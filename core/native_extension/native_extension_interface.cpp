/**************************************************************************/
/*  native_extension_interface.cpp                                        */

#include "native_extension_interface.gen.h"

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/xml_parser.h"
#include "core/native_extension/native_extension.h"
#include "core/object/class_registry.h"
#include "core/object/script_language_extension.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/memory.h"
#include "core/variant/variant.h"
#include "core/version.h"

class CallableCustomExtension : public CallableCustom {
	void *userdata;
	void *token;

	ObjectID object;

	NativeExtensionCallableCustomCall call_func;
	NativeExtensionCallableCustomIsValid is_valid_func;
	NativeExtensionCallableCustomFree free_func;

	NativeExtensionCallableCustomEqual equal_func;
	NativeExtensionCallableCustomLessThan less_than_func;

	NativeExtensionCallableCustomToString to_string_func;

	NativeExtensionCallableCustomGetArgumentCount get_argument_count_func;

	uint32_t _hash;

	static bool default_compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
		const CallableCustomExtension *a = static_cast<const CallableCustomExtension *>(in_a_arg);
		const CallableCustomExtension *b = static_cast<const CallableCustomExtension *>(in_b_arg);

		if (a->call_func != b->call_func || a->userdata != b->userdata) {
			return false;
		}
		return true;
	}

	static bool default_compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
		const CallableCustomExtension *a = static_cast<const CallableCustomExtension *>(in_a_arg);
		const CallableCustomExtension *b = static_cast<const CallableCustomExtension *>(in_b_arg);

		if (a->call_func != b->call_func) {
			return (uintptr_t)a->call_func < (uintptr_t)b->call_func;
		}
		return a->userdata < b->userdata;
	}

	static bool custom_compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
		const CallableCustomExtension *a = static_cast<const CallableCustomExtension *>(in_a_arg);
		const CallableCustomExtension *b = static_cast<const CallableCustomExtension *>(in_b_arg);

		if (a->equal_func != b->equal_func) {
			return false;
		}
		return a->equal_func(a->userdata, b->userdata);
	}

	static bool custom_compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
		const CallableCustomExtension *a = static_cast<const CallableCustomExtension *>(in_a_arg);
		const CallableCustomExtension *b = static_cast<const CallableCustomExtension *>(in_b_arg);

		if (a->less_than_func != b->less_than_func) {
			return default_compare_less(in_a_arg, in_b_arg);
		}
		return a->less_than_func(a->userdata, b->userdata);
	}

public:
	uint32_t hash() const override {
		return _hash;
	}

	String get_as_text() const override {
		if (to_string_func != nullptr) {
			String out;
			NativeExtensionBool is_valid = false;

			to_string_func(userdata, &is_valid, (NativeExtensionStringPtr)&out);

			if (is_valid) {
				return out;
			}
		}
		return "<CallableCustom>";
	}

	CompareEqualFunc get_compare_equal_func() const override {
		return (equal_func != nullptr) ? custom_compare_equal : default_compare_equal;
	}

	CompareLessFunc get_compare_less_func() const override {
		return (less_than_func != nullptr) ? custom_compare_less : default_compare_less;
	}

	bool is_valid() const override {
		if (is_valid_func != nullptr && !is_valid_func(userdata)) {
			return false;
		}
		return call_func != nullptr;
	}

	StringName get_method() const override {
		return StringName();
	}

	ObjectID get_object() const override {
		return object;
	}

	int get_argument_count(bool &out_is_valid) const override {
		if (get_argument_count_func != nullptr) {
			NativeExtensionBool is_valid = false;

			NativeExtensionInt ret = get_argument_count_func(userdata, &is_valid);

			if (is_valid) {
				out_is_valid = true;
				return ret;
			}
		}
		out_is_valid = false;
		return 0;
	}

	void *get_userdata(void *in_token) const {
		return (in_token == token) ? userdata : nullptr;
	}

	void call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const override {
		NativeExtensionCallError error;

		call_func(userdata, (NativeExtensionConstVariantPtr *)in_arguments, in_argcount, (NativeExtensionVariantPtr)&out_return_value, &error);

		out_call_error.error = (Callable::CallError::Error)error.error;
		out_call_error.argument = error.argument;
		out_call_error.expected = error.expected;
	}

	CallableCustomExtension(NativeExtensionCallableCustomInfo2 *in_info) {
		userdata = in_info->callable_userdata;
		token = in_info->token;

		object = in_info->object_id;

		call_func = in_info->call_func;
		is_valid_func = in_info->is_valid_func;
		free_func = in_info->free_func;

		equal_func = in_info->equal_func;
		less_than_func = in_info->less_than_func;

		to_string_func = in_info->to_string_func;

		get_argument_count_func = in_info->get_argument_count_func;

		// Pre-calculate the hash.
		if (in_info->hash_func != nullptr) {
			_hash = in_info->hash_func(userdata);
		} else {
			_hash = hash_murmur3_one_64((uint64_t)call_func);
			_hash = hash_murmur3_one_64((uint64_t)userdata, _hash);
		}
	}

	~CallableCustomExtension() {
		if (free_func != nullptr) {
			free_func(userdata);
		}
	}
};

// Core interface functions.
NativeExtensionInterfaceFunctionPtr native_extension_get_proc_address(const char *in_name_arg) {
	return NativeExtension::get_interface_function(in_name_arg);
}

static void native_extension_get_orblit_version2(NativeExtensionOrblitVersion2 *out_orblit_version) {
	out_orblit_version->major = ORBLIT_VERSION_MAJOR;
	out_orblit_version->minor = ORBLIT_VERSION_MINOR;
	out_orblit_version->patch = ORBLIT_VERSION_PATCH;
	out_orblit_version->hex = ORBLIT_VERSION_HEX;
	out_orblit_version->status = ORBLIT_VERSION_STATUS;
	out_orblit_version->build = ORBLIT_VERSION_BUILD;
	out_orblit_version->hash = ORBLIT_VERSION_HASH;
	out_orblit_version->timestamp = ORBLIT_VERSION_TIMESTAMP;
	out_orblit_version->string = ORBLIT_VERSION_FULL_NAME;
}

// Memory Functions

static void *native_extension_mem_alloc2(size_t in_size_arg, NativeExtensionBool in_prepad_align) {
	return Memory::alloc_static(in_size_arg, in_prepad_align);
}

static void *native_extension_mem_realloc2(void *in_mem, size_t in_size_arg, NativeExtensionBool in_prepad_align) {
	return Memory::realloc_static(in_mem, in_size_arg, in_prepad_align);
}

static void native_extension_mem_free2(void *in_mem, NativeExtensionBool in_prepad_align) {
	Memory::free_static(in_mem, in_prepad_align);
}

// Helper print functions.
static void native_extension_print_error(const char *in_description, const char *in_function, const char *in_file, int32_t in_line, NativeExtensionBool in_editor_notify) {
	_err_print_error(in_function, in_file, in_line, in_description, in_editor_notify, ERR_HANDLER_ERROR);
}
static void native_extension_print_error_with_message(const char *in_description, const char *in_message, const char *in_function, const char *in_file, int32_t in_line, NativeExtensionBool in_editor_notify) {
	_err_print_error(in_function, in_file, in_line, in_description, in_message, in_editor_notify, ERR_HANDLER_ERROR);
}
static void native_extension_print_warning(const char *in_description, const char *in_function, const char *in_file, int32_t in_line, NativeExtensionBool in_editor_notify) {
	_err_print_error(in_function, in_file, in_line, in_description, in_editor_notify, ERR_HANDLER_WARNING);
}
static void native_extension_print_warning_with_message(const char *in_description, const char *in_message, const char *in_function, const char *in_file, int32_t in_line, NativeExtensionBool in_editor_notify) {
	_err_print_error(in_function, in_file, in_line, in_description, in_message, in_editor_notify, ERR_HANDLER_WARNING);
}
static void native_extension_print_script_error(const char *in_description, const char *in_function, const char *in_file, int32_t in_line, NativeExtensionBool in_editor_notify) {
	_err_print_error(in_function, in_file, in_line, in_description, in_editor_notify, ERR_HANDLER_SCRIPT);
}
static void native_extension_print_script_error_with_message(const char *in_description, const char *in_message, const char *in_function, const char *in_file, int32_t in_line, NativeExtensionBool in_editor_notify) {
	_err_print_error(in_function, in_file, in_line, in_description, in_message, in_editor_notify, ERR_HANDLER_SCRIPT);
}

uint64_t native_extension_get_native_struct_size(NativeExtensionConstStringNamePtr in_name_arg) {
	const StringName name = *reinterpret_cast<const StringName *>(in_name_arg);
	return ClassRegistry::get_native_struct_size(name);
}

// Variant functions

static void native_extension_variant_new_copy(NativeExtensionUninitializedVariantPtr out_dest, NativeExtensionConstVariantPtr in_src) {
	heap_new_in_place(reinterpret_cast<Variant *>(out_dest), Variant(*reinterpret_cast<const Variant *>(in_src)));
}
static void native_extension_variant_new_nil(NativeExtensionUninitializedVariantPtr out_dest) {
	heap_new_in_place(reinterpret_cast<Variant *>(out_dest), Variant);
}
static void native_extension_variant_destroy(NativeExtensionVariantPtr in_self) {
	reinterpret_cast<Variant *>(in_self)->~Variant();
}

// variant type

static void native_extension_variant_call(NativeExtensionVariantPtr in_self, NativeExtensionConstStringNamePtr in_method, const NativeExtensionConstVariantPtr *in_args, NativeExtensionInt in_argcount, NativeExtensionUninitializedVariantPtr out_return, NativeExtensionCallError *out_error_arg) {
	Variant *self = (Variant *)in_self;
	const StringName method = *reinterpret_cast<const StringName *>(in_method);
	const Variant **args = (const Variant **)in_args;
	Callable::CallError error;
	heap_new_in_place(out_return, Variant);
	Variant *ret = reinterpret_cast<Variant *>(out_return);
	self->callp(method, args, in_argcount, *ret, error);

	if (out_error_arg) {
		out_error_arg->error = (NativeExtensionCallErrorType)(error.error);
		out_error_arg->argument = error.argument;
		out_error_arg->expected = error.expected;
	}
}

static void native_extension_variant_call_static(NativeExtensionVariantType in_type_arg, NativeExtensionConstStringNamePtr in_method, const NativeExtensionConstVariantPtr *in_args, NativeExtensionInt in_argcount, NativeExtensionUninitializedVariantPtr out_return, NativeExtensionCallError *out_error_arg) {
	Variant::Type type = (Variant::Type)in_type_arg;
	const StringName method = *reinterpret_cast<const StringName *>(in_method);
	const Variant **args = (const Variant **)in_args;
	Callable::CallError error;
	heap_new_in_place(out_return, Variant);
	Variant *ret = reinterpret_cast<Variant *>(out_return);
	Variant::call_static(type, method, args, in_argcount, *ret, error);

	if (out_error_arg) {
		out_error_arg->error = (NativeExtensionCallErrorType)error.error;
		out_error_arg->argument = error.argument;
		out_error_arg->expected = error.expected;
	}
}

static void native_extension_variant_evaluate(NativeExtensionVariantOperator in_op, NativeExtensionConstVariantPtr in_a_arg, NativeExtensionConstVariantPtr in_b_arg, NativeExtensionUninitializedVariantPtr out_return, NativeExtensionBool *out_valid) {
	Variant::Operator op = (Variant::Operator)in_op;
	const Variant *a = (const Variant *)in_a_arg;
	const Variant *b = (const Variant *)in_b_arg;
	bool valid;
	heap_new_in_place(out_return, Variant);
	Variant *ret = reinterpret_cast<Variant *>(out_return);
	Variant::evaluate(op, *a, *b, *ret, valid);
	*out_valid = valid;
}

static void native_extension_variant_set(NativeExtensionVariantPtr in_self, NativeExtensionConstVariantPtr in_key, NativeExtensionConstVariantPtr in_value, NativeExtensionBool *out_valid) {
	Variant *self = (Variant *)in_self;
	const Variant *key = (const Variant *)in_key;
	const Variant *value = (const Variant *)in_value;

	bool valid;
	self->set(*key, *value, &valid);
	*out_valid = valid;
}

static void native_extension_variant_set_named(NativeExtensionVariantPtr in_self, NativeExtensionConstStringNamePtr in_key, NativeExtensionConstVariantPtr in_value, NativeExtensionBool *out_valid) {
	Variant *self = (Variant *)in_self;
	const StringName *key = (const StringName *)in_key;
	const Variant *value = (const Variant *)in_value;

	bool valid;
	self->set_named(*key, *value, valid);
	*out_valid = valid;
}

static void native_extension_variant_set_keyed(NativeExtensionVariantPtr in_self, NativeExtensionConstVariantPtr in_key, NativeExtensionConstVariantPtr in_value, NativeExtensionBool *out_valid) {
	Variant *self = (Variant *)in_self;
	const Variant *key = (const Variant *)in_key;
	const Variant *value = (const Variant *)in_value;

	bool valid;
	self->set_keyed(*key, *value, valid);
	*out_valid = valid;
}

static void native_extension_variant_set_indexed(NativeExtensionVariantPtr in_self, NativeExtensionInt in_index, NativeExtensionConstVariantPtr in_value, NativeExtensionBool *out_valid, NativeExtensionBool *out_oob) {
	Variant *self = (Variant *)in_self;
	const Variant *value = (const Variant *)in_value;

	bool valid;
	bool oob;
	self->set_indexed(in_index, *value, valid, oob);
	*out_valid = valid;
	*out_oob = oob;
}

static void native_extension_variant_get(NativeExtensionConstVariantPtr in_self, NativeExtensionConstVariantPtr in_key, NativeExtensionUninitializedVariantPtr out_ret, NativeExtensionBool *out_valid) {
	const Variant *self = (const Variant *)in_self;
	const Variant *key = (const Variant *)in_key;

	bool valid;
	heap_new_in_place(out_ret, Variant(self->get(*key, &valid)));
	*out_valid = valid;
}

static void native_extension_variant_get_named(NativeExtensionConstVariantPtr in_self, NativeExtensionConstStringNamePtr in_key, NativeExtensionUninitializedVariantPtr out_ret, NativeExtensionBool *out_valid) {
	const Variant *self = (const Variant *)in_self;
	const StringName *key = (const StringName *)in_key;

	bool valid;
	heap_new_in_place(out_ret, Variant(self->get_named(*key, valid)));
	*out_valid = valid;
}

static void native_extension_variant_get_keyed(NativeExtensionConstVariantPtr in_self, NativeExtensionConstVariantPtr in_key, NativeExtensionUninitializedVariantPtr out_ret, NativeExtensionBool *out_valid) {
	const Variant *self = (const Variant *)in_self;
	const Variant *key = (const Variant *)in_key;

	bool valid;
	heap_new_in_place(out_ret, Variant(self->get_keyed(*key, valid)));
	*out_valid = valid;
}

static void native_extension_variant_get_indexed(NativeExtensionConstVariantPtr in_self, NativeExtensionInt in_index, NativeExtensionUninitializedVariantPtr out_ret, NativeExtensionBool *out_valid, NativeExtensionBool *out_oob) {
	const Variant *self = (const Variant *)in_self;

	bool valid;
	bool oob;
	heap_new_in_place(out_ret, Variant(self->get_indexed(in_index, valid, oob)));
	*out_valid = valid;
	*out_oob = oob;
}

/// Iteration.
static NativeExtensionBool native_extension_variant_iter_init(NativeExtensionConstVariantPtr in_self, NativeExtensionUninitializedVariantPtr out_iter, NativeExtensionBool *out_valid) {
	const Variant *self = (const Variant *)in_self;
	heap_new_in_place(out_iter, Variant);
	Variant *iter = reinterpret_cast<Variant *>(out_iter);

	bool valid;
	bool ret = self->iter_init(*iter, valid);
	*out_valid = valid;
	return ret;
}

static NativeExtensionBool native_extension_variant_iter_next(NativeExtensionConstVariantPtr in_self, NativeExtensionVariantPtr out_iter, NativeExtensionBool *out_valid) {
	const Variant *self = (const Variant *)in_self;
	Variant *iter = (Variant *)out_iter;

	bool valid;
	bool ret = self->iter_next(*iter, valid);
	*out_valid = valid;
	return ret;
}

static void native_extension_variant_iter_get(NativeExtensionConstVariantPtr in_self, NativeExtensionVariantPtr out_iter, NativeExtensionUninitializedVariantPtr out_ret, NativeExtensionBool *out_valid) {
	const Variant *self = (const Variant *)in_self;
	Variant *iter = (Variant *)out_iter;

	bool valid;
	heap_new_in_place(out_ret, Variant(self->iter_get(*iter, valid)));
	*out_valid = valid;
}

/// Variant functions.
static NativeExtensionInt native_extension_variant_hash(NativeExtensionConstVariantPtr in_self) {
	const Variant *self = (const Variant *)in_self;
	return self->hash();
}

static NativeExtensionInt native_extension_variant_recursive_hash(NativeExtensionConstVariantPtr in_self, NativeExtensionInt in_recursion_count) {
	const Variant *self = (const Variant *)in_self;
	return self->recursive_hash(in_recursion_count);
}

static NativeExtensionBool native_extension_variant_hash_compare(NativeExtensionConstVariantPtr in_self, NativeExtensionConstVariantPtr in_other) {
	const Variant *self = (const Variant *)in_self;
	const Variant *other = (const Variant *)in_other;
	return self->hash_compare(*other);
}

static NativeExtensionBool native_extension_variant_booleanize(NativeExtensionConstVariantPtr in_self) {
	const Variant *self = (const Variant *)in_self;
	return self->booleanize();
}

static void native_extension_variant_duplicate(NativeExtensionConstVariantPtr in_self, NativeExtensionUninitializedVariantPtr out_ret, NativeExtensionBool in_deep) {
	const Variant *self = (const Variant *)in_self;
	heap_new_in_place(out_ret, Variant(self->duplicate(in_deep)));
}

static void native_extension_variant_stringify(NativeExtensionConstVariantPtr in_self, NativeExtensionUninitializedVariantPtr out_ret) {
	const Variant *self = (const Variant *)in_self;
	heap_new_in_place(out_ret, String(*self));
}

static NativeExtensionVariantType native_extension_variant_get_type(NativeExtensionConstVariantPtr in_self) {
	const Variant *self = (const Variant *)in_self;
	return (NativeExtensionVariantType)self->get_type();
}

static NativeExtensionBool native_extension_variant_has_method(NativeExtensionConstVariantPtr in_self, NativeExtensionConstStringNamePtr in_method) {
	const Variant *self = (const Variant *)in_self;
	const StringName *method = (const StringName *)in_method;
	return self->has_method(*method);
}

static NativeExtensionBool native_extension_variant_has_member(NativeExtensionVariantType in_type_arg, NativeExtensionConstStringNamePtr in_member) {
	return Variant::has_member((Variant::Type)in_type_arg, *((const StringName *)in_member));
}

static NativeExtensionBool native_extension_variant_has_key(NativeExtensionConstVariantPtr in_self, NativeExtensionConstVariantPtr in_key, NativeExtensionBool *out_valid) {
	const Variant *self = (const Variant *)in_self;
	const Variant *key = (const Variant *)in_key;
	bool valid;
	bool ret = self->has_key(*key, valid);
	*out_valid = valid;
	return ret;
}

static NativeExtensionObjectInstanceID native_extension_variant_get_object_instance_id(NativeExtensionConstVariantPtr in_self) {
	const Variant *self = (const Variant *)in_self;
	if (likely(self->get_type() == Variant::OBJECT)) {
		return self->operator ObjectID();
	}
	return 0;
}

static void native_extension_variant_get_type_name(NativeExtensionVariantType in_type_arg, NativeExtensionUninitializedVariantPtr out_ret) {
	String name = Variant::get_type_name((Variant::Type)in_type_arg);
	heap_new_in_place(out_ret, String(name));
}

static NativeExtensionVariantType native_extension_variant_get_type_by_name(NativeExtensionConstStringPtr in_type_arg) {
	const String *type = (const String *)in_type_arg;
	return static_cast<NativeExtensionVariantType>(Variant::get_type_by_name(*type));
}

static NativeExtensionBool native_extension_variant_can_convert(NativeExtensionVariantType in_from, NativeExtensionVariantType in_to) {
	return Variant::can_convert((Variant::Type)in_from, (Variant::Type)in_to);
}

static NativeExtensionBool native_extension_variant_can_convert_strict(NativeExtensionVariantType in_from, NativeExtensionVariantType in_to) {
	return Variant::can_convert_strict((Variant::Type)in_from, (Variant::Type)in_to);
}

// Variant interaction.
static NativeExtensionVariantFromTypeConstructorFunc native_extension_get_variant_from_type_constructor(NativeExtensionVariantType in_type_arg) {
	switch (in_type_arg) {
		case NATIVE_EXTENSION_VARIANT_TYPE_BOOL:
			return VariantTypeConstructor<bool>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_INT:
			return VariantTypeConstructor<int64_t>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_FLOAT:
			return VariantTypeConstructor<double>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_STRING:
			return VariantTypeConstructor<String>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR2:
			return VariantTypeConstructor<Vector2>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR2I:
			return VariantTypeConstructor<Vector2i>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_RECT2:
			return VariantTypeConstructor<Rect2>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_RECT2I:
			return VariantTypeConstructor<Rect2i>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR3:
			return VariantTypeConstructor<Vector3>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR3I:
			return VariantTypeConstructor<Vector3i>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_TRANSFORM2D:
			return VariantTypeConstructor<Transform2D>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR4:
			return VariantTypeConstructor<Vector4>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR4I:
			return VariantTypeConstructor<Vector4i>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PLANE:
			return VariantTypeConstructor<Plane>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_QUATERNION:
			return VariantTypeConstructor<Quaternion>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_AABB:
			return VariantTypeConstructor<AABB>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_BASIS:
			return VariantTypeConstructor<Basis>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_TRANSFORM3D:
			return VariantTypeConstructor<Transform3D>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PROJECTION:
			return VariantTypeConstructor<Projection>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_COLOR:
			return VariantTypeConstructor<Color>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_STRING_NAME:
			return VariantTypeConstructor<StringName>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_ENTITY_PATH:
			return VariantTypeConstructor<EntityPath>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_RID:
			return VariantTypeConstructor<RID>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_OBJECT:
			return VariantTypeConstructor<Object *>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_CALLABLE:
			return VariantTypeConstructor<Callable>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_SIGNAL:
			return VariantTypeConstructor<Signal>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_DICTIONARY:
			return VariantTypeConstructor<Dictionary>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_ARRAY:
			return VariantTypeConstructor<Array>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY:
			return VariantTypeConstructor<PackedByteArray>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY:
			return VariantTypeConstructor<PackedInt32Array>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_INT64_ARRAY:
			return VariantTypeConstructor<PackedInt64Array>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_FLOAT32_ARRAY:
			return VariantTypeConstructor<PackedFloat32Array>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_FLOAT64_ARRAY:
			return VariantTypeConstructor<PackedFloat64Array>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY:
			return VariantTypeConstructor<PackedStringArray>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_VECTOR2_ARRAY:
			return VariantTypeConstructor<PackedVector2Array>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_VECTOR3_ARRAY:
			return VariantTypeConstructor<PackedVector3Array>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_VECTOR4_ARRAY:
			return VariantTypeConstructor<PackedVector4Array>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_COLOR_ARRAY:
			return VariantTypeConstructor<PackedColorArray>::variant_from_type;
		case NATIVE_EXTENSION_VARIANT_TYPE_NIL:
		case NATIVE_EXTENSION_VARIANT_TYPE_VARIANT_MAX:
			RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Getting Variant conversion function with invalid type");
	}
	RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Getting Variant conversion function with invalid type");
}

static NativeExtensionTypeFromVariantConstructorFunc native_extension_get_variant_to_type_constructor(NativeExtensionVariantType in_type_arg) {
	switch (in_type_arg) {
		case NATIVE_EXTENSION_VARIANT_TYPE_BOOL:
			return VariantTypeConstructor<bool>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_INT:
			return VariantTypeConstructor<int64_t>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_FLOAT:
			return VariantTypeConstructor<double>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_STRING:
			return VariantTypeConstructor<String>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR2:
			return VariantTypeConstructor<Vector2>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR2I:
			return VariantTypeConstructor<Vector2i>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_RECT2:
			return VariantTypeConstructor<Rect2>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_RECT2I:
			return VariantTypeConstructor<Rect2i>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR3:
			return VariantTypeConstructor<Vector3>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR3I:
			return VariantTypeConstructor<Vector3i>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_TRANSFORM2D:
			return VariantTypeConstructor<Transform2D>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR4:
			return VariantTypeConstructor<Vector4>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR4I:
			return VariantTypeConstructor<Vector4i>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PLANE:
			return VariantTypeConstructor<Plane>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_QUATERNION:
			return VariantTypeConstructor<Quaternion>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_AABB:
			return VariantTypeConstructor<AABB>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_BASIS:
			return VariantTypeConstructor<Basis>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_TRANSFORM3D:
			return VariantTypeConstructor<Transform3D>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PROJECTION:
			return VariantTypeConstructor<Projection>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_COLOR:
			return VariantTypeConstructor<Color>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_STRING_NAME:
			return VariantTypeConstructor<StringName>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_ENTITY_PATH:
			return VariantTypeConstructor<EntityPath>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_RID:
			return VariantTypeConstructor<RID>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_OBJECT:
			return VariantTypeConstructor<Object *>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_CALLABLE:
			return VariantTypeConstructor<Callable>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_SIGNAL:
			return VariantTypeConstructor<Signal>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_DICTIONARY:
			return VariantTypeConstructor<Dictionary>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_ARRAY:
			return VariantTypeConstructor<Array>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY:
			return VariantTypeConstructor<PackedByteArray>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY:
			return VariantTypeConstructor<PackedInt32Array>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_INT64_ARRAY:
			return VariantTypeConstructor<PackedInt64Array>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_FLOAT32_ARRAY:
			return VariantTypeConstructor<PackedFloat32Array>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_FLOAT64_ARRAY:
			return VariantTypeConstructor<PackedFloat64Array>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY:
			return VariantTypeConstructor<PackedStringArray>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_VECTOR2_ARRAY:
			return VariantTypeConstructor<PackedVector2Array>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_VECTOR3_ARRAY:
			return VariantTypeConstructor<PackedVector3Array>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_VECTOR4_ARRAY:
			return VariantTypeConstructor<PackedVector4Array>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_COLOR_ARRAY:
			return VariantTypeConstructor<PackedColorArray>::type_from_variant;
		case NATIVE_EXTENSION_VARIANT_TYPE_NIL:
		case NATIVE_EXTENSION_VARIANT_TYPE_VARIANT_MAX:
			RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Getting Variant conversion function with invalid type");
	}
	RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Getting Variant conversion function with invalid type");
}

static NativeExtensionVariantGetInternalPtrFunc native_extension_variant_get_ptr_internal_getter(NativeExtensionVariantType in_type_arg) {
	switch (in_type_arg) {
		case NATIVE_EXTENSION_VARIANT_TYPE_BOOL:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<bool *(*)(Variant *)>(VariantInternal::get_bool));
		case NATIVE_EXTENSION_VARIANT_TYPE_INT:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<int64_t *(*)(Variant *)>(VariantInternal::get_int));
		case NATIVE_EXTENSION_VARIANT_TYPE_FLOAT:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<double *(*)(Variant *)>(VariantInternal::get_float));
		case NATIVE_EXTENSION_VARIANT_TYPE_STRING:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<String *(*)(Variant *)>(VariantInternal::get_string));
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR2:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Vector2 *(*)(Variant *)>(VariantInternal::get_vector2));
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR2I:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Vector2i *(*)(Variant *)>(VariantInternal::get_vector2i));
		case NATIVE_EXTENSION_VARIANT_TYPE_RECT2:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Rect2 *(*)(Variant *)>(VariantInternal::get_rect2));
		case NATIVE_EXTENSION_VARIANT_TYPE_RECT2I:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Rect2i *(*)(Variant *)>(VariantInternal::get_rect2i));
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR3:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Vector3 *(*)(Variant *)>(VariantInternal::get_vector3));
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR3I:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Vector3i *(*)(Variant *)>(VariantInternal::get_vector3i));
		case NATIVE_EXTENSION_VARIANT_TYPE_TRANSFORM2D:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Transform2D *(*)(Variant *)>(VariantInternal::get_transform2d));
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR4:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Vector4 *(*)(Variant *)>(VariantInternal::get_vector4));
		case NATIVE_EXTENSION_VARIANT_TYPE_VECTOR4I:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Vector4i *(*)(Variant *)>(VariantInternal::get_vector4i));
		case NATIVE_EXTENSION_VARIANT_TYPE_PLANE:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Plane *(*)(Variant *)>(VariantInternal::get_plane));
		case NATIVE_EXTENSION_VARIANT_TYPE_QUATERNION:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Quaternion *(*)(Variant *)>(VariantInternal::get_quaternion));
		case NATIVE_EXTENSION_VARIANT_TYPE_AABB:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<AABB *(*)(Variant *)>(VariantInternal::get_aabb));
		case NATIVE_EXTENSION_VARIANT_TYPE_BASIS:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Basis *(*)(Variant *)>(VariantInternal::get_basis));
		case NATIVE_EXTENSION_VARIANT_TYPE_TRANSFORM3D:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Transform3D *(*)(Variant *)>(VariantInternal::get_transform));
		case NATIVE_EXTENSION_VARIANT_TYPE_PROJECTION:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Projection *(*)(Variant *)>(VariantInternal::get_projection));
		case NATIVE_EXTENSION_VARIANT_TYPE_COLOR:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Color *(*)(Variant *)>(VariantInternal::get_color));
		case NATIVE_EXTENSION_VARIANT_TYPE_STRING_NAME:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<StringName *(*)(Variant *)>(VariantInternal::get_string_name));
		case NATIVE_EXTENSION_VARIANT_TYPE_ENTITY_PATH:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<EntityPath *(*)(Variant *)>(VariantInternal::get_node_path));
		case NATIVE_EXTENSION_VARIANT_TYPE_RID:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<RID *(*)(Variant *)>(VariantInternal::get_rid));
		case NATIVE_EXTENSION_VARIANT_TYPE_OBJECT:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Object **(*)(Variant *)>(VariantInternal::get_object));
		case NATIVE_EXTENSION_VARIANT_TYPE_CALLABLE:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Callable *(*)(Variant *)>(VariantInternal::get_callable));
		case NATIVE_EXTENSION_VARIANT_TYPE_SIGNAL:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Signal *(*)(Variant *)>(VariantInternal::get_signal));
		case NATIVE_EXTENSION_VARIANT_TYPE_DICTIONARY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Dictionary *(*)(Variant *)>(VariantInternal::get_dictionary));
		case NATIVE_EXTENSION_VARIANT_TYPE_ARRAY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<Array *(*)(Variant *)>(VariantInternal::get_array));
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_BYTE_ARRAY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<PackedByteArray *(*)(Variant *)>(VariantInternal::get_byte_array));
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_INT32_ARRAY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<PackedInt32Array *(*)(Variant *)>(VariantInternal::get_int32_array));
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_INT64_ARRAY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<PackedInt64Array *(*)(Variant *)>(VariantInternal::get_int64_array));
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_FLOAT32_ARRAY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<PackedFloat32Array *(*)(Variant *)>(VariantInternal::get_float32_array));
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_FLOAT64_ARRAY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<PackedFloat64Array *(*)(Variant *)>(VariantInternal::get_float64_array));
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_STRING_ARRAY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<PackedStringArray *(*)(Variant *)>(VariantInternal::get_string_array));
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_VECTOR2_ARRAY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<PackedVector2Array *(*)(Variant *)>(VariantInternal::get_vector2_array));
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_VECTOR3_ARRAY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<PackedVector3Array *(*)(Variant *)>(VariantInternal::get_vector3_array));
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_COLOR_ARRAY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<PackedColorArray *(*)(Variant *)>(VariantInternal::get_color_array));
		case NATIVE_EXTENSION_VARIANT_TYPE_PACKED_VECTOR4_ARRAY:
			return reinterpret_cast<NativeExtensionVariantGetInternalPtrFunc>(static_cast<PackedVector4Array *(*)(Variant *)>(VariantInternal::get_vector4_array));
		case NATIVE_EXTENSION_VARIANT_TYPE_NIL:
		case NATIVE_EXTENSION_VARIANT_TYPE_VARIANT_MAX:
			RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Getting Variant get internal pointer function with invalid type.");
	}
	RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Getting Variant get internal pointer function with invalid type.");
}

// ptrcalls
static NativeExtensionPtrOperatorEvaluator native_extension_variant_get_ptr_operator_evaluator(NativeExtensionVariantOperator in_operator, NativeExtensionVariantType in_type_a, NativeExtensionVariantType in_type_b) {
	return (NativeExtensionPtrOperatorEvaluator)Variant::get_ptr_operator_evaluator(Variant::Operator(in_operator), Variant::Type(in_type_a), Variant::Type(in_type_b));
}
static NativeExtensionPtrBuiltInMethod native_extension_variant_get_ptr_builtin_method(NativeExtensionVariantType in_type_arg, NativeExtensionConstStringNamePtr in_method, NativeExtensionInt in_hash) {
	const StringName method = *reinterpret_cast<const StringName *>(in_method);
	NativeExtensionPtrBuiltInMethod ptr = (NativeExtensionPtrBuiltInMethod)Variant::get_ptr_builtin_method_by_hash(Variant::Type(in_type_arg), method, in_hash);
	if (!ptr) {
		PRINT_ERROR("Error getting method " + method + ", missing or hash mismatch.");
	}
	return ptr;
}
static NativeExtensionPtrConstructor native_extension_variant_get_ptr_constructor(NativeExtensionVariantType in_type_arg, int32_t in_constructor) {
	return (NativeExtensionPtrConstructor)Variant::get_ptr_constructor(Variant::Type(in_type_arg), in_constructor);
}
static NativeExtensionPtrDestructor native_extension_variant_get_ptr_destructor(NativeExtensionVariantType in_type_arg) {
	return (NativeExtensionPtrDestructor)Variant::get_ptr_destructor(Variant::Type(in_type_arg));
}
static void native_extension_variant_construct(NativeExtensionVariantType in_type_arg, NativeExtensionUninitializedVariantPtr out_base_arg, const NativeExtensionConstVariantPtr *in_args, int32_t in_argument_count, NativeExtensionCallError *out_error_arg) {
	heap_new_in_place(out_base_arg, Variant);
	Variant *base = reinterpret_cast<Variant *>(out_base_arg);

	Callable::CallError error;
	Variant::construct(Variant::Type(in_type_arg), *base, (const Variant **)in_args, in_argument_count, error);

	if (out_error_arg) {
		out_error_arg->error = (NativeExtensionCallErrorType)(error.error);
		out_error_arg->argument = error.argument;
		out_error_arg->expected = error.expected;
	}
}
static NativeExtensionPtrSetter native_extension_variant_get_ptr_setter(NativeExtensionVariantType in_type_arg, NativeExtensionConstStringNamePtr in_member) {
	const StringName member = *reinterpret_cast<const StringName *>(in_member);
	return (NativeExtensionPtrSetter)Variant::get_member_ptr_setter(Variant::Type(in_type_arg), member);
}
static NativeExtensionPtrGetter native_extension_variant_get_ptr_getter(NativeExtensionVariantType in_type_arg, NativeExtensionConstStringNamePtr in_member) {
	const StringName member = *reinterpret_cast<const StringName *>(in_member);
	return (NativeExtensionPtrGetter)Variant::get_member_ptr_getter(Variant::Type(in_type_arg), member);
}
static NativeExtensionPtrIndexedSetter native_extension_variant_get_ptr_indexed_setter(NativeExtensionVariantType in_type_arg) {
	return (NativeExtensionPtrIndexedSetter)Variant::get_member_ptr_indexed_setter(Variant::Type(in_type_arg));
}
static NativeExtensionPtrIndexedGetter native_extension_variant_get_ptr_indexed_getter(NativeExtensionVariantType in_type_arg) {
	return (NativeExtensionPtrIndexedGetter)Variant::get_member_ptr_indexed_getter(Variant::Type(in_type_arg));
}
static NativeExtensionPtrKeyedSetter native_extension_variant_get_ptr_keyed_setter(NativeExtensionVariantType in_type_arg) {
	return (NativeExtensionPtrKeyedSetter)Variant::get_member_ptr_keyed_setter(Variant::Type(in_type_arg));
}
static NativeExtensionPtrKeyedGetter native_extension_variant_get_ptr_keyed_getter(NativeExtensionVariantType in_type_arg) {
	return (NativeExtensionPtrKeyedGetter)Variant::get_member_ptr_keyed_getter(Variant::Type(in_type_arg));
}
static NativeExtensionPtrKeyedChecker native_extension_variant_get_ptr_keyed_checker(NativeExtensionVariantType in_type_arg) {
	return (NativeExtensionPtrKeyedChecker)Variant::get_member_ptr_keyed_checker(Variant::Type(in_type_arg));
}
static void native_extension_variant_get_constant_value(NativeExtensionVariantType in_type_arg, NativeExtensionConstStringNamePtr in_constant, NativeExtensionUninitializedVariantPtr out_ret) {
	StringName constant = *reinterpret_cast<const StringName *>(in_constant);
	heap_new_in_place(out_ret, Variant(Variant::get_constant_value(Variant::Type(in_type_arg), constant)));
}
static NativeExtensionPtrUtilityFunction native_extension_variant_get_ptr_utility_function(NativeExtensionConstStringNamePtr in_function, NativeExtensionInt in_hash) {
	StringName function = *reinterpret_cast<const StringName *>(in_function);
	uint32_t hash = Variant::get_utility_function_hash(function);
	if (hash != in_hash) {
		PRINT_ERROR_ONCE("Error getting utility function " + function + ", hash mismatch.");
		return nullptr;
	}
	return (NativeExtensionPtrUtilityFunction)Variant::get_ptr_utility_function(function);
}

//string helpers

static void native_extension_string_new_with_latin1_chars(NativeExtensionUninitializedStringPtr out_dest, const char *in_contents) {
	String *dest = heap_new_in_place(out_dest, String);
	dest->append_latin1(Span<char>(in_contents, in_contents ? strlen(in_contents) : 0));
}

static void native_extension_string_new_with_utf8_chars(NativeExtensionUninitializedStringPtr out_dest, const char *in_contents) {
	String *dest = heap_new_in_place(out_dest, String);
	dest->append_utf8(in_contents);
}

static void native_extension_string_new_with_utf16_chars(NativeExtensionUninitializedStringPtr out_dest, const char16_t *in_contents) {
	String *dest = heap_new_in_place(out_dest, String);
	dest->append_utf16(in_contents);
}

static void native_extension_string_new_with_utf32_chars(NativeExtensionUninitializedStringPtr out_dest, const char32_t *in_contents) {
	String *dest = heap_new_in_place(out_dest, String);
	dest->append_utf32(Span(in_contents, in_contents ? strlen(in_contents) : 0));
}

static void native_extension_string_new_with_wide_chars(NativeExtensionUninitializedStringPtr out_dest, const wchar_t *in_contents) {
	if constexpr (sizeof(wchar_t) == 2) {
		// wchar_t is 16 bit (UTF-16).
		String *dest = heap_new_in_place(out_dest, String);
		dest->append_utf16((const char16_t *)in_contents);
	} else {
		// wchar_t is 32 bit (UTF-32).
		String *string = heap_new_in_place(out_dest, String);
		string->append_utf32(Span((const char32_t *)in_contents, in_contents ? strlen(in_contents) : 0));
	}
}

static void native_extension_string_new_with_latin1_chars_and_len(NativeExtensionUninitializedStringPtr out_dest, const char *in_contents, NativeExtensionInt in_size_arg) {
	const size_t string_length = in_contents ? (in_size_arg < 0 ? strlen(in_contents) : strnlen(in_contents, in_size_arg)) : 0;
	String *dest = heap_new_in_place(out_dest, String);
	dest->append_latin1(Span(in_contents, string_length));
}

static NativeExtensionInt native_extension_string_new_with_utf8_chars_and_len2(NativeExtensionUninitializedStringPtr out_dest, const char *in_contents, NativeExtensionInt in_size_arg) {
	String *dest = heap_new_in_place(out_dest, String);
	return (NativeExtensionInt)dest->append_utf8(in_contents, in_size_arg);
}

static NativeExtensionInt native_extension_string_new_with_utf16_chars_and_len2(NativeExtensionUninitializedStringPtr out_dest, const char16_t *in_contents, NativeExtensionInt in_char_count, NativeExtensionBool in_default_little_endian) {
	String *dest = heap_new_in_place(out_dest, String);
	return (NativeExtensionInt)dest->append_utf16(in_contents, in_char_count, in_default_little_endian);
}

static void native_extension_string_new_with_utf32_chars_and_len(NativeExtensionUninitializedStringPtr out_dest, const char32_t *in_contents, NativeExtensionInt in_char_count) {
	const size_t string_length = in_contents ? (in_char_count < 0 ? strlen(in_contents) : strnlen(in_contents, in_char_count)) : 0;
	String *string = heap_new_in_place(out_dest, String);
	string->append_utf32(Span(in_contents, string_length));
}

static void native_extension_string_new_with_wide_chars_and_len(NativeExtensionUninitializedStringPtr out_dest, const wchar_t *in_contents, NativeExtensionInt in_char_count) {
	if constexpr (sizeof(wchar_t) == 2) {
		// wchar_t is 16 bit (UTF-16).
		String *dest = heap_new_in_place(out_dest, String);
		dest->append_utf16((const char16_t *)in_contents, in_char_count);
	} else {
		// wchar_t is 32 bit (UTF-32).
		const size_t string_length = in_contents ? (in_char_count < 0 ? strlen(in_contents) : strnlen((const char32_t *)in_contents, in_char_count)) : 0;
		String *string = heap_new_in_place(out_dest, String);
		string->append_utf32(Span((const char32_t *)in_contents, string_length));
	}
}

static NativeExtensionInt native_extension_string_to_latin1_chars(NativeExtensionConstStringPtr in_self, char *out_text, NativeExtensionInt in_max_write_length) {
	String *self = (String *)in_self;
	CharString cs = self->latin1();
	NativeExtensionInt len = cs.length();
	if (out_text) {
		const char *s_text = cs.ptr();
		for (NativeExtensionInt i = 0; i < MIN(len, in_max_write_length); i++) {
			out_text[i] = s_text[i];
		}
	}
	return len;
}
static NativeExtensionInt native_extension_string_to_utf8_chars(NativeExtensionConstStringPtr in_self, char *out_text, NativeExtensionInt in_max_write_length) {
	String *self = (String *)in_self;
	CharString cs = self->utf8();
	NativeExtensionInt len = cs.length();
	if (out_text) {
		const char *s_text = cs.ptr();
		for (NativeExtensionInt i = 0; i < MIN(len, in_max_write_length); i++) {
			out_text[i] = s_text[i];
		}
	}
	return len;
}
static NativeExtensionInt native_extension_string_to_utf16_chars(NativeExtensionConstStringPtr in_self, char16_t *out_text, NativeExtensionInt in_max_write_length) {
	String *self = (String *)in_self;
	Char16String cs = self->utf16();
	NativeExtensionInt len = cs.length();
	if (out_text) {
		const char16_t *s_text = cs.ptr();
		for (NativeExtensionInt i = 0; i < MIN(len, in_max_write_length); i++) {
			out_text[i] = s_text[i];
		}
	}
	return len;
}
static NativeExtensionInt native_extension_string_to_utf32_chars(NativeExtensionConstStringPtr in_self, char32_t *out_text, NativeExtensionInt in_max_write_length) {
	String *self = (String *)in_self;
	NativeExtensionInt len = self->length();
	if (out_text) {
		const char32_t *s_text = self->ptr();
		for (NativeExtensionInt i = 0; i < MIN(len, in_max_write_length); i++) {
			out_text[i] = s_text[i];
		}
	}
	return len;
}
static NativeExtensionInt native_extension_string_to_wide_chars(NativeExtensionConstStringPtr in_self, wchar_t *out_text, NativeExtensionInt in_max_write_length) {
	if constexpr (sizeof(wchar_t) == 4) {
		return native_extension_string_to_utf32_chars(in_self, (char32_t *)out_text, in_max_write_length);
	} else {
		return native_extension_string_to_utf16_chars(in_self, (char16_t *)out_text, in_max_write_length);
	}
}

static char32_t *native_extension_string_operator_index(NativeExtensionStringPtr in_self, NativeExtensionInt in_index) {
	String *self = (String *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->length() + 1)) {
		return nullptr;
	}
	return &self->ptrw()[in_index];
}

static const char32_t *native_extension_string_operator_index_const(NativeExtensionConstStringPtr in_self, NativeExtensionInt in_index) {
	const String *self = (const String *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->length() + 1)) {
		return nullptr;
	}
	return &self->ptr()[in_index];
}

static void native_extension_string_operator_plus_eq_string(NativeExtensionStringPtr in_self, NativeExtensionConstStringPtr in_b_arg) {
	String *self = (String *)in_self;
	const String *b = (const String *)in_b_arg;
	*self += *b;
}

static void native_extension_string_operator_plus_eq_char(NativeExtensionStringPtr in_self, char32_t in_b_arg) {
	String *self = (String *)in_self;
	*self += in_b_arg;
}

static void native_extension_string_operator_plus_eq_cstr(NativeExtensionStringPtr in_self, const char *in_b_arg) {
	String *self = (String *)in_self;
	*self += in_b_arg;
}

static void native_extension_string_operator_plus_eq_wcstr(NativeExtensionStringPtr in_self, const wchar_t *in_b_arg) {
	String *self = (String *)in_self;
	*self += in_b_arg;
}

static void native_extension_string_operator_plus_eq_c32str(NativeExtensionStringPtr in_self, const char32_t *in_b_arg) {
	String *self = (String *)in_self;
	*self += in_b_arg;
}

static NativeExtensionInt native_extension_string_resize(NativeExtensionStringPtr in_self, NativeExtensionInt in_length_arg) {
	String *self = (String *)in_self;
	return (*self).resize_uninitialized(in_length_arg);
}

static void native_extension_string_name_new_with_latin1_chars(NativeExtensionUninitializedStringNamePtr out_dest, const char *in_contents, NativeExtensionBool in_is_static) {
	heap_new_in_place(out_dest, StringName(in_contents, static_cast<bool>(in_is_static)));
}

static void native_extension_string_name_new_with_utf8_chars(NativeExtensionUninitializedStringNamePtr out_dest, const char *in_contents) {
	String tmp = String::utf8(in_contents);
	heap_new_in_place(out_dest, StringName(tmp));
}

static void native_extension_string_name_new_with_utf8_chars_and_len(NativeExtensionUninitializedStringNamePtr out_dest, const char *in_contents, NativeExtensionInt in_size_arg) {
	String tmp = String::utf8(in_contents, in_size_arg);
	heap_new_in_place(out_dest, StringName(tmp));
}

static NativeExtensionInt native_extension_xml_parser_open_buffer(NativeExtensionObjectPtr in_instance, const uint8_t *in_buffer_arg, size_t in_size_arg) {
	XMLParser *xml = (XMLParser *)in_instance;
	return (NativeExtensionInt)xml->_open_buffer(in_buffer_arg, in_size_arg);
}

static void native_extension_file_access_store_buffer(NativeExtensionObjectPtr in_instance, const uint8_t *in_src, uint64_t in_length_arg) {
	FileAccess *fa = (FileAccess *)in_instance;
	fa->store_buffer(in_src, in_length_arg);
}

static uint64_t native_extension_file_access_get_buffer(NativeExtensionConstObjectPtr in_instance, uint8_t *in_dst, uint64_t in_length_arg) {
	const FileAccess *fa = (FileAccess *)in_instance;
	return fa->get_buffer(in_dst, in_length_arg);
}

static uint8_t *native_extension_image_ptrw(NativeExtensionObjectPtr in_instance) {
	Image *img = (Image *)in_instance;
	return img->ptrw();
}

static const uint8_t *native_extension_image_ptr(NativeExtensionObjectPtr in_instance) {
	Image *img = (Image *)in_instance;
	return img->ptr();
}

static int64_t native_extension_worker_thread_pool_add_native_group_task(NativeExtensionObjectPtr in_instance, void (*in_func_arg)(void *, uint32_t), void *in_userdata, int in_elements, int in_tasks, NativeExtensionBool in_high_priority, NativeExtensionConstStringPtr in_description) {
	WorkerThreadPool *p = (WorkerThreadPool *)in_instance;
	const String *description = (const String *)in_description;
	return (int64_t)p->add_native_group_task(in_func_arg, in_userdata, in_elements, in_tasks, static_cast<bool>(in_high_priority), *description);
}

static int64_t native_extension_worker_thread_pool_add_native_task(NativeExtensionObjectPtr in_instance, void (*in_func_arg)(void *), void *in_userdata, NativeExtensionBool in_high_priority, NativeExtensionConstStringPtr in_description) {
	WorkerThreadPool *p = (WorkerThreadPool *)in_instance;
	const String *description = (const String *)in_description;
	return (int64_t)p->add_native_task(in_func_arg, in_userdata, static_cast<bool>(in_high_priority), *description);
}

/* Packed array functions */

static uint8_t *native_extension_packed_byte_array_operator_index(NativeExtensionTypePtr in_self, NativeExtensionInt in_index) {
	PackedByteArray *self = (PackedByteArray *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return &self->ptrw()[in_index];
}

static const uint8_t *native_extension_packed_byte_array_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionInt in_index) {
	const PackedByteArray *self = (const PackedByteArray *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return &self->ptr()[in_index];
}

static NativeExtensionTypePtr native_extension_packed_color_array_operator_index(NativeExtensionTypePtr in_self, NativeExtensionInt in_index) {
	PackedColorArray *self = (PackedColorArray *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionTypePtr)&self->ptrw()[in_index];
}

static NativeExtensionTypePtr native_extension_packed_color_array_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionInt in_index) {
	const PackedColorArray *self = (const PackedColorArray *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionTypePtr)&self->ptr()[in_index];
}

static float *native_extension_packed_float32_array_operator_index(NativeExtensionTypePtr in_self, NativeExtensionInt in_index) {
	PackedFloat32Array *self = (PackedFloat32Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return &self->ptrw()[in_index];
}

static const float *native_extension_packed_float32_array_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionInt in_index) {
	const PackedFloat32Array *self = (const PackedFloat32Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return &self->ptr()[in_index];
}

static double *native_extension_packed_float64_array_operator_index(NativeExtensionTypePtr in_self, NativeExtensionInt in_index) {
	PackedFloat64Array *self = (PackedFloat64Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return &self->ptrw()[in_index];
}

static const double *native_extension_packed_float64_array_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionInt in_index) {
	const PackedFloat64Array *self = (const PackedFloat64Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return &self->ptr()[in_index];
}

static int32_t *native_extension_packed_int32_array_operator_index(NativeExtensionTypePtr in_self, NativeExtensionInt in_index) {
	PackedInt32Array *self = (PackedInt32Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return &self->ptrw()[in_index];
}

static const int32_t *native_extension_packed_int32_array_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionInt in_index) {
	const PackedInt32Array *self = (const PackedInt32Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return &self->ptr()[in_index];
}

static int64_t *native_extension_packed_int64_array_operator_index(NativeExtensionTypePtr in_self, NativeExtensionInt in_index) {
	PackedInt64Array *self = (PackedInt64Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return &self->ptrw()[in_index];
}

static const int64_t *native_extension_packed_int64_array_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionInt in_index) {
	const PackedInt64Array *self = (const PackedInt64Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return &self->ptr()[in_index];
}

static NativeExtensionStringPtr native_extension_packed_string_array_operator_index(NativeExtensionTypePtr in_self, NativeExtensionInt in_index) {
	PackedStringArray *self = (PackedStringArray *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionStringPtr)&self->ptrw()[in_index];
}

static NativeExtensionStringPtr native_extension_packed_string_array_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionInt in_index) {
	const PackedStringArray *self = (const PackedStringArray *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionStringPtr)&self->ptr()[in_index];
}

static NativeExtensionTypePtr native_extension_packed_vector2_array_operator_index(NativeExtensionTypePtr in_self, NativeExtensionInt in_index) {
	PackedVector2Array *self = (PackedVector2Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionTypePtr)&self->ptrw()[in_index];
}

static NativeExtensionTypePtr native_extension_packed_vector2_array_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionInt in_index) {
	const PackedVector2Array *self = (const PackedVector2Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionTypePtr)&self->ptr()[in_index];
}

static NativeExtensionTypePtr native_extension_packed_vector3_array_operator_index(NativeExtensionTypePtr in_self, NativeExtensionInt in_index) {
	PackedVector3Array *self = (PackedVector3Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionTypePtr)&self->ptrw()[in_index];
}

static NativeExtensionTypePtr native_extension_packed_vector3_array_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionInt in_index) {
	const PackedVector3Array *self = (const PackedVector3Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionTypePtr)&self->ptr()[in_index];
}

static NativeExtensionTypePtr native_extension_packed_vector4_array_operator_index(NativeExtensionTypePtr in_self, NativeExtensionInt in_index) {
	PackedVector4Array *self = (PackedVector4Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionTypePtr)&self->ptrw()[in_index];
}

static NativeExtensionTypePtr native_extension_packed_vector4_array_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionInt in_index) {
	const PackedVector4Array *self = (const PackedVector4Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionTypePtr)&self->ptr()[in_index];
}

static NativeExtensionVariantPtr native_extension_array_operator_index(NativeExtensionTypePtr in_self, NativeExtensionInt in_index) {
	Array *self = (Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionVariantPtr)&self->operator[](in_index);
}

static NativeExtensionVariantPtr native_extension_array_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionInt in_index) {
	const Array *self = (const Array *)in_self;
	if (unlikely(in_index < 0 || in_index >= self->size())) {
		return nullptr;
	}
	return (NativeExtensionVariantPtr)&self->operator[](in_index);
}

void native_extension_array_set_typed(NativeExtensionTypePtr in_self, NativeExtensionVariantType in_type_arg, NativeExtensionConstStringNamePtr in_class_name, NativeExtensionConstVariantPtr in_script) {
	Array *self = reinterpret_cast<Array *>(in_self);
	const StringName *class_name = reinterpret_cast<const StringName *>(in_class_name);
	const Variant *script = reinterpret_cast<const Variant *>(in_script);
	self->set_typed((uint32_t)in_type_arg, *class_name, *script);
}

/* Dictionary functions */

static NativeExtensionVariantPtr native_extension_dictionary_operator_index(NativeExtensionTypePtr in_self, NativeExtensionConstVariantPtr in_key) {
	Dictionary *self = (Dictionary *)in_self;
	return (NativeExtensionVariantPtr)&self->operator[](*(const Variant *)in_key);
}

static NativeExtensionVariantPtr native_extension_dictionary_operator_index_const(NativeExtensionConstTypePtr in_self, NativeExtensionConstVariantPtr in_key) {
	const Dictionary *self = (const Dictionary *)in_self;
	return (NativeExtensionVariantPtr)&self->operator[](*(const Variant *)in_key);
}

void native_extension_dictionary_set_typed(NativeExtensionTypePtr in_self, NativeExtensionVariantType in_key_type, NativeExtensionConstStringNamePtr in_key_class_name, NativeExtensionConstVariantPtr in_key_script, NativeExtensionVariantType in_value_type, NativeExtensionConstStringNamePtr in_value_class_name, NativeExtensionConstVariantPtr in_value_script) {
	Dictionary *self = reinterpret_cast<Dictionary *>(in_self);
	const StringName *key_class_name = reinterpret_cast<const StringName *>(in_key_class_name);
	const Variant *key_script = reinterpret_cast<const Variant *>(in_key_script);
	const StringName *value_class_name = reinterpret_cast<const StringName *>(in_value_class_name);
	const Variant *value_script = reinterpret_cast<const Variant *>(in_value_script);
	self->set_typed((uint32_t)in_key_type, *key_class_name, *key_script, (uint32_t)in_value_type, *value_class_name, *value_script);
}

/* OBJECT API */

static void native_extension_object_method_bind_call(NativeExtensionMethodBindPtr in_method_bind, NativeExtensionObjectPtr in_instance, const NativeExtensionConstVariantPtr *in_args, NativeExtensionInt in_arg_count, NativeExtensionUninitializedVariantPtr out_return, NativeExtensionCallError *out_error_arg) {
	const MethodBind *mb = reinterpret_cast<const MethodBind *>(in_method_bind);
	Object *o = (Object *)in_instance;
	const Variant **args = (const Variant **)in_args;
	Callable::CallError error;

	heap_new_in_place(out_return, Variant(mb->call(o, args, in_arg_count, error)));

	if (out_error_arg) {
		out_error_arg->error = (NativeExtensionCallErrorType)(error.error);
		out_error_arg->argument = error.argument;
		out_error_arg->expected = error.expected;
	}
}

static void native_extension_object_method_bind_ptrcall(NativeExtensionMethodBindPtr in_method_bind, NativeExtensionObjectPtr in_instance, const NativeExtensionConstTypePtr *in_args, NativeExtensionTypePtr in_ret) {
	const MethodBind *mb = reinterpret_cast<const MethodBind *>(in_method_bind);
	Object *o = (Object *)in_instance;
	mb->ptrcall(o, (const void **)in_args, in_ret);
}

static void native_extension_object_destroy(NativeExtensionObjectPtr in_o) {
	heap_delete((Object *)in_o);
}

static NativeExtensionObjectPtr native_extension_global_get_singleton(NativeExtensionConstStringNamePtr in_name_arg) {
	const StringName name = *reinterpret_cast<const StringName *>(in_name_arg);
	return (NativeExtensionObjectPtr)Engine::get_singleton()->get_singleton_object(name);
}

static void *native_extension_object_get_instance_binding(NativeExtensionObjectPtr in_object, void *in_token, const NativeExtensionInstanceBindingCallbacks *in_callbacks) {
	Object *o = (Object *)in_object;
	return o->get_instance_binding(in_token, in_callbacks);
}

static void native_extension_object_set_instance_binding(NativeExtensionObjectPtr in_object, void *in_token, void *in_binding, const NativeExtensionInstanceBindingCallbacks *in_callbacks) {
	Object *o = (Object *)in_object;
	o->set_instance_binding(in_token, in_binding, in_callbacks);
}

static void native_extension_object_free_instance_binding(NativeExtensionObjectPtr in_object, void *in_token) {
	Object *o = (Object *)in_object;
	o->free_instance_binding(in_token);
}

static void native_extension_object_set_instance(NativeExtensionObjectPtr in_object, NativeExtensionConstStringNamePtr in_classname, NativeExtensionClassInstancePtr in_instance) {
	const StringName classname = *reinterpret_cast<const StringName *>(in_classname);
	Object *o = (Object *)in_object;
	ClassRegistry::set_object_extension_instance(o, classname, in_instance);
}

static NativeExtensionObjectPtr native_extension_object_get_instance_from_id(NativeExtensionObjectInstanceID in_instance_id) {
	return (NativeExtensionObjectPtr)ObjectRegistry::get_instance(ObjectID(in_instance_id));
}

static NativeExtensionBool native_extension_object_get_class_name(NativeExtensionConstObjectPtr in_object, NativeExtensionClassLibraryPtr in_library, NativeExtensionUninitializedStringNamePtr out_class_name) {
	if (!in_object) {
		return false;
	}
	const Object *o = (const Object *)in_object;

	heap_new_in_place(out_class_name, StringName);
	StringName *class_name = reinterpret_cast<StringName *>(out_class_name);
	*class_name = o->get_class_name_for_extension((NativeExtension *)in_library);

	return true;
}

static NativeExtensionObjectInstanceID native_extension_object_get_instance_id(NativeExtensionConstObjectPtr in_object) {
	const Object *o = (const Object *)in_object;
	return (NativeExtensionObjectInstanceID)o->get_instance_id();
}

static NativeExtensionBool native_extension_object_has_script_method(NativeExtensionConstObjectPtr in_object, NativeExtensionConstStringNamePtr in_method) {
	Object *o = (Object *)in_object;
	const StringName method = *reinterpret_cast<const StringName *>(in_method);

	ScriptInstance *script_instance = o->get_script_instance();
	if (script_instance) {
		return script_instance->has_method(method);
	}
	return false;
}

static void native_extension_object_call_script_method(NativeExtensionObjectPtr in_object, NativeExtensionConstStringNamePtr in_method, const NativeExtensionConstVariantPtr *in_args, NativeExtensionInt in_argument_count, NativeExtensionUninitializedVariantPtr out_return, NativeExtensionCallError *out_error_arg) {
	Object *o = (Object *)in_object;
	const StringName method = *reinterpret_cast<const StringName *>(in_method);
	const Variant **args = (const Variant **)in_args;

	Callable::CallError error; // TODO: Check `error`?
	heap_new_in_place(out_return, Variant);
	*(Variant *)out_return = o->callp(method, args, in_argument_count, error);

	if (out_error_arg) {
		out_error_arg->error = (NativeExtensionCallErrorType)(error.error);
		out_error_arg->argument = error.argument;
		out_error_arg->expected = error.expected;
	}
}

static NativeExtensionObjectPtr native_extension_ref_get_object(NativeExtensionConstRefPtr in_ref) {
	const Ref<RefCounted> *ref = (const Ref<RefCounted> *)in_ref;
	if (ref == nullptr || ref->is_null()) {
		return (NativeExtensionObjectPtr) nullptr;
	} else {
		return (NativeExtensionObjectPtr)ref->ptr();
	}
}

static void native_extension_ref_set_object(NativeExtensionRefPtr in_ref, NativeExtensionObjectPtr in_object) {
	Ref<RefCounted> *ref = (Ref<RefCounted> *)in_ref;
	RETURN_IF_NULL(ref);

	Object *o = (RefCounted *)in_object;
	ref->reference_ptr(o);
}

static NativeExtensionScriptInstancePtr native_extension_script_instance_create3(const NativeExtensionScriptInstanceInfo3 *in_info, NativeExtensionScriptInstanceDataPtr in_instance_data) {
	ScriptInstanceExtension *script_instance_extension = heap_new(ScriptInstanceExtension);
	script_instance_extension->instance = in_instance_data;
	script_instance_extension->native_info = in_info;
	return reinterpret_cast<NativeExtensionScriptInstancePtr>(script_instance_extension);
}

static NativeExtensionScriptInstancePtr native_extension_placeholder_script_instance_create(NativeExtensionObjectPtr in_language, NativeExtensionObjectPtr in_script, NativeExtensionObjectPtr in_owner) {
	ScriptLanguage *language = (ScriptLanguage *)in_language;
	Ref<Script> script;
	script.reference_ptr((Script *)in_script);
	Object *owner = (Object *)in_owner;

	PlaceHolderScriptInstance *placeholder = heap_new(PlaceHolderScriptInstance(language, script, owner));
	return reinterpret_cast<NativeExtensionScriptInstancePtr>(placeholder);
}

static void native_extension_placeholder_script_instance_update(NativeExtensionScriptInstancePtr in_placeholder, NativeExtensionConstTypePtr in_properties, NativeExtensionConstTypePtr in_values_arg) {
	PlaceHolderScriptInstance *placeholder = dynamic_cast<PlaceHolderScriptInstance *>(reinterpret_cast<ScriptInstance *>(in_placeholder));
	RETURN_IF_NULL_MSG(placeholder, "Unable to update placeholder, expected a PlaceHolderScriptInstance but received an invalid type.");

	const Array &properties = *reinterpret_cast<const Array *>(in_properties);
	const Dictionary &values = *reinterpret_cast<const Dictionary *>(in_values_arg);

	List<PropertyInfo> properties_list;
	HashMap<StringName, Variant> values_map;

	for (int i = 0; i < properties.size(); i++) {
		Dictionary d = properties[i];
		properties_list.push_back(PropertyInfo::from_dict(d));
	}

	for (const KeyValue<Variant, Variant> &kv : values) {
		values_map.insert(kv.key, kv.value);
	}

	placeholder->update(properties_list, values_map);
}

static NativeExtensionScriptInstanceDataPtr native_extension_object_get_script_instance(NativeExtensionConstObjectPtr in_object, NativeExtensionConstObjectPtr in_language) {
	if (!in_object || !in_language) {
		return nullptr;
	}

	const Object *o = (const Object *)in_object;
	ScriptInstanceExtension *script_instance_extension = reinterpret_cast<ScriptInstanceExtension *>(o->get_script_instance());
	if (!script_instance_extension) {
		return nullptr;
	}

	const ScriptLanguage *language = script_instance_extension->get_language();
	if (language != in_language) {
		return nullptr;
	}

	return script_instance_extension->instance;
}

static void native_extension_object_set_script_instance(NativeExtensionObjectPtr in_object, NativeExtensionScriptInstancePtr in_script_instance) {
	RETURN_IF_NULL(in_object);

	Object *o = (Object *)in_object;
	ScriptInstance *script_instance = (ScriptInstanceExtension *)in_script_instance;

	o->set_script_instance(script_instance);
}

static void native_extension_callable_custom_create2(NativeExtensionUninitializedTypePtr out_callable, NativeExtensionCallableCustomInfo2 *in_custom_callable_info) {
	heap_new_in_place(out_callable, Callable(heap_new(CallableCustomExtension(in_custom_callable_info))));
}

static void *native_extension_callable_custom_get_userdata(NativeExtensionTypePtr in_callable, void *in_token) {
	const Callable &callable = *reinterpret_cast<const Callable *>(in_callable);
	if (!callable.is_custom()) {
		return nullptr;
	}
	const CallableCustomExtension *custom_callable = dynamic_cast<const CallableCustomExtension *>(callable.get_custom());
	if (!custom_callable) {
		return nullptr;
	}
	return custom_callable->get_userdata(in_token);
}

static NativeExtensionMethodBindPtr native_extension_class_registry_get_method_bind(NativeExtensionConstStringNamePtr in_classname, NativeExtensionConstStringNamePtr in_methodname, NativeExtensionInt in_hash) {
	const StringName classname = *reinterpret_cast<const StringName *>(in_classname);
	const StringName methodname = *reinterpret_cast<const StringName *>(in_methodname);
	bool exists = false;
	const MethodBind *mb = ClassRegistry::get_method_by_hash(classname, methodname, in_hash, &exists);

	if (!mb && exists) {
		PRINT_ERROR(vformat("Method '%s.%s' has changed and no compatibility fallback has been provided. Please open an issue.", classname, methodname));
		return nullptr;
	}
	RETURN_VALUE_IF_NULL(mb, nullptr);
	return (NativeExtensionMethodBindPtr)mb;
}

static NativeExtensionObjectPtr native_extension_class_registry_construct_object3(NativeExtensionConstStringNamePtr in_classname) {
	const StringName classname = *reinterpret_cast<const StringName *>(in_classname);
	return (NativeExtensionObjectPtr)ClassRegistry::instantiate_without_postinitialization_with_refcount(classname);
}

static void native_extension_editor_add_plugin(NativeExtensionConstStringNamePtr in_classname) {
#ifdef TOOLS_ENABLED
	const StringName classname = *reinterpret_cast<const StringName *>(in_classname);
	NativeExtensionEditorPlugins::add_extension_class(classname);
#endif
}

static void native_extension_editor_remove_plugin(NativeExtensionConstStringNamePtr in_classname) {
#ifdef TOOLS_ENABLED
	const StringName classname = *reinterpret_cast<const StringName *>(in_classname);
	NativeExtensionEditorPlugins::remove_extension_class(classname);
#endif
}

static void native_extension_editor_help_load_xml_from_utf8_chars_and_len(const char *in_data_arg, NativeExtensionInt in_size_arg) {
#ifdef TOOLS_ENABLED
	NativeExtensionEditorHelp::load_xml_buffer((const uint8_t *)in_data_arg, in_size_arg);
#endif
}

static void native_extension_editor_help_load_xml_from_utf8_chars(const char *in_data_arg) {
#ifdef TOOLS_ENABLED
	size_t len = strlen(in_data_arg);
	native_extension_editor_help_load_xml_from_utf8_chars_and_len(in_data_arg, len);
#endif
}

#define REGISTER_INTERFACE_FUNC(m_name) NativeExtension::register_interface_function(#m_name, (NativeExtensionInterfaceFunctionPtr) & native_extension_##m_name)

void native_extension_setup_interface() {
	REGISTER_INTERFACE_FUNC(get_orblit_version2);
	REGISTER_INTERFACE_FUNC(mem_alloc2);
	REGISTER_INTERFACE_FUNC(mem_realloc2);
	REGISTER_INTERFACE_FUNC(mem_free2);
	REGISTER_INTERFACE_FUNC(print_error);
	REGISTER_INTERFACE_FUNC(print_error_with_message);
	REGISTER_INTERFACE_FUNC(print_warning);
	REGISTER_INTERFACE_FUNC(print_warning_with_message);
	REGISTER_INTERFACE_FUNC(print_script_error);
	REGISTER_INTERFACE_FUNC(print_script_error_with_message);
	REGISTER_INTERFACE_FUNC(get_native_struct_size);
	REGISTER_INTERFACE_FUNC(variant_new_copy);
	REGISTER_INTERFACE_FUNC(variant_new_nil);
	REGISTER_INTERFACE_FUNC(variant_destroy);
	REGISTER_INTERFACE_FUNC(variant_call);
	REGISTER_INTERFACE_FUNC(variant_call_static);
	REGISTER_INTERFACE_FUNC(variant_evaluate);
	REGISTER_INTERFACE_FUNC(variant_set);
	REGISTER_INTERFACE_FUNC(variant_set_named);
	REGISTER_INTERFACE_FUNC(variant_set_keyed);
	REGISTER_INTERFACE_FUNC(variant_set_indexed);
	REGISTER_INTERFACE_FUNC(variant_get);
	REGISTER_INTERFACE_FUNC(variant_get_named);
	REGISTER_INTERFACE_FUNC(variant_get_keyed);
	REGISTER_INTERFACE_FUNC(variant_get_indexed);
	REGISTER_INTERFACE_FUNC(variant_iter_init);
	REGISTER_INTERFACE_FUNC(variant_iter_next);
	REGISTER_INTERFACE_FUNC(variant_iter_get);
	REGISTER_INTERFACE_FUNC(variant_hash);
	REGISTER_INTERFACE_FUNC(variant_recursive_hash);
	REGISTER_INTERFACE_FUNC(variant_hash_compare);
	REGISTER_INTERFACE_FUNC(variant_booleanize);
	REGISTER_INTERFACE_FUNC(variant_duplicate);
	REGISTER_INTERFACE_FUNC(variant_stringify);
	REGISTER_INTERFACE_FUNC(variant_get_type);
	REGISTER_INTERFACE_FUNC(variant_has_method);
	REGISTER_INTERFACE_FUNC(variant_has_member);
	REGISTER_INTERFACE_FUNC(variant_has_key);
	REGISTER_INTERFACE_FUNC(variant_get_object_instance_id);
	REGISTER_INTERFACE_FUNC(variant_get_type_name);
	REGISTER_INTERFACE_FUNC(variant_get_type_by_name);
	REGISTER_INTERFACE_FUNC(variant_can_convert);
	REGISTER_INTERFACE_FUNC(variant_can_convert_strict);
	REGISTER_INTERFACE_FUNC(get_variant_from_type_constructor);
	REGISTER_INTERFACE_FUNC(get_variant_to_type_constructor);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_internal_getter);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_operator_evaluator);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_builtin_method);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_constructor);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_destructor);
	REGISTER_INTERFACE_FUNC(variant_construct);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_setter);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_getter);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_indexed_setter);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_indexed_getter);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_keyed_setter);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_keyed_getter);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_keyed_checker);
	REGISTER_INTERFACE_FUNC(variant_get_constant_value);
	REGISTER_INTERFACE_FUNC(variant_get_ptr_utility_function);
	REGISTER_INTERFACE_FUNC(string_new_with_latin1_chars);
	REGISTER_INTERFACE_FUNC(string_new_with_utf8_chars);
	REGISTER_INTERFACE_FUNC(string_new_with_utf16_chars);
	REGISTER_INTERFACE_FUNC(string_new_with_utf32_chars);
	REGISTER_INTERFACE_FUNC(string_new_with_wide_chars);
	REGISTER_INTERFACE_FUNC(string_new_with_latin1_chars_and_len);
	REGISTER_INTERFACE_FUNC(string_new_with_utf8_chars_and_len2);
	REGISTER_INTERFACE_FUNC(string_new_with_utf16_chars_and_len2);
	REGISTER_INTERFACE_FUNC(string_new_with_utf32_chars_and_len);
	REGISTER_INTERFACE_FUNC(string_new_with_wide_chars_and_len);
	REGISTER_INTERFACE_FUNC(string_to_latin1_chars);
	REGISTER_INTERFACE_FUNC(string_to_utf8_chars);
	REGISTER_INTERFACE_FUNC(string_to_utf16_chars);
	REGISTER_INTERFACE_FUNC(string_to_utf32_chars);
	REGISTER_INTERFACE_FUNC(string_to_wide_chars);
	REGISTER_INTERFACE_FUNC(string_operator_index);
	REGISTER_INTERFACE_FUNC(string_operator_index_const);
	REGISTER_INTERFACE_FUNC(string_operator_plus_eq_string);
	REGISTER_INTERFACE_FUNC(string_operator_plus_eq_char);
	REGISTER_INTERFACE_FUNC(string_operator_plus_eq_cstr);
	REGISTER_INTERFACE_FUNC(string_operator_plus_eq_wcstr);
	REGISTER_INTERFACE_FUNC(string_operator_plus_eq_c32str);
	REGISTER_INTERFACE_FUNC(string_resize);
	REGISTER_INTERFACE_FUNC(string_name_new_with_latin1_chars);
	REGISTER_INTERFACE_FUNC(string_name_new_with_utf8_chars);
	REGISTER_INTERFACE_FUNC(string_name_new_with_utf8_chars_and_len);
	REGISTER_INTERFACE_FUNC(xml_parser_open_buffer);
	REGISTER_INTERFACE_FUNC(file_access_store_buffer);
	REGISTER_INTERFACE_FUNC(file_access_get_buffer);
	REGISTER_INTERFACE_FUNC(worker_thread_pool_add_native_group_task);
	REGISTER_INTERFACE_FUNC(worker_thread_pool_add_native_task);
	REGISTER_INTERFACE_FUNC(packed_byte_array_operator_index);
	REGISTER_INTERFACE_FUNC(packed_byte_array_operator_index_const);
	REGISTER_INTERFACE_FUNC(packed_color_array_operator_index);
	REGISTER_INTERFACE_FUNC(packed_color_array_operator_index_const);
	REGISTER_INTERFACE_FUNC(packed_float32_array_operator_index);
	REGISTER_INTERFACE_FUNC(packed_float32_array_operator_index_const);
	REGISTER_INTERFACE_FUNC(packed_float64_array_operator_index);
	REGISTER_INTERFACE_FUNC(packed_float64_array_operator_index_const);
	REGISTER_INTERFACE_FUNC(packed_int32_array_operator_index);
	REGISTER_INTERFACE_FUNC(packed_int32_array_operator_index_const);
	REGISTER_INTERFACE_FUNC(packed_int64_array_operator_index);
	REGISTER_INTERFACE_FUNC(packed_int64_array_operator_index_const);
	REGISTER_INTERFACE_FUNC(packed_string_array_operator_index);
	REGISTER_INTERFACE_FUNC(packed_string_array_operator_index_const);
	REGISTER_INTERFACE_FUNC(packed_vector2_array_operator_index);
	REGISTER_INTERFACE_FUNC(packed_vector2_array_operator_index_const);
	REGISTER_INTERFACE_FUNC(packed_vector3_array_operator_index);
	REGISTER_INTERFACE_FUNC(packed_vector3_array_operator_index_const);
	REGISTER_INTERFACE_FUNC(packed_vector4_array_operator_index);
	REGISTER_INTERFACE_FUNC(packed_vector4_array_operator_index_const);
	REGISTER_INTERFACE_FUNC(array_operator_index);
	REGISTER_INTERFACE_FUNC(array_operator_index_const);
	REGISTER_INTERFACE_FUNC(array_set_typed);
	REGISTER_INTERFACE_FUNC(dictionary_operator_index);
	REGISTER_INTERFACE_FUNC(dictionary_operator_index_const);
	REGISTER_INTERFACE_FUNC(dictionary_set_typed);
	REGISTER_INTERFACE_FUNC(object_method_bind_call);
	REGISTER_INTERFACE_FUNC(object_method_bind_ptrcall);
	REGISTER_INTERFACE_FUNC(object_destroy);
	REGISTER_INTERFACE_FUNC(global_get_singleton);
	REGISTER_INTERFACE_FUNC(object_get_instance_binding);
	REGISTER_INTERFACE_FUNC(object_set_instance_binding);
	REGISTER_INTERFACE_FUNC(object_free_instance_binding);
	REGISTER_INTERFACE_FUNC(object_set_instance);
	REGISTER_INTERFACE_FUNC(object_get_class_name);
	REGISTER_INTERFACE_FUNC(object_get_instance_from_id);
	REGISTER_INTERFACE_FUNC(object_get_instance_id);
	REGISTER_INTERFACE_FUNC(object_has_script_method);
	REGISTER_INTERFACE_FUNC(object_call_script_method);
	REGISTER_INTERFACE_FUNC(ref_get_object);
	REGISTER_INTERFACE_FUNC(ref_set_object);
	REGISTER_INTERFACE_FUNC(script_instance_create3);
	REGISTER_INTERFACE_FUNC(placeholder_script_instance_create);
	REGISTER_INTERFACE_FUNC(placeholder_script_instance_update);
	REGISTER_INTERFACE_FUNC(object_get_script_instance);
	REGISTER_INTERFACE_FUNC(object_set_script_instance);
	REGISTER_INTERFACE_FUNC(callable_custom_create2);
	REGISTER_INTERFACE_FUNC(callable_custom_get_userdata);
	REGISTER_INTERFACE_FUNC(class_registry_construct_object3);
	REGISTER_INTERFACE_FUNC(class_registry_get_method_bind);
	REGISTER_INTERFACE_FUNC(editor_add_plugin);
	REGISTER_INTERFACE_FUNC(editor_remove_plugin);
	REGISTER_INTERFACE_FUNC(editor_help_load_xml_from_utf8_chars);
	REGISTER_INTERFACE_FUNC(editor_help_load_xml_from_utf8_chars_and_len);
	REGISTER_INTERFACE_FUNC(image_ptrw);
	REGISTER_INTERFACE_FUNC(image_ptr);
}

#undef REGISTER_INTERFACE_FUNCTION
