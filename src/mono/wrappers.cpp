#include "wrappers.h"
#include "../core/log.h"

#include <windows.h>
#include <cstring>
#include <mutex>

namespace Mono {

    static thread_local bool g_attached = false;

    bool AttachThread()
    {
        if (!Ready())
        {
            return false;
        }

        if (g_attached)
        {
            return true;
        }

        MonoDomain* domain = Domain();
        if (!domain)
        {
            return false;
        }

        if (g.thread_attach)
        {
            g.thread_attach(domain);
        }
        g_attached = true;
        return true;
    }

    void DetachThread()
    {
        if (g_attached && g.thread_detach)
        {
            g.thread_detach(nullptr);
        }
        g_attached = false;
    }

    bool IsAttached()
    {
        return g_attached;
    }

    static bool SameAssembly(const char* name, const char* want)
    {
        if (!name || !want)
        {
            return false;
        }

        size_t nameLen = strlen(name);
        size_t wantLen = strlen(want);
        if (nameLen > 4 && _stricmp(name + nameLen - 4, ".dll") == 0)
        {
            nameLen -= 4;
        }
        if (wantLen > 4 && _stricmp(want + wantLen - 4, ".dll") == 0)
        {
            wantLen -= 4;
        }
        if (nameLen != wantLen)
        {
            return false;
        }
        return _strnicmp(name, want, wantLen) == 0;
    }

    MonoImage* FindImage(const char* assemblyName)
    {
        struct Context {
            const char* want;
            MonoImage* found;
        } ctx = { assemblyName, nullptr };

        g.assembly_foreach(
            [](MonoAssembly* assembly, void* user) {
                auto* c = static_cast<Context*>(user);
                if (c->found)
                {
                    return;
                }
                MonoImage* image = g.assembly_get_image(assembly);
                if (!image)
                {
                    return;
                }
                const char* name = g.image_get_name(image);
                if (SameAssembly(name, c->want))
                {
                    c->found = image;
                }
            },
            &ctx);

        return ctx.found;
    }

    static const int kTypeDefTable = 0x02;
    static const int kTypeDefNameColumn = 1;
    static const int kTypeDefNamespaceColumn = 2;
    static const unsigned int kTypeDefToken = 0x02000000u;

    static MonoClass* FindClassByMetadata(MonoImage* image, const char* nameSpace, const char* name)
    {
        if (!image || !name || !nameSpace)
        {
            return nullptr;
        }

        if (!g.image_get_table_info || !g.table_info_get_rows ||
            !g.metadata_decode_row_col || !g.metadata_string_heap || !g.class_get)
        {
            return nullptr;
        }

        const void* table = g.image_get_table_info(image, kTypeDefTable);
        if (!table)
        {
            return nullptr;
        }

        const unsigned int rows = g.table_info_get_rows(table);
        for (unsigned int index = 0; index < rows; ++index)
        {
            const char* typeName = g.metadata_string_heap(
                image, g.metadata_decode_row_col(table, static_cast<int>(index), kTypeDefNameColumn));
            if (!typeName || strcmp(typeName, name) != 0)
            {
                continue;
            }

            if (nameSpace[0] != '\0')
            {
                const char* typeNamespace = g.metadata_string_heap(
                    image, g.metadata_decode_row_col(table, static_cast<int>(index), kTypeDefNamespaceColumn));
                if (!typeNamespace || strcmp(typeNamespace, nameSpace) != 0)
                {
                    continue;
                }
            }

            MonoClass* klass = g.class_get(image, kTypeDefToken | (index + 1));
            if (klass)
            {
                return klass;
            }
        }

        return nullptr;
    }

    static MonoClass* SearchClassTree(MonoClass* klass, const char* nameSpace, const char* name)
    {
        if (!klass)
        {
            return nullptr;
        }

        const char* className = g.class_get_name(klass);
        if (className && strcmp(className, name) == 0)
        {
            const char* classNamespace = g.class_get_namespace(klass);
            if (nameSpace[0] == '\0' || (classNamespace && strcmp(classNamespace, nameSpace) == 0))
            {
                return klass;
            }
        }

        if (!g.class_get_nested_types)
        {
            return nullptr;
        }

        void* iter = nullptr;
        MonoClass* nested = nullptr;
        while ((nested = static_cast<MonoClass*>(g.class_get_nested_types(klass, &iter))) != nullptr)
        {
            MonoClass* found = SearchClassTree(nested, nameSpace, name);
            if (found)
            {
                return found;
            }
        }
        return nullptr;
    }

    static MonoClass* FindClassByTree(MonoImage* image, const char* nameSpace, const char* name)
    {
        if (!image || !name || !nameSpace || !g.class_from_name ||
            !g.image_get_table_info || !g.table_info_get_rows ||
            !g.metadata_decode_row_col || !g.metadata_string_heap)
        {
            return nullptr;
        }

        const void* table = g.image_get_table_info(image, kTypeDefTable);
        if (!table)
        {
            return nullptr;
        }

        const unsigned int rows = g.table_info_get_rows(table);
        for (unsigned int index = 0; index < rows; ++index)
        {
            const char* typeName = g.metadata_string_heap(
                image, g.metadata_decode_row_col(table, static_cast<int>(index), kTypeDefNameColumn));
            if (!typeName)
            {
                continue;
            }

            const char* typeNamespace = g.metadata_string_heap(
                image, g.metadata_decode_row_col(table, static_cast<int>(index), kTypeDefNamespaceColumn));

            MonoClass* top = g.class_from_name(image, typeNamespace ? typeNamespace : "", typeName);
            if (!top)
            {
                continue;
            }

            MonoClass* found = SearchClassTree(top, nameSpace, name);
            if (found)
            {
                return found;
            }
        }
        return nullptr;
    }

    Class FindClass(const char* assemblyName, const char* nameSpace, const char* name)
    {
        MonoImage* image = FindImage(assemblyName);
        if (!image)
        {
            return Class();
        }

        MonoClass* klass = g.class_from_name(image, nameSpace, name);
        if (!klass)
        {
            klass = FindClassByTree(image, nameSpace, name);
        }
        if (!klass)
        {
            klass = FindClassByMetadata(image, nameSpace, name);
        }
        return Class(klass);
    }

    void LogAssemblies()
    {
        if (!g.assembly_foreach || !g.assembly_get_image || !g.image_get_name)
        {
            return;
        }

        g.assembly_foreach(
            [](MonoAssembly* assembly, void*) {
                MonoImage* image = g.assembly_get_image(assembly);
                if (!image)
                {
                    return;
                }
                const char* name = g.image_get_name(image);
                Log::Info("mono: assembly %s", name ? name : "?");
            },
            nullptr);
    }

    std::string ObjectClassName(MonoObject* object)
    {        if (!object)
        {
            return std::string();
        }
        MonoClass* klass = g.object_get_class(object);
        if (!klass)
        {
            return std::string();
        }
        return Class(klass).FullName();
    }

    Field::Field(MonoClass* owner, MonoClassField* field)
        : m_field(field), m_owner(owner)
    {
    }

    const char* Field::Name() const
    {
        return m_field ? g.field_get_name(m_field) : "";
    }

    int Field::Offset() const
    {
        return m_field ? g.field_get_offset(m_field) : -1;
    }

    unsigned int Field::Flags() const
    {
        return m_field ? g.field_get_flags(m_field) : 0;
    }

    MonoType* Field::Type() const
    {
        return m_field ? g.field_get_type(m_field) : nullptr;
    }

    int Field::TypeKind() const
    {
        MonoType* type = Type();
        return type ? g.type_get_type(type) : TypeEnd;
    }

    MonoClass* Field::TypeClass() const
    {
        MonoType* type = Type();
        return type ? g.class_from_mono_type(type) : nullptr;
    }

    bool Field::IsStatic() const
    {
        return (Flags() & 0x10) != 0;
    }

    bool Field::IsPrimitive() const
    {
        switch (TypeKind())
        {
        case TypeBoolean:
        case TypeChar:
        case TypeI1:
        case TypeU1:
        case TypeI2:
        case TypeU2:
        case TypeI4:
        case TypeU4:
        case TypeI8:
        case TypeU8:
        case TypeR4:
        case TypeR8:
            return true;
        default:
            return false;
        }
    }

    bool Field::IsString() const
    {
        return TypeKind() == TypeString;
    }

    bool Field::IsEnum() const
    {
        if (TypeKind() != TypeValueType)
        {
            return false;
        }
        Class parent = Class(TypeClass()).Parent();
        if (!parent.Valid())
        {
            return false;
        }
        const char* name = parent.Name();
        return name && strcmp(name, "Enum") == 0;
    }

    bool Field::Read(MonoObject* instance, void* out, int size) const
    {
        if (!m_field)
        {
            return false;
        }
        if (IsStatic())
        {
            return ReadStatic(out, size);
        }
        if (!instance)
        {
            return false;
        }
        memset(out, 0, size);
        g.field_get_value(instance, m_field, out);
        return true;
    }

    bool Field::Write(MonoObject* instance, const void* in, int size) const
    {
        (void)size;
        if (!m_field)
        {
            return false;
        }
        if (IsStatic())
        {
            return WriteStatic(in, size);
        }
        if (!instance)
        {
            return false;
        }
        g.field_set_value(instance, m_field, const_cast<void*>(in));
        return true;
    }

    bool Field::ReadStatic(void* out, int size) const
    {
        if (!m_field || !m_owner)
        {
            return false;
        }
        MonoVTable* vtable = g.class_vtable(Domain(), m_owner);
        if (!vtable)
        {
            return false;
        }
        memset(out, 0, size);
        g.field_static_get_value(vtable, m_field, out);
        return true;
    }

    bool Field::WriteStatic(const void* in, int size) const
    {
        (void)size;
        if (!m_field || !m_owner)
        {
            return false;
        }
        MonoVTable* vtable = g.class_vtable(Domain(), m_owner);
        if (!vtable)
        {
            return false;
        }
        g.field_static_set_value(vtable, m_field, const_cast<void*>(in));
        return true;
    }

    std::string Field::GetString(MonoObject* instance) const
    {
        if (!IsString())
        {
            return std::string();
        }
        MonoObject* value = nullptr;
        if (!Read(instance, &value, static_cast<int>(sizeof(value))) || !value)
        {
            return std::string();
        }
        auto* str = reinterpret_cast<MonoString*>(value);
        char* utf8 = g.string_to_utf8(str);
        if (!utf8)
        {
            return std::string();
        }
        std::string result(utf8);
        g.free(utf8);
        return result;
    }

    bool Field::SetString(MonoObject* instance, const std::string& value) const
    {
        if (!IsString())
        {
            return false;
        }
        MonoString* str = g.string_new(Domain(), value.c_str());
        if (!str)
        {
            return false;
        }
        MonoObject* object = reinterpret_cast<MonoObject*>(str);
        return Write(instance, &object, static_cast<int>(sizeof(object)));
    }

    Class::Class(MonoClass* klass)
        : m_class(klass)
    {
    }

    const char* Class::Name() const
    {
        return m_class ? g.class_get_name(m_class) : "";
    }

    const char* Class::NameSpace() const
    {
        return m_class ? g.class_get_namespace(m_class) : "";
    }

    std::string Class::FullName() const
    {
        const char* ns = NameSpace();
        const char* name = Name();
        if (ns && ns[0])
        {
            return std::string(ns) + "." + name;
        }
        return std::string(name);
    }

    Class Class::Parent() const
    {
        return m_class ? Class(g.class_get_parent(m_class)) : Class();
    }

    bool Class::IsSubclassOf(const char* ns, const char* name) const
    {
        Class current = *this;
        while (current.Valid())
        {
            const char* cns = current.NameSpace();
            const char* cname = current.Name();
            if (cns && cname && strcmp(cns, ns) == 0 && strcmp(cname, name) == 0)
            {
                return true;
            }
            current = current.Parent();
        }
        return false;
    }

    Field Class::FieldByName(const char* name) const
    {
        if (!m_class)
        {
            return Field();
        }
        MonoClassField* field = g.class_get_field_from_name(m_class, name);
        return Field(m_class, field);
    }

    std::vector<Field> Class::Fields() const
    {
        std::vector<Field> result;
        if (!m_class)
        {
            return result;
        }

        void* iter = nullptr;
        MonoClassField* field = nullptr;
        while ((field = g.class_get_fields(m_class, &iter)) != nullptr)
        {
            result.emplace_back(m_class, field);
        }
        return result;
    }

    MonoVTable* Class::VTable() const
    {
        return m_class ? g.class_vtable(Domain(), m_class) : nullptr;
    }

    void* Class::StaticData() const
    {
        MonoVTable* vtable = VTable();
        return vtable ? g.vtable_get_static_field_data(vtable) : nullptr;
    }

    int Class::InstanceSize() const
    {
        return m_class ? g.class_instance_size(m_class) : 0;
    }

    int Class::ValueSize() const
    {
        return m_class ? g.class_value_size(m_class, nullptr) : 0;
    }

    MonoObject* Class::NewObject() const
    {
        if (!m_class)
        {
            return nullptr;
        }
        return g.object_new(Domain(), m_class);
    }

    MonoObject* Class::BoxValue(const void* value, int size) const
    {
        if (!m_class)
        {
            return nullptr;
        }
        MonoObject* boxed = g.object_new(Domain(), m_class);
        if (!boxed)
        {
            return nullptr;
        }
        void* dest = g.object_unbox(boxed);
        if (!dest)
        {
            return nullptr;
        }
        memcpy(dest, value, static_cast<size_t>(size));
        return boxed;
    }

    MonoMethod* Class::Method(const char* name, int paramCount) const
    {
        return m_class ? g.class_get_method_from_name(m_class, name, paramCount) : nullptr;
    }

    MonoMethod* Class::MethodWithParam(const char* name, int paramCount, int firstParamKind) const
    {
        if (!m_class || !g.class_get_methods || !g.method_signature ||
            !g.signature_get_param_count || !g.signature_get_params)
        {
            return Method(name, paramCount);
        }

        void* iter = nullptr;
        MonoMethod* method = nullptr;
        while ((method = static_cast<MonoMethod*>(g.class_get_methods(m_class, &iter))) != nullptr)
        {
            const char* methodName = g.method_get_name(method);
            if (!methodName || strcmp(methodName, name) != 0)
            {
                continue;
            }

            MonoMethodSignature* signature = g.method_signature(method);
            if (!signature || g.signature_get_param_count(signature) != paramCount)
            {
                continue;
            }

            if (paramCount > 0)
            {
                void* paramIter = nullptr;
                MonoType* first = g.signature_get_params(signature, &paramIter);
                if (!first || g.type_get_type(first) != firstParamKind)
                {
                    continue;
                }
            }

            return method;
        }

        return nullptr;
    }

    MonoObject* Class::Invoke(void* instance, MonoMethod* method, void** params, MonoObject** exception) const
    {
        if (!method)
        {
            return nullptr;
        }
        return g.runtime_invoke(method, instance, params, exception);
    }
}
