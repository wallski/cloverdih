#include "state.h"
#include "../core/log.h"

#include <windows.h>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <map>
#include <atomic>
#include <utility>
#include <vector>

namespace Game {

    static Mono::Class g_gameDataClass;
    static Mono::Class g_gameplayDataClass;
    static Mono::Class g_gameplayMasterClass;
    static Mono::Class g_bigIntClass;

    static ObjectView g_gameDataView;
    static ObjectView g_gameplayDataView;
    static ObjectView g_gameplayMasterView;

    static bool g_initialized = false;
    static std::mutex g_lock;
    static int g_headerSize = 16;

    struct MirrorKey
    {
        const void* instance;
        const FieldNode* node;

        bool operator<(const MirrorKey& other) const
        {
            if (instance != other.instance)
            {
                return instance < other.instance;
            }
            return node < other.node;
        }
    };

    struct MirrorCell
    {
        double number = 0.0;
        bool boolean = false;
        bool touched = false;
    };

    struct PendingWrite
    {
        MonoObject* instance = nullptr;
        const FieldNode* node = nullptr;
        double number = 0.0;
        bool boolean = false;
        bool isBool = false;
    };

    static std::mutex g_mirrorLock;
    static std::map<MirrorKey, MirrorCell> g_mirror;
    static std::mutex g_writeLock;
    static std::vector<PendingWrite> g_writes;

    static std::atomic<MonoObject*> g_mirrorGameData{ nullptr };
    static std::atomic<MonoObject*> g_mirrorGameplayData{ nullptr };
    static std::atomic<MonoObject*> g_mirrorGameplayMaster{ nullptr };

    static Kind Classify(int monoKind, bool isEnum)
    {
        if (isEnum)
        {
            return Kind::Enum;
        }

        switch (monoKind)
        {
        case Mono::TypeBoolean: return Kind::Bool;
        case Mono::TypeChar: return Kind::Char;
        case Mono::TypeI1: return Kind::SByte;
        case Mono::TypeU1: return Kind::Byte;
        case Mono::TypeI2: return Kind::Short;
        case Mono::TypeU2: return Kind::UShort;
        case Mono::TypeI4: return Kind::Int;
        case Mono::TypeU4: return Kind::UInt;
        case Mono::TypeI8: return Kind::Long;
        case Mono::TypeU8: return Kind::ULong;
        case Mono::TypeR4: return Kind::Float;
        case Mono::TypeR8: return Kind::Double;
        case Mono::TypeString: return Kind::String;
        case Mono::TypeValueType: return Kind::Value;
        case Mono::TypeClass:
        case Mono::TypeObject: return Kind::Object;
        case Mono::TypeArray:
        case Mono::TypeSzArray: return Kind::Array;
        default: return Kind::Unknown;
        }
    }

    static bool IsEnum(Mono::Class klass)
    {
        Mono::Class parent = klass.Parent();
        if (!parent.Valid())
        {
            return false;
        }
        const char* ns = parent.NameSpace();
        const char* name = parent.Name();
        return ns && name && strcmp(ns, "System") == 0 && strcmp(name, "Enum") == 0;
    }

    static int SizeOf(int monoKind, Mono::Class klass)
    {
        switch (monoKind)
        {
        case Mono::TypeBoolean:
        case Mono::TypeI1:
        case Mono::TypeU1: return 1;
        case Mono::TypeChar:
        case Mono::TypeI2:
        case Mono::TypeU2: return 2;
        case Mono::TypeI4:
        case Mono::TypeU4:
        case Mono::TypeR4: return 4;
        case Mono::TypeI8:
        case Mono::TypeU8:
        case Mono::TypeR8: return 8;
        case Mono::TypeString:
        case Mono::TypeClass:
        case Mono::TypeObject:
        case Mono::TypeArray:
        case Mono::TypeSzArray: return static_cast<int>(sizeof(void*));
        case Mono::TypeValueType: return klass.Valid() ? klass.ValueSize() : 0;
        default: return static_cast<int>(sizeof(void*));
        }
    }

    static std::string TypeName(MonoType* type)
    {
        if (!type)
        {
            return std::string();
        }
        char* name = Mono::g.type_get_name(type);
        if (!name)
        {
            return std::string();
        }
        std::string result(name);
        Mono::g.free(name);
        return result;
    }

    static bool IsLeafKind(Kind kind)
    {
        switch (kind)
        {
        case Kind::Bool:
        case Kind::SByte:
        case Kind::Byte:
        case Kind::Short:
        case Kind::UShort:
        case Kind::Int:
        case Kind::UInt:
        case Kind::Long:
        case Kind::ULong:
        case Kind::Float:
        case Kind::Double:
        case Kind::Char:
        case Kind::String:
        case Kind::Enum:
            return true;
        default:
            return false;
        }
    }

    static void ExpandValue(FieldNode& node, Mono::Class valueClass, int depth)
    {
        if (!valueClass.Valid() || depth > 3)
        {
            return;
        }

        for (Mono::Field field : valueClass.Fields())
        {
            if (field.IsStatic())
            {
                continue;
            }

            int monoKind = field.TypeKind();
            Mono::Class typeClass = Mono::Class(field.TypeClass());
            bool isEnum = typeClass.Valid() && IsEnum(typeClass);

            FieldNode child;
            child.name = field.Name();
            child.typeName = TypeName(field.Type());
            child.monoKind = monoKind;
            child.kind = Classify(monoKind, isEnum);
            child.isStatic = false;
            child.rootField = node.rootField;
            child.rootSize = node.rootSize;
            child.size = SizeOf(monoKind, typeClass);
            child.offsets = node.offsets;
            child.offsets.push_back(field.Offset());

            if (child.kind == Kind::Value)
            {
                ExpandValue(child, typeClass, depth + 1);
            }

            node.children.push_back(child);
        }
    }

    static FieldNode BuildNode(Mono::Field field)
    {
        FieldNode node;
        node.name = field.Name();
        node.typeName = TypeName(field.Type());
        node.monoKind = field.TypeKind();
        node.isStatic = field.IsStatic();

        Mono::Class typeClass = Mono::Class(field.TypeClass());
        bool isEnum = typeClass.Valid() && IsEnum(typeClass);
        node.kind = Classify(node.monoKind, isEnum);
        node.size = SizeOf(node.monoKind, typeClass);
        node.rootField = field;
        node.rootSize = node.size;
        node.isBigInteger = (node.typeName == "System.Numerics.BigInteger");

        if (node.kind == Kind::Value)
        {
            node.rootSize = typeClass.Valid() ? typeClass.ValueSize() : node.size;
            ExpandValue(node, typeClass, 0);
        }

        return node;
    }

    static void BuildView(ObjectView& view, Mono::Class klass, const char* name)
    {
        view.name = name;
        view.klass = klass;
        view.instance = nullptr;
        view.fields.clear();

        if (!klass.Valid())
        {
            return;
        }

        for (Mono::Field field : klass.Fields())
        {
            view.fields.push_back(BuildNode(field));
        }
    }

    static MonoObject* ReadObjectField(Mono::Class klass, MonoObject* instance, const char* name)
    {
        if (!klass.Valid())
        {
            return nullptr;
        }
        Mono::Field field = klass.FieldByName(name);
        if (!field.Valid())
        {
            return nullptr;
        }
        MonoObject* value = nullptr;
        if (!field.Get(instance, value))
        {
            return nullptr;
        }
        return value;
    }

    static Mono::Class FindGameClass(const char* name)
    {
        Mono::Class klass = Mono::FindClass("Assembly-CSharp", "", name);
        if (!klass.Valid())
        {
            Log::Error("resolve: class missing: %s", name);
        }
        return klass;
    }

    bool Init()
    {
        std::lock_guard<std::mutex> guard(g_lock);
        if (g_initialized)
        {
            return true;
        }

        if (!Mono::AttachThread())
        {
            return false;
        }

        g_gameDataClass = FindGameClass("GameData");
        g_gameplayDataClass = FindGameClass("GameplayData");
        g_gameplayMasterClass = FindGameClass("GameplayMaster");
        g_bigIntClass = Mono::FindClass("System.Numerics", "System.Numerics", "BigInteger");

        Log::Info("resolve: GameData=%s GameplayData=%s GameplayMaster=%s BigInteger=%s",
            g_gameDataClass.Valid() ? "ok" : "missing",
            g_gameplayDataClass.Valid() ? "ok" : "missing",
            g_gameplayMasterClass.Valid() ? "ok" : "missing",
            g_bigIntClass.Valid() ? "ok" : "missing");

        if (g_bigIntClass.Valid() && Mono::g.class_instance_size && Mono::g.class_value_size)
        {
            const int boxed = Mono::g.class_instance_size(g_bigIntClass.Raw());
            const int value = Mono::g.class_value_size(g_bigIntClass.Raw(), nullptr);
            if (boxed > value && value > 0)
            {
                g_headerSize = boxed - value;
            }
        }
        Log::Info("resolve: object header=%d byte(s)", g_headerSize);

        if (!g_gameDataClass.Valid() || !g_gameplayDataClass.Valid())
        {
            return false;
        }

        BuildView(g_gameDataView, g_gameDataClass, "GameData");
        BuildView(g_gameplayDataView, g_gameplayDataClass, "GameplayData");
        BuildView(g_gameplayMasterView, g_gameplayMasterClass, "GameplayMaster");

        Log::Info("game classes resolved (GameData=%d fields, GameplayData=%d fields, GameplayMaster=%d fields)",
            static_cast<int>(g_gameDataView.fields.size()),
            static_cast<int>(g_gameplayDataView.fields.size()),
            static_cast<int>(g_gameplayMasterView.fields.size()));

        Mono::Field instField = g_gameDataClass.FieldByName("inst");
        MonoObject* instValue = nullptr;
        const bool instRead = instField.Valid() && instField.Get(nullptr, instValue);
        Log::Info("resolve: GameData name='%s' ns='%s' instField=%d instRead=%d inst=%p vtable=%p",
            g_gameDataClass.Name(), g_gameDataClass.NameSpace(),
            instField.Valid() ? 1 : 0, instRead ? 1 : 0,
            instValue, static_cast<void*>(g_gameDataClass.VTable()));

        g_initialized = true;
        return true;
    }

    bool Ready()
    {
        return g_initialized;
    }

    static const char* kInstanceNames[] = { "inst", "instance", "_instance", "Instance", "i" };

    static MonoObject* RealGameDataInstance()
    {
        if (!g_gameDataClass.Valid())
        {
            return nullptr;
        }

        for (const char* name : kInstanceNames)
        {
            Mono::Field field = g_gameDataClass.FieldByName(name);
            if (!field.Valid())
            {
                continue;
            }
            MonoObject* value = nullptr;
            if (field.Get(nullptr, value) && value)
            {
                return value;
            }
        }
        return nullptr;
    }

    MonoObject* GameDataInstance()
    {
        return g_mirrorGameData.load();
    }

    static MonoObject* RealGameplayData(MonoObject* data)
    {
        if (!data)
        {
            return nullptr;
        }

        const char* names[] = { "gameplayData", "gameplay", "data", "gd" };
        for (const char* name : names)
        {
            MonoObject* value = ReadObjectField(g_gameDataClass, data, name);
            if (value)
            {
                return value;
            }
        }
        return nullptr;
    }

    MonoObject* GameplayData()
    {
        return g_mirrorGameplayData.load();
    }

    static MonoObject* RealGameplayMaster()
    {
        if (!g_gameplayMasterClass.Valid())
        {
            return nullptr;
        }

        for (const char* name : kInstanceNames)
        {
            Mono::Field field = g_gameplayMasterClass.FieldByName(name);
            if (!field.Valid())
            {
                continue;
            }
            MonoObject* value = nullptr;
            if (field.Get(nullptr, value) && value)
            {
                return value;
            }
        }
        return nullptr;
    }

    MonoObject* GameplayMaster()
    {
        return g_mirrorGameplayMaster.load();
    }

    MonoObject* PlayerState()
    {
        MonoObject* data = RealGameDataInstance();
        if (!data)
        {
            return nullptr;
        }

        const char* names[] = { "playerState", "playerData", "player", "playerProgress" };
        for (const char* name : names)
        {
            MonoObject* value = ReadObjectField(g_gameDataClass, data, name);
            if (value)
            {
                return value;
            }
        }
        return nullptr;
    }

    const ObjectView* ViewGameplayData()
    {
        return &g_gameplayDataView;
    }

    const ObjectView* ViewGameplayMaster()
    {
        return &g_gameplayMasterView;
    }

    const ObjectView* ViewGameData()
    {
        return &g_gameDataView;
    }

    const FieldNode* Find(const ObjectView& view, const std::string& name)
    {
        for (const FieldNode& node : view.fields)
        {
            if (node.name == name)
            {
                return &node;
            }
        }
        return nullptr;
    }

    static int TotalOffset(const FieldNode& node)
    {
        int total = 0;
        for (int offset : node.offsets)
        {
            total += offset;
        }

        total -= g_headerSize * static_cast<int>(node.offsets.size());
        return total;
    }

    bool ReadField(MonoObject* instance, const FieldNode& node, void* out, int size)
    {
        if (node.rootSize <= 0)
        {
            return false;
        }

        std::vector<unsigned char> buffer(static_cast<size_t>(node.rootSize), 0);
        if (!node.rootField.Read(instance, buffer.data(), node.rootSize))
        {
            return false;
        }

        const int offset = TotalOffset(node);
        if (offset < 0 || offset + size > node.rootSize)
        {
            return false;
        }

        memcpy(out, buffer.data() + offset, static_cast<size_t>(size));
        return true;
    }

    bool WriteField(MonoObject* instance, const FieldNode& node, const void* in, int size)
    {
        if (node.rootSize <= 0)
        {
            return false;
        }

        std::vector<unsigned char> buffer(static_cast<size_t>(node.rootSize), 0);
        if (!node.rootField.Read(instance, buffer.data(), node.rootSize))
        {
            return false;
        }

        const int offset = TotalOffset(node);
        if (offset < 0 || offset + size > node.rootSize)
        {
            return false;
        }

        memcpy(buffer.data() + offset, in, static_cast<size_t>(size));
        return node.rootField.Write(instance, buffer.data(), node.rootSize);
    }

    bool ReadFloat(MonoObject* instance, const FieldNode& node, float& out)
    {
        if (node.kind == Kind::Float)
        {
            return ReadField(instance, node, &out, 4);
        }
        if (node.kind == Kind::Double)
        {
            double value = 0.0;
            if (!ReadField(instance, node, &value, 8))
            {
                return false;
            }
            out = static_cast<float>(value);
            return true;
        }
        return false;
    }

    bool WriteFloat(MonoObject* instance, const FieldNode& node, float value)
    {
        if (node.kind == Kind::Float)
        {
            return WriteField(instance, node, &value, 4);
        }
        if (node.kind == Kind::Double)
        {
            double wide = static_cast<double>(value);
            return WriteField(instance, node, &wide, 8);
        }
        return false;
    }

    bool ReadInt(MonoObject* instance, const FieldNode& node, int& out)
    {
        switch (node.kind)
        {
        case Kind::Int:
        case Kind::UInt:
            return ReadField(instance, node, &out, 4);
        case Kind::Short:
        case Kind::UShort:
        {
            short value = 0;
            if (!ReadField(instance, node, &value, 2))
            {
                return false;
            }
            out = value;
            return true;
        }
        case Kind::Byte:
        case Kind::SByte:
        {
            unsigned char value = 0;
            if (!ReadField(instance, node, &value, 1))
            {
                return false;
            }
            out = value;
            return true;
        }
        case Kind::Bool:
        {
            bool value = false;
            if (!ReadField(instance, node, &value, 1))
            {
                return false;
            }
            out = value ? 1 : 0;
            return true;
        }
        case Kind::Long:
        {
            long long value = 0;
            if (!ReadField(instance, node, &value, 8))
            {
                return false;
            }
            out = static_cast<int>(value);
            return true;
        }
        default:
            return false;
        }
    }

    bool WriteInt(MonoObject* instance, const FieldNode& node, int value)
    {
        switch (node.kind)
        {
        case Kind::Int:
        case Kind::UInt:
            return WriteField(instance, node, &value, 4);
        case Kind::Short:
        case Kind::UShort:
        {
            short narrow = static_cast<short>(value);
            return WriteField(instance, node, &narrow, 2);
        }
        case Kind::Byte:
        case Kind::SByte:
        {
            unsigned char narrow = static_cast<unsigned char>(value);
            return WriteField(instance, node, &narrow, 1);
        }
        case Kind::Bool:
        {
            bool flag = value != 0;
            return WriteField(instance, node, &flag, 1);
        }
        case Kind::Long:
        {
            long long wide = value;
            return WriteField(instance, node, &wide, 8);
        }
        default:
            return false;
        }
    }

    bool ReadLong(MonoObject* instance, const FieldNode& node, long long& out)
    {
        switch (node.kind)
        {
        case Kind::Long:
        case Kind::ULong:
            return ReadField(instance, node, &out, 8);
        case Kind::Int:
        case Kind::UInt:
        {
            int value = 0;
            if (!ReadField(instance, node, &value, 4))
            {
                return false;
            }
            out = value;
            return true;
        }
        default:
        {
            int value = 0;
            if (!ReadInt(instance, node, value))
            {
                return false;
            }
            out = value;
            return true;
        }
        }
    }

    bool WriteLong(MonoObject* instance, const FieldNode& node, long long value)
    {
        switch (node.kind)
        {
        case Kind::Long:
        case Kind::ULong:
            return WriteField(instance, node, &value, 8);
        case Kind::Int:
        case Kind::UInt:
        {
            int narrow = static_cast<int>(value);
            return WriteField(instance, node, &narrow, 4);
        }
        default:
            return WriteInt(instance, node, static_cast<int>(value));
        }
    }

    static bool RealReadBool(MonoObject* instance, const FieldNode& node, bool& out)
    {
        if (node.kind != Kind::Bool)
        {
            return false;
        }
        return ReadField(instance, node, &out, 1);
    }

    static bool RealWriteBool(MonoObject* instance, const FieldNode& node, bool value)
    {
        if (node.kind != Kind::Bool)
        {
            return false;
        }
        return WriteField(instance, node, &value, 1);
    }

    static const FieldNode* PrimaryNumeric(const FieldNode& node)
    {
        if (node.kind == Kind::Value && !node.children.empty())
        {
            const FieldNode* best = nullptr;
            int bestSize = -1;
            for (const FieldNode& child : node.children)
            {
                const FieldNode* candidate = &child;
                if (child.kind == Kind::Value)
                {
                    candidate = PrimaryNumeric(child);
                }
                if (!candidate)
                {
                    continue;
                }
                switch (candidate->kind)
                {
                case Kind::Long:
                case Kind::ULong:
                case Kind::Int:
                case Kind::UInt:
                case Kind::Short:
                case Kind::UShort:
                case Kind::Byte:
                case Kind::SByte:
                case Kind::Double:
                case Kind::Float:
                    if (candidate->size > bestSize)
                    {
                        best = candidate;
                        bestSize = candidate->size;
                    }
                    break;
                default:
                    break;
                }
            }
            return best;
        }

        if (IsLeafKind(node.kind))
        {
            return &node;
        }
        return nullptr;
    }

    static bool ReadNumeric(MonoObject* instance, const FieldNode& node, double& out)
    {
        switch (node.kind)
        {
        case Kind::Float:
        {
            float value = 0.0f;
            if (!ReadField(instance, node, &value, 4)) return false;
            out = value;
            return true;
        }
        case Kind::Double:
        {
            double value = 0.0;
            if (!ReadField(instance, node, &value, 8)) return false;
            out = value;
            return true;
        }
        case Kind::Long:
        case Kind::ULong:
        {
            long long value = 0;
            if (!ReadField(instance, node, &value, 8)) return false;
            out = static_cast<double>(value);
            return true;
        }
        case Kind::Int:
        case Kind::UInt:
        {
            int value = 0;
            if (!ReadField(instance, node, &value, 4)) return false;
            out = value;
            return true;
        }
        case Kind::Short:
        case Kind::UShort:
        {
            short value = 0;
            if (!ReadField(instance, node, &value, 2)) return false;
            out = value;
            return true;
        }
        case Kind::Byte:
        case Kind::SByte:
        {
            unsigned char value = 0;
            if (!ReadField(instance, node, &value, 1)) return false;
            out = value;
            return true;
        }
        default:
            return false;
        }
    }

    static bool WriteNumeric(MonoObject* instance, const FieldNode& node, double value)
    {
        switch (node.kind)
        {
        case Kind::Float:
        {
            float narrow = static_cast<float>(value);
            return WriteField(instance, node, &narrow, 4);
        }
        case Kind::Double:
            return WriteField(instance, node, &value, 8);
        case Kind::Long:
        case Kind::ULong:
        {
            long long wide = static_cast<long long>(value);
            return WriteField(instance, node, &wide, 8);
        }
        case Kind::Int:
        case Kind::UInt:
        {
            int narrow = static_cast<int>(value);
            return WriteField(instance, node, &narrow, 4);
        }
        case Kind::Short:
        case Kind::UShort:
        {
            short narrow = static_cast<short>(value);
            return WriteField(instance, node, &narrow, 2);
        }
        case Kind::Byte:
        case Kind::SByte:
        {
            unsigned char narrow = static_cast<unsigned char>(value);
            return WriteField(instance, node, &narrow, 1);
        }
        default:
            return false;
        }
    }

    static bool RealBigIntGet(MonoObject* instance, const FieldNode& node, double& out)
    {
        if (!g_bigIntClass.Valid() || node.rootSize <= 0 || !instance)
        {
            return false;
        }

        std::vector<unsigned char> buffer(static_cast<size_t>(node.rootSize), 0);
        if (!node.rootField.Read(instance, buffer.data(), node.rootSize))
        {
            return false;
        }

        MonoObject* boxed = g_bigIntClass.NewObject();
        if (!boxed)
        {
            return false;
        }

        void* dest = Mono::g.object_unbox(boxed);
        if (!dest)
        {
            return false;
        }
        memcpy(dest, buffer.data(), static_cast<size_t>(node.rootSize));

        MonoMethod* toString = g_bigIntClass.Method("ToString", 0);
        if (!toString)
        {
            return false;
        }

        MonoObject* exception = nullptr;
        MonoObject* text = g_bigIntClass.Invoke(dest, toString, nullptr, &exception);
        if (exception || !text)
        {
            return false;
        }

        char* utf8 = Mono::g.string_to_utf8(reinterpret_cast<MonoString*>(text));
        if (!utf8)
        {
            return false;
        }

        out = strtod(utf8, nullptr);
        Mono::g.free(utf8);
        return true;
    }

    static bool RealBigIntSet(MonoObject* instance, const FieldNode& node, long long value)
    {
        if (!g_bigIntClass.Valid() || node.rootSize <= 0 || !instance)
        {
            return false;
        }

        MonoMethod* parse = g_bigIntClass.MethodWithParam("Parse", 1, Mono::TypeString);
        if (!parse)
        {
            parse = g_bigIntClass.Method("Parse", 1);
        }
        if (!parse)
        {
            return false;
        }

        char text[32];
        _snprintf_s(text, sizeof(text), _TRUNCATE, "%lld", value);

        MonoString* str = Mono::g.string_new(Mono::Domain(), text);
        if (!str)
        {
            return false;
        }

        void* args[1] = { reinterpret_cast<void*>(str) };
        MonoObject* exception = nullptr;
        MonoObject* result = g_bigIntClass.Invoke(nullptr, parse, args, &exception);
        if (exception || !result)
        {
            return false;
        }

        void* data = Mono::g.object_unbox(result);
        if (!data)
        {
            return false;
        }

        return node.rootField.Write(instance, data, node.rootSize);
    }

    static MirrorCell ComputeCell(const void* instancePtr, const FieldNode& node)
    {
        MirrorCell cell;
        MonoObject* instance = const_cast<MonoObject*>(static_cast<const MonoObject*>(instancePtr));
        if (!instance)
        {
            return cell;
        }

        if (node.kind == Kind::Bool)
        {
            bool value = false;
            if (RealReadBool(instance, node, value))
            {
                cell.boolean = value;
                cell.number = value ? 1.0 : 0.0;
            }
            return cell;
        }

        double value = 0.0;
        if (node.isBigInteger)
        {
            if (RealBigIntGet(instance, node, value))
            {
                cell.number = value;
            }
            return cell;
        }

        const FieldNode* primary = PrimaryNumeric(node);
        if (primary && ReadNumeric(instance, *primary, value))
        {
            cell.number = value;
        }
        return cell;
    }

    static void ApplyWrite(const PendingWrite& write)
    {
        if (!write.instance || !write.node)
        {
            return;
        }

        const FieldNode& node = *write.node;
        if (write.isBool)
        {
            RealWriteBool(write.instance, node, write.boolean);
            return;
        }
        if (node.isBigInteger)
        {
            RealBigIntSet(write.instance, node, static_cast<long long>(write.number));
            return;
        }
        const FieldNode* primary = PrimaryNumeric(node);
        if (primary)
        {
            WriteNumeric(write.instance, *primary, write.number);
        }
    }

    static bool IsLiveRoot(const void* instance)
    {
        if (!instance)
        {
            return false;
        }
        return instance == g_mirrorGameData.load()
            || instance == g_mirrorGameplayData.load()
            || instance == g_mirrorGameplayMaster.load();
    }

    void Tick()
    {
        if (!g_initialized || !Mono::AttachThread())
        {
            return;
        }

        MonoObject* gameData = RealGameDataInstance();
        MonoObject* gameplayData = RealGameplayData(gameData);
        MonoObject* gameplayMaster = RealGameplayMaster();

        g_mirrorGameData.store(gameData);
        g_mirrorGameplayData.store(gameplayData);
        g_mirrorGameplayMaster.store(gameplayMaster);

        static MonoObject* prevGameData = nullptr;
        static MonoObject* prevGameplayData = nullptr;
        static MonoObject* prevGameplayMaster = nullptr;
        static bool havePrevious = false;

        const bool changed = havePrevious &&
            (gameData != prevGameData
                || gameplayData != prevGameplayData
                || gameplayMaster != prevGameplayMaster);

        prevGameData = gameData;
        prevGameplayData = gameplayData;
        prevGameplayMaster = gameplayMaster;
        havePrevious = true;

        if (changed)
        {
            {
                std::lock_guard<std::mutex> guard(g_writeLock);
                g_writes.clear();
            }
            {
                std::lock_guard<std::mutex> guard(g_mirrorLock);
                g_mirror.clear();
            }
            Log::Info("tick: root instance changed, dropped stale writes and mirror");
        }

        std::vector<PendingWrite> writes;
        {
            std::lock_guard<std::mutex> guard(g_writeLock);
            writes.swap(g_writes);
        }
        for (const PendingWrite& write : writes)
        {
            if (IsLiveRoot(write.instance))
            {
                ApplyWrite(write);
            }
        }

        std::vector<MirrorKey> keys;
        {
            std::lock_guard<std::mutex> guard(g_mirrorLock);
            for (auto& entry : g_mirror)
            {
                if (entry.second.touched)
                {
                    entry.second.touched = false;
                    keys.push_back(entry.first);
                }
            }
        }

        std::vector<std::pair<MirrorKey, MirrorCell>> refreshed;
        refreshed.reserve(keys.size());
        for (const MirrorKey& key : keys)
        {
            if (!IsLiveRoot(key.instance))
            {
                continue;
            }
            refreshed.emplace_back(key, ComputeCell(key.instance, *key.node));
        }

        {
            std::lock_guard<std::mutex> guard(g_mirrorLock);
            for (const auto& entry : refreshed)
            {
                auto it = g_mirror.find(entry.first);
                if (it != g_mirror.end())
                {
                    it->second.number = entry.second.number;
                    it->second.boolean = entry.second.boolean;
                }
            }
        }
    }

    static bool MirrorGetNumber(MonoObject* instance, const FieldNode& node, double& out)
    {
        if (!instance)
        {
            return false;
        }

        std::lock_guard<std::mutex> guard(g_mirrorLock);
        MirrorKey key{ instance, &node };
        auto it = g_mirror.find(key);
        if (it == g_mirror.end())
        {
            MirrorCell cell;
            cell.touched = true;
            g_mirror.emplace(key, cell);
            out = 0.0;
            return true;
        }
        it->second.touched = true;
        out = it->second.number;
        return true;
    }

    static bool MirrorGetBool(MonoObject* instance, const FieldNode& node, bool& out)
    {
        if (!instance || node.kind != Kind::Bool)
        {
            return false;
        }

        std::lock_guard<std::mutex> guard(g_mirrorLock);
        MirrorKey key{ instance, &node };
        auto it = g_mirror.find(key);
        if (it == g_mirror.end())
        {
            MirrorCell cell;
            cell.touched = true;
            g_mirror.emplace(key, cell);
            out = false;
            return true;
        }
        it->second.touched = true;
        out = it->second.boolean;
        return true;
    }

    static void EnqueueWrite(MonoObject* instance, const FieldNode& node, double number, bool boolean, bool isBool)
    {
        if (!instance)
        {
            return;
        }

        {
            std::lock_guard<std::mutex> mirrorGuard(g_mirrorLock);
            MirrorKey key{ instance, &node };
            auto it = g_mirror.find(key);
            if (it != g_mirror.end())
            {
                if (isBool)
                {
                    it->second.boolean = boolean;
                }
                else
                {
                    it->second.number = number;
                }
            }
        }

        std::lock_guard<std::mutex> guard(g_writeLock);
        PendingWrite write;
        write.instance = instance;
        write.node = &node;
        write.number = number;
        write.boolean = boolean;
        write.isBool = isBool;
        g_writes.push_back(write);
    }

    bool ReadNumber(MonoObject* instance, const ObjectView& view, const char* name, double& out)
    {
        const FieldNode* node = Find(view, name);
        if (!node)
        {
            return false;
        }
        return MirrorGetNumber(instance, *node, out);
    }

    bool WriteNumber(MonoObject* instance, const ObjectView& view, const char* name, double value)
    {
        const FieldNode* node = Find(view, name);
        if (!node)
        {
            return false;
        }
        EnqueueWrite(instance, *node, value, false, false);
        return true;
    }

    bool ReadNodeValue(MonoObject* instance, const FieldNode& node, double& out)
    {
        return MirrorGetNumber(instance, node, out);
    }

    bool WriteNodeValue(MonoObject* instance, const FieldNode& node, double value)
    {
        EnqueueWrite(instance, node, value, false, false);
        return true;
    }

    bool BigIntGet(MonoObject* instance, const FieldNode& node, double& out)
    {
        return MirrorGetNumber(instance, node, out);
    }

    bool BigIntSet(MonoObject* instance, const FieldNode& node, long long value)
    {
        EnqueueWrite(instance, node, static_cast<double>(value), false, false);
        return true;
    }

    bool ReadBool(MonoObject* instance, const FieldNode& node, bool& out)
    {
        return MirrorGetBool(instance, node, out);
    }

    bool WriteBool(MonoObject* instance, const FieldNode& node, bool value)
    {
        EnqueueWrite(instance, node, value ? 1.0 : 0.0, value, true);
        return true;
    }

    bool GetCoins(double& out)
    {
        const FieldNode* node = Find(*ViewGameplayData(), "coins");
        if (!node)
        {
            return false;
        }
        return MirrorGetNumber(GameplayData(), *node, out);
    }

    bool SetCoins(double value)
    {
        const FieldNode* node = Find(*ViewGameplayData(), "coins");
        if (!node)
        {
            return false;
        }
        EnqueueWrite(GameplayData(), *node, value, false, false);
        return true;
    }

    bool GetNumber(const char* name, double& out)
    {
        const FieldNode* node = Find(*ViewGameplayData(), name);
        if (!node)
        {
            return false;
        }
        return MirrorGetNumber(GameplayData(), *node, out);
    }

    bool SetNumber(const char* name, double value)
    {
        const FieldNode* node = Find(*ViewGameplayData(), name);
        if (!node)
        {
            return false;
        }
        EnqueueWrite(GameplayData(), *node, value, false, false);
        return true;
    }

    bool GetMasterNumber(const char* name, double& out)
    {
        const FieldNode* node = Find(*ViewGameplayMaster(), name);
        if (!node)
        {
            return false;
        }
        return MirrorGetNumber(GameplayMaster(), *node, out);
    }

    bool SetMasterNumber(const char* name, double value)
    {
        const FieldNode* node = Find(*ViewGameplayMaster(), name);
        if (!node)
        {
            return false;
        }
        EnqueueWrite(GameplayMaster(), *node, value, false, false);
        return true;
    }

    bool GetGameNumber(const char* name, double& out)
    {
        const FieldNode* node = Find(*ViewGameData(), name);
        if (!node)
        {
            return false;
        }
        return MirrorGetNumber(GameDataInstance(), *node, out);
    }

    bool SetGameNumber(const char* name, double value)
    {
        const FieldNode* node = Find(*ViewGameData(), name);
        if (!node)
        {
            return false;
        }
        EnqueueWrite(GameDataInstance(), *node, value, false, false);
        return true;
    }

    bool GetTickets(int& out)
    {
        double value = 0.0;
        if (!GetNumber("cloverTickets", value))
        {
            return false;
        }
        out = static_cast<int>(value);
        return true;
    }

    bool SetTickets(int value)
    {
        return SetNumber("cloverTickets", static_cast<double>(value));
    }

    bool GetSpins(int& out)
    {
        double value = 0.0;
        if (!GetNumber("spinsLeft", value))
        {
            return false;
        }
        out = static_cast<int>(value);
        return true;
    }

    bool SetSpins(int value)
    {
        return SetNumber("spinsLeft", static_cast<double>(value));
    }
}
