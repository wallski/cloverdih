#pragma once

#include "../mono/wrappers.h"

#include <string>
#include <vector>

namespace Game {

    enum class Kind {
        Unknown,
        Bool,
        SByte,
        Byte,
        Short,
        UShort,
        Int,
        UInt,
        Long,
        ULong,
        Float,
        Double,
        Char,
        String,
        Enum,
        Value,
        Object,
        Array,
    };

    struct FieldNode {
        std::string name;
        std::string typeName;
        Kind kind = Kind::Unknown;
        int monoKind = 0;
        int size = 0;
        bool isStatic = false;
        bool isBigInteger = false;

        Mono::Field rootField;
        int rootSize = 0;
        std::vector<int> offsets;

        std::vector<FieldNode> children;
    };

    struct ObjectView {
        std::string name;
        Mono::Class klass;
        MonoObject* instance = nullptr;
        std::vector<FieldNode> fields;
    };

    bool Init();
    bool Ready();
    void Tick();

    MonoObject* GameDataInstance();
    MonoObject* GameplayData();
    MonoObject* GameplayMaster();
    MonoObject* PlayerState();

    const ObjectView* ViewGameplayData();
    const ObjectView* ViewGameplayMaster();
    const ObjectView* ViewGameData();

    bool ReadField(MonoObject* instance, const FieldNode& node, void* out, int size);
    bool WriteField(MonoObject* instance, const FieldNode& node, const void* in, int size);

    bool ReadFloat(MonoObject* instance, const FieldNode& node, float& out);
    bool WriteFloat(MonoObject* instance, const FieldNode& node, float value);
    bool ReadInt(MonoObject* instance, const FieldNode& node, int& out);
    bool WriteInt(MonoObject* instance, const FieldNode& node, int value);
    bool ReadLong(MonoObject* instance, const FieldNode& node, long long& out);
    bool WriteLong(MonoObject* instance, const FieldNode& node, long long value);
    bool ReadBool(MonoObject* instance, const FieldNode& node, bool& out);
    bool WriteBool(MonoObject* instance, const FieldNode& node, bool value);

    const FieldNode* Find(const ObjectView& view, const std::string& name);

    bool GetCoins(double& out);
    bool SetCoins(double value);
    bool BigIntGet(MonoObject* instance, const FieldNode& node, double& out);
    bool BigIntSet(MonoObject* instance, const FieldNode& node, long long value);

    bool GetNumber(const char* name, double& out);
    bool SetNumber(const char* name, double value);
    bool ReadNumber(MonoObject* instance, const ObjectView& view, const char* name, double& out);
    bool WriteNumber(MonoObject* instance, const ObjectView& view, const char* name, double value);
    bool ReadNodeValue(MonoObject* instance, const FieldNode& node, double& out);
    bool WriteNodeValue(MonoObject* instance, const FieldNode& node, double value);
    bool GetMasterNumber(const char* name, double& out);
    bool SetMasterNumber(const char* name, double value);
    bool GetGameNumber(const char* name, double& out);
    bool SetGameNumber(const char* name, double value);
    bool GetTickets(int& out);
    bool SetTickets(int value);
    bool GetSpins(int& out);
    bool SetSpins(int value);
}
