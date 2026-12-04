/**************************************************************************/
/*  runtime_interop.cpp                                                   */

#include "runtime_interop.h"

#include "../csharp_script.h"
#include "../host/dotnet_host_cache.h"
#include "../interop_types.h"
#include "../managed_callable.h"
#include "../signal_awaiter_utils.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/debugger/engine_debugger.h"
#include "core/debugger/script_debugger.h"
#include "core/io/compression.h"
#include "core/io/marshalls.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/method_bind.h"
#include "core/os/os.h"
#include "core/script_api.h"
#include "core/string/string_name.h"
#include "core/variant/variant_parser.h"

#ifdef TOOLS_ENABLED
#include "editor/file_system/editor_file_system.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

// For ArrayPrivate and DictionaryPrivate
static_assert(sizeof(SafeRefCount) == sizeof(uint32_t));

typedef Object *(*orblitsharp_class_creation_func)(bool);

bool orblitsharp_dotnet_module_is_initialized() {
	return DotNetHost::get_singleton()->is_initialized();
}

const MethodBind *orblitsharp_method_bind_get_method(const StringName *in_classname, const StringName *in_methodname) {
	return ClassRegistry::get_method(*in_classname, *in_methodname);
}

const MethodBind *orblitsharp_method_bind_get_method_by_hash(const StringName *in_classname, const StringName *in_methodname, uint64_t in_hash) {
	return ClassRegistry::get_method_by_hash(*in_classname, *in_methodname, in_hash);
}

orblitsharp_class_creation_func orblitsharp_get_class_constructor(const StringName *in_classname) {
	ClassRegistry::ClassInfo *class_info = ClassRegistry::classes.getptr(*in_classname);
	if (class_info) {
		return class_info->creation_func;
	}
	return nullptr;
}

Object *orblitsharp_engine_get_singleton(const String *in_name_arg) {
	return Engine::get_singleton()->get_singleton_object(*in_name_arg);
}

int64_t orblitsharp_stack_info_vector_resize(
		Vector<ScriptLanguage::StackInfo> *in_stack_info_vector, int in_size_arg) {
	return (int64_t)in_stack_info_vector->resize(in_size_arg);
}

void orblitsharp_stack_info_vector_destroy(
		Vector<ScriptLanguage::StackInfo> *in_stack_info_vector) {
	in_stack_info_vector->~Vector();
}

void orblitsharp_internal_script_debugger_send_error(const String *in_func_arg,
		const String *in_file, int32_t in_line, const String *in_err, const String *in_descr,
		ErrorHandlerType in_type_arg, const Vector<ScriptLanguage::StackInfo> *in_stack_info_vector) {
	const String file = ProjectSettings::get_singleton()->localize_path(in_file->simplify_path());
	EngineDebugger::get_script_debugger()->send_error(*in_func_arg, file, in_line, *in_err, *in_descr,
			true, in_type_arg, *in_stack_info_vector);
}

bool orblitsharp_internal_script_debugger_is_active() {
	return EngineDebugger::is_active();
}

GCHandleIntPtr orblitsharp_internal_object_get_associated_gchandle(Object *in_ptr_arg) {
#ifdef DEBUG_ENABLED
	CRASH_IF(in_ptr_arg == nullptr);
#endif

	if (in_ptr_arg->get_script_instance()) {
		CSharpInstance *cs_instance = CAST_CSHARP_INSTANCE(in_ptr_arg->get_script_instance());
		if (cs_instance) {
			if (!cs_instance->is_destructing_script_instance()) {
				return cs_instance->get_gchandle_intptr();
			}
			return { nullptr };
		}
	}

	void *data = CSharpLanguage::get_existing_instance_binding(in_ptr_arg);

	if (data) {
		CSharpScriptBinding &script_binding = ((RBMap<Object *, CSharpScriptBinding>::Element *)data)->get();
		if (script_binding.inited) {
			DotNetGCHandleData &gchandle = script_binding.gchandle;
			return !gchandle.is_released() ? gchandle.get_intptr() : GCHandleIntPtr{ nullptr };
		}
	}

	return { nullptr };
}

void orblitsharp_internal_object_disposed(Object *in_ptr_arg, GCHandleIntPtr in_gchandle_to_free) {
#ifdef DEBUG_ENABLED
	CRASH_IF(in_ptr_arg == nullptr);
#endif

	if (in_ptr_arg->get_script_instance()) {
		CSharpInstance *cs_instance = CAST_CSHARP_INSTANCE(in_ptr_arg->get_script_instance());
		if (cs_instance) {
			if (!cs_instance->is_destructing_script_instance()) {
				cs_instance->mono_object_disposed(in_gchandle_to_free);
				in_ptr_arg->set_script_instance(nullptr);
			}
			return;
		}
	}

	void *data = CSharpLanguage::get_existing_instance_binding(in_ptr_arg);

	if (data) {
		CSharpScriptBinding &script_binding = ((RBMap<Object *, CSharpScriptBinding>::Element *)data)->get();
		if (script_binding.inited) {
			if (!script_binding.gchandle.is_released()) {
				CSharpLanguage::release_binding_gchandle_thread_safe(in_gchandle_to_free, script_binding);
			}
		}
	}
}

void orblitsharp_internal_refcounted_disposed(Object *in_ptr_arg, GCHandleIntPtr in_gchandle_to_free, bool in_is_finalizer) {
#ifdef DEBUG_ENABLED
	CRASH_IF(in_ptr_arg == nullptr);
	// This is only called with RefCounted derived classes
	CRASH_IF(!Object::cast_to<RefCounted>(in_ptr_arg));
#endif

	RefCounted *rc = static_cast<RefCounted *>(in_ptr_arg);

	if (rc->get_script_instance()) {
		CSharpInstance *cs_instance = CAST_CSHARP_INSTANCE(rc->get_script_instance());
		if (cs_instance) {
			if (!cs_instance->is_destructing_script_instance()) {
				bool delete_owner;
				bool remove_script_instance;

				cs_instance->mono_object_disposed_baseref(in_gchandle_to_free, in_is_finalizer,
						delete_owner, remove_script_instance);

				if (delete_owner) {
					heap_delete(rc);
				} else if (remove_script_instance) {
					rc->set_script_instance(nullptr);
				}
			}
			return;
		}
	}

	// Unsafe refcount decrement. The managed instance also counts as a reference.
	// See: CSharpLanguage::alloc_instance_binding_data(Object *in_object)
	CSharpLanguage::get_singleton()->pre_unsafe_unreference(rc);
	if (rc->unreference()) {
		heap_delete(rc);
	} else {
		void *data = CSharpLanguage::get_existing_instance_binding(rc);

		if (data) {
			CSharpScriptBinding &script_binding = ((RBMap<Object *, CSharpScriptBinding>::Element *)data)->get();
			if (script_binding.inited) {
				if (!script_binding.gchandle.is_released()) {
					if (rc->get_reference_count() == 1 && script_binding.gchandle.is_weak()) {
						// The GCHandle is just swapped, so get the swapped handle to release
						// See: CSharpLanguage::_instance_binding_reference_callback(void *in_token, void *in_binding, NativeExtensionBool in_reference)
						in_gchandle_to_free = script_binding.gchandle.get_intptr();
					}
					CSharpLanguage::release_binding_gchandle_thread_safe(in_gchandle_to_free, script_binding);
				}
			}
		}
	}
}

int64_t orblitsharp_internal_signal_awaiter_connect(Object *in_source, StringName *in_signal, Object *in_target, GCHandleIntPtr in_awaiter_handle_ptr) {
	StringName signal = in_signal ? *in_signal : StringName();
	return (int64_t)dotnet_host_connect_signal_awaiter(in_source, signal, in_target, in_awaiter_handle_ptr);
}

GCHandleIntPtr orblitsharp_internal_unmanaged_get_script_instance_managed(Object *in_unmanaged, bool *out_has_cs_script_instance) {
#ifdef DEBUG_ENABLED
	CRASH_IF(!in_unmanaged);
	CRASH_IF(!out_has_cs_script_instance);
#endif

	if (in_unmanaged->get_script_instance()) {
		CSharpInstance *cs_instance = CAST_CSHARP_INSTANCE(in_unmanaged->get_script_instance());

		if (cs_instance) {
			*out_has_cs_script_instance = true;
			return cs_instance->get_gchandle_intptr();
		}
	}

	*out_has_cs_script_instance = false;
	return { nullptr };
}

GCHandleIntPtr orblitsharp_internal_unmanaged_get_instance_binding_managed(Object *in_unmanaged) {
#ifdef DEBUG_ENABLED
	CRASH_IF(!in_unmanaged);
#endif

	void *data = CSharpLanguage::get_instance_binding_with_setup(in_unmanaged);
	RETURN_VALUE_IF_NULL(data, { nullptr });
	CSharpScriptBinding &script_binding = ((RBMap<Object *, CSharpScriptBinding>::Element *)data)->value();
	RETURN_VALUE_IF(!script_binding.inited, { nullptr });

	return script_binding.gchandle.get_intptr();
}

GCHandleIntPtr orblitsharp_internal_unmanaged_instance_binding_create_managed(Object *in_unmanaged, GCHandleIntPtr in_old_gchandle) {
#ifdef DEBUG_ENABLED
	CRASH_IF(!in_unmanaged);
#endif

	void *data = CSharpLanguage::get_instance_binding_with_setup(in_unmanaged);
	RETURN_VALUE_IF_NULL(data, { nullptr });
	CSharpScriptBinding &script_binding = ((RBMap<Object *, CSharpScriptBinding>::Element *)data)->value();
	RETURN_VALUE_IF(!script_binding.inited, { nullptr });

	DotNetGCHandleData &gchandle = script_binding.gchandle;

	// TODO: Possible data race?
	CRASH_IF(gchandle.get_intptr().value != in_old_gchandle.value);

	CSharpLanguage::get_singleton()->release_script_gchandle(gchandle);
	script_binding.inited = false;

	// Create a new one

#ifdef DEBUG_ENABLED
	CRASH_IF(script_binding.type_name == StringName());
#endif

	bool parent_is_object_class = in_unmanaged->is_class(script_binding.type_name);
	RETURN_VALUE_IF_MSG(!parent_is_object_class, { nullptr },
			"Type inherits from native type '" + script_binding.type_name + "', so it can't be instantiated in object of type: '" + in_unmanaged->get_class() + "'.");

	GCHandleIntPtr strong_gchandle =
			DotNetHostCache::managed_callbacks.ScriptManagerBridge_CreateManagedForOrblitObjectBinding(
					&script_binding.type_name, in_unmanaged);

	RETURN_VALUE_IF_NULL(strong_gchandle.value, { nullptr });

	gchandle = DotNetGCHandleData(strong_gchandle, dotnet_host::GCHandleType::STRONG_HANDLE);
	script_binding.inited = true;

	// Tie managed to unmanaged
	RefCounted *rc = Object::cast_to<RefCounted>(in_unmanaged);

	if (rc) {
		// Unsafe refcount increment. The managed instance also counts as a reference.
		// This way if the unmanaged world has no references to our owner
		// but the managed instance is alive, the refcount will be 1 instead of 0.
		// See: orblit_icall_RefCounted_Dtor(MonoObject *in_obj, Object *in_ptr_arg)
		rc->reference();
		CSharpLanguage::get_singleton()->post_unsafe_reference(rc);
	}

	return gchandle.get_intptr();
}

void orblitsharp_internal_tie_native_managed_to_unmanaged(GCHandleIntPtr in_gchandle_intptr, Object *in_unmanaged, const StringName *in_native_name, bool in_ref_counted) {
	CSharpLanguage::tie_native_managed_to_unmanaged(in_gchandle_intptr, in_unmanaged, in_native_name, in_ref_counted);
}

void orblitsharp_internal_tie_user_managed_to_unmanaged(GCHandleIntPtr in_gchandle_intptr, Object *in_unmanaged, Ref<CSharpScript> *in_script, bool in_ref_counted) {
	CSharpLanguage::tie_user_managed_to_unmanaged(in_gchandle_intptr, in_unmanaged, in_script, in_ref_counted);
}

void orblitsharp_internal_tie_managed_to_unmanaged_with_pre_setup(GCHandleIntPtr in_gchandle_intptr, Object *in_unmanaged) {
	CSharpLanguage::tie_managed_to_unmanaged_with_pre_setup(in_gchandle_intptr, in_unmanaged);
}

void orblitsharp_internal_new_csharp_script(Ref<CSharpScript> *out_dest) {
	heap_new_in_place(out_dest, Ref<CSharpScript>(heap_new(CSharpScript)));
}

void orblitsharp_internal_editor_file_system_update_files(const PackedStringArray &in_script_paths) {
#ifdef TOOLS_ENABLED
	// If the EditorFileSystem singleton is available, update the file;
	// otherwise, the file will be updated when the singleton becomes available.
	EditorFileSystem *efs = EditorFileSystem::get_singleton();
	if (efs) {
		efs->update_files(in_script_paths);
	}
#else
	// EditorFileSystem is only available when running in the Orblit editor.
	ASSERT_IN_DEV_BUILD(false);
#endif
}

bool orblitsharp_internal_script_load(const String *in_path, Ref<CSharpScript> *out_dest) {
	Ref<Resource> res = ResourceLoader::load(*in_path);
	if (res.is_valid()) {
		heap_new_in_place(out_dest, Ref<CSharpScript>(res));
		return true;
	} else {
		heap_new_in_place(out_dest, Ref<CSharpScript>());
		return false;
	}
}

void orblitsharp_internal_reload_registered_script(CSharpScript *in_script) {
	CRASH_IF(!in_script);
	CSharpScript::reload_registered_script(Ref<CSharpScript>(in_script));
}

void orblitsharp_array_filter_objects_by_native(StringName *in_native_name, const Array *in_input, Array *out_output) {
	heap_new_in_place(out_output, Array);

	for (int i = 0; i < in_input->size(); ++i) {
		if (((Object *)(*in_input)[i])->is_class(*in_native_name)) {
			out_output->push_back(in_input[i]);
		}
	}
}

void orblitsharp_array_filter_objects_by_non_native(const Array *in_input, Array *out_output) {
	heap_new_in_place(out_output, Array);

	for (int i = 0; i < in_input->size(); ++i) {
		CSharpInstance *si = CAST_CSHARP_INSTANCE(((Object *)(*in_input)[i])->get_script_instance());

		if (si != nullptr) {
			out_output->push_back(in_input[i]);
		}
	}
}

void orblitsharp_ref_new_from_ref_counted_ptr(Ref<RefCounted> *out_dest, RefCounted *in_ref_counted_ptr) {
	heap_new_in_place(out_dest, Ref<RefCounted>(in_ref_counted_ptr));
}

void orblitsharp_ref_destroy(Ref<RefCounted> *in_instance) {
	in_instance->~Ref();
}

void orblitsharp_string_name_new_from_string(StringName *out_dest, const String *in_name_arg) {
	heap_new_in_place(out_dest, StringName(*in_name_arg));
}

void orblitsharp_node_path_new_from_string(EntityPath *out_dest, const String *in_name_arg) {
	heap_new_in_place(out_dest, EntityPath(*in_name_arg));
}

void orblitsharp_string_name_as_string(String *out_dest, const StringName *in_name_arg) {
	heap_new_in_place(out_dest, String(in_name_arg->string()));
}

void orblitsharp_node_path_as_string(String *out_dest, const EntityPath *in_np) {
	heap_new_in_place(out_dest, String(in_np->operator String()));
}

orblit_packed_array orblitsharp_packed_byte_array_new_mem_copy(const uint8_t *in_src, int32_t in_length_arg) {
	orblit_packed_array ret;
	heap_new_in_place(&ret, PackedByteArray);
	PackedByteArray *array = reinterpret_cast<PackedByteArray *>(&ret);
	array->resize(in_length_arg);
	uint8_t *dst = array->ptrw();
	memcpy(dst, in_src, in_length_arg * sizeof(uint8_t));
	return ret;
}

orblit_packed_array orblitsharp_packed_int32_array_new_mem_copy(const int32_t *in_src, int32_t in_length_arg) {
	orblit_packed_array ret;
	heap_new_in_place(&ret, PackedInt32Array);
	PackedInt32Array *array = reinterpret_cast<PackedInt32Array *>(&ret);
	array->resize(in_length_arg);
	int32_t *dst = array->ptrw();
	memcpy(dst, in_src, in_length_arg * sizeof(int32_t));
	return ret;
}

orblit_packed_array orblitsharp_packed_int64_array_new_mem_copy(const int64_t *in_src, int32_t in_length_arg) {
	orblit_packed_array ret;
	heap_new_in_place(&ret, PackedInt64Array);
	PackedInt64Array *array = reinterpret_cast<PackedInt64Array *>(&ret);
	array->resize(in_length_arg);
	int64_t *dst = array->ptrw();
	memcpy(dst, in_src, in_length_arg * sizeof(int64_t));
	return ret;
}

orblit_packed_array orblitsharp_packed_float32_array_new_mem_copy(const float *in_src, int32_t in_length_arg) {
	orblit_packed_array ret;
	heap_new_in_place(&ret, PackedFloat32Array);
	PackedFloat32Array *array = reinterpret_cast<PackedFloat32Array *>(&ret);
	array->resize(in_length_arg);
	float *dst = array->ptrw();
	memcpy(dst, in_src, in_length_arg * sizeof(float));
	return ret;
}

orblit_packed_array orblitsharp_packed_float64_array_new_mem_copy(const double *in_src, int32_t in_length_arg) {
	orblit_packed_array ret;
	heap_new_in_place(&ret, PackedFloat64Array);
	PackedFloat64Array *array = reinterpret_cast<PackedFloat64Array *>(&ret);
	array->resize(in_length_arg);
	double *dst = array->ptrw();
	memcpy(dst, in_src, in_length_arg * sizeof(double));
	return ret;
}

orblit_packed_array orblitsharp_packed_vector2_array_new_mem_copy(const Vector2 *in_src, int32_t in_length_arg) {
	orblit_packed_array ret;
	heap_new_in_place(&ret, PackedVector2Array);
	PackedVector2Array *array = reinterpret_cast<PackedVector2Array *>(&ret);
	array->resize(in_length_arg);
	Vector2 *dst = array->ptrw();
	memcpy(dst, in_src, in_length_arg * sizeof(Vector2));
	return ret;
}

orblit_packed_array orblitsharp_packed_vector3_array_new_mem_copy(const Vector3 *in_src, int32_t in_length_arg) {
	orblit_packed_array ret;
	heap_new_in_place(&ret, PackedVector3Array);
	PackedVector3Array *array = reinterpret_cast<PackedVector3Array *>(&ret);
	array->resize(in_length_arg);
	Vector3 *dst = array->ptrw();
	memcpy(dst, in_src, in_length_arg * sizeof(Vector3));
	return ret;
}

orblit_packed_array orblitsharp_packed_vector4_array_new_mem_copy(const Vector4 *in_src, int32_t in_length_arg) {
	orblit_packed_array ret;
	heap_new_in_place(&ret, PackedVector4Array);
	PackedVector4Array *array = reinterpret_cast<PackedVector4Array *>(&ret);
	array->resize(in_length_arg);
	Vector4 *dst = array->ptrw();
	memcpy(dst, in_src, in_length_arg * sizeof(Vector4));
	return ret;
}

orblit_packed_array orblitsharp_packed_color_array_new_mem_copy(const Color *in_src, int32_t in_length_arg) {
	orblit_packed_array ret;
	heap_new_in_place(&ret, PackedColorArray);
	PackedColorArray *array = reinterpret_cast<PackedColorArray *>(&ret);
	array->resize(in_length_arg);
	Color *dst = array->ptrw();
	memcpy(dst, in_src, in_length_arg * sizeof(Color));
	return ret;
}

void orblitsharp_packed_string_array_add(PackedStringArray *out_dest, const String *in_element) {
	out_dest->append(*in_element);
}

void orblitsharp_callable_new_with_delegate(GCHandleIntPtr in_delegate_handle, void *in_trampoline,
		const Object *in_object, Callable *out_callable) {
	// TODO: Use pooling for ManagedCallable instances.
	ObjectID objid = in_object ? in_object->get_instance_id() : ObjectID();
	CallableCustom *managed_callable = heap_new(ManagedCallable(in_delegate_handle, in_trampoline, objid));
	heap_new_in_place(out_callable, Callable(managed_callable));
}

bool orblitsharp_callable_get_data_for_marshalling(const Callable *in_callable,
		GCHandleIntPtr *out_delegate_handle, void **out_trampoline, Object **out_object, StringName *out_name_arg) {
	if (in_callable->is_custom()) {
		CallableCustom *custom = in_callable->get_custom();
		CallableCustom::CompareEqualFunc compare_equal_func = custom->get_compare_equal_func();

		if (compare_equal_func == ManagedCallable::compare_equal_func_ptr) {
			ManagedCallable *managed_callable = static_cast<ManagedCallable *>(custom);
			*out_delegate_handle = managed_callable->get_delegate();
			*out_trampoline = managed_callable->get_trampoline();
			*out_object = nullptr;
			heap_new_in_place(out_name_arg, StringName());
			return true;
		} else if (compare_equal_func == SignalAwaiterCallable::compare_equal_func_ptr) {
			SignalAwaiterCallable *signal_awaiter_callable = static_cast<SignalAwaiterCallable *>(custom);
			*out_delegate_handle = { nullptr };
			*out_trampoline = nullptr;
			*out_object = ObjectRegistry::get_instance(signal_awaiter_callable->get_object());
			heap_new_in_place(out_name_arg, StringName(signal_awaiter_callable->get_signal()));
			return true;
		} else if (compare_equal_func == EventSignalCallable::compare_equal_func_ptr) {
			EventSignalCallable *event_signal_callable = static_cast<EventSignalCallable *>(custom);
			*out_delegate_handle = { nullptr };
			*out_trampoline = nullptr;
			*out_object = ObjectRegistry::get_instance(event_signal_callable->get_object());
			heap_new_in_place(out_name_arg, StringName(event_signal_callable->get_signal()));
			return true;
		}

		// Some other CallableCustom. We only support ManagedCallable.
		*out_delegate_handle = { nullptr };
		*out_trampoline = nullptr;
		*out_object = nullptr;
		heap_new_in_place(out_name_arg, StringName());
		return false;
	} else {
		*out_delegate_handle = { nullptr };
		*out_trampoline = nullptr;
		*out_object = ObjectRegistry::get_instance(in_callable->get_object_id());
		heap_new_in_place(out_name_arg, StringName(in_callable->get_method()));
		return true;
	}
}

orblit_variant orblitsharp_callable_call(Callable *in_callable, const Variant **in_args, const int32_t in_arg_count, Callable::CallError *in_call_error) {
	orblit_variant ret;
	heap_new_in_place(&ret, Variant);

	Variant *ret_val = (Variant *)&ret;

	in_callable->callp(in_args, in_arg_count, *ret_val, *in_call_error);

	return ret;
}

void orblitsharp_callable_call_deferred(Callable *in_callable, const Variant **in_args, const int32_t in_arg_count) {
	in_callable->call_deferredp(in_args, in_arg_count);
}

orblit_color orblitsharp_color_from_ok_hsl(float in_h_arg, float in_s, float in_l_arg, float in_alpha) {
	orblit_color ret;
	Color *dest = (Color *)&ret;
	heap_new_in_place(dest, Color(Color::from_ok_hsl(in_h_arg, in_s, in_l_arg, in_alpha)));
	return ret;
}

float orblitsharp_color_get_ok_hsl_h(const Color *in_self) {
	return in_self->get_ok_hsl_h();
}

float orblitsharp_color_get_ok_hsl_s(const Color *in_self) {
	return in_self->get_ok_hsl_s();
}

float orblitsharp_color_get_ok_hsl_l(const Color *in_self) {
	return in_self->get_ok_hsl_l();
}

// GDNative functions

// gdnative.h

void orblitsharp_method_bind_ptrcall(MethodBind *in_method_bind, Object *in_instance, const void **in_args, void *in_ret) {
	in_method_bind->ptrcall(in_instance, in_args, in_ret);
}

orblit_variant orblitsharp_method_bind_call(MethodBind *in_method_bind, Object *in_instance, const orblit_variant **in_args, const int32_t in_arg_count, Callable::CallError *in_call_error) {
	orblit_variant ret;
	heap_new_in_place(&ret, Variant());

	Variant *ret_val = (Variant *)&ret;

	*ret_val = in_method_bind->call(in_instance, (const Variant **)in_args, in_arg_count, *in_call_error);

	return ret;
}

// variant.h

void orblitsharp_variant_new_copy(orblit_variant *out_dest, const Variant *in_src) {
	heap_new_in_place(out_dest, Variant(*in_src));
}

void orblitsharp_variant_new_string_name(orblit_variant *out_dest, const StringName *in_s) {
	heap_new_in_place(out_dest, Variant(*in_s));
}

void orblitsharp_variant_new_node_path(orblit_variant *out_dest, const EntityPath *in_np) {
	heap_new_in_place(out_dest, Variant(*in_np));
}

void orblitsharp_variant_new_object(orblit_variant *out_dest, const Object *in_obj) {
	heap_new_in_place(out_dest, Variant(in_obj));
}

void orblitsharp_variant_new_transform2d(orblit_variant *out_dest, const Transform2D *in_t2d) {
	heap_new_in_place(out_dest, Variant(*in_t2d));
}

void orblitsharp_variant_new_basis(orblit_variant *out_dest, const Basis *in_basis) {
	heap_new_in_place(out_dest, Variant(*in_basis));
}

void orblitsharp_variant_new_transform3d(orblit_variant *out_dest, const Transform3D *in_trans) {
	heap_new_in_place(out_dest, Variant(*in_trans));
}

void orblitsharp_variant_new_projection(orblit_variant *out_dest, const Projection *in_proj) {
	heap_new_in_place(out_dest, Variant(*in_proj));
}

void orblitsharp_variant_new_aabb(orblit_variant *out_dest, const AABB *in_aabb_arg) {
	heap_new_in_place(out_dest, Variant(*in_aabb_arg));
}

void orblitsharp_variant_new_dictionary(orblit_variant *out_dest, const Dictionary *in_dict_arg) {
	heap_new_in_place(out_dest, Variant(*in_dict_arg));
}

void orblitsharp_variant_new_array(orblit_variant *out_dest, const Array *in_arr) {
	heap_new_in_place(out_dest, Variant(*in_arr));
}

void orblitsharp_variant_new_packed_byte_array(orblit_variant *out_dest, const PackedByteArray *in_pba) {
	heap_new_in_place(out_dest, Variant(*in_pba));
}

void orblitsharp_variant_new_packed_int32_array(orblit_variant *out_dest, const PackedInt32Array *in_pia) {
	heap_new_in_place(out_dest, Variant(*in_pia));
}

void orblitsharp_variant_new_packed_int64_array(orblit_variant *out_dest, const PackedInt64Array *in_pia) {
	heap_new_in_place(out_dest, Variant(*in_pia));
}

void orblitsharp_variant_new_packed_float32_array(orblit_variant *out_dest, const PackedFloat32Array *in_pra) {
	heap_new_in_place(out_dest, Variant(*in_pra));
}

void orblitsharp_variant_new_packed_float64_array(orblit_variant *out_dest, const PackedFloat64Array *in_pra) {
	heap_new_in_place(out_dest, Variant(*in_pra));
}

void orblitsharp_variant_new_packed_string_array(orblit_variant *out_dest, const PackedStringArray *in_psa) {
	heap_new_in_place(out_dest, Variant(*in_psa));
}

void orblitsharp_variant_new_packed_vector2_array(orblit_variant *out_dest, const PackedVector2Array *in_pv2a) {
	heap_new_in_place(out_dest, Variant(*in_pv2a));
}

void orblitsharp_variant_new_packed_vector3_array(orblit_variant *out_dest, const PackedVector3Array *in_pv3a) {
	heap_new_in_place(out_dest, Variant(*in_pv3a));
}

void orblitsharp_variant_new_packed_vector4_array(orblit_variant *out_dest, const PackedVector4Array *in_pv4a) {
	heap_new_in_place(out_dest, Variant(*in_pv4a));
}

void orblitsharp_variant_new_packed_color_array(orblit_variant *out_dest, const PackedColorArray *in_pca) {
	heap_new_in_place(out_dest, Variant(*in_pca));
}

bool orblitsharp_variant_as_bool(const Variant *in_self) {
	return in_self->operator bool();
}

int64_t orblitsharp_variant_as_int(const Variant *in_self) {
	return in_self->operator int64_t();
}

double orblitsharp_variant_as_float(const Variant *in_self) {
	return in_self->operator double();
}

orblit_string orblitsharp_variant_as_string(const Variant *in_self) {
	orblit_string raw_dest;
	String *dest = (String *)&raw_dest;
	heap_new_in_place(dest, String(in_self->operator String()));
	return raw_dest;
}

orblit_vector2 orblitsharp_variant_as_vector2(const Variant *in_self) {
	orblit_vector2 raw_dest;
	Vector2 *dest = (Vector2 *)&raw_dest;
	heap_new_in_place(dest, Vector2(in_self->operator Vector2()));
	return raw_dest;
}

orblit_vector2i orblitsharp_variant_as_vector2i(const Variant *in_self) {
	orblit_vector2i raw_dest;
	Vector2i *dest = (Vector2i *)&raw_dest;
	heap_new_in_place(dest, Vector2i(in_self->operator Vector2i()));
	return raw_dest;
}

orblit_rect2 orblitsharp_variant_as_rect2(const Variant *in_self) {
	orblit_rect2 raw_dest;
	Rect2 *dest = (Rect2 *)&raw_dest;
	heap_new_in_place(dest, Rect2(in_self->operator Rect2()));
	return raw_dest;
}

orblit_rect2i orblitsharp_variant_as_rect2i(const Variant *in_self) {
	orblit_rect2i raw_dest;
	Rect2i *dest = (Rect2i *)&raw_dest;
	heap_new_in_place(dest, Rect2i(in_self->operator Rect2i()));
	return raw_dest;
}

orblit_vector3 orblitsharp_variant_as_vector3(const Variant *in_self) {
	orblit_vector3 raw_dest;
	Vector3 *dest = (Vector3 *)&raw_dest;
	heap_new_in_place(dest, Vector3(in_self->operator Vector3()));
	return raw_dest;
}

orblit_vector3i orblitsharp_variant_as_vector3i(const Variant *in_self) {
	orblit_vector3i raw_dest;
	Vector3i *dest = (Vector3i *)&raw_dest;
	heap_new_in_place(dest, Vector3i(in_self->operator Vector3i()));
	return raw_dest;
}

orblit_transform2d orblitsharp_variant_as_transform2d(const Variant *in_self) {
	orblit_transform2d raw_dest;
	Transform2D *dest = (Transform2D *)&raw_dest;
	heap_new_in_place(dest, Transform2D(in_self->operator Transform2D()));
	return raw_dest;
}

orblit_vector4 orblitsharp_variant_as_vector4(const Variant *in_self) {
	orblit_vector4 raw_dest;
	Vector4 *dest = (Vector4 *)&raw_dest;
	heap_new_in_place(dest, Vector4(in_self->operator Vector4()));
	return raw_dest;
}

orblit_vector4i orblitsharp_variant_as_vector4i(const Variant *in_self) {
	orblit_vector4i raw_dest;
	Vector4i *dest = (Vector4i *)&raw_dest;
	heap_new_in_place(dest, Vector4i(in_self->operator Vector4i()));
	return raw_dest;
}

orblit_plane orblitsharp_variant_as_plane(const Variant *in_self) {
	orblit_plane raw_dest;
	Plane *dest = (Plane *)&raw_dest;
	heap_new_in_place(dest, Plane(in_self->operator Plane()));
	return raw_dest;
}

orblit_quaternion orblitsharp_variant_as_quaternion(const Variant *in_self) {
	orblit_quaternion raw_dest;
	Quaternion *dest = (Quaternion *)&raw_dest;
	heap_new_in_place(dest, Quaternion(in_self->operator Quaternion()));
	return raw_dest;
}

orblit_aabb orblitsharp_variant_as_aabb(const Variant *in_self) {
	orblit_aabb raw_dest;
	AABB *dest = (AABB *)&raw_dest;
	heap_new_in_place(dest, AABB(in_self->operator ::AABB()));
	return raw_dest;
}

orblit_basis orblitsharp_variant_as_basis(const Variant *in_self) {
	orblit_basis raw_dest;
	Basis *dest = (Basis *)&raw_dest;
	heap_new_in_place(dest, Basis(in_self->operator Basis()));
	return raw_dest;
}

orblit_transform3d orblitsharp_variant_as_transform3d(const Variant *in_self) {
	orblit_transform3d raw_dest;
	Transform3D *dest = (Transform3D *)&raw_dest;
	heap_new_in_place(dest, Transform3D(in_self->operator Transform3D()));
	return raw_dest;
}

orblit_projection orblitsharp_variant_as_projection(const Variant *in_self) {
	orblit_projection raw_dest;
	Projection *dest = (Projection *)&raw_dest;
	heap_new_in_place(dest, Projection(in_self->operator Projection()));
	return raw_dest;
}

orblit_color orblitsharp_variant_as_color(const Variant *in_self) {
	orblit_color raw_dest;
	Color *dest = (Color *)&raw_dest;
	heap_new_in_place(dest, Color(in_self->operator Color()));
	return raw_dest;
}

orblit_string_name orblitsharp_variant_as_string_name(const Variant *in_self) {
	orblit_string_name raw_dest;
	StringName *dest = (StringName *)&raw_dest;
	heap_new_in_place(dest, StringName(in_self->operator StringName()));
	return raw_dest;
}

orblit_node_path orblitsharp_variant_as_node_path(const Variant *in_self) {
	orblit_node_path raw_dest;
	EntityPath *dest = (EntityPath *)&raw_dest;
	heap_new_in_place(dest, EntityPath(in_self->operator EntityPath()));
	return raw_dest;
}

orblit_rid orblitsharp_variant_as_rid(const Variant *in_self) {
	orblit_rid raw_dest;
	RID *dest = (RID *)&raw_dest;
	heap_new_in_place(dest, RID(in_self->operator ::RID()));
	return raw_dest;
}

orblit_callable orblitsharp_variant_as_callable(const Variant *in_self) {
	orblit_callable raw_dest;
	Callable *dest = (Callable *)&raw_dest;
	heap_new_in_place(dest, Callable(in_self->operator Callable()));
	return raw_dest;
}

orblit_signal orblitsharp_variant_as_signal(const Variant *in_self) {
	orblit_signal raw_dest;
	Signal *dest = (Signal *)&raw_dest;
	heap_new_in_place(dest, Signal(in_self->operator Signal()));
	return raw_dest;
}

orblit_dictionary orblitsharp_variant_as_dictionary(const Variant *in_self) {
	orblit_dictionary raw_dest;
	Dictionary *dest = (Dictionary *)&raw_dest;
	heap_new_in_place(dest, Dictionary(in_self->operator Dictionary()));
	return raw_dest;
}

orblit_array orblitsharp_variant_as_array(const Variant *in_self) {
	orblit_array raw_dest;
	Array *dest = (Array *)&raw_dest;
	heap_new_in_place(dest, Array(in_self->operator Array()));
	return raw_dest;
}

orblit_packed_array orblitsharp_variant_as_packed_byte_array(const Variant *in_self) {
	orblit_packed_array raw_dest;
	PackedByteArray *dest = (PackedByteArray *)&raw_dest;
	heap_new_in_place(dest, PackedByteArray(in_self->operator PackedByteArray()));
	return raw_dest;
}

orblit_packed_array orblitsharp_variant_as_packed_int32_array(const Variant *in_self) {
	orblit_packed_array raw_dest;
	PackedInt32Array *dest = (PackedInt32Array *)&raw_dest;
	heap_new_in_place(dest, PackedInt32Array(in_self->operator PackedInt32Array()));
	return raw_dest;
}

orblit_packed_array orblitsharp_variant_as_packed_int64_array(const Variant *in_self) {
	orblit_packed_array raw_dest;
	PackedInt64Array *dest = (PackedInt64Array *)&raw_dest;
	heap_new_in_place(dest, PackedInt64Array(in_self->operator PackedInt64Array()));
	return raw_dest;
}

orblit_packed_array orblitsharp_variant_as_packed_float32_array(const Variant *in_self) {
	orblit_packed_array raw_dest;
	PackedFloat32Array *dest = (PackedFloat32Array *)&raw_dest;
	heap_new_in_place(dest, PackedFloat32Array(in_self->operator PackedFloat32Array()));
	return raw_dest;
}

orblit_packed_array orblitsharp_variant_as_packed_float64_array(const Variant *in_self) {
	orblit_packed_array raw_dest;
	PackedFloat64Array *dest = (PackedFloat64Array *)&raw_dest;
	heap_new_in_place(dest, PackedFloat64Array(in_self->operator PackedFloat64Array()));
	return raw_dest;
}

orblit_packed_array orblitsharp_variant_as_packed_string_array(const Variant *in_self) {
	orblit_packed_array raw_dest;
	PackedStringArray *dest = (PackedStringArray *)&raw_dest;
	heap_new_in_place(dest, PackedStringArray(in_self->operator PackedStringArray()));
	return raw_dest;
}

orblit_packed_array orblitsharp_variant_as_packed_vector2_array(const Variant *in_self) {
	orblit_packed_array raw_dest;
	PackedVector2Array *dest = (PackedVector2Array *)&raw_dest;
	heap_new_in_place(dest, PackedVector2Array(in_self->operator PackedVector2Array()));
	return raw_dest;
}

orblit_packed_array orblitsharp_variant_as_packed_vector3_array(const Variant *in_self) {
	orblit_packed_array raw_dest;
	PackedVector3Array *dest = (PackedVector3Array *)&raw_dest;
	heap_new_in_place(dest, PackedVector3Array(in_self->operator PackedVector3Array()));
	return raw_dest;
}

orblit_packed_array orblitsharp_variant_as_packed_vector4_array(const Variant *in_self) {
	orblit_packed_array raw_dest;
	PackedVector4Array *dest = (PackedVector4Array *)&raw_dest;
	heap_new_in_place(dest, PackedVector4Array(in_self->operator PackedVector4Array()));
	return raw_dest;
}

orblit_packed_array orblitsharp_variant_as_packed_color_array(const Variant *in_self) {
	orblit_packed_array raw_dest;
	PackedColorArray *dest = (PackedColorArray *)&raw_dest;
	heap_new_in_place(dest, PackedColorArray(in_self->operator PackedColorArray()));
	return raw_dest;
}

bool orblitsharp_variant_equals(const orblit_variant *in_a_arg, const orblit_variant *in_b_arg) {
	return *reinterpret_cast<const Variant *>(in_a_arg) == *reinterpret_cast<const Variant *>(in_b_arg);
}

// string.h

void orblitsharp_string_new_with_utf16_chars(String *out_dest, const char16_t *in_contents) {
	heap_new_in_place(out_dest, String());
	out_dest->append_utf16(in_contents);
}

// string_name.h

void orblitsharp_string_name_new_copy(StringName *out_dest, const StringName *in_src) {
	heap_new_in_place(out_dest, StringName(*in_src));
}

// entity_path.h

void orblitsharp_node_path_new_copy(EntityPath *out_dest, const EntityPath *in_src) {
	heap_new_in_place(out_dest, EntityPath(*in_src));
}

// array.h

void orblitsharp_array_new(Array *out_dest) {
	heap_new_in_place(out_dest, Array);
}

void orblitsharp_array_new_copy(Array *out_dest, const Array *in_src) {
	heap_new_in_place(out_dest, Array(*in_src));
}

orblit_variant *orblitsharp_array_ptrw(orblit_array *in_self) {
	return reinterpret_cast<orblit_variant *>(&reinterpret_cast<Array *>(in_self)->operator[](0));
}

// dictionary.h

void orblitsharp_dictionary_new(Dictionary *out_dest) {
	heap_new_in_place(out_dest, Dictionary);
}

void orblitsharp_dictionary_new_copy(Dictionary *out_dest, const Dictionary *in_src) {
	heap_new_in_place(out_dest, Dictionary(*in_src));
}

// destroy functions

void orblitsharp_packed_byte_array_destroy(PackedByteArray *in_self) {
	in_self->~PackedByteArray();
}

void orblitsharp_packed_int32_array_destroy(PackedInt32Array *in_self) {
	in_self->~PackedInt32Array();
}

void orblitsharp_packed_int64_array_destroy(PackedInt64Array *in_self) {
	in_self->~PackedInt64Array();
}

void orblitsharp_packed_float32_array_destroy(PackedFloat32Array *in_self) {
	in_self->~PackedFloat32Array();
}

void orblitsharp_packed_float64_array_destroy(PackedFloat64Array *in_self) {
	in_self->~PackedFloat64Array();
}

void orblitsharp_packed_string_array_destroy(PackedStringArray *in_self) {
	in_self->~PackedStringArray();
}

void orblitsharp_packed_vector2_array_destroy(PackedVector2Array *in_self) {
	in_self->~PackedVector2Array();
}

void orblitsharp_packed_vector3_array_destroy(PackedVector3Array *in_self) {
	in_self->~PackedVector3Array();
}

void orblitsharp_packed_vector4_array_destroy(PackedVector4Array *in_self) {
	in_self->~PackedVector4Array();
}

void orblitsharp_packed_color_array_destroy(PackedColorArray *in_self) {
	in_self->~PackedColorArray();
}

void orblitsharp_variant_destroy(Variant *in_self) {
	in_self->~Variant();
}

void orblitsharp_string_destroy(String *in_self) {
	in_self->~String();
}

void orblitsharp_string_name_destroy(StringName *in_self) {
	in_self->~StringName();
}

void orblitsharp_node_path_destroy(EntityPath *in_self) {
	in_self->~EntityPath();
}

void orblitsharp_signal_destroy(Signal *in_self) {
	in_self->~Signal();
}

void orblitsharp_callable_destroy(Callable *in_self) {
	in_self->~Callable();
}

void orblitsharp_array_destroy(Array *in_self) {
	in_self->~Array();
}

void orblitsharp_dictionary_destroy(Dictionary *in_self) {
	in_self->~Dictionary();
}

// Array

int32_t orblitsharp_array_add(Array *in_self, const Variant *in_item) {
	in_self->append(*in_item);
	return in_self->size();
}

int32_t orblitsharp_array_add_range(Array *in_self, const Array *in_collection) {
	in_self->append_array(*in_collection);
	return in_self->size();
}

int32_t orblitsharp_array_binary_search(const Array *in_self, int32_t in_index, int32_t in_length_arg, const Variant *in_value) {
	RETURN_VALUE_IF(in_index < 0, -1);
	RETURN_VALUE_IF(in_length_arg < 0, -1);
	RETURN_VALUE_IF(in_self->size() - in_index < in_length_arg, -1);

	const Variant &value = *in_value;
	const Array &array = *in_self;

	int lo = in_index;
	int hi = in_index + in_length_arg - 1;
	while (lo <= hi) {
		int mid = lo + ((hi - lo) >> 1);
		const Variant &mid_item = array[mid];

		if (mid_item == value) {
			return mid;
		}
		if (mid_item < value) {
			lo = mid + 1;
		} else {
			hi = mid - 1;
		}
	}

	return ~lo;
}

void orblitsharp_array_duplicate(const Array *in_self, bool in_deep, Array *out_dest) {
	heap_new_in_place(out_dest, Array(in_self->duplicate(in_deep)));
}

void orblitsharp_array_fill(Array *in_self, const Variant *in_value) {
	in_self->fill(*in_value);
}

int32_t orblitsharp_array_index_of(const Array *in_self, const Variant *in_item, int32_t in_index = 0) {
	return in_self->find(*in_item, in_index);
}

void orblitsharp_array_insert(Array *in_self, int32_t in_index, const Variant *in_item) {
	in_self->insert(in_index, *in_item);
}

int32_t orblitsharp_array_last_index_of(const Array *in_self, const Variant *in_item, int32_t in_index) {
	return in_self->rfind(*in_item, in_index);
}

void orblitsharp_array_make_read_only(Array *in_self) {
	in_self->make_read_only();
}

void orblitsharp_array_set_typed(Array *in_self, uint32_t in_elem_type, const StringName *in_elem_class_name, const Ref<CSharpScript> *in_elem_script) {
	StringName elem_class_name = *in_elem_class_name;
	if (in_elem_script && in_elem_script->is_valid()) {
		elem_class_name = in_elem_script->ptr()->get_instance_base_type();
	}
	in_self->set_typed(in_elem_type, elem_class_name, in_elem_script->ptr());
}

bool orblitsharp_array_is_typed(const Array *in_self) {
	return in_self->is_typed();
}

void orblitsharp_array_max(const Array *in_self, Variant *out_value_arg) {
	*out_value_arg = in_self->max();
}

void orblitsharp_array_min(const Array *in_self, Variant *out_value_arg) {
	*out_value_arg = in_self->min();
}

void orblitsharp_array_pick_random(const Array *in_self, Variant *out_value_arg) {
	*out_value_arg = in_self->pick_random();
}

bool orblitsharp_array_recursive_equal(const Array *in_self, const Array *in_other) {
	return in_self->recursive_equal(*in_other, 0);
}

void orblitsharp_array_remove_at(Array *in_self, int32_t in_index) {
	in_self->remove_at(in_index);
}

int64_t orblitsharp_array_resize(Array *in_self, int32_t in_new_size) {
	return (int64_t)in_self->resize(in_new_size);
}

void orblitsharp_array_reverse(Array *in_self) {
	in_self->reverse();
}

void orblitsharp_array_shuffle(Array *in_self) {
	in_self->shuffle();
}

void orblitsharp_array_slice(Array *in_self, int32_t in_start, int32_t in_end_arg, int32_t in_step_arg, bool in_deep, Array *out_dest) {
	heap_new_in_place(out_dest, Array(in_self->slice(in_start, in_end_arg, in_step_arg, in_deep)));
}

void orblitsharp_array_sort(Array *in_self) {
	in_self->sort();
}

void orblitsharp_array_to_string(const Array *in_self, String *out_str) {
	*out_str = Variant(*in_self).operator String();
}

void orblitsharp_packed_byte_array_compress(const PackedByteArray *in_src, int in_mode, PackedByteArray *out_dst) {
	if (in_src->size() > 0) {
		Compression::Mode mode = (Compression::Mode)(in_mode);
		out_dst->resize(Compression::get_max_compressed_buffer_size(in_src->size(), mode));
		int result = Compression::compress(out_dst->ptrw(), in_src->ptr(), in_src->size(), mode);

		result = result >= 0 ? result : 0;
		out_dst->resize(result);
	}
}

void orblitsharp_packed_byte_array_decompress(const PackedByteArray *in_src, int64_t in_buffer_size, int in_mode, PackedByteArray *out_dst) {
	int64_t buffer_size = in_buffer_size;
	Compression::Mode mode = (Compression::Mode)(in_mode);

	if (buffer_size <= 0) {
		RETURN_AFTER_ERROR_MSG("Decompression buffer size must be greater than zero.");
	}
	if (in_src->size() == 0) {
		RETURN_AFTER_ERROR_MSG("Compressed buffer size must be greater than zero.");
	}

	out_dst->resize(buffer_size);
	int result = Compression::decompress(out_dst->ptrw(), buffer_size, in_src->ptr(), in_src->size(), mode);

	result = result >= 0 ? result : 0;
	out_dst->resize(result);
}

void orblitsharp_packed_byte_array_decompress_dynamic(const PackedByteArray *in_src, int64_t in_max_output_size, int in_mode, PackedByteArray *out_dst) {
	int64_t max_output_size = in_max_output_size;
	Compression::Mode mode = (Compression::Mode)(in_mode);

	int result = Compression::decompress_dynamic(out_dst, max_output_size, in_src->ptr(), in_src->size(), mode);

	if (result != OK) {
		out_dst->clear();
		RETURN_AFTER_ERROR_MSG("Decompression failed.");
	}
}

// Dictionary

bool orblitsharp_dictionary_try_get_value(const Dictionary *in_self, const Variant *in_key, Variant *out_value_arg) {
	const Variant *ret = in_self->getptr(*in_key);
	if (ret == nullptr) {
		heap_new_in_place(out_value_arg, Variant());
		return false;
	}
	heap_new_in_place(out_value_arg, Variant(*ret));
	return true;
}

void orblitsharp_dictionary_set_value(Dictionary *in_self, const Variant *in_key, const Variant *in_value) {
	in_self->operator[](*in_key) = *in_value;
}

void orblitsharp_dictionary_keys(const Dictionary *in_self, Array *out_dest) {
	heap_new_in_place(out_dest, Array(in_self->keys()));
}

void orblitsharp_dictionary_values(const Dictionary *in_self, Array *out_dest) {
	heap_new_in_place(out_dest, Array(in_self->values()));
}

int32_t orblitsharp_dictionary_count(const Dictionary *in_self) {
	return in_self->size();
}

void orblitsharp_dictionary_key_value_pair_at(const Dictionary *in_self, int32_t in_index, Variant *out_key, Variant *out_value_arg) {
	heap_new_in_place(out_key, Variant(in_self->get_key_at_index(in_index)));
	heap_new_in_place(out_value_arg, Variant(in_self->get_value_at_index(in_index)));
}

void orblitsharp_dictionary_add(Dictionary *in_self, const Variant *in_key, const Variant *in_value) {
	in_self->operator[](*in_key) = *in_value;
}

void orblitsharp_dictionary_clear(Dictionary *in_self) {
	in_self->clear();
}

bool orblitsharp_dictionary_contains_key(const Dictionary *in_self, const Variant *in_key) {
	return in_self->has(*in_key);
}

void orblitsharp_dictionary_duplicate(const Dictionary *in_self, bool in_deep, Dictionary *out_dest) {
	heap_new_in_place(out_dest, Dictionary(in_self->duplicate(in_deep)));
}

void orblitsharp_dictionary_merge(Dictionary *in_self, const Dictionary *in_dictionary, bool in_overwrite) {
	in_self->merge(*in_dictionary, in_overwrite);
}

bool orblitsharp_dictionary_recursive_equal(const Dictionary *in_self, const Dictionary *in_other) {
	return in_self->recursive_equal(*in_other, 0);
}

bool orblitsharp_dictionary_remove_key(Dictionary *in_self, const Variant *in_key) {
	return in_self->erase(*in_key);
}

void orblitsharp_dictionary_make_read_only(Dictionary *in_self) {
	in_self->make_read_only();
}

void orblitsharp_dictionary_set_typed(Dictionary *in_self, uint32_t in_key_type, const StringName *in_key_class_name, const Ref<CSharpScript> *in_key_script, uint32_t in_value_type, const StringName *in_value_class_name, const Ref<CSharpScript> *in_value_script) {
	StringName key_class_name = *in_key_class_name;
	if (in_key_script && in_key_script->is_valid()) {
		key_class_name = in_key_script->ptr()->get_instance_base_type();
	}
	StringName value_class_name = *in_value_class_name;
	if (in_value_script && in_value_script->is_valid()) {
		value_class_name = in_value_script->ptr()->get_instance_base_type();
	}
	in_self->set_typed(in_key_type, key_class_name, in_key_script->ptr(), in_value_type, value_class_name, in_value_script->ptr());
}

bool orblitsharp_dictionary_is_typed_key(const Dictionary *in_self) {
	return in_self->is_typed_key();
}

bool orblitsharp_dictionary_is_typed_value(const Dictionary *in_self) {
	return in_self->is_typed_value();
}

uint32_t orblitsharp_dictionary_get_typed_key_builtin(const Dictionary *in_self) {
	return in_self->get_typed_key_builtin();
}

uint32_t orblitsharp_dictionary_get_typed_value_builtin(const Dictionary *in_self) {
	return in_self->get_typed_value_builtin();
}

void orblitsharp_dictionary_get_typed_key_class_name(const Dictionary *in_self, StringName *out_dest) {
	heap_new_in_place(out_dest, StringName(in_self->get_typed_key_class_name()));
}

void orblitsharp_dictionary_get_typed_value_class_name(const Dictionary *in_self, StringName *out_dest) {
	heap_new_in_place(out_dest, StringName(in_self->get_typed_value_class_name()));
}

void orblitsharp_dictionary_get_typed_key_script(const Dictionary *in_self, Variant *out_dest) {
	heap_new_in_place(out_dest, Variant(in_self->get_typed_key_script()));
}

void orblitsharp_dictionary_get_typed_value_script(const Dictionary *in_self, Variant *out_dest) {
	heap_new_in_place(out_dest, Variant(in_self->get_typed_value_script()));
}

void orblitsharp_dictionary_to_string(const Dictionary *in_self, String *out_str) {
	*out_str = Variant(*in_self).operator String();
}

void orblitsharp_string_simplify_path(const String *in_self, String *out_simplified_path) {
	heap_new_in_place(out_simplified_path, String(in_self->simplify_path()));
}

void orblitsharp_string_capitalize(const String *in_self, String *out_capitalized) {
	heap_new_in_place(out_capitalized, String(in_self->capitalize()));
}

void orblitsharp_string_to_camel_case(const String *in_self, String *out_camel_case) {
	heap_new_in_place(out_camel_case, String(in_self->to_camel_case()));
}

void orblitsharp_string_to_pascal_case(const String *in_self, String *out_pascal_case) {
	heap_new_in_place(out_pascal_case, String(in_self->to_pascal_case()));
}

void orblitsharp_string_to_snake_case(const String *in_self, String *out_snake_case) {
	heap_new_in_place(out_snake_case, String(in_self->to_snake_case()));
}

void orblitsharp_string_to_kebab_case(const String *in_self, String *out_kebab_case) {
	heap_new_in_place(out_kebab_case, String(in_self->to_kebab_case()));
}

void orblitsharp_node_path_get_as_property_path(const EntityPath *in_ptr_arg, EntityPath *out_dest) {
	heap_new_in_place(out_dest, EntityPath(in_ptr_arg->get_as_property_path()));
}

void orblitsharp_node_path_get_concatenated_names(const EntityPath *in_self, String *out_subnames) {
	heap_new_in_place(out_subnames, String(in_self->get_concatenated_names()));
}

void orblitsharp_node_path_get_concatenated_subnames(const EntityPath *in_self, String *out_subnames) {
	heap_new_in_place(out_subnames, String(in_self->get_concatenated_subnames()));
}

void orblitsharp_node_path_get_name(const EntityPath *in_self, uint32_t in_idx_arg, String *out_name_arg) {
	heap_new_in_place(out_name_arg, String(in_self->get_name(in_idx_arg)));
}

int32_t orblitsharp_node_path_get_name_count(const EntityPath *in_self) {
	return in_self->get_name_count();
}

void orblitsharp_node_path_get_subname(const EntityPath *in_self, uint32_t in_idx_arg, String *out_subname) {
	heap_new_in_place(out_subname, String(in_self->get_subname(in_idx_arg)));
}

int32_t orblitsharp_node_path_get_subname_count(const EntityPath *in_self) {
	return in_self->get_subname_count();
}

bool orblitsharp_node_path_is_absolute(const EntityPath *in_self) {
	return in_self->is_absolute();
}

bool orblitsharp_node_path_equals(const EntityPath *in_self, const EntityPath *in_other) {
	return *in_self == *in_other;
}

int orblitsharp_node_path_hash(const EntityPath *in_self) {
	return in_self->hash();
}

void orblitsharp_randomize() {
	Math::randomize();
}

uint32_t orblitsharp_randi() {
	return Math::rand();
}

float orblitsharp_randf() {
	return Math::randf();
}

int32_t orblitsharp_randi_range(int32_t in_from, int32_t in_to) {
	return Math::random(in_from, in_to);
}

double orblitsharp_randf_range(double in_from, double in_to) {
	return Math::random(in_from, in_to);
}

double orblitsharp_randfn(double in_mean, double in_deviation) {
	return Math::randfn(in_mean, in_deviation);
}

void orblitsharp_seed(uint64_t in_seed) {
	Math::seed(in_seed);
}

uint32_t orblitsharp_rand_from_seed(uint64_t in_seed, uint64_t *out_new_seed) {
	uint32_t ret = Math::rand_from_seed(&in_seed);
	*out_new_seed = in_seed;
	return ret;
}

void orblitsharp_weakref(Object *in_ptr_arg, Ref<RefCounted> *out_weak_ref) {
	if (!in_ptr_arg) {
		return;
	}

	Ref<ScriptApi::WeakRef> wref;
	RefCounted *rc = Object::cast_to<RefCounted>(in_ptr_arg);

	if (rc) {
		Ref<RefCounted> r = rc;
		if (r.is_null()) {
			return;
		}

		wref.instantiate();
		wref->set_ref(r);
	} else {
		wref.instantiate();
		wref->set_obj(in_ptr_arg);
	}

	heap_new_in_place(out_weak_ref, Ref<RefCounted>(wref));
}

void orblitsharp_print(const orblit_string *in_what) {
	print_line(*reinterpret_cast<const String *>(in_what));
}

void orblitsharp_print_rich(const orblit_string *in_what) {
	print_line_rich(*reinterpret_cast<const String *>(in_what));
}

void orblitsharp_printerr(const orblit_string *in_what) {
	print_error(*reinterpret_cast<const String *>(in_what));
}

void orblitsharp_printt(const orblit_string *in_what) {
	print_line(*reinterpret_cast<const String *>(in_what));
}

void orblitsharp_prints(const orblit_string *in_what) {
	print_line(*reinterpret_cast<const String *>(in_what));
}

void orblitsharp_printraw(const orblit_string *in_what) {
	OS::get_singleton()->print("%s", reinterpret_cast<const String *>(in_what)->utf8().get_data());
}

void orblitsharp_err_print_error(const orblit_string *in_function, const orblit_string *in_file, int32_t in_line, const orblit_string *in_error_arg, const orblit_string *in_message, bool in_editor_notify, ErrorHandlerType in_type_arg) {
	_err_print_error(
			reinterpret_cast<const String *>(in_function)->utf8().get_data(),
			reinterpret_cast<const String *>(in_file)->utf8().get_data(),
			in_line,
			reinterpret_cast<const String *>(in_error_arg)->utf8().get_data(),
			reinterpret_cast<const String *>(in_message)->utf8().get_data(),
			in_editor_notify, in_type_arg);
}

void orblitsharp_var_to_str(const orblit_variant *in_var_arg, orblit_string *out_ret) {
	const Variant &var = *reinterpret_cast<const Variant *>(in_var_arg);
	String &vars = *heap_new_in_place(out_ret, String);
	VariantWriter::write_to_string(var, vars);
}

void orblitsharp_str_to_var(const orblit_string *in_str, orblit_variant *out_ret) {
	Variant ret;

	VariantParser::StreamString ss;
	ss.s = *reinterpret_cast<const String *>(in_str);

	String errs;
	int line;
	Error err = VariantParser::parse(&ss, ret, errs, line);
	if (err != OK) {
		String err_str = "Parse error at line " + itos(line) + ": " + errs + ".";
		PRINT_ERROR(err_str);
		ret = err_str;
	}
	heap_new_in_place(out_ret, Variant(ret));
}

void orblitsharp_var_to_bytes(const orblit_variant *in_var_arg, bool in_full_objects, orblit_packed_array *out_bytes_arg) {
	const Variant &var = *reinterpret_cast<const Variant *>(in_var_arg);
	PackedByteArray &bytes = *heap_new_in_place(out_bytes_arg, PackedByteArray);

	int len;
	Error err = encode_variant(var, nullptr, len, in_full_objects);
	RETURN_IF_MSG(err != OK, "Unexpected error encoding variable to bytes, likely unserializable type found (Object or RID).");

	bytes.resize(len);
	encode_variant(var, bytes.ptrw(), len, in_full_objects);
}

void orblitsharp_bytes_to_var(const orblit_packed_array *in_bytes_arg, bool in_allow_objects, orblit_variant *out_ret) {
	const PackedByteArray *bytes = reinterpret_cast<const PackedByteArray *>(in_bytes_arg);
	Variant ret;
	Error err = decode_variant(ret, bytes->ptr(), bytes->size(), nullptr, in_allow_objects);
	if (err != OK) {
		ret = RTR("Not enough bytes for decoding bytes, or invalid format.");
	}
	heap_new_in_place(out_ret, Variant(ret));
}

int orblitsharp_hash(const orblit_variant *in_var_arg) {
	return reinterpret_cast<const Variant *>(in_var_arg)->hash();
}

void orblitsharp_convert(const orblit_variant *in_what, int32_t in_type_arg, orblit_variant *out_ret) {
	const Variant *args[1] = { reinterpret_cast<const Variant *>(in_what) };
	Callable::CallError ce;
	Variant ret;
	Variant::construct(Variant::Type(in_type_arg), ret, args, 1, ce);
	if (ce.error != Callable::CallError::CALL_OK) {
		heap_new_in_place(out_ret, Variant);
		RETURN_AFTER_ERROR_MSG("Unable to convert parameter from '" +
				Variant::get_type_name(reinterpret_cast<const Variant *>(in_what)->get_type()) +
				"' to '" + Variant::get_type_name(Variant::Type(in_type_arg)) + "'.");
	}
	heap_new_in_place(out_ret, Variant(ret));
}

Object *orblitsharp_instance_from_id(uint64_t in_instance_id) {
	return ObjectRegistry::get_instance(ObjectID(in_instance_id));
}

void orblitsharp_object_to_string(Object *in_ptr_arg, orblit_string *out_str) {
#ifdef DEBUG_ENABLED
	// Cannot happen in C#; would get an ObjectDisposedException instead.
	CRASH_IF(in_ptr_arg == nullptr);
#endif
	// Can't call 'Object::to_string()' here, as that can end up calling 'ToString' again resulting in an endless circular loop.
	heap_new_in_place(out_str,
			String("<" + in_ptr_arg->get_class() + "#" + itos(in_ptr_arg->get_instance_id()) + ">"));
}

void orblitsharp_initialize_marshaling_information(size_t *out_ref_count_offset, size_t *out_capacity_offset, size_t *out_size_offset, size_t *out_data_offset) {
	// Must be kept in sync with cowdata.h
	// These are the definitions from cowdata.h that we must send out to managed land so that native interop struct (string/array/etc) alignment
	// calculations match, since C# isn't aware of native alignments.
	// For example, some platforms define max_align_t in such a way that alignof(max_align_t) and sizeof(max_align_t) returns 32, not 16.
	static constexpr size_t ref_count_offset = 0;
	static constexpr size_t capacity_offset = Memory::get_aligned_address(ref_count_offset + sizeof(SafeNumeric<uint64_t>), alignof(uint64_t));
	static constexpr size_t size_offset = Memory::get_aligned_address(capacity_offset + sizeof(uint64_t), alignof(uint64_t));
	static constexpr size_t data_offset = Memory::get_aligned_address(size_offset + sizeof(uint64_t), Memory::MAX_ALIGN);

	*out_ref_count_offset = ref_count_offset;
	*out_capacity_offset = capacity_offset;
	*out_size_offset = size_offset;
	*out_data_offset = data_offset;
}

#ifdef __cplusplus
}
#endif

// The order in this array must match the declaration order of
// the methods in 'OrblitSharp/Core/NativeInterop/NativeFuncs.cs'.
static const void *unmanaged_callbacks[]{
	(void *)orblitsharp_dotnet_module_is_initialized,
	(void *)orblitsharp_initialize_marshaling_information,
	(void *)orblitsharp_method_bind_get_method,
	(void *)orblitsharp_method_bind_get_method_by_hash,
	(void *)orblitsharp_get_class_constructor,
	(void *)orblitsharp_engine_get_singleton,
	(void *)orblitsharp_stack_info_vector_resize,
	(void *)orblitsharp_stack_info_vector_destroy,
	(void *)orblitsharp_internal_editor_file_system_update_files,
	(void *)orblitsharp_internal_script_debugger_send_error,
	(void *)orblitsharp_internal_script_debugger_is_active,
	(void *)orblitsharp_internal_object_get_associated_gchandle,
	(void *)orblitsharp_internal_object_disposed,
	(void *)orblitsharp_internal_refcounted_disposed,
	(void *)orblitsharp_internal_signal_awaiter_connect,
	(void *)orblitsharp_internal_tie_native_managed_to_unmanaged,
	(void *)orblitsharp_internal_tie_user_managed_to_unmanaged,
	(void *)orblitsharp_internal_tie_managed_to_unmanaged_with_pre_setup,
	(void *)orblitsharp_internal_unmanaged_get_script_instance_managed,
	(void *)orblitsharp_internal_unmanaged_get_instance_binding_managed,
	(void *)orblitsharp_internal_unmanaged_instance_binding_create_managed,
	(void *)orblitsharp_internal_new_csharp_script,
	(void *)orblitsharp_internal_script_load,
	(void *)orblitsharp_internal_reload_registered_script,
	(void *)orblitsharp_array_filter_objects_by_native,
	(void *)orblitsharp_array_filter_objects_by_non_native,
	(void *)orblitsharp_ref_new_from_ref_counted_ptr,
	(void *)orblitsharp_ref_destroy,
	(void *)orblitsharp_string_name_new_from_string,
	(void *)orblitsharp_node_path_new_from_string,
	(void *)orblitsharp_string_name_as_string,
	(void *)orblitsharp_node_path_as_string,
	(void *)orblitsharp_packed_byte_array_new_mem_copy,
	(void *)orblitsharp_packed_int32_array_new_mem_copy,
	(void *)orblitsharp_packed_int64_array_new_mem_copy,
	(void *)orblitsharp_packed_float32_array_new_mem_copy,
	(void *)orblitsharp_packed_float64_array_new_mem_copy,
	(void *)orblitsharp_packed_vector2_array_new_mem_copy,
	(void *)orblitsharp_packed_vector3_array_new_mem_copy,
	(void *)orblitsharp_packed_vector4_array_new_mem_copy,
	(void *)orblitsharp_packed_color_array_new_mem_copy,
	(void *)orblitsharp_packed_string_array_add,
	(void *)orblitsharp_callable_new_with_delegate,
	(void *)orblitsharp_callable_get_data_for_marshalling,
	(void *)orblitsharp_callable_call,
	(void *)orblitsharp_callable_call_deferred,
	(void *)orblitsharp_color_from_ok_hsl,
	(void *)orblitsharp_color_get_ok_hsl_h,
	(void *)orblitsharp_color_get_ok_hsl_s,
	(void *)orblitsharp_color_get_ok_hsl_l,
	(void *)orblitsharp_method_bind_ptrcall,
	(void *)orblitsharp_method_bind_call,
	(void *)orblitsharp_variant_new_string_name,
	(void *)orblitsharp_variant_new_copy,
	(void *)orblitsharp_variant_new_node_path,
	(void *)orblitsharp_variant_new_object,
	(void *)orblitsharp_variant_new_transform2d,
	(void *)orblitsharp_variant_new_basis,
	(void *)orblitsharp_variant_new_transform3d,
	(void *)orblitsharp_variant_new_projection,
	(void *)orblitsharp_variant_new_aabb,
	(void *)orblitsharp_variant_new_dictionary,
	(void *)orblitsharp_variant_new_array,
	(void *)orblitsharp_variant_new_packed_byte_array,
	(void *)orblitsharp_variant_new_packed_int32_array,
	(void *)orblitsharp_variant_new_packed_int64_array,
	(void *)orblitsharp_variant_new_packed_float32_array,
	(void *)orblitsharp_variant_new_packed_float64_array,
	(void *)orblitsharp_variant_new_packed_string_array,
	(void *)orblitsharp_variant_new_packed_vector2_array,
	(void *)orblitsharp_variant_new_packed_vector3_array,
	(void *)orblitsharp_variant_new_packed_vector4_array,
	(void *)orblitsharp_variant_new_packed_color_array,
	(void *)orblitsharp_variant_as_bool,
	(void *)orblitsharp_variant_as_int,
	(void *)orblitsharp_variant_as_float,
	(void *)orblitsharp_variant_as_string,
	(void *)orblitsharp_variant_as_vector2,
	(void *)orblitsharp_variant_as_vector2i,
	(void *)orblitsharp_variant_as_rect2,
	(void *)orblitsharp_variant_as_rect2i,
	(void *)orblitsharp_variant_as_vector3,
	(void *)orblitsharp_variant_as_vector3i,
	(void *)orblitsharp_variant_as_transform2d,
	(void *)orblitsharp_variant_as_vector4,
	(void *)orblitsharp_variant_as_vector4i,
	(void *)orblitsharp_variant_as_plane,
	(void *)orblitsharp_variant_as_quaternion,
	(void *)orblitsharp_variant_as_aabb,
	(void *)orblitsharp_variant_as_basis,
	(void *)orblitsharp_variant_as_transform3d,
	(void *)orblitsharp_variant_as_projection,
	(void *)orblitsharp_variant_as_color,
	(void *)orblitsharp_variant_as_string_name,
	(void *)orblitsharp_variant_as_node_path,
	(void *)orblitsharp_variant_as_rid,
	(void *)orblitsharp_variant_as_callable,
	(void *)orblitsharp_variant_as_signal,
	(void *)orblitsharp_variant_as_dictionary,
	(void *)orblitsharp_variant_as_array,
	(void *)orblitsharp_variant_as_packed_byte_array,
	(void *)orblitsharp_variant_as_packed_int32_array,
	(void *)orblitsharp_variant_as_packed_int64_array,
	(void *)orblitsharp_variant_as_packed_float32_array,
	(void *)orblitsharp_variant_as_packed_float64_array,
	(void *)orblitsharp_variant_as_packed_string_array,
	(void *)orblitsharp_variant_as_packed_vector2_array,
	(void *)orblitsharp_variant_as_packed_vector3_array,
	(void *)orblitsharp_variant_as_packed_vector4_array,
	(void *)orblitsharp_variant_as_packed_color_array,
	(void *)orblitsharp_variant_equals,
	(void *)orblitsharp_string_new_with_utf16_chars,
	(void *)orblitsharp_string_name_new_copy,
	(void *)orblitsharp_node_path_new_copy,
	(void *)orblitsharp_array_new,
	(void *)orblitsharp_array_new_copy,
	(void *)orblitsharp_array_ptrw,
	(void *)orblitsharp_dictionary_new,
	(void *)orblitsharp_dictionary_new_copy,
	(void *)orblitsharp_packed_byte_array_destroy,
	(void *)orblitsharp_packed_int32_array_destroy,
	(void *)orblitsharp_packed_int64_array_destroy,
	(void *)orblitsharp_packed_float32_array_destroy,
	(void *)orblitsharp_packed_float64_array_destroy,
	(void *)orblitsharp_packed_string_array_destroy,
	(void *)orblitsharp_packed_vector2_array_destroy,
	(void *)orblitsharp_packed_vector3_array_destroy,
	(void *)orblitsharp_packed_vector4_array_destroy,
	(void *)orblitsharp_packed_color_array_destroy,
	(void *)orblitsharp_variant_destroy,
	(void *)orblitsharp_string_destroy,
	(void *)orblitsharp_string_name_destroy,
	(void *)orblitsharp_node_path_destroy,
	(void *)orblitsharp_signal_destroy,
	(void *)orblitsharp_callable_destroy,
	(void *)orblitsharp_array_destroy,
	(void *)orblitsharp_dictionary_destroy,
	(void *)orblitsharp_array_add,
	(void *)orblitsharp_array_add_range,
	(void *)orblitsharp_array_binary_search,
	(void *)orblitsharp_array_duplicate,
	(void *)orblitsharp_array_fill,
	(void *)orblitsharp_array_index_of,
	(void *)orblitsharp_array_insert,
	(void *)orblitsharp_array_last_index_of,
	(void *)orblitsharp_array_make_read_only,
	(void *)orblitsharp_array_set_typed,
	(void *)orblitsharp_array_is_typed,
	(void *)orblitsharp_array_max,
	(void *)orblitsharp_array_min,
	(void *)orblitsharp_array_pick_random,
	(void *)orblitsharp_array_recursive_equal,
	(void *)orblitsharp_array_remove_at,
	(void *)orblitsharp_array_resize,
	(void *)orblitsharp_array_reverse,
	(void *)orblitsharp_array_shuffle,
	(void *)orblitsharp_array_slice,
	(void *)orblitsharp_array_sort,
	(void *)orblitsharp_array_to_string,
	(void *)orblitsharp_packed_byte_array_compress,
	(void *)orblitsharp_packed_byte_array_decompress,
	(void *)orblitsharp_packed_byte_array_decompress_dynamic,
	(void *)orblitsharp_dictionary_try_get_value,
	(void *)orblitsharp_dictionary_set_value,
	(void *)orblitsharp_dictionary_keys,
	(void *)orblitsharp_dictionary_values,
	(void *)orblitsharp_dictionary_count,
	(void *)orblitsharp_dictionary_key_value_pair_at,
	(void *)orblitsharp_dictionary_add,
	(void *)orblitsharp_dictionary_clear,
	(void *)orblitsharp_dictionary_contains_key,
	(void *)orblitsharp_dictionary_duplicate,
	(void *)orblitsharp_dictionary_merge,
	(void *)orblitsharp_dictionary_recursive_equal,
	(void *)orblitsharp_dictionary_remove_key,
	(void *)orblitsharp_dictionary_make_read_only,
	(void *)orblitsharp_dictionary_set_typed,
	(void *)orblitsharp_dictionary_is_typed_key,
	(void *)orblitsharp_dictionary_is_typed_value,
	(void *)orblitsharp_dictionary_get_typed_key_builtin,
	(void *)orblitsharp_dictionary_get_typed_value_builtin,
	(void *)orblitsharp_dictionary_get_typed_key_class_name,
	(void *)orblitsharp_dictionary_get_typed_value_class_name,
	(void *)orblitsharp_dictionary_get_typed_key_script,
	(void *)orblitsharp_dictionary_get_typed_value_script,
	(void *)orblitsharp_dictionary_to_string,
	(void *)orblitsharp_string_simplify_path,
	(void *)orblitsharp_string_capitalize,
	(void *)orblitsharp_string_to_camel_case,
	(void *)orblitsharp_string_to_pascal_case,
	(void *)orblitsharp_string_to_snake_case,
	(void *)orblitsharp_string_to_kebab_case,
	(void *)orblitsharp_node_path_get_as_property_path,
	(void *)orblitsharp_node_path_get_concatenated_names,
	(void *)orblitsharp_node_path_get_concatenated_subnames,
	(void *)orblitsharp_node_path_get_name,
	(void *)orblitsharp_node_path_get_name_count,
	(void *)orblitsharp_node_path_get_subname,
	(void *)orblitsharp_node_path_get_subname_count,
	(void *)orblitsharp_node_path_is_absolute,
	(void *)orblitsharp_node_path_equals,
	(void *)orblitsharp_node_path_hash,
	(void *)orblitsharp_bytes_to_var,
	(void *)orblitsharp_convert,
	(void *)orblitsharp_hash,
	(void *)orblitsharp_instance_from_id,
	(void *)orblitsharp_print,
	(void *)orblitsharp_print_rich,
	(void *)orblitsharp_printerr,
	(void *)orblitsharp_printraw,
	(void *)orblitsharp_prints,
	(void *)orblitsharp_printt,
	(void *)orblitsharp_randf,
	(void *)orblitsharp_randi,
	(void *)orblitsharp_randomize,
	(void *)orblitsharp_randf_range,
	(void *)orblitsharp_randfn,
	(void *)orblitsharp_randi_range,
	(void *)orblitsharp_rand_from_seed,
	(void *)orblitsharp_seed,
	(void *)orblitsharp_weakref,
	(void *)orblitsharp_str_to_var,
	(void *)orblitsharp_var_to_bytes,
	(void *)orblitsharp_var_to_str,
	(void *)orblitsharp_err_print_error,
	(void *)orblitsharp_object_to_string,
};

const void **orblitsharp::get_runtime_interop_funcs(int32_t &out_size_arg) {
	out_size_arg = sizeof(unmanaged_callbacks);
	return unmanaged_callbacks;
}
