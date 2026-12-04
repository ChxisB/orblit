/**************************************************************************/
/*  variant_construct.h                                                   */

#pragma once

#include "core/containers/a_hash_map.h"
#include "core/variant/binder_common.h"
#include "core/variant/variant.h"
#include "core/variant/variant_internal.h"

template <typename T>
struct PtrConstruct {};

#define MAKE_PTRCONSTRUCT(m_type) \
	template <> \
	struct PtrConstruct<m_type> { \
		_FORCE_INLINE_ static void construct(const m_type &in_value, void *in_ptr_arg) { \
			heap_new_in_place(in_ptr_arg, m_type(in_value)); \
		} \
	};

MAKE_PTRCONSTRUCT(bool);
MAKE_PTRCONSTRUCT(int64_t);
MAKE_PTRCONSTRUCT(double);
MAKE_PTRCONSTRUCT(String);
MAKE_PTRCONSTRUCT(Vector2);
MAKE_PTRCONSTRUCT(Vector2i);
MAKE_PTRCONSTRUCT(Rect2);
MAKE_PTRCONSTRUCT(Rect2i);
MAKE_PTRCONSTRUCT(Vector3);
MAKE_PTRCONSTRUCT(Vector3i);
MAKE_PTRCONSTRUCT(Vector4);
MAKE_PTRCONSTRUCT(Vector4i);
MAKE_PTRCONSTRUCT(Transform2D);
MAKE_PTRCONSTRUCT(Plane);
MAKE_PTRCONSTRUCT(Quaternion);
MAKE_PTRCONSTRUCT(AABB);
MAKE_PTRCONSTRUCT(Basis);
MAKE_PTRCONSTRUCT(Transform3D);
MAKE_PTRCONSTRUCT(Projection);
MAKE_PTRCONSTRUCT(Color);
MAKE_PTRCONSTRUCT(StringName);
MAKE_PTRCONSTRUCT(EntityPath);
MAKE_PTRCONSTRUCT(RID);

template <>
struct PtrConstruct<Object *> {
	_FORCE_INLINE_ static void construct(Object *in_value, void *in_ptr_arg) {
		*((Object **)in_ptr_arg) = in_value;
	}
};

MAKE_PTRCONSTRUCT(Callable);
MAKE_PTRCONSTRUCT(Signal);
MAKE_PTRCONSTRUCT(Dictionary);
MAKE_PTRCONSTRUCT(Array);
MAKE_PTRCONSTRUCT(PackedByteArray);
MAKE_PTRCONSTRUCT(PackedInt32Array);
MAKE_PTRCONSTRUCT(PackedInt64Array);
MAKE_PTRCONSTRUCT(PackedFloat32Array);
MAKE_PTRCONSTRUCT(PackedFloat64Array);
MAKE_PTRCONSTRUCT(PackedStringArray);
MAKE_PTRCONSTRUCT(PackedVector2Array);
MAKE_PTRCONSTRUCT(PackedVector3Array);
MAKE_PTRCONSTRUCT(PackedColorArray);
MAKE_PTRCONSTRUCT(PackedVector4Array);
MAKE_PTRCONSTRUCT(Variant);

template <typename T, typename... P>
class VariantConstructor {
	template <size_t... Is>
	static _FORCE_INLINE_ void construct_helper(T &out_base_arg, const Variant **in_args, Callable::CallError &out_error_arg, IndexSequence<Is...>) {
		out_error_arg.error = Callable::CallError::CALL_OK;

#ifdef DEBUG_ENABLED
		out_base_arg = T(VariantCasterAndValidate<P>::cast(in_args, Is, out_error_arg)...);
#else
		out_base_arg = T(VariantCaster<P>::cast(*in_args[Is])...);
#endif // DEBUG_ENABLED
	}

	template <size_t... Is>
	static _FORCE_INLINE_ void validated_construct_helper(T &out_base_arg, const Variant **in_args, IndexSequence<Is...>) {
		out_base_arg = T((VariantInternalAccessor<P>::get(in_args[Is]))...);
	}

	template <size_t... Is>
	static _FORCE_INLINE_ void ptr_construct_helper(void *in_base, const void **in_args, IndexSequence<Is...>) {
		PtrConstruct<T>::construct(T(PtrToArg<P>::convert(in_args[Is])...), in_base);
	}

public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		out_error_arg.error = Callable::CallError::CALL_OK;
		VariantTypeChanger<T>::change(&out_ret);
		construct_helper(VariantInternalAccessor<T>::get(&out_ret), in_args, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		VariantTypeChanger<T>::change(out_ret);
		validated_construct_helper(VariantInternalAccessor<T>::get(out_ret), in_args, BuildIndexSequence<sizeof...(P)>{});
	}
	static void ptr_construct(void *in_base, const void **in_args) {
		ptr_construct_helper(in_base, in_args, BuildIndexSequence<sizeof...(P)>{});
	}

	static int get_argument_count() {
		return sizeof...(P);
	}

	static Variant::Type get_argument_type(int in_arg) {
		return call_get_argument_type<P...>(in_arg);
	}

	static Variant::Type get_base_type() {
		return GetTypeInfo<T>::VARIANT_TYPE;
	}
};

class VariantConstructorObject {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		if (in_args[0]->get_type() == Variant::NIL) {
			VariantInternal::clear(&out_ret);
			VariantTypeChanger<Object *>::change(&out_ret);
			VariantInternal::object_reset_data(&out_ret);
			out_error_arg.error = Callable::CallError::CALL_OK;
		} else if (in_args[0]->get_type() == Variant::OBJECT) {
			VariantTypeChanger<Object *>::change(&out_ret);
			VariantInternal::object_assign(&out_ret, in_args[0]);
			out_error_arg.error = Callable::CallError::CALL_OK;
		} else {
			VariantInternal::clear(&out_ret);
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::OBJECT;
		}
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		VariantTypeChanger<Object *>::change(out_ret);
		VariantInternal::object_assign(out_ret, in_args[0]);
	}
	static void ptr_construct(void *in_base, const void **in_args) {
		PtrConstruct<Object *>::construct(PtrToArg<Object *>::convert(in_args[0]), in_base);
	}

	static int get_argument_count() {
		return 1;
	}

	static Variant::Type get_argument_type(int in_arg) {
		return Variant::OBJECT;
	}

	static Variant::Type get_base_type() {
		return Variant::OBJECT;
	}
};

class VariantConstructorNilObject {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		if (in_args[0]->get_type() != Variant::NIL) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::NIL;
		}

		VariantInternal::clear(&out_ret);
		VariantTypeChanger<Object *>::change(&out_ret);
		VariantInternal::object_reset_data(&out_ret);
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		VariantInternal::clear(out_ret);
		VariantTypeChanger<Object *>::change(out_ret);
		VariantInternal::object_reset_data(out_ret);
	}
	static void ptr_construct(void *in_base, const void **in_args) {
		PtrConstruct<Object *>::construct(nullptr, in_base);
	}

	static int get_argument_count() {
		return 1;
	}

	static Variant::Type get_argument_type(int in_arg) {
		return Variant::NIL;
	}

	static Variant::Type get_base_type() {
		return Variant::OBJECT;
	}
};

template <typename T>
class VariantConstructorFromString {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		if (!in_args[0]->is_string()) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::STRING;
			return;
		}

		VariantTypeChanger<T>::change(&out_ret);
		const String src_str = *in_args[0];

		if (out_ret.get_type() == Variant::Type::INT) {
			out_ret = src_str.to_int();
		} else if (out_ret.get_type() == Variant::Type::FLOAT) {
			out_ret = src_str.to_float();
		}
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		VariantTypeChanger<T>::change(out_ret);
		const String &src_str = VariantInternalAccessor<String>::get(in_args[0]);
		T ret = Variant();
		if (out_ret->get_type() == Variant::Type::INT) {
			ret = src_str.to_int();
		} else if (out_ret->get_type() == Variant::Type::FLOAT) {
			ret = src_str.to_float();
		}
		*out_ret = ret;
	}

	static void ptr_construct(void *in_base, const void **in_args) {
		String src_str = PtrToArg<String>::convert(in_args[0]);
		T dst_var = Variant();
		Variant type_test = Variant(dst_var);
		if (type_test.get_type() == Variant::Type::INT) {
			dst_var = src_str.to_int();
		} else if (type_test.get_type() == Variant::Type::FLOAT) {
			dst_var = src_str.to_float();
		}
		PtrConstruct<T>::construct(dst_var, in_base);
	}

	static int get_argument_count() {
		return 1;
	}

	static Variant::Type get_argument_type(int in_arg) {
		return Variant::STRING;
	}

	static Variant::Type get_base_type() {
		return GetTypeInfo<T>::VARIANT_TYPE;
	}
};

class VariantConstructorCallableArgs {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		ObjectID object_id;
		StringName method;

		if (in_args[0]->get_type() == Variant::NIL) {
			// leave as is
		} else if (in_args[0]->get_type() == Variant::OBJECT) {
			object_id = VariantInternal::get_object_id(in_args[0]);
		} else {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::OBJECT;
			return;
		}

		if (in_args[1]->get_type() == Variant::STRING_NAME) {
			method = VariantInternalAccessor<StringName>::get(in_args[1]);
		} else if (in_args[1]->get_type() == Variant::STRING) {
			method = VariantInternalAccessor<String>::get(in_args[1]);
		} else {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 1;
			out_error_arg.expected = Variant::STRING_NAME;
			return;
		}

		VariantTypeChanger<Callable>::change(&out_ret);
		VariantInternalAccessor<Callable>::get(&out_ret) = Callable(object_id, method);
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		VariantTypeChanger<Callable>::change(out_ret);
		VariantInternalAccessor<Callable>::get(out_ret) = Callable(VariantInternal::get_object_id(in_args[0]), VariantInternalAccessor<StringName>::get(in_args[1]));
	}
	static void ptr_construct(void *in_base, const void **in_args) {
		PtrConstruct<Callable>::construct(Callable(PtrToArg<Object *>::convert(in_args[0]), PtrToArg<StringName>::convert(in_args[1])), in_base);
	}

	static int get_argument_count() {
		return 2;
	}

	static Variant::Type get_argument_type(int in_arg) {
		if (in_arg == 0) {
			return Variant::OBJECT;
		} else {
			return Variant::STRING_NAME;
		}
	}

	static Variant::Type get_base_type() {
		return Variant::CALLABLE;
	}
};

class VariantConstructorSignalArgs {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		ObjectID object_id;
		StringName method;

		if (in_args[0]->get_type() == Variant::NIL) {
			// leave as is
		} else if (in_args[0]->get_type() == Variant::OBJECT) {
			object_id = VariantInternal::get_object_id(in_args[0]);
		} else {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::OBJECT;
			return;
		}

		if (in_args[1]->get_type() == Variant::STRING_NAME) {
			method = VariantInternalAccessor<StringName>::get(in_args[1]);
		} else if (in_args[1]->get_type() == Variant::STRING) {
			method = VariantInternalAccessor<String>::get(in_args[1]);
		} else {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 1;
			out_error_arg.expected = Variant::STRING_NAME;
			return;
		}

		VariantTypeChanger<Signal>::change(&out_ret);
		VariantInternalAccessor<Signal>::get(&out_ret) = Signal(object_id, method);
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		VariantTypeChanger<Signal>::change(out_ret);
		VariantInternalAccessor<Signal>::get(out_ret) = Signal(VariantInternal::get_object_id(in_args[0]), VariantInternalAccessor<StringName>::get(in_args[1]));
	}
	static void ptr_construct(void *in_base, const void **in_args) {
		PtrConstruct<Signal>::construct(Signal(PtrToArg<Object *>::convert(in_args[0]), PtrToArg<StringName>::convert(in_args[1])), in_base);
	}

	static int get_argument_count() {
		return 2;
	}

	static Variant::Type get_argument_type(int in_arg) {
		if (in_arg == 0) {
			return Variant::OBJECT;
		} else {
			return Variant::STRING_NAME;
		}
	}

	static Variant::Type get_base_type() {
		return Variant::SIGNAL;
	}
};

class VariantConstructorTypedDictionary {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		if (in_args[0]->get_type() != Variant::DICTIONARY) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::DICTIONARY;
			return;
		}

		if (in_args[1]->get_type() != Variant::INT) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 1;
			out_error_arg.expected = Variant::INT;
			return;
		}

		if (in_args[2]->get_type() != Variant::STRING_NAME) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 2;
			out_error_arg.expected = Variant::STRING_NAME;
			return;
		}

		if (in_args[4]->get_type() != Variant::INT) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 4;
			out_error_arg.expected = Variant::INT;
			return;
		}

		if (in_args[5]->get_type() != Variant::STRING_NAME) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 5;
			out_error_arg.expected = Variant::STRING_NAME;
			return;
		}

		const Dictionary &base_dict = VariantInternalAccessor<Dictionary>::get(in_args[0]);
		const uint32_t key_type = in_args[1]->operator uint32_t();
		const StringName &key_class_name = VariantInternalAccessor<StringName>::get(in_args[2]);
		const uint32_t value_type = in_args[4]->operator uint32_t();
		const StringName &value_class_name = VariantInternalAccessor<StringName>::get(in_args[5]);
		out_ret = Dictionary(base_dict, key_type, key_class_name, *in_args[3], value_type, value_class_name, *in_args[6]);
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		const Dictionary &base_dict = VariantInternalAccessor<Dictionary>::get(in_args[0]);
		const uint32_t key_type = in_args[1]->operator uint32_t();
		const StringName &key_class_name = VariantInternalAccessor<StringName>::get(in_args[2]);
		const uint32_t value_type = in_args[4]->operator uint32_t();
		const StringName &value_class_name = VariantInternalAccessor<StringName>::get(in_args[5]);
		*out_ret = Dictionary(base_dict, key_type, key_class_name, *in_args[3], value_type, value_class_name, *in_args[6]);
	}

	static void ptr_construct(void *in_base, const void **in_args) {
		const Dictionary &base_dict = PtrToArg<Dictionary>::convert(in_args[0]);
		const uint32_t key_type = PtrToArg<uint32_t>::convert(in_args[1]);
		const StringName &key_class_name = PtrToArg<StringName>::convert(in_args[2]);
		const Variant &key_script = PtrToArg<Variant>::convert(in_args[3]);
		const uint32_t value_type = PtrToArg<uint32_t>::convert(in_args[4]);
		const StringName &value_class_name = PtrToArg<StringName>::convert(in_args[5]);
		const Variant &value_script = PtrToArg<Variant>::convert(in_args[6]);
		Dictionary dst_arr = Dictionary(base_dict, key_type, key_class_name, key_script, value_type, value_class_name, value_script);

		PtrConstruct<Dictionary>::construct(dst_arr, in_base);
	}

	static int get_argument_count() {
		return 7;
	}

	static Variant::Type get_argument_type(int in_arg) {
		switch (in_arg) {
			case 0: {
				return Variant::DICTIONARY;
			} break;
			case 1: {
				return Variant::INT;
			} break;
			case 2: {
				return Variant::STRING_NAME;
			} break;
			case 3: {
				return Variant::NIL;
			} break;
			case 4: {
				return Variant::INT;
			} break;
			case 5: {
				return Variant::STRING_NAME;
			} break;
			case 6: {
				return Variant::NIL;
			} break;
			default: {
				return Variant::NIL;
			} break;
		}
	}

	static Variant::Type get_base_type() {
		return Variant::DICTIONARY;
	}
};

class VariantConstructorTypedArray {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		if (in_args[0]->get_type() != Variant::ARRAY) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::ARRAY;
			return;
		}

		if (in_args[1]->get_type() != Variant::INT) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 1;
			out_error_arg.expected = Variant::INT;
			return;
		}

		if (!in_args[2]->is_string()) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 2;
			out_error_arg.expected = Variant::STRING_NAME;
			return;
		}

		const Array &base_arr = VariantInternalAccessor<Array>::get(in_args[0]);
		const uint32_t type = in_args[1]->operator uint32_t();
		out_ret = Array(base_arr, type, *in_args[2], *in_args[3]);
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		const Array &base_arr = VariantInternalAccessor<Array>::get(in_args[0]);
		const uint32_t type = in_args[1]->operator uint32_t();
		const StringName &class_name = VariantInternalAccessor<StringName>::get(in_args[2]);
		*out_ret = Array(base_arr, type, class_name, *in_args[3]);
	}

	static void ptr_construct(void *in_base, const void **in_args) {
		const Array &base_arr = PtrToArg<Array>::convert(in_args[0]);
		const uint32_t type = PtrToArg<uint32_t>::convert(in_args[1]);
		const StringName &class_name = PtrToArg<StringName>::convert(in_args[2]);
		const Variant &script = PtrToArg<Variant>::convert(in_args[3]);
		Array dst_arr = Array(base_arr, type, class_name, script);

		PtrConstruct<Array>::construct(dst_arr, in_base);
	}

	static int get_argument_count() {
		return 4;
	}

	static Variant::Type get_argument_type(int in_arg) {
		switch (in_arg) {
			case 0: {
				return Variant::ARRAY;
			} break;
			case 1: {
				return Variant::INT;
			} break;
			case 2: {
				return Variant::STRING_NAME;
			} break;
			case 3: {
				return Variant::NIL;
			} break;
			default: {
				return Variant::NIL;
			} break;
		}
	}

	static Variant::Type get_base_type() {
		return Variant::ARRAY;
	}
};

template <typename T>
class VariantConstructorToArray {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		if (in_args[0]->get_type() != GetTypeInfo<T>::VARIANT_TYPE) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = GetTypeInfo<T>::VARIANT_TYPE;
			return;
		}

		out_ret = Array();
		Array &dst_arr = VariantInternalAccessor<Array>::get(&out_ret);
		const T &src_arr = VariantInternalAccessor<T>::get(in_args[0]);

		int size = src_arr.size();
		dst_arr.resize(size);
		for (int i = 0; i < size; i++) {
			dst_arr[i] = src_arr[i];
		}
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		*out_ret = Array();
		Array &dst_arr = VariantInternalAccessor<Array>::get(out_ret);
		const T &src_arr = VariantInternalAccessor<T>::get(in_args[0]);

		int size = src_arr.size();
		dst_arr.resize(size);
		for (int i = 0; i < size; i++) {
			dst_arr[i] = src_arr[i];
		}
	}
	static void ptr_construct(void *in_base, const void **in_args) {
		Array dst_arr;
		T src_arr = PtrToArg<T>::convert(in_args[0]);

		int size = src_arr.size();
		dst_arr.resize(size);
		for (int i = 0; i < size; i++) {
			dst_arr[i] = src_arr[i];
		}

		PtrConstruct<Array>::construct(dst_arr, in_base);
	}

	static int get_argument_count() {
		return 1;
	}

	static Variant::Type get_argument_type(int in_arg) {
		return GetTypeInfo<T>::VARIANT_TYPE;
	}

	static Variant::Type get_base_type() {
		return Variant::ARRAY;
	}
};

template <typename T>
class VariantConstructorFromArray {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		if (in_args[0]->get_type() != Variant::ARRAY) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::ARRAY;
			return;
		}

		VariantTypeChanger<T>::change(&out_ret);
		const Array &src_arr = VariantInternalAccessor<Array>::get(in_args[0]);
		T &dst_arr = VariantInternalAccessor<T>::get(&out_ret);

		int size = src_arr.size();
		dst_arr.resize(size);
		for (int i = 0; i < size; i++) {
			dst_arr.write[i] = src_arr[i];
		}
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		VariantTypeChanger<T>::change(out_ret);
		const Array &src_arr = VariantInternalAccessor<Array>::get(in_args[0]);
		T &dst_arr = VariantInternalAccessor<T>::get(out_ret);

		int size = src_arr.size();
		dst_arr.resize(size);
		for (int i = 0; i < size; i++) {
			dst_arr.write[i] = src_arr[i];
		}
	}
	static void ptr_construct(void *in_base, const void **in_args) {
		Array src_arr = PtrToArg<Array>::convert(in_args[0]);
		T dst_arr;

		int size = src_arr.size();
		dst_arr.resize(size);
		for (int i = 0; i < size; i++) {
			dst_arr.write[i] = src_arr[i];
		}

		PtrConstruct<T>::construct(dst_arr, in_base);
	}

	static int get_argument_count() {
		return 1;
	}

	static Variant::Type get_argument_type(int in_arg) {
		return Variant::ARRAY;
	}

	static Variant::Type get_base_type() {
		return GetTypeInfo<T>::VARIANT_TYPE;
	}
};

class VariantConstructorNil {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		if (in_args[0]->get_type() != Variant::NIL) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::NIL;
			return;
		}

		out_error_arg.error = Callable::CallError::CALL_OK;
		VariantInternal::clear(&out_ret);
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		VariantInternal::clear(out_ret);
	}
	static void ptr_construct(void *in_base, const void **in_args) {
		PtrConstruct<Variant>::construct(Variant(), in_base);
	}

	static int get_argument_count() {
		return 1;
	}

	static Variant::Type get_argument_type(int in_arg) {
		return Variant::NIL;
	}

	static Variant::Type get_base_type() {
		return Variant::NIL;
	}
};

template <typename T>
class VariantConstructNoArgs {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		VariantTypeChanger<T>::change_and_reset(&out_ret);
		out_error_arg.error = Callable::CallError::CALL_OK;
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		VariantTypeChanger<T>::change_and_reset(out_ret);
	}
	static void ptr_construct(void *in_base, const void **in_args) {
		PtrConstruct<T>::construct(T(), in_base);
	}

	static int get_argument_count() {
		return 0;
	}

	static Variant::Type get_argument_type(int in_arg) {
		return Variant::NIL;
	}

	static Variant::Type get_base_type() {
		return GetTypeInfo<T>::VARIANT_TYPE;
	}
};

class VariantConstructNoArgsNil {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		VariantInternal::clear(&out_ret);
		out_error_arg.error = Callable::CallError::CALL_OK;
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		VariantInternal::clear(out_ret);
	}
	static void ptr_construct(void *in_base, const void **in_args) {
		RETURN_AFTER_ERROR_MSG("Cannot ptrcall nil constructor");
	}

	static int get_argument_count() {
		return 0;
	}

	static Variant::Type get_argument_type(int in_arg) {
		return Variant::NIL;
	}

	static Variant::Type get_base_type() {
		return Variant::NIL;
	}
};

class VariantConstructNoArgsObject {
public:
	static void construct(Variant &out_ret, const Variant **in_args, Callable::CallError &out_error_arg) {
		out_ret = (Object *)nullptr; // Must construct a TYPE_OBJECT containing nullptr.
		out_error_arg.error = Callable::CallError::CALL_OK;
	}

	static inline void validated_construct(Variant *out_ret, const Variant **in_args) {
		*out_ret = (Object *)nullptr; // Must construct a TYPE_OBJECT containing nullptr.
	}
	static void ptr_construct(void *in_base, const void **in_args) {
		PtrConstruct<Object *>::construct(nullptr, in_base);
	}

	static int get_argument_count() {
		return 0;
	}

	static Variant::Type get_argument_type(int in_arg) {
		return Variant::NIL;
	}

	static Variant::Type get_base_type() {
		return Variant::OBJECT;
	}
};
