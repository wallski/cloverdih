#include "api.h"
#include "../core/log.h"

namespace Mono {

    Api g = {};
    static HMODULE g_module = nullptr;
    static int g_bound = 0;

    template <typename T>
    static bool Bind(HMODULE module, T& target, const char* name)
    {
        target = reinterpret_cast<T>(GetProcAddress(module, name));
        if (!target)
        {
            Log::Error("mono export missing: %s", name);
            return false;
        }
        ++g_bound;
        return true;
    }

    HMODULE Module()
    {
        return g_module;
    }
    bool Initialize()
    {
        if (g_module)
        {
            return true;
        }

        const char* candidates[] = {
            "mono-2.0-bdwgc.dll",
            "mono-2.0-sgen.dll",
            "mono.dll",
        };

        for (const char* name : candidates)
        {
            g_module = GetModuleHandleA(name);
            if (g_module)
            {
                Log::Info("mono: runtime %s", name);
                break;
            }
        }

        if (!g_module)
        {
            Log::Error("mono runtime module not loaded");
            return false;
        }

        bool ok = true;

        ok &= Bind(g_module, g.get_root_domain, "mono_get_root_domain");
        ok &= Bind(g_module, g.domain_get, "mono_domain_get");
        ok &= Bind(g_module, g.thread_attach, "mono_thread_attach");
        ok &= Bind(g_module, g.thread_detach, "mono_thread_detach");

        ok &= Bind(g_module, g.assembly_foreach, "mono_assembly_foreach");
        ok &= Bind(g_module, g.assembly_get_image, "mono_assembly_get_image");
        ok &= Bind(g_module, g.image_get_name, "mono_image_get_name");
        ok &= Bind(g_module, g.image_get_table_info, "mono_image_get_table_info");
        ok &= Bind(g_module, g.table_info_get_rows, "mono_table_info_get_rows");
        ok &= Bind(g_module, g.metadata_decode_row_col, "mono_metadata_decode_row_col");
        ok &= Bind(g_module, g.metadata_string_heap, "mono_metadata_string_heap");
        ok &= Bind(g_module, g.class_get, "mono_class_get");
        ok &= Bind(g_module, g.class_get_nested_types, "mono_class_get_nested_types");

        ok &= Bind(g_module, g.class_from_name, "mono_class_from_name");
        ok &= Bind(g_module, g.class_get_image, "mono_class_get_image");
        ok &= Bind(g_module, g.class_get_parent, "mono_class_get_parent");
        ok &= Bind(g_module, g.class_get_name, "mono_class_get_name");
        ok &= Bind(g_module, g.class_get_namespace, "mono_class_get_namespace");

        ok &= Bind(g_module, g.class_get_field_from_name, "mono_class_get_field_from_name");
        ok &= Bind(g_module, g.class_get_fields, "mono_class_get_fields");
        ok &= Bind(g_module, g.field_get_name, "mono_field_get_name");
        ok &= Bind(g_module, g.field_get_offset, "mono_field_get_offset");
        ok &= Bind(g_module, g.field_get_flags, "mono_field_get_flags");
        ok &= Bind(g_module, g.field_get_type, "mono_field_get_type");
        ok &= Bind(g_module, g.field_get_value, "mono_field_get_value");
        ok &= Bind(g_module, g.field_set_value, "mono_field_set_value");
        ok &= Bind(g_module, g.field_static_get_value, "mono_field_static_get_value");
        ok &= Bind(g_module, g.field_static_set_value, "mono_field_static_set_value");

        ok &= Bind(g_module, g.class_vtable, "mono_class_vtable");
        ok &= Bind(g_module, g.vtable_get_static_field_data, "mono_vtable_get_static_field_data");

        ok &= Bind(g_module, g.class_from_mono_type, "mono_class_from_mono_type");
        ok &= Bind(g_module, g.type_get_type, "mono_type_get_type");
        ok &= Bind(g_module, g.type_get_name, "mono_type_get_name");
        ok &= Bind(g_module, g.class_instance_size, "mono_class_instance_size");
        ok &= Bind(g_module, g.class_value_size, "mono_class_value_size");

        ok &= Bind(g_module, g.class_get_method_from_name, "mono_class_get_method_from_name");
        Bind(g_module, g.class_get_methods, "mono_class_get_methods");
        Bind(g_module, g.method_get_name, "mono_method_get_name");
        Bind(g_module, g.method_signature, "mono_method_signature");
        Bind(g_module, g.signature_get_param_count, "mono_signature_get_param_count");
        Bind(g_module, g.signature_get_params, "mono_signature_get_params");
        ok &= Bind(g_module, g.runtime_invoke, "mono_runtime_invoke");
        ok &= Bind(g_module, g.runtime_invoke_array, "mono_runtime_invoke_array");
        ok &= Bind(g_module, g.object_unbox, "mono_object_unbox");
        ok &= Bind(g_module, g.object_new, "mono_object_new");
        ok &= Bind(g_module, g.object_get_class, "mono_object_get_class");

        ok &= Bind(g_module, g.string_new, "mono_string_new");
        ok &= Bind(g_module, g.string_to_utf8, "mono_string_to_utf8");
        ok &= Bind(g_module, g.array_class_get, "mono_array_class_get");
        ok &= Bind(g_module, g.array_new, "mono_array_new");
        ok &= Bind(g_module, g.array_length, "mono_array_length");

        ok &= Bind(g_module, g.free, "mono_free");

        if (!ok)
        {
            Log::Error("mono: %d exports bound, some missing", g_bound);
            return false;
        }

        Log::Info("mono: %d exports bound", g_bound);
        return true;
    }

    bool Ready()
    {
        return g_module != nullptr && g.get_root_domain != nullptr;
    }

    MonoDomain* Domain()
    {
        if (!Ready())
        {
            return nullptr;
        }

        MonoDomain* domain = g.get_root_domain();
        if (!domain)
        {
            domain = g.domain_get();
        }
        return domain;
    }
}
