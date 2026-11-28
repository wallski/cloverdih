#pragma once

#include "api.h"

#include <string>
#include <vector>

namespace Mono {

    class Class;

    class Field {
    public:
        Field() = default;
        Field(MonoClass* owner, MonoClassField* field);

        bool Valid() const { return m_field != nullptr; }
        MonoClassField* Raw() const { return m_field; }
        MonoClass* Owner() const { return m_owner; }

        const char* Name() const;
        int Offset() const;
        unsigned int Flags() const;
        MonoType* Type() const;
        int TypeKind() const;
        MonoClass* TypeClass() const;

        bool IsStatic() const;
        bool IsPrimitive() const;
        bool IsString() const;
        bool IsEnum() const;

        bool Read(MonoObject* instance, void* out, int size) const;
        bool Write(MonoObject* instance, const void* in, int size) const;

        bool ReadStatic(void* out, int size) const;
        bool WriteStatic(const void* in, int size) const;

        template <typename T>
        bool Get(MonoObject* instance, T& out) const
        {
            return Read(instance, &out, static_cast<int>(sizeof(T)));
        }

        template <typename T>
        bool Set(MonoObject* instance, const T& value) const
        {
            return Write(instance, &value, static_cast<int>(sizeof(T)));
        }

        template <typename T>
        bool GetStatic(T& out) const
        {
            return ReadStatic(&out, static_cast<int>(sizeof(T)));
        }

        template <typename T>
        bool SetStatic(const T& value) const
        {
            return WriteStatic(&value, static_cast<int>(sizeof(T)));
        }

        std::string GetString(MonoObject* instance) const;
        bool SetString(MonoObject* instance, const std::string& value) const;

    private:
        MonoClassField* m_field = nullptr;
        MonoClass* m_owner = nullptr;
    };

    class Class {
    public:
        Class() = default;
        explicit Class(MonoClass* klass);

        bool Valid() const { return m_class != nullptr; }
        MonoClass* Raw() const { return m_class; }

        const char* Name() const;
        const char* NameSpace() const;
        std::string FullName() const;

        Class Parent() const;
        bool IsSubclassOf(const char* ns, const char* name) const;

        Field FieldByName(const char* name) const;
        std::vector<Field> Fields() const;

        MonoVTable* VTable() const;
        void* StaticData() const;
        int InstanceSize() const;
        int ValueSize() const;

        MonoObject* NewObject() const;
        MonoObject* BoxValue(const void* value, int size) const;

        MonoMethod* Method(const char* name, int paramCount) const;
        MonoMethod* MethodWithParam(const char* name, int paramCount, int firstParamKind) const;
        MonoObject* Invoke(void* instance, MonoMethod* method, void** params, MonoObject** exception) const;

    private:
        MonoClass* m_class = nullptr;
    };

    MonoImage* FindImage(const char* assemblyName);
    Class FindClass(const char* assemblyName, const char* nameSpace, const char* name);
    std::string ObjectClassName(MonoObject* object);
    void LogAssemblies();

    bool AttachThread();
    void DetachThread();
    bool IsAttached();
}
