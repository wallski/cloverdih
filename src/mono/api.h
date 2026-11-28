#pragma once

#include <windows.h>

struct _MonoDomain;
struct _MonoAssembly;
struct _MonoImage;
struct _MonoClass;
struct _MonoClassField;
struct _MonoObject;
struct _MonoVTable;
struct _MonoType;
struct _MonoMethod;
struct _MonoString;
struct _MonoArray;
struct _MonoProperty;
struct _MonoMethodSignature;

using MonoDomain = _MonoDomain;
using MonoAssembly = _MonoAssembly;
using MonoImage = _MonoImage;
using MonoClass = _MonoClass;
using MonoClassField = _MonoClassField;
using MonoObject = _MonoObject;
using MonoVTable = _MonoVTable;
using MonoType = _MonoType;
using MonoMethod = _MonoMethod;
using MonoString = _MonoString;
using MonoArray = _MonoArray;
using MonoProperty = _MonoProperty;
using MonoMethodSignature = _MonoMethodSignature;

using MonoAssemblyFunc = void(__cdecl*)(MonoAssembly*, void*);

namespace Mono {

    enum TypeKind : int {
        TypeEnd = 0x00,
        TypeVoid = 0x01,
        TypeBoolean = 0x02,
        TypeChar = 0x03,
        TypeI1 = 0x04,
        TypeU1 = 0x05,
        TypeI2 = 0x06,
        TypeU2 = 0x07,
        TypeI4 = 0x08,
        TypeU4 = 0x09,
        TypeI8 = 0x0a,
        TypeU8 = 0x0b,
        TypeR4 = 0x0c,
        TypeR8 = 0x0d,
        TypeString = 0x0e,
        TypePtr = 0x0f,
        TypeByRef = 0x10,
        TypeValueType = 0x11,
        TypeClass = 0x12,
        TypeVar = 0x13,
        TypeArray = 0x14,
        TypeGenericInst = 0x15,
        TypeTypedByRef = 0x16,
        TypeI = 0x18,
        TypeU = 0x19,
        TypeObject = 0x1c,
        TypeSzArray = 0x1d,
    };

    struct Api {
        MonoDomain* (__cdecl* get_root_domain)();
        MonoDomain* (__cdecl* domain_get)();
        void* (__cdecl* thread_attach)(MonoDomain*);
        void(__cdecl* thread_detach)(void*);

        void(__cdecl* assembly_foreach)(MonoAssemblyFunc, void*);
        MonoImage* (__cdecl* assembly_get_image)(MonoAssembly*);
        const char* (__cdecl* image_get_name)(MonoImage*);
        void* (__cdecl* image_get_table_info)(MonoImage*, int);
        unsigned int(__cdecl* table_info_get_rows)(const void*);
        unsigned int(__cdecl* metadata_decode_row_col)(const void*, int, int);
        const char* (__cdecl* metadata_string_heap)(MonoImage*, unsigned int);
        MonoClass* (__cdecl* class_get)(MonoImage*, unsigned int);
        MonoClass* (__cdecl* class_get_nested_types)(MonoClass*, void**);

        MonoClass* (__cdecl* class_from_name)(MonoImage*, const char*, const char*);
        MonoImage* (__cdecl* class_get_image)(MonoClass*);
        MonoClass* (__cdecl* class_get_parent)(MonoClass*);
        const char* (__cdecl* class_get_name)(MonoClass*);
        const char* (__cdecl* class_get_namespace)(MonoClass*);

        MonoClassField* (__cdecl* class_get_field_from_name)(MonoClass*, const char*);
        MonoClassField* (__cdecl* class_get_fields)(MonoClass*, void**);
        const char* (__cdecl* field_get_name)(MonoClassField*);
        int(__cdecl* field_get_offset)(MonoClassField*);
        unsigned int(__cdecl* field_get_flags)(MonoClassField*);
        MonoType* (__cdecl* field_get_type)(MonoClassField*);
        void(__cdecl* field_get_value)(MonoObject*, MonoClassField*, void*);
        void(__cdecl* field_set_value)(MonoObject*, MonoClassField*, void*);
        void(__cdecl* field_static_get_value)(MonoVTable*, MonoClassField*, void*);
        void(__cdecl* field_static_set_value)(MonoVTable*, MonoClassField*, void*);

        MonoVTable* (__cdecl* class_vtable)(MonoDomain*, MonoClass*);
        char* (__cdecl* vtable_get_static_field_data)(MonoVTable*);

        MonoClass* (__cdecl* class_from_mono_type)(MonoType*);
        int(__cdecl* type_get_type)(MonoType*);
        char* (__cdecl* type_get_name)(MonoType*);
        int(__cdecl* class_instance_size)(MonoClass*);
        int(__cdecl* class_value_size)(MonoClass*, unsigned int*);

        MonoMethod* (__cdecl* class_get_method_from_name)(MonoClass*, const char*, int);
        void* (__cdecl* class_get_methods)(MonoClass*, void**);
        const char* (__cdecl* method_get_name)(MonoMethod*);
        MonoMethodSignature* (__cdecl* method_signature)(MonoMethod*);
        int(__cdecl* signature_get_param_count)(MonoMethodSignature*);
        MonoType* (__cdecl* signature_get_params)(MonoMethodSignature*, void**);
        MonoObject* (__cdecl* runtime_invoke)(MonoMethod*, void*, void**, MonoObject**);
        MonoObject* (__cdecl* runtime_invoke_array)(MonoMethod*, void*, MonoArray*, MonoObject**);
        void* (__cdecl* object_unbox)(MonoObject*);
        MonoObject* (__cdecl* object_new)(MonoDomain*, MonoClass*);
        MonoClass* (__cdecl* object_get_class)(MonoObject*);

        MonoString* (__cdecl* string_new)(MonoDomain*, const char*);
        char* (__cdecl* string_to_utf8)(MonoString*);
        MonoClass* (__cdecl* array_class_get)(MonoDomain*, MonoClass*, unsigned int);
        MonoArray* (__cdecl* array_new)(MonoDomain*, MonoClass*, unsigned int);
        unsigned int(__cdecl* array_length)(MonoArray*);

        void(__cdecl* free)(void*);
    };

    extern Api g;

    bool Initialize();
    bool Ready();
    HMODULE Module();
    MonoDomain* Domain();
}
