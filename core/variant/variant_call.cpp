/**************************************************************************/
/*  variant_call.cpp                                                      */

#include "core/containers/a_hash_map.h"
#include "core/containers/local_vector.h"
#include "core/debugger/engine_debugger.h"
#include "core/io/compression.h"
#include "core/io/marshalls.h"
#include "core/os/os.h"
#include "core/variant/binder_common.h"
#include "core/variant/method_ptrcall.h"
#include "core/variant/variant.h"
#include "core/variant/variant_internal.h"

typedef void (*VariantFunc)(Variant &out_ret, Variant &in_self, const Variant **in_args);
typedef void (*VariantConstructFunc)(Variant &out_ret, const Variant **in_args);

template <typename R, typename... P>
static _FORCE_INLINE_ void vc_static_method_call(R (*in_method)(P...), const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	call_with_variant_args_static_ret_dv(in_method, in_args, in_argcount, out_ret, out_error_arg, in_defvals);
}

template <typename... P>
static _FORCE_INLINE_ void vc_static_method_call(void (*in_method)(P...), const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	call_with_variant_args_static_dv(in_method, in_args, in_argcount, out_error_arg, in_defvals);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_method_call(R (T::*in_method)(P...), Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	call_with_variant_args_ret_dv(&VariantInternalAccessor<T>::get(in_base), in_method, in_args, in_argcount, out_ret, out_error_arg, in_defvals);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_method_call(R (T::*in_method)(P...) const, Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	call_with_variant_args_retc_dv(&VariantInternalAccessor<T>::get(in_base), in_method, in_args, in_argcount, out_ret, out_error_arg, in_defvals);
}

template <typename T, typename... P>
static _FORCE_INLINE_ void vc_method_call(void (T::*in_method)(P...), Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	VariantInternal::clear(&out_ret);
	call_with_variant_args_dv(&VariantInternalAccessor<T>::get(in_base), in_method, in_args, in_argcount, out_error_arg, in_defvals);
}

template <typename T, typename... P>
static _FORCE_INLINE_ void vc_method_call(void (T::*in_method)(P...) const, Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	VariantInternal::clear(&out_ret);
	call_with_variant_argsc_dv(&VariantInternalAccessor<T>::get(in_base), in_method, in_args, in_argcount, out_error_arg, in_defvals);
}

template <typename From, typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_method_call(R (T::*in_method)(P...), Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	T converted(static_cast<T>(VariantInternalAccessor<From>::get(in_base)));
	call_with_variant_args_ret_dv(&converted, in_method, in_args, in_argcount, out_ret, out_error_arg, in_defvals);
}

template <typename From, typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_method_call(R (T::*in_method)(P...) const, Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	T converted(static_cast<T>(VariantInternalAccessor<From>::get(in_base)));
	call_with_variant_args_retc_dv(&converted, in_method, in_args, in_argcount, out_ret, out_error_arg, in_defvals);
}

template <typename From, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_method_call(void (T::*in_method)(P...), Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	T converted(static_cast<T>(VariantInternalAccessor<From>::get(in_base)));
	call_with_variant_args_dv(&converted, in_method, in_args, in_argcount, out_error_arg, in_defvals);
}

template <typename From, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_method_call(void (T::*in_method)(P...) const, Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	T converted(static_cast<T>(VariantInternalAccessor<From>::get(in_base)));
	call_with_variant_argsc_dv(&converted, in_method, in_args, in_argcount, out_error_arg, in_defvals);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_method_call_static(R (*in_method)(T *, P...), Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	call_with_variant_args_retc_static_helper_dv(&VariantInternalAccessor<T>::get(in_base), in_method, in_args, in_argcount, out_ret, in_defvals, out_error_arg);
}

template <typename T, typename... P>
static _FORCE_INLINE_ void vc_method_call_static(void (*in_method)(T *, P...), Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
	call_with_variant_args_static_helper_dv(&VariantInternalAccessor<T>::get(in_base), in_method, in_args, in_argcount, in_defvals, out_error_arg);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_validated_call(R (T::*in_method)(P...), Variant *in_base, const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_ret(in_base, in_method, in_args, out_ret);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_validated_call(R (T::*in_method)(P...) const, Variant *in_base, const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_retc(in_base, in_method, in_args, out_ret);
}
template <typename T, typename... P>
static _FORCE_INLINE_ void vc_validated_call(void (T::*in_method)(P...), Variant *in_base, const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args(in_base, in_method, in_args);
}

template <typename T, typename... P>
static _FORCE_INLINE_ void vc_validated_call(void (T::*in_method)(P...) const, Variant *in_base, const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_argsc(in_base, in_method, in_args);
}

template <typename From, typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_validated_call(R (T::*in_method)(P...), Variant *in_base, const Variant **in_args, Variant *out_ret) {
	T converted(static_cast<T>(VariantInternalAccessor<From>::get(in_base)));
	call_with_validated_variant_args_ret_helper<T, R, P...>(&converted, in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename From, typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_validated_call(R (T::*in_method)(P...) const, Variant *in_base, const Variant **in_args, Variant *out_ret) {
	T converted(static_cast<T>(VariantInternalAccessor<From>::get(in_base)));
	call_with_validated_variant_args_retc_helper<T, R, P...>(&converted, in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}
template <typename From, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_validated_call(void (T::*in_method)(P...), Variant *in_base, const Variant **in_args, Variant *out_ret) {
	T converted(static_cast<T>(VariantInternalAccessor<From>::get(in_base)));
	call_with_validated_variant_args_helper<T, P...>(&converted, in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename From, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_validated_call(void (T::*in_method)(P...) const, Variant *in_base, const Variant **in_args, Variant *out_ret) {
	T converted(static_cast<T>(VariantInternalAccessor<From>::get(in_base)));
	call_with_validated_variant_argsc_helper<T, P...>(&converted, in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_validated_call_static(R (*in_method)(T *, P...), Variant *in_base, const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_static_retc(in_base, in_method, in_args, out_ret);
}

template <typename T, typename... P>
static _FORCE_INLINE_ void vc_validated_call_static(void (*in_method)(T *, P...), Variant *in_base, const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_static(in_base, in_method, in_args);
}

template <typename R, typename... P>
static _FORCE_INLINE_ void vc_validated_static_call(R (*in_method)(P...), const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_static_method_ret(in_method, in_args, out_ret);
}

template <typename... P>
static _FORCE_INLINE_ void vc_validated_static_call(void (*in_method)(P...), const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_static_method(in_method, in_args);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_ptrcall(R (T::*in_method)(P...), void *in_base, const void **in_args, void *out_ret) {
	call_with_ptr_args_ret(reinterpret_cast<T *>(in_base), in_method, in_args, out_ret);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_ptrcall(R (T::*in_method)(P...) const, void *in_base, const void **in_args, void *out_ret) {
	call_with_ptr_args_retc(reinterpret_cast<T *>(in_base), in_method, in_args, out_ret);
}

template <typename T, typename... P>
static _FORCE_INLINE_ void vc_ptrcall(void (T::*in_method)(P...), void *in_base, const void **in_args, void *out_ret) {
	call_with_ptr_args(reinterpret_cast<T *>(in_base), in_method, in_args);
}

template <typename T, typename... P>
static _FORCE_INLINE_ void vc_ptrcall(void (T::*in_method)(P...) const, void *in_base, const void **in_args, void *out_ret) {
	call_with_ptr_argsc(reinterpret_cast<T *>(in_base), in_method, in_args);
}

template <typename From, typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_ptrcall(R (T::*in_method)(P...), void *in_base, const void **in_args, void *out_ret) {
	T converted(*reinterpret_cast<From *>(in_base));
	call_with_ptr_args_ret(&converted, in_method, in_args, out_ret);
}

template <typename From, typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_ptrcall(R (T::*in_method)(P...) const, void *in_base, const void **in_args, void *out_ret) {
	T converted(*reinterpret_cast<From *>(in_base));
	call_with_ptr_args_retc(&converted, in_method, in_args, out_ret);
}

template <typename From, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_ptrcall(void (T::*in_method)(P...), void *in_base, const void **in_args, void *out_ret) {
	T converted(*reinterpret_cast<From *>(in_base));
	call_with_ptr_args(&converted, in_method, in_args);
}

template <typename From, typename T, typename... P>
static _FORCE_INLINE_ void vc_convert_ptrcall(void (T::*in_method)(P...) const, void *in_base, const void **in_args, void *out_ret) {
	T converted(*reinterpret_cast<From *>(in_base));
	call_with_ptr_argsc(&converted, in_method, in_args);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ int vc_get_argument_count(R (T::*in_method)(P...)) {
	return sizeof...(P);
}
template <typename R, typename T, typename... P>
static _FORCE_INLINE_ int vc_get_argument_count(R (T::*in_method)(P...) const) {
	return sizeof...(P);
}

template <typename T, typename... P>
static _FORCE_INLINE_ int vc_get_argument_count(void (T::*in_method)(P...)) {
	return sizeof...(P);
}

template <typename T, typename... P>
static _FORCE_INLINE_ int vc_get_argument_count(void (T::*in_method)(P...) const) {
	return sizeof...(P);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ int vc_get_argument_count(R (*in_method)(T *, P...)) {
	return sizeof...(P);
}

template <typename R, typename... P>
static _FORCE_INLINE_ int vc_get_argument_count_static(R (*in_method)(P...)) {
	return sizeof...(P);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_argument_type(R (T::*in_method)(P...), int in_arg) {
	return call_get_argument_type<P...>(in_arg);
}
template <typename R, typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_argument_type(R (T::*in_method)(P...) const, int in_arg) {
	return call_get_argument_type<P...>(in_arg);
}

template <typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_argument_type(void (T::*in_method)(P...), int in_arg) {
	return call_get_argument_type<P...>(in_arg);
}

template <typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_argument_type(void (T::*in_method)(P...) const, int in_arg) {
	return call_get_argument_type<P...>(in_arg);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_argument_type(R (*in_method)(T *, P...), int in_arg) {
	return call_get_argument_type<P...>(in_arg);
}

template <typename R, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_argument_type_static(R (*in_method)(P...), int in_arg) {
	return call_get_argument_type<P...>(in_arg);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_return_type(R (T::*in_method)(P...)) {
	return GetTypeInfo<R>::VARIANT_TYPE;
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_return_type(R (T::*in_method)(P...) const) {
	return GetTypeInfo<R>::VARIANT_TYPE;
}

template <typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_return_type(void (T::*in_method)(P...)) {
	return Variant::NIL;
}

template <typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_return_type(void (T::*in_method)(P...) const) {
	return Variant::NIL;
}

template <typename R, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_return_type(R (*in_method)(P...)) {
	return GetTypeInfo<R>::VARIANT_TYPE;
}

template <typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_return_type(void (*in_method)(P...)) {
	return Variant::NIL;
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ bool vc_has_return_type(R (T::*in_method)(P...)) {
	return true;
}
template <typename R, typename T, typename... P>
static _FORCE_INLINE_ bool vc_has_return_type(R (T::*in_method)(P...) const) {
	return true;
}

template <typename T, typename... P>
static _FORCE_INLINE_ bool vc_has_return_type(void (T::*in_method)(P...)) {
	return false;
}

template <typename T, typename... P>
static _FORCE_INLINE_ bool vc_has_return_type(void (T::*in_method)(P...) const) {
	return false;
}

template <typename... P>
static _FORCE_INLINE_ bool vc_has_return_type_static(void (*in_method)(P...)) {
	return false;
}

template <typename R, typename... P>
static _FORCE_INLINE_ bool vc_has_return_type_static(R (*in_method)(P...)) {
	return true;
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ bool vc_is_const(R (T::*in_method)(P...)) {
	return false;
}
template <typename R, typename T, typename... P>
static _FORCE_INLINE_ bool vc_is_const(R (T::*in_method)(P...) const) {
	return true;
}

template <typename T, typename... P>
static _FORCE_INLINE_ bool vc_is_const(void (T::*in_method)(P...)) {
	return false;
}

template <typename T, typename... P>
static _FORCE_INLINE_ bool vc_is_const(void (T::*in_method)(P...) const) {
	return true;
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_base_type(R (T::*in_method)(P...)) {
	return GetTypeInfo<T>::VARIANT_TYPE;
}
template <typename R, typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_base_type(R (T::*in_method)(P...) const) {
	return GetTypeInfo<T>::VARIANT_TYPE;
}

template <typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_base_type(void (T::*in_method)(P...)) {
	return GetTypeInfo<T>::VARIANT_TYPE;
}

template <typename T, typename... P>
static _FORCE_INLINE_ Variant::Type vc_get_base_type(void (T::*in_method)(P...) const) {
	return GetTypeInfo<T>::VARIANT_TYPE;
}

template <typename R, typename... P>
static _FORCE_INLINE_ void vc_static_ptrcall(R (*in_method)(P...), const void **in_args, void *out_ret) {
	call_with_ptr_args_static_method_ret<R, P...>(in_method, in_args, out_ret);
}

template <typename... P>
static _FORCE_INLINE_ void vc_static_ptrcall(void (*in_method)(P...), const void **in_args, void *out_ret) {
	call_with_ptr_args_static_method<P...>(in_method, in_args);
}

template <typename R, typename T, typename... P>
static _FORCE_INLINE_ void vc_ptrcall(R (*in_method)(T *, P...), void *in_base, const void **in_args, void *out_ret) {
	call_with_ptr_args_static_retc<T, R, P...>(reinterpret_cast<T *>(in_base), in_method, in_args, out_ret);
}

template <typename T, typename... P>
static _FORCE_INLINE_ void vc_ptrcall(void (*in_method)(T *, P...), void *in_base, const void **in_args, void *out_ret) {
	call_with_ptr_args_static<T, P...>(reinterpret_cast<T *>(in_base), in_method, in_args);
}

struct _VariantCall {
	// Bounds-checked element access for Array and the packed arrays.
	template <typename Packed>
	using ElementOf = std::decay_t<decltype(std::declval<const Packed &>().get(0))>;

	template <typename Packed>
	static ElementOf<Packed> packed_get(Packed *in_instance, int64_t in_index) {
		RETURN_VALUE_IF_BAD_INDEX(in_index, in_instance->size(), ElementOf<Packed>());
		return in_instance->get(in_index);
	}

	template <typename Packed>
	static void packed_set(Packed *in_instance, int64_t in_index, const ElementOf<Packed> &in_value) {
		RETURN_IF_BAD_INDEX(in_index, in_instance->size());
		in_instance->set(in_index, in_value);
	}

	static String func_PackedByteArray_get_string_from_ascii(PackedByteArray *in_instance) {
		String s;
		if (in_instance->size() > 0) {
			const uint8_t *r = in_instance->ptr();
			CharString cs;
			cs.resize_uninitialized(in_instance->size() + 1);
			memcpy(cs.ptrw(), r, in_instance->size());
			cs[(int)in_instance->size()] = 0;

			s = cs.get_data();
		}
		return s;
	}

	static void func_PackedByteArray_bswap16(PackedByteArray *in_instance, int64_t in_offset_arg, int64_t in_count) {
		size_t sz = in_instance->size();
		if (sz == 0 || in_count == 0) {
			return;
		}
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(sz) - 2);
		if (in_count < 0) {
			in_count = floor((sz - in_offset_arg) / 2);
		}
		RETURN_IF(in_count > floor((sz - in_offset_arg) / 2));

		uint16_t *w = (uint16_t *)(in_instance->ptrw() + in_offset_arg);
		for (int64_t i = 0; i < in_count; i++) {
			w[i] = BSWAP16(w[i]);
		}
	}

	static void func_PackedByteArray_bswap32(PackedByteArray *in_instance, int64_t in_offset_arg, int64_t in_count) {
		size_t sz = in_instance->size();
		if (sz == 0 || in_count == 0) {
			return;
		}
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(sz) - 4);
		if (in_count < 0) {
			in_count = floor((sz - in_offset_arg) / 4);
		}
		RETURN_IF(in_count > floor((sz - in_offset_arg) / 4));

		uint32_t *w = (uint32_t *)(in_instance->ptrw() + in_offset_arg);
		for (int64_t i = 0; i < in_count; i++) {
			w[i] = BSWAP32(w[i]);
		}
	}

	static void func_PackedByteArray_bswap64(PackedByteArray *in_instance, int64_t in_offset_arg, int64_t in_count) {
		size_t sz = in_instance->size();
		if (sz == 0 || in_count == 0) {
			return;
		}
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(sz) - 8);
		if (in_count < 0) {
			in_count = floor((sz - in_offset_arg) / 8);
		}
		RETURN_IF(in_count > floor((sz - in_offset_arg) / 8));

		uint64_t *w = (uint64_t *)(in_instance->ptrw() + in_offset_arg);
		for (int64_t i = 0; i < in_count; i++) {
			w[i] = BSWAP64(w[i]);
		}
	}

	static String func_PackedByteArray_get_string_from_utf8(PackedByteArray *in_instance) {
		String s;
		if (in_instance->size() > 0) {
			const uint8_t *r = in_instance->ptr();
			s.append_utf8((const char *)r, in_instance->size());
		}
		return s;
	}

	static String func_PackedByteArray_get_string_from_utf16(PackedByteArray *in_instance) {
		String s;
		if (in_instance->size() > 0) {
			const uint8_t *r = in_instance->ptr();
			s.append_utf16((const char16_t *)r, std::floor((double)in_instance->size() / (double)sizeof(char16_t)));
		}
		return s;
	}

	static String func_PackedByteArray_get_string_from_utf32(PackedByteArray *in_instance) {
		String s;
		if (in_instance->size() > 0) {
			const uint8_t *r = in_instance->ptr();
			s.append_utf32(Span((const char32_t *)r, std::floor((double)in_instance->size() / (double)sizeof(char32_t))));
		}
		return s;
	}

	static String func_PackedByteArray_get_string_from_wchar(PackedByteArray *in_instance) {
		String s;
		if (in_instance->size() > 0) {
			const uint8_t *r = in_instance->ptr();
#ifdef WINDOWS_ENABLED
			s.append_utf16((const char16_t *)r, std::floor((double)in_instance->size() / (double)sizeof(char16_t)));
#else
			s.append_utf32(Span((const char32_t *)r, std::floor((double)in_instance->size() / (double)sizeof(char32_t))));
#endif
		}
		return s;
	}

	static String func_PackedByteArray_get_string_from_multibyte_char(PackedByteArray *in_instance, const String &in_encoding) {
		String s;
		if (in_instance->size() > 0) {
			s = OS::get_singleton()->multibyte_to_string(in_encoding, *in_instance);
		}
		return s;
	}

	static PackedByteArray func_PackedByteArray_compress(PackedByteArray *in_instance, int in_mode) {
		PackedByteArray packed;
		const int64_t input_size = in_instance->size();
		if (input_size == 0) {
			return packed;
		}
		const Compression::Mode mode = (Compression::Mode)(in_mode);
		packed.resize(Compression::get_max_compressed_buffer_size(input_size, mode));
		const int64_t written = Compression::compress(packed.ptrw(), in_instance->ptr(), input_size, mode);
		packed.resize(MAX<int64_t>(written, 0));
		return packed;
	}

	static PackedByteArray func_PackedByteArray_decompress(PackedByteArray *in_instance, int64_t in_buffer_size, int in_mode) {
		PackedByteArray unpacked;
		if (in_buffer_size <= 0) {
			RETURN_VALUE_AFTER_ERROR_MSG(unpacked, "Decompression buffer size must be greater than zero.");
		}
		if (in_instance->size() == 0) {
			RETURN_VALUE_AFTER_ERROR_MSG(unpacked, "Compressed buffer size must be greater than zero.");
		}
		unpacked.resize(in_buffer_size);
		const int64_t produced = Compression::decompress(unpacked.ptrw(), in_buffer_size, in_instance->ptr(), in_instance->size(), (Compression::Mode)(in_mode));
		unpacked.resize(MAX<int64_t>(produced, 0));
		return unpacked;
	}

	static PackedByteArray func_PackedByteArray_decompress_dynamic(PackedByteArray *in_instance, int64_t in_buffer_size, int in_mode) {
		PackedByteArray unpacked;
		const int status = Compression::decompress_dynamic(&unpacked, in_buffer_size, in_instance->ptr(), in_instance->size(), (Compression::Mode)(in_mode));
		if (status != OK) {
			unpacked.clear();
			RETURN_VALUE_AFTER_ERROR_MSG(unpacked, "Decompression failed.");
		}
		return unpacked;
	}

	static String func_PackedByteArray_hex_encode(PackedByteArray *in_instance) {
		if (in_instance->size() == 0) {
			return String();
		}
		const uint8_t *r = in_instance->ptr();
		String s = String::hex_encode_buffer(&r[0], in_instance->size());
		return s;
	}

	static int64_t func_PackedByteArray_decode_u8(PackedByteArray *in_instance, int64_t in_offset_arg) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 1, 0);
		const uint8_t *r = in_instance->ptr();
		return r[in_offset_arg];
	}
	static int64_t func_PackedByteArray_decode_s8(PackedByteArray *in_instance, int64_t in_offset_arg) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 1, 0);
		const uint8_t *r = in_instance->ptr();
		return *((const int8_t *)&r[in_offset_arg]);
	}
	static int64_t func_PackedByteArray_decode_u16(PackedByteArray *in_instance, int64_t in_offset_arg) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0 || in_offset_arg > (int64_t(size) - 2), 0);
		const uint8_t *r = in_instance->ptr();
		return decode_uint16(&r[in_offset_arg]);
	}
	static int64_t func_PackedByteArray_decode_s16(PackedByteArray *in_instance, int64_t in_offset_arg) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0 || in_offset_arg > (int64_t(size) - 2), 0);
		const uint8_t *r = in_instance->ptr();
		return (int16_t)decode_uint16(&r[in_offset_arg]);
	}
	static int64_t func_PackedByteArray_decode_u32(PackedByteArray *in_instance, int64_t in_offset_arg) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0 || in_offset_arg > (int64_t(size) - 4), 0);
		const uint8_t *r = in_instance->ptr();
		return decode_uint32(&r[in_offset_arg]);
	}
	static int64_t func_PackedByteArray_decode_s32(PackedByteArray *in_instance, int64_t in_offset_arg) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0 || in_offset_arg > (int64_t(size) - 4), 0);
		const uint8_t *r = in_instance->ptr();
		return (int32_t)decode_uint32(&r[in_offset_arg]);
	}
	static int64_t func_PackedByteArray_decode_u64(PackedByteArray *in_instance, int64_t in_offset_arg) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0 || in_offset_arg > (int64_t(size) - 8), 0);
		const uint8_t *r = in_instance->ptr();
		return (int64_t)decode_uint64(&r[in_offset_arg]);
	}
	static int64_t func_PackedByteArray_decode_s64(PackedByteArray *in_instance, int64_t in_offset_arg) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0 || in_offset_arg > (int64_t(size) - 8), 0);
		const uint8_t *r = in_instance->ptr();
		return (int64_t)decode_uint64(&r[in_offset_arg]);
	}
	static double func_PackedByteArray_decode_half(PackedByteArray *in_instance, int64_t in_offset_arg) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0 || in_offset_arg > (int64_t(size) - 2), 0);
		const uint8_t *r = in_instance->ptr();
		return Math::half_to_float(decode_uint16(&r[in_offset_arg]));
	}
	static double func_PackedByteArray_decode_float(PackedByteArray *in_instance, int64_t in_offset_arg) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0 || in_offset_arg > (int64_t(size) - 4), 0);
		const uint8_t *r = in_instance->ptr();
		return decode_float(&r[in_offset_arg]);
	}

	static double func_PackedByteArray_decode_double(PackedByteArray *in_instance, int64_t in_offset_arg) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0 || in_offset_arg > (int64_t(size) - 8), 0);
		const uint8_t *r = in_instance->ptr();
		return decode_double(&r[in_offset_arg]);
	}

	static bool func_PackedByteArray_has_encoded_var(PackedByteArray *in_instance, int64_t in_offset_arg, bool in_allow_objects) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0, false);
		const uint8_t *r = in_instance->ptr();
		Variant ret;
		Error err = decode_variant(ret, r + in_offset_arg, size - in_offset_arg, nullptr, in_allow_objects);
		return err == OK;
	}

	static Variant func_PackedByteArray_decode_var(PackedByteArray *in_instance, int64_t in_offset_arg, bool in_allow_objects) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0, Variant());
		const uint8_t *r = in_instance->ptr();
		Variant ret;
		Error err = decode_variant(ret, r + in_offset_arg, size - in_offset_arg, nullptr, in_allow_objects);
		if (err != OK) {
			ret = Variant();
		}
		return ret;
	}

	static int64_t func_PackedByteArray_decode_var_size(PackedByteArray *in_instance, int64_t in_offset_arg, bool in_allow_objects) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0, 0);
		const uint8_t *r = in_instance->ptr();
		Variant ret;
		int out_size_arg;
		Error err = decode_variant(ret, r + in_offset_arg, size - in_offset_arg, &out_size_arg, in_allow_objects);
		if (err == OK) {
			return out_size_arg;
		}
		return 0;
	}

	static PackedInt32Array func_PackedByteArray_decode_s32_array(PackedByteArray *in_instance) {
		uint64_t size = in_instance->size();
		PackedInt32Array dest;
		if (size == 0) {
			return dest;
		}
		RETURN_VALUE_IF_MSG(size % sizeof(int32_t), dest, "PackedByteArray size must be a multiple of 4 (size of 32-bit integer) to convert to PackedInt32Array.");
		const uint8_t *r = in_instance->ptr();
		dest.resize(size / sizeof(int32_t));
		RETURN_VALUE_IF(dest.is_empty(), dest); // Avoid UB in case resize failed.
		memcpy(dest.ptrw(), r, dest.size() * sizeof(int32_t));
		return dest;
	}

	static PackedInt64Array func_PackedByteArray_decode_s64_array(PackedByteArray *in_instance) {
		uint64_t size = in_instance->size();
		PackedInt64Array dest;
		if (size == 0) {
			return dest;
		}
		RETURN_VALUE_IF_MSG(size % sizeof(int64_t), dest, "PackedByteArray size must be a multiple of 8 (size of 64-bit integer) to convert to PackedInt64Array.");
		const uint8_t *r = in_instance->ptr();
		dest.resize(size / sizeof(int64_t));
		RETURN_VALUE_IF(dest.is_empty(), dest); // Avoid UB in case resize failed.
		memcpy(dest.ptrw(), r, dest.size() * sizeof(int64_t));
		return dest;
	}

	static PackedFloat32Array func_PackedByteArray_decode_float_array(PackedByteArray *in_instance) {
		uint64_t size = in_instance->size();
		PackedFloat32Array dest;
		if (size == 0) {
			return dest;
		}
		RETURN_VALUE_IF_MSG(size % sizeof(float), dest, "PackedByteArray size must be a multiple of 4 (size of 32-bit float) to convert to PackedFloat32Array.");
		const uint8_t *r = in_instance->ptr();
		dest.resize(size / sizeof(float));
		RETURN_VALUE_IF(dest.is_empty(), dest); // Avoid UB in case resize failed.
		memcpy(dest.ptrw(), r, dest.size() * sizeof(float));
		return dest;
	}

	static PackedFloat64Array func_PackedByteArray_decode_double_array(PackedByteArray *in_instance) {
		uint64_t size = in_instance->size();
		PackedFloat64Array dest;
		if (size == 0) {
			return dest;
		}
		RETURN_VALUE_IF_MSG(size % sizeof(double), dest, "PackedByteArray size must be a multiple of 8 (size of 64-bit double) to convert to PackedFloat64Array.");
		const uint8_t *r = in_instance->ptr();
		dest.resize(size / sizeof(double));
		RETURN_VALUE_IF(dest.is_empty(), dest); // Avoid UB in case resize failed.
		memcpy(dest.ptrw(), r, dest.size() * sizeof(double));
		return dest;
	}

	static PackedVector2Array func_PackedByteArray_decode_vector2_array(PackedByteArray *in_instance) {
		uint64_t size = in_instance->size();
		PackedVector2Array dest;
		if (size == 0) {
			return dest;
		}
		RETURN_VALUE_IF_MSG(size % sizeof(Vector2), dest, "PackedByteArray size must be a multiple of " + itos(sizeof(Vector2)) + " (size of Vector2) to convert to PackedVector2Array.");
		const uint8_t *r = in_instance->ptr();
		dest.resize(size / sizeof(Vector2));
		RETURN_VALUE_IF(dest.is_empty(), dest); // Avoid UB in case resize failed.
		memcpy(dest.ptrw(), r, dest.size() * sizeof(Vector2));
		return dest;
	}

	static PackedVector3Array func_PackedByteArray_decode_vector3_array(PackedByteArray *in_instance) {
		uint64_t size = in_instance->size();
		PackedVector3Array dest;
		if (size == 0) {
			return dest;
		}
		RETURN_VALUE_IF_MSG(size % sizeof(Vector3), dest, "PackedByteArray size must be a multiple of " + itos(sizeof(Vector3)) + " (size of Vector3) to convert to PackedVector3Array.");
		const uint8_t *r = in_instance->ptr();
		dest.resize(size / sizeof(Vector3));
		RETURN_VALUE_IF(dest.is_empty(), dest); // Avoid UB in case resize failed.
		memcpy(dest.ptrw(), r, dest.size() * sizeof(Vector3));
		return dest;
	}

	static PackedVector4Array func_PackedByteArray_decode_vector4_array(PackedByteArray *in_instance) {
		uint64_t size = in_instance->size();
		PackedVector4Array dest;
		if (size == 0) {
			return dest;
		}
		RETURN_VALUE_IF_MSG(size % sizeof(Vector4), dest, "PackedByteArray size must be a multiple of " + itos(sizeof(Vector4)) + " (size of Vector4) to convert to PackedVector4Array.");
		const uint8_t *r = in_instance->ptr();
		dest.resize(size / sizeof(Vector4));
		RETURN_VALUE_IF(dest.is_empty(), dest); // Avoid UB in case resize failed.
		memcpy(dest.ptrw(), r, dest.size() * sizeof(Vector4));
		return dest;
	}

	static PackedColorArray func_PackedByteArray_decode_color_array(PackedByteArray *in_instance) {
		uint64_t size = in_instance->size();
		PackedColorArray dest;
		if (size == 0) {
			return dest;
		}
		RETURN_VALUE_IF_MSG(size % sizeof(Color), dest, "PackedByteArray size must be a multiple of " + itos(sizeof(Color)) + " (size of Color variant) to convert to PackedColorArray.");
		const uint8_t *r = in_instance->ptr();
		dest.resize(size / sizeof(Color));
		RETURN_VALUE_IF(dest.is_empty(), dest); // Avoid UB in case resize failed.
		memcpy(dest.ptrw(), r, dest.size() * sizeof(Color));
		return dest;
	}

	static void func_PackedByteArray_encode_u8(PackedByteArray *in_instance, int64_t in_offset_arg, int64_t in_value) {
		uint64_t size = in_instance->size();
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 1);
		uint8_t *w = in_instance->ptrw();
		*((uint8_t *)&w[in_offset_arg]) = in_value;
	}
	static void func_PackedByteArray_encode_s8(PackedByteArray *in_instance, int64_t in_offset_arg, int64_t in_value) {
		uint64_t size = in_instance->size();
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 1);
		uint8_t *w = in_instance->ptrw();
		*((int8_t *)&w[in_offset_arg]) = in_value;
	}

	static void func_PackedByteArray_encode_u16(PackedByteArray *in_instance, int64_t in_offset_arg, int64_t in_value) {
		uint64_t size = in_instance->size();
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 2);
		uint8_t *w = in_instance->ptrw();
		encode_uint16((uint16_t)in_value, &w[in_offset_arg]);
	}
	static void func_PackedByteArray_encode_s16(PackedByteArray *in_instance, int64_t in_offset_arg, int64_t in_value) {
		uint64_t size = in_instance->size();
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 2);
		uint8_t *w = in_instance->ptrw();
		encode_uint16((int16_t)in_value, &w[in_offset_arg]);
	}

	static void func_PackedByteArray_encode_u32(PackedByteArray *in_instance, int64_t in_offset_arg, int64_t in_value) {
		uint64_t size = in_instance->size();
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 4);
		uint8_t *w = in_instance->ptrw();
		encode_uint32((uint32_t)in_value, &w[in_offset_arg]);
	}
	static void func_PackedByteArray_encode_s32(PackedByteArray *in_instance, int64_t in_offset_arg, int64_t in_value) {
		uint64_t size = in_instance->size();
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 4);
		uint8_t *w = in_instance->ptrw();
		encode_uint32((int32_t)in_value, &w[in_offset_arg]);
	}

	static void func_PackedByteArray_encode_u64(PackedByteArray *in_instance, int64_t in_offset_arg, int64_t in_value) {
		uint64_t size = in_instance->size();
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 8);
		uint8_t *w = in_instance->ptrw();
		encode_uint64((uint64_t)in_value, &w[in_offset_arg]);
	}
	static void func_PackedByteArray_encode_s64(PackedByteArray *in_instance, int64_t in_offset_arg, int64_t in_value) {
		uint64_t size = in_instance->size();
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 8);
		uint8_t *w = in_instance->ptrw();
		encode_uint64((int64_t)in_value, &w[in_offset_arg]);
	}

	static void func_PackedByteArray_encode_half(PackedByteArray *in_instance, int64_t in_offset_arg, double in_value) {
		uint64_t size = in_instance->size();
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 2);
		uint8_t *w = in_instance->ptrw();
		encode_uint16(Math::make_half_float(in_value), &w[in_offset_arg]);
	}
	static void func_PackedByteArray_encode_float(PackedByteArray *in_instance, int64_t in_offset_arg, double in_value) {
		uint64_t size = in_instance->size();
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 4);
		uint8_t *w = in_instance->ptrw();
		encode_float(in_value, &w[in_offset_arg]);
	}
	static void func_PackedByteArray_encode_double(PackedByteArray *in_instance, int64_t in_offset_arg, double in_value) {
		uint64_t size = in_instance->size();
		RETURN_IF(in_offset_arg < 0 || in_offset_arg > int64_t(size) - 8);
		uint8_t *w = in_instance->ptrw();
		encode_double(in_value, &w[in_offset_arg]);
	}
	static int64_t func_PackedByteArray_encode_var(PackedByteArray *in_instance, int64_t in_offset_arg, const Variant &in_value, bool in_allow_objects) {
		uint64_t size = in_instance->size();
		RETURN_VALUE_IF(in_offset_arg < 0, -1);
		uint8_t *w = in_instance->ptrw();
		int len;
		Error err = encode_variant(in_value, nullptr, len, in_allow_objects);
		if (err != OK) {
			return -1;
		}
		if (uint64_t(in_offset_arg + len) > size) {
			return -1; // did not fit
		}
		encode_variant(in_value, w + in_offset_arg, len, in_allow_objects);

		return len;
	}

	static PackedByteArray func_PackedStringArray_to_byte_array(PackedStringArray *in_instance) {
		PackedByteArray bytes;
		for (int64_t i = 0; i < in_instance->size(); i++) {
			bytes.append_array(in_instance->get(i).to_utf8_buffer());
			bytes.append(0);
		}
		return bytes;
	}

	static void func_Callable_call(Variant *in_variant, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
		Callable *callable = &VariantInternalAccessor<Callable>::get(in_variant);
		callable->callp(in_args, in_argcount, out_ret, out_error_arg);
	}

	static void func_Callable_call_deferred(Variant *in_variant, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
		Callable *callable = &VariantInternalAccessor<Callable>::get(in_variant);
		callable->call_deferredp(in_args, in_argcount);
	}

	static void func_Callable_rpc(Variant *in_variant, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
		Callable *callable = &VariantInternalAccessor<Callable>::get(in_variant);
		callable->rpcp(0, in_args, in_argcount, out_error_arg);
	}

	static void func_Callable_rpc_id(Variant *in_variant, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
		if (in_argcount == 0) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
			out_error_arg.expected = 1;
		} else if (in_args[0]->get_type() != Variant::INT) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = 0;
			out_error_arg.expected = Variant::INT;
		} else {
			Callable *callable = &VariantInternalAccessor<Callable>::get(in_variant);
			callable->rpcp(*in_args[0], &in_args[1], in_argcount - 1, out_error_arg);
		}
	}

	static void func_Callable_bind(Variant *in_variant, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
		Callable *callable = &VariantInternalAccessor<Callable>::get(in_variant);
		out_ret = callable->bindp(in_args, in_argcount);
	}

	static int func_Callable_get_argument_count(Callable *in_callable) {
		return in_callable->get_argument_count();
	}

	static void func_Signal_emit(Variant *in_variant, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
		Signal *signal = &VariantInternalAccessor<Signal>::get(in_variant);
		signal->emit(in_args, in_argcount);
	}

	// Storage for constants added via add_variant_constant(). Once ClassDescriptor supports storing these directly, this can be removed and the variants constants can be stored in the ClassDescriptor instead. Integer constants and enums are already handled that way.
	static HashMap<StringName, Variant> *variant_constants;

	static void add_constant(int in_type_arg, const StringName &in_constant_name, int64_t in_constant_value) {
#ifdef DEBUG_ENABLED
		RETURN_IF(variant_constants[in_type_arg].has(in_constant_name));
#endif // DEBUG_ENABLED
		const_cast<ClassDescriptor &>(Variant::_get_class_descriptor_for_type(static_cast<Variant::Type>(in_type_arg))).bind_integer_constant(StringName(), in_constant_name, in_constant_value);
	}

	static void add_variant_constant(int in_type_arg, const StringName &in_constant_name, const Variant &in_constant_value) {
#ifdef DEBUG_ENABLED
		RETURN_IF(variant_constants[in_type_arg].has(in_constant_name));
		RETURN_IF(Variant::_get_class_descriptor_for_type(static_cast<Variant::Type>(in_type_arg)).members(true).has(in_constant_name));
#endif // DEBUG_ENABLED
		variant_constants[in_type_arg][in_constant_name] = in_constant_value;
	}

	static void add_enum_constant(int in_type_arg, const StringName &in_enum_type_name, const StringName &in_enumeration_name, int in_enum_value) {
#ifdef DEBUG_ENABLED
		RETURN_IF(variant_constants[in_type_arg].has(in_enumeration_name));
#endif // DEBUG_ENABLED
		const_cast<ClassDescriptor &>(Variant::_get_class_descriptor_for_type(static_cast<Variant::Type>(in_type_arg))).bind_integer_constant(in_enum_type_name, in_enumeration_name, in_enum_value);
	}
};

HashMap<StringName, Variant> *_VariantCall::variant_constants = nullptr;

struct VariantBuiltInMethodInfo {
	void (*call)(Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) = nullptr;
	Variant::Type (*get_argument_type)(int in_arg) = nullptr;
	Variant::PTRBuiltInMethod ptrcall = nullptr;
	Variant::ValidatedBuiltInMethod validated_call = nullptr;

	Vector<String> argument_names;
	Vector<Variant> default_arguments;

	int argument_count = 0;
	Variant::Type return_type = Variant::NIL;
	bool has_return_type = false;
	bool is_vararg = false;
	bool is_static = false;
	bool is_const = false;

	// A Variant-typed slot is typed NIL, which the editor needs to see as "any value".
	static PropertyInfo typed_slot(Variant::Type in_type_arg) {
		PropertyInfo slot;
		slot.type = in_type_arg;
		if (in_type_arg == Variant::NIL) {
			slot.usage |= PROPERTY_USAGE_NIL_IS_VARIANT;
		}
		return slot;
	}

	uint32_t method_flags() const {
		uint32_t flags = 0;
		flags |= is_const ? METHOD_FLAG_CONST : 0;
		flags |= is_vararg ? METHOD_FLAG_VARARG : 0;
		flags |= is_static ? METHOD_FLAG_STATIC : 0;
		return flags;
	}

	String argument_name(int in_index) const {
#ifdef DEBUG_ENABLED
		return argument_names[in_index];
#else
		return "arg" + itos(in_index + 1);
#endif // DEBUG_ENABLED
	}

	MethodInfo get_method_info(const StringName &in_name_arg) const {
		MethodInfo info;
		info.name = in_name_arg;
		info.flags |= method_flags();
		info.default_arguments = default_arguments;
		if (has_return_type) {
			info.return_val = typed_slot(return_type);
		}
		for (int i = 0; i < argument_count; i++) {
			PropertyInfo argument = typed_slot(get_argument_type(i));
			argument.name = argument_name(i);
			info.arguments.push_back(argument);
		}
		return info;
	}

	// The hash identifies the signature for extensions, so its inputs and their order are fixed.
	uint32_t get_hash() const {
		uint32_t hash = hash_murmur3_one_32(is_const);
		const auto mix = [&hash](uint32_t in_value) { hash = hash_murmur3_one_32(in_value, hash); };
		mix(is_static);
		mix(is_vararg);
		mix(has_return_type);
		if (has_return_type) {
			mix(return_type);
		}
		mix(argument_count);
		for (int i = 0; i < argument_count; i++) {
			mix(get_argument_type(i));
		}
		return hash_fmix32(hash);
	}
};

using BuiltinMethodMap = AHashMap<StringName, VariantBuiltInMethodInfo>;
static List<StringName> *builtin_method_names;
static BuiltinMethodMap *builtin_method_info;

// Names of overloaded functions cannot be template arguments directly. Passing one through these
// helpers picks the overload by its signature shape, the same way a function call would.
template <typename R, typename T, typename... P>
static constexpr auto vc_member(R (T::*in_method)(P...)) {
	return in_method;
}

template <typename R, typename T, typename... P>
static constexpr auto vc_member(R (T::*in_method)(P...) const) {
	return in_method;
}

template <typename R, typename... P>
static constexpr auto vc_free(R (*in_function)(P...)) {
	return in_function;
}

// A binding type wires one builtin method into the three ways it can be called (variant call,
// validated call and pointer call) and describes its signature. The wrapped function is a template
// argument, so every path reaches it directly.

template <auto Method>
struct MemberBinding {
	static void call(Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
		vc_method_call(Method, in_base, in_args, in_argcount, out_ret, in_defvals, out_error_arg);
	}

	static void validated_call(Variant *in_base, const Variant **in_args, int, Variant *out_ret) {
		vc_validated_call(Method, in_base, in_args, out_ret);
	}

	static void ptrcall(void *in_base, const void **in_args, void *out_ret, int) {
		vc_ptrcall(Method, in_base, in_args, out_ret);
	}

	static Variant::Type argument_type(int in_arg) {
		return vc_get_argument_type(Method, in_arg);
	}

	static Variant::Type base_type() {
		return vc_get_base_type(Method);
	}

	static void describe(VariantBuiltInMethodInfo &out_info) {
		out_info.argument_count = vc_get_argument_count(Method);
		out_info.return_type = vc_get_return_type(Method);
		out_info.has_return_type = vc_has_return_type(Method);
		out_info.is_const = vc_is_const(Method);
	}
};

// Calls a member of another type on a copy of the receiver converted to that type.
template <typename From, auto Method>
struct ConvertedBinding : MemberBinding<Method> {
	static void call(Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
		vc_convert_method_call<From>(Method, in_base, in_args, in_argcount, out_ret, in_defvals, out_error_arg);
	}

	static void validated_call(Variant *in_base, const Variant **in_args, int, Variant *out_ret) {
		vc_convert_validated_call<From>(Method, in_base, in_args, out_ret);
	}

	static void ptrcall(void *in_base, const void **in_args, void *out_ret, int) {
		vc_convert_ptrcall<From>(Method, in_base, in_args, out_ret);
	}

	static Variant::Type base_type() {
		return GetTypeInfo<From>::VARIANT_TYPE;
	}
};

template <typename Owner, auto Function>
struct StaticBinding {
	static void call(Variant *, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
		vc_static_method_call(Function, in_args, in_argcount, out_ret, in_defvals, out_error_arg);
	}

	static void validated_call(Variant *, const Variant **in_args, int, Variant *out_ret) {
		vc_validated_static_call(Function, in_args, out_ret);
	}

	static void ptrcall(void *, const void **in_args, void *out_ret, int) {
		vc_static_ptrcall(Function, in_args, out_ret);
	}

	static Variant::Type argument_type(int in_arg) {
		return vc_get_argument_type_static(Function, in_arg);
	}

	static Variant::Type base_type() {
		return GetTypeInfo<Owner>::VARIANT_TYPE;
	}

	static void describe(VariantBuiltInMethodInfo &out_info) {
		out_info.argument_count = vc_get_argument_count_static(Function);
		out_info.return_type = vc_get_return_type(Function);
		out_info.has_return_type = vc_has_return_type_static(Function);
		out_info.is_static = true;
	}
};

// A free function that takes a pointer to the receiver as its first parameter.
template <typename Owner, auto Function, bool IsConst>
struct FunctionBinding {
	static void call(Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_defvals, Callable::CallError &out_error_arg) {
		vc_method_call_static(Function, in_base, in_args, in_argcount, out_ret, in_defvals, out_error_arg);
	}

	static void validated_call(Variant *in_base, const Variant **in_args, int, Variant *out_ret) {
		vc_validated_call_static(Function, in_base, in_args, out_ret);
	}

	static void ptrcall(void *in_base, const void **in_args, void *out_ret, int) {
		vc_ptrcall(Function, in_base, in_args, out_ret);
	}

	static Variant::Type argument_type(int in_arg) {
		return vc_get_argument_type(Function, in_arg);
	}

	static Variant::Type base_type() {
		return GetTypeInfo<Owner>::VARIANT_TYPE;
	}

	static void describe(VariantBuiltInMethodInfo &out_info) {
		out_info.argument_count = vc_get_argument_count(Function);
		out_info.return_type = vc_get_return_type(Function);
		out_info.has_return_type = vc_has_return_type_static(Function);
		out_info.is_const = IsConst;
	}
};

// A variadic function gets its arguments as a variant array, so a pointer call first boxes them.
template <typename Owner, typename Function>
static Variant vc_vararg_ptrcall(Function in_function, void *in_base, const void **in_args, int in_argcount) {
	LocalVector<Variant> boxed;
	LocalVector<const Variant *> boxed_ptrs;
	boxed.resize(in_argcount);
	boxed_ptrs.resize(in_argcount);
	for (int i = 0; i < in_argcount; i++) {
		boxed[i] = PtrToArg<Variant>::convert(in_args[i]);
		boxed_ptrs[i] = &boxed[i];
	}
	Variant receiver = PtrToArg<Owner>::convert(in_base);
	Variant result;
	Callable::CallError error;
	in_function(&receiver, boxed_ptrs.ptr(), in_argcount, result, error);
	return result;
}

template <typename Function>
static void vc_vararg_validated(Function in_function, Variant *in_base, const Variant **in_args, int in_argcount, Variant *out_ret) {
	Callable::CallError error;
	in_function(in_base, in_args, in_argcount, *out_ret, error);
}

// A variadic method with no named arguments.
template <typename Owner, auto Function, bool HasReturn, typename Return>
struct VarargBinding {
	static void call(Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &, Callable::CallError &out_error_arg) {
		Function(in_base, in_args, in_argcount, out_ret, out_error_arg);
	}

	static void validated_call(Variant *in_base, const Variant **in_args, int in_argcount, Variant *out_ret) {
		vc_vararg_validated(Function, in_base, in_args, in_argcount, out_ret);
	}

	static void ptrcall(void *in_base, const void **in_args, void *out_ret, int in_argcount) {
		Variant result = vc_vararg_ptrcall<Owner>(Function, in_base, in_args, in_argcount);
		if (HasReturn) {
			PtrToArg<Return>::encode(result, out_ret);
		}
	}

	static Variant::Type argument_type(int) {
		return Variant::NIL;
	}

	static Variant::Type base_type() {
		return GetTypeInfo<Owner>::VARIANT_TYPE;
	}

	static void describe(VariantBuiltInMethodInfo &out_info) {
		out_info.argument_count = 0;
		out_info.return_type = GetTypeInfo<Return>::VARIANT_TYPE;
		out_info.has_return_type = HasReturn;
		out_info.is_const = true;
		out_info.is_vararg = true;
	}
};

// A variadic method that also names one leading argument of a fixed type.
template <typename Owner, auto Function, Variant::Type LeadingType>
struct VarargLeadingBinding {
	static void call(Variant *in_base, const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &, Callable::CallError &out_error_arg) {
		Function(in_base, in_args, in_argcount, out_ret, out_error_arg);
	}

	static void validated_call(Variant *in_base, const Variant **in_args, int in_argcount, Variant *out_ret) {
		vc_vararg_validated(Function, in_base, in_args, in_argcount, out_ret);
	}

	static void ptrcall(void *in_base, const void **in_args, void *, int in_argcount) {
		vc_vararg_ptrcall<Owner>(Function, in_base, in_args, in_argcount);
	}

	static Variant::Type argument_type(int) {
		return LeadingType;
	}

	static Variant::Type base_type() {
		return GetTypeInfo<Owner>::VARIANT_TYPE;
	}

	static void describe(VariantBuiltInMethodInfo &out_info) {
		out_info.argument_count = 1;
		out_info.return_type = Variant::NIL;
		out_info.has_return_type = false;
		out_info.is_const = true;
		out_info.is_vararg = true;
	}
};

template <typename Binding>
static void register_builtin_method(const StringName &in_name, const Vector<String> &in_argnames, const Vector<Variant> &in_def_args) {
	const Variant::Type base = Binding::base_type();
	RETURN_IF(builtin_method_info[base].has(in_name));

	VariantBuiltInMethodInfo info;
	info.call = Binding::call;
	info.validated_call = Binding::validated_call;
	info.ptrcall = Binding::ptrcall;
	info.get_argument_type = Binding::argument_type;
	info.default_arguments = in_def_args;
	info.argument_names = in_argnames;
	Binding::describe(info);

#ifdef DEBUG_ENABLED
	if (!info.is_vararg && info.argument_count != info.argument_names.size()) {
		return;
	}
#endif // DEBUG_ENABLED

	builtin_method_info[base].insert(in_name, info);
	builtin_method_names[base].push_back(in_name);
}

// An object receiver can take a call only while it is alive. With a debugger attached, an id that no
// longer resolves means the object was freed behind the variant's back.
static bool object_can_take_call(const Object *in_object, const ObjectID &in_id) {
	if (!in_object) {
		return false;
	}
#ifdef DEBUG_ENABLED
	if (EngineDebugger::is_active() && !in_id.is_ref_counted() && ObjectRegistry::get_instance(in_id) == nullptr) {
		return false;
	}
#endif // DEBUG_ENABLED
	return true;
}

void Variant::callp(const StringName &in_method, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
	if (type == Variant::OBJECT) {
		if (!object_can_take_call(_get_obj().obj, _get_obj().id)) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL;
			return;
		}
		out_ret = _get_obj().obj->callp(in_method, in_args, in_argcount, out_error_arg);
		return;
	}

	out_error_arg.error = Callable::CallError::CALL_OK;
	const VariantBuiltInMethodInfo *info = builtin_method_info[type].getptr(in_method);
	if (!info) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		return;
	}
	info->call(this, in_args, in_argcount, out_ret, info->default_arguments, out_error_arg);
}

void Variant::call_const(const StringName &in_method, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
	if (type == Variant::OBJECT) {
		if (!object_can_take_call(_get_obj().obj, _get_obj().id)) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL;
			return;
		}
		out_ret = _get_obj().obj->call_const(in_method, in_args, in_argcount, out_error_arg);
		return;
	}

	out_error_arg.error = Callable::CallError::CALL_OK;
	const VariantBuiltInMethodInfo *info = builtin_method_info[type].getptr(in_method);
	if (!info) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		return;
	}
	if (!info->is_const) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_METHOD_NOT_CONST;
		return;
	}
	info->call(this, in_args, in_argcount, out_ret, info->default_arguments, out_error_arg);
}

void Variant::call_static(Variant::Type in_type_arg, const StringName &in_method, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
	out_error_arg.error = Callable::CallError::CALL_OK;
	const VariantBuiltInMethodInfo *info = builtin_method_info[in_type_arg].getptr(in_method);
	if (!info) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		return;
	}
	if (!info->is_static) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL;
		return;
	}
	info->call(nullptr, in_args, in_argcount, out_ret, info->default_arguments, out_error_arg);
}

bool Variant::has_method(const StringName &in_method) const {
	if (type == OBJECT) {
		const Object *obj = get_validated_object();
		return obj && obj->has_method(in_method);
	}
	return builtin_method_info[type].has(in_method);
}

bool Variant::has_builtin_method(Variant::Type in_type_arg, const StringName &in_method) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, false);
	return builtin_method_info[in_type_arg].has(in_method);
}

// Looks a method up and reads one field of it. An unknown type or method is reported and gives
// the fallback.
template <typename Result, typename Reader>
static Result read_builtin_method(Variant::Type in_type_arg, const StringName &in_method, Result in_fallback, Reader in_read) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, in_fallback);
	const VariantBuiltInMethodInfo *method = builtin_method_info[in_type_arg].getptr(in_method);
	RETURN_VALUE_IF_NULL(method, in_fallback);
	return in_read(*method);
}

Variant::ValidatedBuiltInMethod Variant::get_validated_builtin_method(Variant::Type in_type_arg, const StringName &in_method) {
	return read_builtin_method<ValidatedBuiltInMethod>(in_type_arg, in_method, nullptr, [](const VariantBuiltInMethodInfo &m) { return m.validated_call; });
}

Variant::PTRBuiltInMethod Variant::get_ptr_builtin_method(Variant::Type in_type_arg, const StringName &in_method) {
	return read_builtin_method<PTRBuiltInMethod>(in_type_arg, in_method, nullptr, [](const VariantBuiltInMethodInfo &m) { return m.ptrcall; });
}

Variant::PTRBuiltInMethod Variant::get_ptr_builtin_method_by_hash(Variant::Type in_type_arg, const StringName &in_method, uint32_t in_hash) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, nullptr);
	const VariantBuiltInMethodInfo *method = builtin_method_info[in_type_arg].getptr(in_method);
	return method && method->get_hash() == in_hash ? method->ptrcall : nullptr;
}

MethodInfo Variant::get_builtin_method_info(Variant::Type in_type_arg, const StringName &in_method) {
	return read_builtin_method(in_type_arg, in_method, MethodInfo(), [&](const VariantBuiltInMethodInfo &m) { return m.get_method_info(in_method); });
}

int Variant::get_builtin_method_argument_count(Variant::Type in_type_arg, const StringName &in_method) {
	return read_builtin_method(in_type_arg, in_method, 0, [](const VariantBuiltInMethodInfo &m) { return m.argument_count; });
}

Variant::Type Variant::get_builtin_method_argument_type(Variant::Type in_type_arg, const StringName &in_method, int in_argument) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, Variant::NIL);
	const VariantBuiltInMethodInfo *method = builtin_method_info[in_type_arg].getptr(in_method);
	RETURN_VALUE_IF_NULL(method, Variant::NIL);
	RETURN_VALUE_IF_BAD_INDEX(in_argument, method->argument_count, Variant::NIL);
	return method->get_argument_type(in_argument);
}

String Variant::get_builtin_method_argument_name(Variant::Type in_type_arg, const StringName &in_method, int in_argument) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, String());
	const VariantBuiltInMethodInfo *method = builtin_method_info[in_type_arg].getptr(in_method);
	RETURN_VALUE_IF_NULL(method, String());
#ifdef DEBUG_ENABLED
	RETURN_VALUE_IF_BAD_INDEX(in_argument, method->argument_count, String());
	return method->argument_names[in_argument];
#else
	return "arg" + itos(in_argument + 1);
#endif // DEBUG_ENABLED
}

Vector<Variant> Variant::get_builtin_method_default_arguments(Variant::Type in_type_arg, const StringName &in_method) {
	return read_builtin_method(in_type_arg, in_method, Vector<Variant>(), [](const VariantBuiltInMethodInfo &m) { return m.default_arguments; });
}

bool Variant::has_builtin_method_return_value(Variant::Type in_type_arg, const StringName &in_method) {
	return read_builtin_method(in_type_arg, in_method, false, [](const VariantBuiltInMethodInfo &m) { return m.has_return_type; });
}

void Variant::get_builtin_method_list(Variant::Type in_type_arg, List<StringName> *in_list_arg) {
	RETURN_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX);
	for (const StringName &name : builtin_method_names[in_type_arg]) {
		in_list_arg->push_back(name);
	}
}

int Variant::get_builtin_method_count(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, -1);
	return builtin_method_names[in_type_arg].size();
}

Variant::Type Variant::get_builtin_method_return_type(Variant::Type in_type_arg, const StringName &in_method) {
	return read_builtin_method(in_type_arg, in_method, Variant::NIL, [](const VariantBuiltInMethodInfo &m) { return m.return_type; });
}

bool Variant::is_builtin_method_const(Variant::Type in_type_arg, const StringName &in_method) {
	return read_builtin_method(in_type_arg, in_method, false, [](const VariantBuiltInMethodInfo &m) { return m.is_const; });
}

bool Variant::is_builtin_method_static(Variant::Type in_type_arg, const StringName &in_method) {
	return read_builtin_method(in_type_arg, in_method, false, [](const VariantBuiltInMethodInfo &m) { return m.is_static; });
}

bool Variant::is_builtin_method_vararg(Variant::Type in_type_arg, const StringName &in_method) {
	return read_builtin_method(in_type_arg, in_method, false, [](const VariantBuiltInMethodInfo &m) { return m.is_vararg; });
}

uint32_t Variant::get_builtin_method_hash(Variant::Type in_type_arg, const StringName &in_method) {
	return read_builtin_method(in_type_arg, in_method, uint32_t(0), [](const VariantBuiltInMethodInfo &m) { return m.get_hash(); });
}

void Variant::get_method_list(List<MethodInfo> *in_list_arg) const {
	if (type == OBJECT) {
		Object *obj = get_validated_object();
		if (obj) {
			obj->get_method_list(in_list_arg);
		}
		return;
	}
	for (const StringName &name : builtin_method_names[type]) {
		const VariantBuiltInMethodInfo *method = builtin_method_info[type].getptr(name);
		CONTINUE_IF(!method);
		in_list_arg->push_back(method->get_method_info(name));
	}
}

// A constant that is not part of an enum. Enum members share the table but are listed separately.
static bool is_plain_integer_constant(const ClassDescriptor::Member *in_member) {
	return in_member && in_member->type == ClassDescriptor::Member::Type::INTEGER_CONSTANT && !in_member->payload.integer_constant.enum_info;
}

static const ClassDescriptor::Member *find_enum_member(const ClassDescriptor &in_descriptor, const StringName &in_enum_name) {
	const ClassDescriptor::Member *member = in_descriptor.members().getptr(in_enum_name);
	return member && member->type == ClassDescriptor::Member::Type::ENUM ? member : nullptr;
}

void Variant::get_constants_for_type(Variant::Type in_type_arg, List<StringName> *in_constants) {
	RETURN_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX);

	for (const KeyValue<StringName, ClassDescriptor::Member> &entry : _get_class_descriptor_for_type(in_type_arg).members()) {
		if (is_plain_integer_constant(&entry.value)) {
			in_constants->push_back(entry.key);
		}
	}
	for (const KeyValue<StringName, Variant> &entry : _VariantCall::variant_constants[in_type_arg]) {
		in_constants->push_back(entry.key);
	}
}

int Variant::get_constants_count_for_type(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, -1);

	List<StringName> constants;
	get_constants_for_type(in_type_arg, &constants);
	return constants.size();
}

bool Variant::has_constant(Variant::Type in_type_arg, const StringName &in_value) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, false);
	const ClassDescriptor::Member *member = _get_class_descriptor_for_type(in_type_arg).members().getptr(in_value);
	return is_plain_integer_constant(member) || _VariantCall::variant_constants[in_type_arg].has(in_value);
}

Variant Variant::get_constant_value(Variant::Type in_type_arg, const StringName &in_value, bool *out_valid) {
	if (out_valid) {
		*out_valid = false;
	}
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, 0);

	const ClassDescriptor::Member *member = _get_class_descriptor_for_type(in_type_arg).members().getptr(in_value);
	if (is_plain_integer_constant(member)) {
		if (out_valid) {
			*out_valid = true;
		}
		return member->payload.integer_constant.value;
	}

	HashMap<StringName, Variant>::Iterator found = _VariantCall::variant_constants[in_type_arg].find(in_value);
	if (!found) {
		return -1;
	}
	if (out_valid) {
		*out_valid = true;
	}
	return found->value;
}

void Variant::get_enums_for_type(Variant::Type in_type_arg, List<StringName> *in_enums) {
	RETURN_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX);
	for (const KeyValue<StringName, ClassDescriptor::Member> &entry : _get_class_descriptor_for_type(in_type_arg).members()) {
		if (entry.value.type == ClassDescriptor::Member::Type::ENUM) {
			in_enums->push_back(entry.key);
		}
	}
}

void Variant::get_enumerations_for_enum(Variant::Type in_type_arg, const StringName &in_enum_name, List<StringName> *in_enumerations) {
	RETURN_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX);
	const ClassDescriptor::Member *member = find_enum_member(_get_class_descriptor_for_type(in_type_arg), in_enum_name);
	if (!member) {
		return;
	}
	for (const KeyValue<StringName, int64_t> &value : member->payload.enum_info->values) {
		in_enumerations->push_back(value.key);
	}
}

int Variant::get_enum_value(Variant::Type in_type_arg, const StringName &in_enum_name, const StringName &in_enumeration, bool *out_valid) {
	if (out_valid) {
		*out_valid = false;
	}
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, -1);

	const ClassDescriptor::Member *member = find_enum_member(_get_class_descriptor_for_type(in_type_arg), in_enum_name);
	const int64_t *value = member ? member->payload.enum_info->values.getptr(in_enumeration) : nullptr;
	if (!value) {
		return -1;
	}
	if (out_valid) {
		*out_valid = true;
	}
	return *value;
}

bool Variant::has_enum(Variant::Type in_type_arg, const StringName &in_enum_name) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, false);
	return find_enum_member(_get_class_descriptor_for_type(in_type_arg), in_enum_name) != nullptr;
}

StringName Variant::get_enum_for_enumeration(Variant::Type in_type_arg, const StringName &in_enumeration) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, StringName());
	const ClassDescriptor::EnumInfo *enum_info = _get_class_descriptor_for_type(in_type_arg).get_integer_constant_enum(in_enumeration, false);
	return enum_info ? enum_info->name : StringName();
}

// Registration helpers. m_names and m_defaults are parenthesised lists, for example
// ("from", "len") and (-1). Argument names are only kept in debug builds. A release build reports
// arg1, arg2, ... instead.
#ifdef DEBUG_ENABLED
#define VC_ARG_NAMES(m_names) sarray m_names
#else
#define VC_ARG_NAMES(m_names) sarray()
#endif // DEBUG_ENABLED

// The binding is the variadic tail so that its own template commas pass through.
#define VC_REGISTER(m_name, m_names, m_defaults, ...) \
	register_builtin_method<__VA_ARGS__>(#m_name, VC_ARG_NAMES(m_names), varray m_defaults)

#define bind_method(m_type, m_method, m_names, m_defaults) \
	VC_REGISTER(m_method, m_names, m_defaults, MemberBinding<vc_member(&m_type::m_method)>)

#define bind_methodv(m_type, m_name, m_method, m_names, m_defaults) \
	VC_REGISTER(m_name, m_names, m_defaults, MemberBinding<vc_member(m_method)>)

#define bind_convert_method(m_type_from, m_type_to, m_method, m_names, m_defaults) \
	VC_REGISTER(m_method, m_names, m_defaults, ConvertedBinding<m_type_from, vc_member(&m_type_to::m_method)>)

#define bind_convert_methodv(m_type_from, m_type_to, m_name, m_method, m_names, m_defaults) \
	VC_REGISTER(m_name, m_names, m_defaults, ConvertedBinding<m_type_from, vc_member(m_method)>)

#define bind_static_method(m_type, m_method, m_names, m_defaults) \
	VC_REGISTER(m_method, m_names, m_defaults, StaticBinding<m_type, vc_free(m_type::m_method)>)

#define bind_static_methodv(m_type, m_name, m_method, m_names, m_defaults) \
	VC_REGISTER(m_name, m_names, m_defaults, StaticBinding<m_type, vc_free(m_method)>)

#define bind_function(m_type, m_name, m_function, m_names, m_defaults) \
	VC_REGISTER(m_name, m_names, m_defaults, FunctionBinding<m_type, m_function, true>)

#define bind_functionnc(m_type, m_name, m_function, m_names, m_defaults) \
	VC_REGISTER(m_name, m_names, m_defaults, FunctionBinding<m_type, m_function, false>)

#define bind_string_method(m_method, m_names, m_defaults) \
	bind_method(String, m_method, m_names, m_defaults); \
	bind_convert_method(StringName, String, m_method, m_names, m_defaults)

#define bind_string_methodv(m_name, m_method, m_names, m_defaults) \
	bind_methodv(String, m_name, m_method, m_names, m_defaults); \
	bind_convert_methodv(StringName, String, m_name, m_method, m_names, m_defaults)

// Variadic methods take their arguments as an array, so they carry no argument names.
#define bind_vararg(m_type, m_name, m_function) \
	register_builtin_method<VarargBinding<m_type, m_function, false, Variant>>(#m_name, sarray(), Vector<Variant>())

#define bind_vararg_returning(m_type, m_name, m_return, m_function) \
	register_builtin_method<VarargBinding<m_type, m_function, true, m_return>>(#m_name, sarray(), Vector<Variant>())

#define bind_vararg_leading(m_type, m_name, m_arg_type, m_arg_name, m_function) \
	register_builtin_method<VarargLeadingBinding<m_type, m_function, m_arg_type>>(#m_name, sarray(m_arg_name), Vector<Variant>())

static void _register_variant_builtin_methods_string() {
	_VariantCall::variant_constants = heap_new_array_of<HashMap<StringName, Variant>>(Variant::VARIANT_MAX);
	builtin_method_info = heap_new_array(BuiltinMethodMap, Variant::VARIANT_MAX);
	builtin_method_names = heap_new_array(List<StringName>, Variant::VARIANT_MAX);

	/* String */

	bind_string_method(casecmp_to, ("to"), ());
	bind_string_method(nocasecmp_to, ("to"), ());
	bind_string_method(naturalcasecmp_to, ("to"), ());
	bind_string_method(naturalnocasecmp_to, ("to"), ());
	bind_string_method(filecasecmp_to, ("to"), ());
	bind_string_method(filenocasecmp_to, ("to"), ());
	bind_string_method(length, (), ());
	bind_string_method(substr, ("from", "len"), (-1));
	bind_string_methodv(get_slice, static_cast<String (String::*)(const String &, int) const>(&String::get_slice), ("delimiter", "slice"), ());
	bind_string_method(get_slicec, ("delimiter", "slice"), ());
	bind_string_methodv(get_slice_count, static_cast<int (String::*)(const String &) const>(&String::get_slice_count), ("delimiter"), ());
	bind_string_methodv(find, static_cast<int (String::*)(const String &, int) const>(&String::find), ("what", "from"), (0));
	bind_string_methodv(findn, static_cast<int (String::*)(const String &, int) const>(&String::findn), ("what", "from"), (0));
	bind_string_methodv(count, static_cast<int (String::*)(const String &, int, int) const>(&String::count), ("what", "from", "to"), (0, 0));
	bind_string_methodv(countn, static_cast<int (String::*)(const String &, int, int) const>(&String::countn), ("what", "from", "to"), (0, 0));
	bind_string_methodv(rfind, static_cast<int (String::*)(const String &, int) const>(&String::rfind), ("what", "from"), (-1));
	bind_string_methodv(rfindn, static_cast<int (String::*)(const String &, int) const>(&String::rfindn), ("what", "from"), (-1));
	bind_string_method(match, ("expr"), ());
	bind_string_method(matchn, ("expr"), ());
	bind_string_methodv(begins_with, static_cast<bool (String::*)(const String &) const>(&String::begins_with), ("text"), ());
	bind_string_methodv(ends_with, static_cast<bool (String::*)(const String &) const>(&String::ends_with), ("text"), ());
	bind_string_method(is_subsequence_of, ("text"), ());
	bind_string_method(is_subsequence_ofn, ("text"), ());
	bind_string_method(bigrams, (), ());
	bind_string_method(similarity, ("text"), ());

	bind_string_method(format, ("values", "placeholder"), ("{_}"));
	bind_string_methodv(replace, static_cast<String (String::*)(const String &, const String &) const>(&String::replace), ("what", "forwhat"), ());
	bind_string_methodv(replacen, static_cast<String (String::*)(const String &, const String &) const>(&String::replacen), ("what", "forwhat"), ());
	bind_string_method(replace_char, ("key", "with"), ());
	bind_string_methodv(replace_chars, static_cast<String (String::*)(const String &, char32_t) const>(&String::replace_chars), ("keys", "with"), ());
	bind_string_method(remove_char, ("what"), ());
	bind_string_methodv(remove_chars, static_cast<String (String::*)(const String &) const>(&String::remove_chars), ("chars"), ());
	bind_string_method(repeat, ("count"), ());
	bind_string_method(reverse, (), ());
	bind_string_method(insert, ("position", "what"), ());
	bind_string_method(erase, ("position", "chars"), (1));
	bind_string_method(capitalize, (), ());
	bind_string_method(to_camel_case, (), ());
	bind_string_method(to_pascal_case, (), ());
	bind_string_method(to_snake_case, (), ());
	bind_string_method(to_kebab_case, (), ());
	bind_string_methodv(split, static_cast<Vector<String> (String::*)(const String &, bool, int) const>(&String::split), ("delimiter", "allow_empty", "maxsplit"), ("", true, 0));
	bind_string_methodv(rsplit, static_cast<Vector<String> (String::*)(const String &, bool, int) const>(&String::rsplit), ("delimiter", "allow_empty", "maxsplit"), ("", true, 0));
	bind_string_method(split_floats, ("delimiter", "allow_empty"), (true));
	bind_string_method(join, ("parts"), ());

	bind_string_method(to_upper, (), ());
	bind_string_method(to_lower, (), ());

	bind_string_method(left, ("length"), ());
	bind_string_method(right, ("length"), ());

	bind_string_method(strip_edges, ("left", "right"), (true, true));
	bind_string_method(strip_escapes, (), ());
	bind_string_method(lstrip, ("chars"), ());
	bind_string_method(rstrip, ("chars"), ());
	bind_string_method(get_extension, (), ());
	bind_string_method(get_basename, (), ());
	bind_string_method(path_join, ("path"), ());
	bind_string_method(unicode_at, ("at"), ());
	bind_string_method(indent, ("prefix"), ());
	bind_string_method(dedent, (), ());
	bind_method(String, hash, (), ());
	bind_string_method(md5_text, (), ());
	bind_string_method(sha1_text, (), ());
	bind_string_method(sha256_text, (), ());
	bind_string_method(md5_buffer, (), ());
	bind_string_method(sha1_buffer, (), ());
	bind_string_method(sha256_buffer, (), ());
	bind_string_method(is_empty, (), ());
	bind_string_methodv(contains, static_cast<bool (String::*)(const String &) const>(&String::contains), ("what"), ());
	bind_string_methodv(containsn, static_cast<bool (String::*)(const String &) const>(&String::containsn), ("what"), ());

	bind_string_method(is_absolute_path, (), ());
	bind_string_method(is_relative_path, (), ());
	bind_string_method(simplify_path, (), ());
	bind_string_method(get_base_dir, (), ());
	bind_string_method(get_file, (), ());
	bind_string_method(xml_escape, ("escape_quotes"), (false));
	bind_string_method(xml_unescape, (), ());
	bind_string_method(uri_encode, (), ());
	bind_string_method(uri_decode, (), ());
	bind_string_method(uri_file_decode, (), ());
	bind_string_method(c_escape, (), ());
	bind_string_method(c_unescape, (), ());
	bind_string_method(json_escape, (), ());

	bind_string_method(validate_node_name, (), ());
	bind_string_method(validate_filename, (), ());

	bind_string_method(is_valid_ascii_identifier, (), ());
	bind_string_method(is_valid_unicode_identifier, (), ());
	bind_string_method(is_valid_int, (), ());
	bind_string_method(is_valid_float, (), ());
	bind_string_method(is_valid_hex_number, ("with_prefix"), (false));
	bind_string_method(is_valid_html_color, (), ());
	bind_string_method(is_valid_ip_address, (), ());
	bind_string_method(is_valid_filename, (), ());

	bind_string_method(to_int, (), ());
	bind_string_method(to_float, (), ());
	bind_string_method(hex_to_int, (), ());
	bind_string_method(bin_to_int, (), ());

	bind_string_method(lpad, ("min_length", "character"), (" "));
	bind_string_method(rpad, ("min_length", "character"), (" "));
	bind_string_method(pad_decimals, ("digits"), ());
	bind_string_method(pad_zeros, ("digits"), ());
	bind_string_methodv(trim_prefix, static_cast<String (String::*)(const String &) const>(&String::trim_prefix), ("prefix"), ());
	bind_string_methodv(trim_suffix, static_cast<String (String::*)(const String &) const>(&String::trim_suffix), ("suffix"), ());

	bind_string_method(to_ascii_buffer, (), ());
	bind_string_method(to_utf8_buffer, (), ());
	bind_string_method(to_utf16_buffer, (), ());
	bind_string_method(to_utf32_buffer, (), ());
	bind_string_method(to_wchar_buffer, (), ());
	bind_string_method(to_multibyte_char_buffer, ("encoding"), (String()));
	bind_string_method(hex_decode, (), ());

	bind_static_methodv(String, num_scientific, static_cast<String (*)(double)>(&String::num_scientific), ("number"), ());
	bind_static_method(String, num, ("number", "decimals"), (-1));
	bind_static_method(String, num_int64, ("number", "base", "capitalize_hex"), (10, false));
	bind_static_method(String, num_uint64, ("number", "base", "capitalize_hex"), (10, false));
	bind_static_method(String, chr, ("code"), ());
	bind_static_method(String, humanize_size, ("size"), ());

	/* StringName */

	bind_method(StringName, hash, (), ());
}

static void _register_variant_builtin_methods_math() {
	/* Vector2 */

	bind_method(Vector2, angle, (), ());
	bind_method(Vector2, angle_to, ("to"), ());
	bind_method(Vector2, angle_to_point, ("to"), ());
	bind_method(Vector2, direction_to, ("to"), ());
	bind_method(Vector2, distance_to, ("to"), ());
	bind_method(Vector2, distance_squared_to, ("to"), ());
	bind_method(Vector2, length, (), ());
	bind_method(Vector2, length_squared, (), ());
	bind_method(Vector2, limit_length, ("length"), (1.0));
	bind_method(Vector2, normalized, (), ());
	bind_method(Vector2, is_normalized, (), ());
	bind_method(Vector2, is_equal_approx, ("to"), ());
	bind_method(Vector2, is_zero_approx, (), ());
	bind_method(Vector2, is_finite, (), ());
	bind_method(Vector2, inverse, (), ());
	bind_method(Vector2, posmod, ("mod"), ());
	bind_method(Vector2, posmodv, ("modv"), ());
	bind_method(Vector2, project, ("b"), ());
	bind_method(Vector2, lerp, ("to", "weight"), ());
	bind_method(Vector2, slerp, ("to", "weight"), ());
	bind_method(Vector2, cubic_interpolate, ("b", "pre_a", "post_b", "weight"), ());
	bind_method(Vector2, cubic_interpolate_in_time, ("b", "pre_a", "post_b", "weight", "b_t", "pre_a_t", "post_b_t"), ());
	bind_method(Vector2, bezier_interpolate, ("control_1", "control_2", "end", "t"), ());
	bind_method(Vector2, bezier_derivative, ("control_1", "control_2", "end", "t"), ());
	bind_method(Vector2, max_axis_index, (), ());
	bind_method(Vector2, min_axis_index, (), ());
	bind_method(Vector2, move_toward, ("to", "delta"), ());
	bind_method(Vector2, rotated, ("angle"), ());
	bind_method(Vector2, orthogonal, (), ());
	bind_method(Vector2, floor, (), ());
	bind_method(Vector2, ceil, (), ());
	bind_method(Vector2, round, (), ());
	bind_method(Vector2, aspect, (), ());
	bind_method(Vector2, dot, ("with"), ());
	bind_method(Vector2, slide, ("n"), ());
	bind_method(Vector2, bounce, ("n"), ());
	bind_method(Vector2, reflect, ("line"), ());
	bind_method(Vector2, cross, ("with"), ());
	bind_method(Vector2, abs, (), ());
	bind_method(Vector2, sign, (), ());
	bind_method(Vector2, clamp, ("min", "max"), ());
	bind_method(Vector2, clampf, ("min", "max"), ());
	bind_method(Vector2, snapped, ("step"), ());
	bind_method(Vector2, snappedf, ("step"), ());
	bind_method(Vector2, min, ("with"), ());
	bind_method(Vector2, minf, ("with"), ());
	bind_method(Vector2, max, ("with"), ());
	bind_method(Vector2, maxf, ("with"), ());

	bind_static_method(Vector2, from_angle, ("angle"), ());

	/* Vector2i */

	bind_method(Vector2i, aspect, (), ());
	bind_method(Vector2i, max_axis_index, (), ());
	bind_method(Vector2i, min_axis_index, (), ());
	bind_method(Vector2i, distance_to, ("to"), ());
	bind_method(Vector2i, distance_squared_to, ("to"), ());
	bind_method(Vector2i, length, (), ());
	bind_method(Vector2i, length_squared, (), ());
	bind_method(Vector2i, sign, (), ());
	bind_method(Vector2i, abs, (), ());
	bind_method(Vector2i, clamp, ("min", "max"), ());
	bind_method(Vector2i, clampi, ("min", "max"), ());
	bind_method(Vector2i, snapped, ("step"), ());
	bind_method(Vector2i, snappedi, ("step"), ());
	bind_method(Vector2i, min, ("with"), ());
	bind_method(Vector2i, mini, ("with"), ());
	bind_method(Vector2i, max, ("with"), ());
	bind_method(Vector2i, maxi, ("with"), ());

	/* Rect2 */

	bind_method(Rect2, get_center, (), ());
	bind_method(Rect2, get_area, (), ());
	bind_method(Rect2, has_area, (), ());
	bind_method(Rect2, has_point, ("point"), ());
	bind_method(Rect2, is_equal_approx, ("rect"), ());
	bind_method(Rect2, is_finite, (), ());
	bind_method(Rect2, intersects, ("b", "include_borders"), (false));
	bind_method(Rect2, encloses, ("b"), ());
	bind_method(Rect2, intersection, ("b"), ());
	bind_method(Rect2, merge, ("b"), ());
	bind_method(Rect2, expand, ("to"), ());
	bind_method(Rect2, get_support, ("direction"), ());
	bind_method(Rect2, grow, ("amount"), ());
	bind_methodv(Rect2, grow_side, &Rect2::grow_side_bind, ("side", "amount"), ());
	bind_method(Rect2, grow_individual, ("left", "top", "right", "bottom"), ());
	bind_method(Rect2, abs, (), ());

	/* Rect2i */

	bind_method(Rect2i, get_center, (), ());
	bind_method(Rect2i, get_area, (), ());
	bind_method(Rect2i, has_area, (), ());
	bind_method(Rect2i, has_point, ("point"), ());
	bind_method(Rect2i, intersects, ("b"), ());
	bind_method(Rect2i, encloses, ("b"), ());
	bind_method(Rect2i, intersection, ("b"), ());
	bind_method(Rect2i, merge, ("b"), ());
	bind_method(Rect2i, expand, ("to"), ());
	bind_method(Rect2i, grow, ("amount"), ());
	bind_methodv(Rect2i, grow_side, &Rect2i::grow_side_bind, ("side", "amount"), ());
	bind_method(Rect2i, grow_individual, ("left", "top", "right", "bottom"), ());
	bind_method(Rect2i, abs, (), ());

	/* Vector3 */

	bind_method(Vector3, min_axis_index, (), ());
	bind_method(Vector3, max_axis_index, (), ());
	bind_method(Vector3, angle_to, ("to"), ());
	bind_method(Vector3, signed_angle_to, ("to", "axis"), ());
	bind_method(Vector3, direction_to, ("to"), ());
	bind_method(Vector3, distance_to, ("to"), ());
	bind_method(Vector3, distance_squared_to, ("to"), ());
	bind_method(Vector3, length, (), ());
	bind_method(Vector3, length_squared, (), ());
	bind_method(Vector3, limit_length, ("length"), (1.0));
	bind_method(Vector3, normalized, (), ());
	bind_method(Vector3, is_normalized, (), ());
	bind_method(Vector3, is_equal_approx, ("to"), ());
	bind_method(Vector3, is_zero_approx, (), ());
	bind_method(Vector3, is_finite, (), ());
	bind_method(Vector3, inverse, (), ());
	bind_method(Vector3, clamp, ("min", "max"), ());
	bind_method(Vector3, clampf, ("min", "max"), ());
	bind_method(Vector3, snapped, ("step"), ());
	bind_method(Vector3, snappedf, ("step"), ());
	bind_method(Vector3, rotated, ("axis", "angle"), ());
	bind_method(Vector3, lerp, ("to", "weight"), ());
	bind_method(Vector3, slerp, ("to", "weight"), ());
	bind_method(Vector3, cubic_interpolate, ("b", "pre_a", "post_b", "weight"), ());
	bind_method(Vector3, cubic_interpolate_in_time, ("b", "pre_a", "post_b", "weight", "b_t", "pre_a_t", "post_b_t"), ());
	bind_method(Vector3, bezier_interpolate, ("control_1", "control_2", "end", "t"), ());
	bind_method(Vector3, bezier_derivative, ("control_1", "control_2", "end", "t"), ());
	bind_method(Vector3, move_toward, ("to", "delta"), ());
	bind_method(Vector3, dot, ("with"), ());
	bind_method(Vector3, cross, ("with"), ());
	bind_method(Vector3, outer, ("with"), ());
	bind_method(Vector3, abs, (), ());
	bind_method(Vector3, floor, (), ());
	bind_method(Vector3, ceil, (), ());
	bind_method(Vector3, round, (), ());
	bind_method(Vector3, posmod, ("mod"), ());
	bind_method(Vector3, posmodv, ("modv"), ());
	bind_method(Vector3, project, ("b"), ());
	bind_method(Vector3, slide, ("n"), ());
	bind_method(Vector3, bounce, ("n"), ());
	bind_method(Vector3, reflect, ("n"), ());
	bind_method(Vector3, sign, (), ());
	bind_method(Vector3, octahedron_encode, (), ());
	bind_method(Vector3, min, ("with"), ());
	bind_method(Vector3, minf, ("with"), ());
	bind_method(Vector3, max, ("with"), ());
	bind_method(Vector3, maxf, ("with"), ());
	bind_static_method(Vector3, octahedron_decode, ("uv"), ());

	/* Vector3i */

	bind_method(Vector3i, min_axis_index, (), ());
	bind_method(Vector3i, max_axis_index, (), ());
	bind_method(Vector3i, distance_to, ("to"), ());
	bind_method(Vector3i, distance_squared_to, ("to"), ());
	bind_method(Vector3i, length, (), ());
	bind_method(Vector3i, length_squared, (), ());
	bind_method(Vector3i, sign, (), ());
	bind_method(Vector3i, abs, (), ());
	bind_method(Vector3i, clamp, ("min", "max"), ());
	bind_method(Vector3i, clampi, ("min", "max"), ());
	bind_method(Vector3i, snapped, ("step"), ());
	bind_method(Vector3i, snappedi, ("step"), ());
	bind_method(Vector3i, min, ("with"), ());
	bind_method(Vector3i, mini, ("with"), ());
	bind_method(Vector3i, max, ("with"), ());
	bind_method(Vector3i, maxi, ("with"), ());

	/* Vector4 */

	bind_method(Vector4, min_axis_index, (), ());
	bind_method(Vector4, max_axis_index, (), ());
	bind_method(Vector4, length, (), ());
	bind_method(Vector4, length_squared, (), ());
	bind_method(Vector4, abs, (), ());
	bind_method(Vector4, sign, (), ());
	bind_method(Vector4, floor, (), ());
	bind_method(Vector4, ceil, (), ());
	bind_method(Vector4, round, (), ());
	bind_method(Vector4, lerp, ("to", "weight"), ());
	bind_method(Vector4, cubic_interpolate, ("b", "pre_a", "post_b", "weight"), ());
	bind_method(Vector4, cubic_interpolate_in_time, ("b", "pre_a", "post_b", "weight", "b_t", "pre_a_t", "post_b_t"), ());
	bind_method(Vector4, posmod, ("mod"), ());
	bind_method(Vector4, posmodv, ("modv"), ());
	bind_method(Vector4, snapped, ("step"), ());
	bind_method(Vector4, snappedf, ("step"), ());
	bind_method(Vector4, clamp, ("min", "max"), ());
	bind_method(Vector4, clampf, ("min", "max"), ());
	bind_method(Vector4, normalized, (), ());
	bind_method(Vector4, is_normalized, (), ());
	bind_method(Vector4, direction_to, ("to"), ());
	bind_method(Vector4, distance_to, ("to"), ());
	bind_method(Vector4, distance_squared_to, ("to"), ());
	bind_method(Vector4, dot, ("with"), ());
	bind_method(Vector4, inverse, (), ());
	bind_method(Vector4, is_equal_approx, ("to"), ());
	bind_method(Vector4, is_zero_approx, (), ());
	bind_method(Vector4, is_finite, (), ());
	bind_method(Vector4, min, ("with"), ());
	bind_method(Vector4, minf, ("with"), ());
	bind_method(Vector4, max, ("with"), ());
	bind_method(Vector4, maxf, ("with"), ());

	/* Vector4i */

	bind_method(Vector4i, min_axis_index, (), ());
	bind_method(Vector4i, max_axis_index, (), ());
	bind_method(Vector4i, length, (), ());
	bind_method(Vector4i, length_squared, (), ());
	bind_method(Vector4i, sign, (), ());
	bind_method(Vector4i, abs, (), ());
	bind_method(Vector4i, clamp, ("min", "max"), ());
	bind_method(Vector4i, clampi, ("min", "max"), ());
	bind_method(Vector4i, snapped, ("step"), ());
	bind_method(Vector4i, snappedi, ("step"), ());
	bind_method(Vector4i, min, ("with"), ());
	bind_method(Vector4i, mini, ("with"), ());
	bind_method(Vector4i, max, ("with"), ());
	bind_method(Vector4i, maxi, ("with"), ());
	bind_method(Vector4i, distance_to, ("to"), ());
	bind_method(Vector4i, distance_squared_to, ("to"), ());

	/* Plane */

	bind_method(Plane, normalized, (), ());
	bind_method(Plane, get_center, (), ());
	bind_method(Plane, is_equal_approx, ("to_plane"), ());
	bind_method(Plane, is_finite, (), ());
	bind_method(Plane, is_point_over, ("point"), ());
	bind_method(Plane, distance_to, ("point"), ());
	bind_method(Plane, has_point, ("point", "tolerance"), (CMP_EPSILON));
	bind_method(Plane, project, ("point"), ());
	bind_methodv(Plane, intersect_3, &Plane::intersect_3_bind, ("b", "c"), ());
	bind_methodv(Plane, intersects_ray, &Plane::intersects_ray_bind, ("from", "dir"), ());
	bind_methodv(Plane, intersects_segment, &Plane::intersects_segment_bind, ("from", "to"), ());

	/* Quaternion */

	bind_method(Quaternion, length, (), ());
	bind_method(Quaternion, length_squared, (), ());
	bind_method(Quaternion, normalized, (), ());
	bind_method(Quaternion, is_normalized, (), ());
	bind_method(Quaternion, is_equal_approx, ("to"), ());
	bind_method(Quaternion, is_finite, (), ());
	bind_method(Quaternion, inverse, (), ());
	bind_method(Quaternion, log, (), ());
	bind_method(Quaternion, exp, (), ());
	bind_method(Quaternion, angle_to, ("to"), ());
	bind_method(Quaternion, dot, ("with"), ());
	bind_method(Quaternion, slerp, ("to", "weight"), ());
	bind_method(Quaternion, slerpni, ("to", "weight"), ());
	bind_method(Quaternion, spherical_cubic_interpolate, ("b", "pre_a", "post_b", "weight"), ());
	bind_method(Quaternion, spherical_cubic_interpolate_in_time, ("b", "pre_a", "post_b", "weight", "b_t", "pre_a_t", "post_b_t"), ());
	bind_method(Quaternion, get_euler, ("order"), ((int64_t)EulerOrder::YXZ));
	bind_static_method(Quaternion, from_euler, ("euler"), ());
	bind_method(Quaternion, get_axis, (), ());
	bind_method(Quaternion, get_angle, (), ());

	/* Color */

	bind_method(Color, to_argb32, (), ());
	bind_method(Color, to_abgr32, (), ());
	bind_method(Color, to_rgba32, (), ());
	bind_method(Color, to_argb64, (), ());
	bind_method(Color, to_abgr64, (), ());
	bind_method(Color, to_rgba64, (), ());
	bind_method(Color, to_html, ("with_alpha"), (true));

	bind_method(Color, clamp, ("min", "max"), (Color(0, 0, 0, 0), Color(1, 1, 1, 1)));
	bind_method(Color, inverted, (), ());
	bind_method(Color, lerp, ("to", "weight"), ());
	bind_method(Color, lightened, ("amount"), ());
	bind_method(Color, darkened, ("amount"), ());
	bind_method(Color, blend, ("over"), ());
	bind_method(Color, get_luminance, (), ());
	bind_method(Color, srgb_to_linear, (), ());
	bind_method(Color, linear_to_srgb, (), ());

	bind_method(Color, is_equal_approx, ("to"), ());

	bind_static_method(Color, hex, ("hex"), ());
	bind_static_method(Color, hex64, ("hex"), ());
	bind_static_method(Color, html, ("rgba"), ());
	bind_static_method(Color, html_is_valid, ("color"), ());

	bind_static_method(Color, from_string, ("str", "default"), ());
	bind_static_method(Color, from_hsv, ("h", "s", "v", "alpha"), (1.0));
	bind_static_method(Color, from_ok_hsl, ("h", "s", "l", "alpha"), (1.0));
	bind_static_method(Color, from_rgbe9995, ("rgbe"), ());
	bind_static_method(Color, from_rgba8, ("r8", "g8", "b8", "a8"), (255));
}

DECLARE_VARIANT_ENUM(ResourceDeepDuplicateMode);

static void _register_variant_builtin_methods_misc() {
	/* RID */

	bind_method(RID, is_valid, (), ());
	bind_method(RID, get_id, (), ());

	/* EntityPath */

	bind_method(EntityPath, is_absolute, (), ());
	bind_method(EntityPath, get_name_count, (), ());
	bind_method(EntityPath, get_name, ("idx"), ());
	bind_method(EntityPath, get_subname_count, (), ());
	bind_method(EntityPath, hash, (), ());
	bind_method(EntityPath, get_subname, ("idx"), ());
	bind_method(EntityPath, get_concatenated_names, (), ());
	bind_method(EntityPath, get_concatenated_subnames, (), ());
	bind_method(EntityPath, slice, ("begin", "end"), (INT_MAX));
	bind_method(EntityPath, get_as_property_path, (), ());
	bind_method(EntityPath, is_empty, (), ());

	/* Callable */

	bind_static_method(Callable, create, ("variant", "method"), ());
	bind_method(Callable, callv, ("arguments"), ());
	bind_method(Callable, is_null, (), ());
	bind_method(Callable, is_custom, (), ());
	bind_method(Callable, is_standard, (), ());
	bind_method(Callable, is_valid, (), ());
	bind_method(Callable, get_object, (), ());
	bind_method(Callable, get_object_id, (), ());
	bind_method(Callable, get_method, (), ());
	bind_function(Callable, get_argument_count, _VariantCall::func_Callable_get_argument_count, (), ());
	bind_method(Callable, get_bound_arguments_count, (), ());
	bind_method(Callable, get_bound_arguments, (), ());
	bind_method(Callable, get_unbound_arguments_count, (), ());
	bind_method(Callable, hash, (), ());
	bind_method(Callable, bindv, ("arguments"), ());
	bind_method(Callable, unbind, ("argcount"), ());

	bind_vararg_returning(Callable, call, Variant, _VariantCall::func_Callable_call);
	bind_vararg(Callable, call_deferred, _VariantCall::func_Callable_call_deferred);
	bind_vararg(Callable, rpc, _VariantCall::func_Callable_rpc);
	bind_vararg_leading(Callable, rpc_id, Variant::INT, "peer_id", _VariantCall::func_Callable_rpc_id);
	bind_vararg_returning(Callable, bind, Callable, _VariantCall::func_Callable_bind);

	/* Signal */

	bind_method(Signal, is_null, (), ());
	bind_method(Signal, get_object, (), ());
	bind_method(Signal, get_object_id, (), ());
	bind_method(Signal, get_name, (), ());

	bind_method(Signal, connect, ("callable", "flags"), (0));
	bind_method(Signal, disconnect, ("callable"), ());
	bind_method(Signal, is_connected, ("callable"), ());
	bind_method(Signal, get_connections, (), ());
	bind_method(Signal, has_connections, (), ());

	bind_vararg(Signal, emit, _VariantCall::func_Signal_emit);

	/* Transform2D */

	bind_method(Transform2D, inverse, (), ());
	bind_method(Transform2D, affine_inverse, (), ());
	bind_method(Transform2D, get_rotation, (), ());
	bind_method(Transform2D, get_origin, (), ());
	bind_method(Transform2D, get_scale, (), ());
	bind_method(Transform2D, get_skew, (), ());
	bind_method(Transform2D, orthonormalized, (), ());
	bind_method(Transform2D, rotated, ("angle"), ());
	bind_method(Transform2D, rotated_local, ("angle"), ());
	bind_method(Transform2D, scaled, ("scale"), ());
	bind_method(Transform2D, scaled_local, ("scale"), ());
	bind_method(Transform2D, translated, ("offset"), ());
	bind_method(Transform2D, translated_local, ("offset"), ());
	bind_method(Transform2D, determinant, (), ());
	bind_method(Transform2D, basis_xform, ("v"), ());
	bind_method(Transform2D, basis_xform_inv, ("v"), ());
	bind_method(Transform2D, interpolate_with, ("xform", "weight"), ());
	bind_method(Transform2D, is_conformal, (), ());
	bind_method(Transform2D, is_equal_approx, ("xform"), ());
	bind_method(Transform2D, is_finite, (), ());
	// Do not bind functions like set_rotation, set_scale, set_skew, etc because this type is immutable and can't be modified.
	bind_method(Transform2D, looking_at, ("target"), (Vector2()));

	/* Basis */

	bind_method(Basis, inverse, (), ());
	bind_method(Basis, transposed, (), ());
	bind_method(Basis, orthonormalized, (), ());
	bind_method(Basis, determinant, (), ());
	bind_methodv(Basis, rotated, static_cast<Basis (Basis::*)(const Vector3 &, real_t) const>(&Basis::rotated), ("axis", "angle"), ());
	bind_method(Basis, scaled, ("scale"), ());
	bind_method(Basis, scaled_local, ("scale"), ());
	bind_method(Basis, get_scale, (), ());
	bind_method(Basis, get_euler, ("order"), ((int64_t)EulerOrder::YXZ));
	bind_method(Basis, tdotx, ("with"), ());
	bind_method(Basis, tdoty, ("with"), ());
	bind_method(Basis, tdotz, ("with"), ());
	bind_method(Basis, slerp, ("to", "weight"), ());
	bind_method(Basis, is_conformal, (), ());
	bind_method(Basis, is_equal_approx, ("b"), ());
	bind_method(Basis, is_finite, (), ());
	bind_method(Basis, is_orthonormal, (), ());
	bind_method(Basis, get_rotation_quaternion, (), ());
	bind_static_method(Basis, looking_at, ("target", "up", "use_model_front"), (Vector3::UP, false));
	bind_static_method(Basis, from_scale, ("scale"), ());
	bind_static_method(Basis, from_euler, ("euler", "order"), ((int64_t)EulerOrder::YXZ));

	/* AABB */

	bind_method(AABB, abs, (), ());
	bind_method(AABB, get_center, (), ());
	bind_method(AABB, get_volume, (), ());
	bind_method(AABB, has_volume, (), ());
	bind_method(AABB, has_surface, (), ());
	bind_method(AABB, has_point, ("point"), ());
	bind_method(AABB, is_equal_approx, ("aabb"), ());
	bind_method(AABB, is_finite, (), ());
	bind_method(AABB, intersects, ("with"), ());
	bind_method(AABB, encloses, ("with"), ());
	bind_method(AABB, intersects_plane, ("plane"), ());
	bind_method(AABB, intersection, ("with"), ());
	bind_method(AABB, merge, ("with"), ());
	bind_method(AABB, expand, ("to_point"), ());
	bind_method(AABB, grow, ("by"), ());
	bind_method(AABB, get_support, ("direction"), ());
	bind_method(AABB, get_longest_axis, (), ());
	bind_method(AABB, get_longest_axis_index, (), ());
	bind_method(AABB, get_longest_axis_size, (), ());
	bind_method(AABB, get_shortest_axis, (), ());
	bind_method(AABB, get_shortest_axis_index, (), ());
	bind_method(AABB, get_shortest_axis_size, (), ());
	bind_method(AABB, get_endpoint, ("idx"), ());
	bind_methodv(AABB, intersects_segment, &AABB::intersects_segment_bind, ("from", "to"), ());
	bind_methodv(AABB, intersects_ray, &AABB::intersects_ray_bind, ("from", "dir"), ());

	/* Transform3D */

	bind_method(Transform3D, inverse, (), ());
	bind_method(Transform3D, affine_inverse, (), ());
	bind_method(Transform3D, orthonormalized, (), ());
	bind_method(Transform3D, rotated, ("axis", "angle"), ());
	bind_method(Transform3D, rotated_local, ("axis", "angle"), ());
	bind_method(Transform3D, scaled, ("scale"), ());
	bind_method(Transform3D, scaled_local, ("scale"), ());
	bind_method(Transform3D, translated, ("offset"), ());
	bind_method(Transform3D, translated_local, ("offset"), ());
	bind_method(Transform3D, looking_at, ("target", "up", "use_model_front"), (Vector3::UP, false));
	bind_method(Transform3D, interpolate_with, ("xform", "weight"), ());
	bind_method(Transform3D, is_equal_approx, ("xform"), ());
	bind_method(Transform3D, is_finite, (), ());

	/* Projection */

	bind_static_method(Projection, create_depth_correction, ("flip_y"), ());
	bind_static_method(Projection, create_light_atlas_rect, ("rect"), ());
	bind_static_method(Projection, create_perspective, ("fovy", "aspect", "z_near", "z_far", "flip_fov"), (false));
	bind_static_method(Projection, create_perspective_hmd, ("fovy", "aspect", "z_near", "z_far", "flip_fov", "eye", "intraocular_dist", "convergence_dist"), ());
	bind_static_method(Projection, create_for_hmd, ("eye", "aspect", "intraocular_dist", "display_width", "display_to_lens", "oversample", "z_near", "z_far"), ());
	bind_static_method(Projection, create_orthogonal, ("left", "right", "bottom", "top", "z_near", "z_far"), ());
	bind_static_method(Projection, create_orthogonal_aspect, ("size", "aspect", "z_near", "z_far", "flip_fov"), (false));
	bind_static_method(Projection, create_frustum, ("left", "right", "bottom", "top", "z_near", "z_far"), ());
	bind_static_method(Projection, create_frustum_aspect, ("size", "aspect", "offset", "z_near", "z_far", "flip_fov"), (false));
	bind_static_method(Projection, create_fit_aabb, ("aabb"), ());

	bind_method(Projection, determinant, (), ());
	bind_method(Projection, perspective_znear_adjusted, ("new_znear"), ());
	bind_method(Projection, get_projection_plane, ("plane"), ());
	bind_method(Projection, flipped_y, (), ());
	bind_method(Projection, jitter_offseted, ("offset"), ());

	bind_static_method(Projection, get_fovy, ("fovx", "aspect"), ());

	bind_method(Projection, get_z_far, (), ());
	bind_method(Projection, get_z_near, (), ());
	bind_method(Projection, get_aspect, (), ());
	bind_method(Projection, get_fov, (), ());
	bind_method(Projection, is_orthogonal, (), ());

	bind_method(Projection, get_viewport_half_extents, (), ());
	bind_method(Projection, get_far_plane_half_extents, (), ());

	bind_method(Projection, inverse, (), ());
	bind_method(Projection, get_pixels_per_meter, ("for_pixel_width"), ());
	bind_method(Projection, get_lod_multiplier, (), ());

	/* Dictionary */

	bind_method(Dictionary, size, (), ());
	bind_method(Dictionary, is_empty, (), ());
	bind_method(Dictionary, clear, (), ());
	bind_method(Dictionary, assign, ("dictionary"), ());
	bind_method(Dictionary, sort, (), ());
	bind_method(Dictionary, merge, ("dictionary", "overwrite"), (false));
	bind_method(Dictionary, merged, ("dictionary", "overwrite"), (false));
	bind_method(Dictionary, has, ("key"), ());
	bind_method(Dictionary, has_all, ("keys"), ());
	bind_method(Dictionary, find_key, ("value"), ());
	bind_method(Dictionary, erase, ("key"), ());
	bind_method(Dictionary, hash, (), ());
	bind_method(Dictionary, keys, (), ());
	bind_method(Dictionary, values, (), ());
	bind_method(Dictionary, duplicate, ("deep"), (false));
	bind_method(Dictionary, duplicate_deep, ("deep_subresources_mode"), (RESOURCE_DEEP_DUPLICATE_INTERNAL));
	bind_method(Dictionary, get, ("key", "default"), (Variant()));
	bind_method(Dictionary, get_or_add, ("key", "default"), (Variant()));
	bind_method(Dictionary, set, ("key", "value"), ());
	bind_method(Dictionary, is_typed, (), ());
	bind_method(Dictionary, is_typed_key, (), ());
	bind_method(Dictionary, is_typed_value, (), ());
	bind_method(Dictionary, is_same_typed, ("dictionary"), ());
	bind_method(Dictionary, is_same_typed_key, ("dictionary"), ());
	bind_method(Dictionary, is_same_typed_value, ("dictionary"), ());
	bind_method(Dictionary, get_typed_key_builtin, (), ());
	bind_method(Dictionary, get_typed_value_builtin, (), ());
	bind_method(Dictionary, get_typed_key_class_name, (), ());
	bind_method(Dictionary, get_typed_value_class_name, (), ());
	bind_method(Dictionary, get_typed_key_script, (), ());
	bind_method(Dictionary, get_typed_value_script, (), ());
	bind_method(Dictionary, make_read_only, (), ());
	bind_method(Dictionary, is_read_only, (), ());
	bind_method(Dictionary, recursive_equal, ("dictionary", "recursion_count"), ());
}

template <typename T>
static constexpr auto vector_append_array = static_cast<void (Vector<T>::*)(const Vector<T> &)>(&Vector<T>::append_array);

static void _register_variant_builtin_methods_array() {
	/* Array */

	bind_method(Array, size, (), ());
	bind_method(Array, is_empty, (), ());
	bind_method(Array, clear, (), ());
	bind_method(Array, hash, (), ());
	bind_method(Array, assign, ("array"), ());
	bind_function(Array, get, &_VariantCall::packed_get<Array>, ("index"), ());
	bind_functionnc(Array, set, &_VariantCall::packed_set<Array>, ("index", "value"), ());
	bind_method(Array, push_back, ("value"), ());
	bind_method(Array, push_front, ("value"), ());
	bind_method(Array, append, ("value"), ());
	bind_method(Array, append_array, ("array"), ());
	bind_method(Array, resize, ("size"), ());
	bind_method(Array, insert, ("position", "value"), ());
	bind_method(Array, remove_at, ("position"), ());
	bind_method(Array, fill, ("value"), ());
	bind_method(Array, erase, ("value"), ());
	bind_method(Array, front, (), ());
	bind_method(Array, back, (), ());
	bind_method(Array, pick_random, (), ());
	bind_method(Array, find, ("what", "from"), (0));
	bind_method(Array, find_custom, ("callable", "from"), (0));
	bind_method(Array, rfind, ("what", "from"), (-1));
	bind_method(Array, rfind_custom, ("callable", "from"), (-1));
	bind_method(Array, count, ("value"), ());
	bind_method(Array, has, ("value"), ());
	bind_method(Array, pop_back, (), ());
	bind_method(Array, pop_front, (), ());
	bind_method(Array, pop_at, ("position"), ());
	bind_method(Array, sort, (), ());
	bind_method(Array, sort_custom, ("func"), ());
	bind_method(Array, shuffle, (), ());
	bind_method(Array, bsearch, ("value", "before"), (true));
	bind_method(Array, bsearch_custom, ("value", "func", "before"), (true));
	bind_method(Array, reverse, (), ());
	bind_method(Array, duplicate, ("deep"), (false));
	bind_method(Array, duplicate_deep, ("deep_subresources_mode"), (RESOURCE_DEEP_DUPLICATE_INTERNAL));
	bind_method(Array, slice, ("begin", "end", "step", "deep"), (INT_MAX, 1, false));
	bind_method(Array, filter, ("callable"), ());
	bind_method(Array, map, ("callable"), ());
	bind_method(Array, reduce, ("callable", "accum"), (Variant()));
	bind_method(Array, any, ("callable"), ());
	bind_method(Array, all, ("callable"), ());
	bind_method(Array, max, (), ());
	bind_method(Array, min, (), ());
	bind_method(Array, is_typed, (), ());
	bind_method(Array, is_same_typed, ("array"), ());
	bind_method(Array, get_typed_builtin, (), ());
	bind_method(Array, get_typed_class_name, (), ());
	bind_method(Array, get_typed_script, (), ());
	bind_method(Array, make_read_only, (), ());
	bind_method(Array, is_read_only, (), ());

	/* Packed*Array get/set (see VARCALL_ARRAY_GETTER_SETTER macro) */
	bind_function(PackedByteArray, get, &_VariantCall::packed_get<PackedByteArray>, ("index"), ());
	bind_function(PackedColorArray, get, &_VariantCall::packed_get<PackedColorArray>, ("index"), ());
	bind_function(PackedFloat32Array, get, &_VariantCall::packed_get<PackedFloat32Array>, ("index"), ());
	bind_function(PackedFloat64Array, get, &_VariantCall::packed_get<PackedFloat64Array>, ("index"), ());
	bind_function(PackedInt32Array, get, &_VariantCall::packed_get<PackedInt32Array>, ("index"), ());
	bind_function(PackedInt64Array, get, &_VariantCall::packed_get<PackedInt64Array>, ("index"), ());
	bind_function(PackedStringArray, get, &_VariantCall::packed_get<PackedStringArray>, ("index"), ());
	bind_function(PackedVector2Array, get, &_VariantCall::packed_get<PackedVector2Array>, ("index"), ());
	bind_function(PackedVector3Array, get, &_VariantCall::packed_get<PackedVector3Array>, ("index"), ());
	bind_function(PackedVector4Array, get, &_VariantCall::packed_get<PackedVector4Array>, ("index"), ());

	bind_functionnc(PackedByteArray, set, &_VariantCall::packed_set<PackedByteArray>, ("index", "value"), ());
	bind_functionnc(PackedColorArray, set, &_VariantCall::packed_set<PackedColorArray>, ("index", "value"), ());
	bind_functionnc(PackedFloat32Array, set, &_VariantCall::packed_set<PackedFloat32Array>, ("index", "value"), ());
	bind_functionnc(PackedFloat64Array, set, &_VariantCall::packed_set<PackedFloat64Array>, ("index", "value"), ());
	bind_functionnc(PackedInt32Array, set, &_VariantCall::packed_set<PackedInt32Array>, ("index", "value"), ());
	bind_functionnc(PackedInt64Array, set, &_VariantCall::packed_set<PackedInt64Array>, ("index", "value"), ());
	bind_functionnc(PackedStringArray, set, &_VariantCall::packed_set<PackedStringArray>, ("index", "value"), ());
	bind_functionnc(PackedVector2Array, set, &_VariantCall::packed_set<PackedVector2Array>, ("index", "value"), ());
	bind_functionnc(PackedVector3Array, set, &_VariantCall::packed_set<PackedVector3Array>, ("index", "value"), ());
	bind_functionnc(PackedVector4Array, set, &_VariantCall::packed_set<PackedVector4Array>, ("index", "value"), ());

	/* Byte Array */
	bind_method(PackedByteArray, size, (), ());
	bind_method(PackedByteArray, is_empty, (), ());
	bind_method(PackedByteArray, push_back, ("value"), ());
	bind_method(PackedByteArray, append, ("value"), ());
	bind_methodv(PackedByteArray, append_array, vector_append_array<uint8_t>, ("array"), ());
	bind_method(PackedByteArray, remove_at, ("index"), ());
	bind_method(PackedByteArray, insert, ("at_index", "value"), ());
	bind_method(PackedByteArray, fill, ("value"), ());
	bind_methodv(PackedByteArray, resize, &PackedByteArray::resize_initialized, ("new_size"), ());
	bind_method(PackedByteArray, clear, (), ());
	bind_method(PackedByteArray, has, ("value"), ());
	bind_method(PackedByteArray, reverse, (), ());
	bind_method(PackedByteArray, slice, ("begin", "end"), (INT_MAX));
	bind_method(PackedByteArray, sort, (), ());
	bind_method(PackedByteArray, bsearch, ("value", "before"), (true));
	bind_method(PackedByteArray, duplicate, (), ());
	bind_method(PackedByteArray, find, ("value", "from"), (0));
	bind_method(PackedByteArray, rfind, ("value", "from"), (-1));
	bind_method(PackedByteArray, count, ("value"), ());
	bind_method(PackedByteArray, erase, ("value"), ());

	bind_function(PackedByteArray, get_string_from_ascii, _VariantCall::func_PackedByteArray_get_string_from_ascii, (), ());
	bind_function(PackedByteArray, get_string_from_utf8, _VariantCall::func_PackedByteArray_get_string_from_utf8, (), ());
	bind_function(PackedByteArray, get_string_from_utf16, _VariantCall::func_PackedByteArray_get_string_from_utf16, (), ());
	bind_function(PackedByteArray, get_string_from_utf32, _VariantCall::func_PackedByteArray_get_string_from_utf32, (), ());
	bind_function(PackedByteArray, get_string_from_wchar, _VariantCall::func_PackedByteArray_get_string_from_wchar, (), ());
	bind_function(PackedByteArray, get_string_from_multibyte_char, _VariantCall::func_PackedByteArray_get_string_from_multibyte_char, ("encoding"), (String()));
	bind_function(PackedByteArray, hex_encode, _VariantCall::func_PackedByteArray_hex_encode, (), ());
	bind_function(PackedByteArray, compress, _VariantCall::func_PackedByteArray_compress, ("compression_mode"), (0));
	bind_function(PackedByteArray, decompress, _VariantCall::func_PackedByteArray_decompress, ("buffer_size", "compression_mode"), (0));
	bind_function(PackedByteArray, decompress_dynamic, _VariantCall::func_PackedByteArray_decompress_dynamic, ("max_output_size", "compression_mode"), (0));

	bind_function(PackedByteArray, decode_u8, _VariantCall::func_PackedByteArray_decode_u8, ("byte_offset"), ());
	bind_function(PackedByteArray, decode_s8, _VariantCall::func_PackedByteArray_decode_s8, ("byte_offset"), ());
	bind_function(PackedByteArray, decode_u16, _VariantCall::func_PackedByteArray_decode_u16, ("byte_offset"), ());
	bind_function(PackedByteArray, decode_s16, _VariantCall::func_PackedByteArray_decode_s16, ("byte_offset"), ());
	bind_function(PackedByteArray, decode_u32, _VariantCall::func_PackedByteArray_decode_u32, ("byte_offset"), ());
	bind_function(PackedByteArray, decode_s32, _VariantCall::func_PackedByteArray_decode_s32, ("byte_offset"), ());
	bind_function(PackedByteArray, decode_u64, _VariantCall::func_PackedByteArray_decode_u64, ("byte_offset"), ());
	bind_function(PackedByteArray, decode_s64, _VariantCall::func_PackedByteArray_decode_s64, ("byte_offset"), ());
	bind_function(PackedByteArray, decode_half, _VariantCall::func_PackedByteArray_decode_half, ("byte_offset"), ());
	bind_function(PackedByteArray, decode_float, _VariantCall::func_PackedByteArray_decode_float, ("byte_offset"), ());
	bind_function(PackedByteArray, decode_double, _VariantCall::func_PackedByteArray_decode_double, ("byte_offset"), ());
	bind_function(PackedByteArray, has_encoded_var, _VariantCall::func_PackedByteArray_has_encoded_var, ("byte_offset", "allow_objects"), (false));
	bind_function(PackedByteArray, decode_var, _VariantCall::func_PackedByteArray_decode_var, ("byte_offset", "allow_objects"), (false));
	bind_function(PackedByteArray, decode_var_size, _VariantCall::func_PackedByteArray_decode_var_size, ("byte_offset", "allow_objects"), (false));

	bind_function(PackedByteArray, to_int32_array, _VariantCall::func_PackedByteArray_decode_s32_array, (), ());
	bind_function(PackedByteArray, to_int64_array, _VariantCall::func_PackedByteArray_decode_s64_array, (), ());
	bind_function(PackedByteArray, to_float32_array, _VariantCall::func_PackedByteArray_decode_float_array, (), ());
	bind_function(PackedByteArray, to_float64_array, _VariantCall::func_PackedByteArray_decode_double_array, (), ());
	bind_function(PackedByteArray, to_vector2_array, _VariantCall::func_PackedByteArray_decode_vector2_array, (), ());
	bind_function(PackedByteArray, to_vector3_array, _VariantCall::func_PackedByteArray_decode_vector3_array, (), ());
	bind_function(PackedByteArray, to_vector4_array, _VariantCall::func_PackedByteArray_decode_vector4_array, (), ());
	bind_function(PackedByteArray, to_color_array, _VariantCall::func_PackedByteArray_decode_color_array, (), ());

	bind_functionnc(PackedByteArray, bswap16, _VariantCall::func_PackedByteArray_bswap16, ("offset", "count"), (0, -1));
	bind_functionnc(PackedByteArray, bswap32, _VariantCall::func_PackedByteArray_bswap32, ("offset", "count"), (0, -1));
	bind_functionnc(PackedByteArray, bswap64, _VariantCall::func_PackedByteArray_bswap64, ("offset", "count"), (0, -1));

	bind_functionnc(PackedByteArray, encode_u8, _VariantCall::func_PackedByteArray_encode_u8, ("byte_offset", "value"), ());
	bind_functionnc(PackedByteArray, encode_s8, _VariantCall::func_PackedByteArray_encode_s8, ("byte_offset", "value"), ());
	bind_functionnc(PackedByteArray, encode_u16, _VariantCall::func_PackedByteArray_encode_u16, ("byte_offset", "value"), ());
	bind_functionnc(PackedByteArray, encode_s16, _VariantCall::func_PackedByteArray_encode_s16, ("byte_offset", "value"), ());
	bind_functionnc(PackedByteArray, encode_u32, _VariantCall::func_PackedByteArray_encode_u32, ("byte_offset", "value"), ());
	bind_functionnc(PackedByteArray, encode_s32, _VariantCall::func_PackedByteArray_encode_s32, ("byte_offset", "value"), ());
	bind_functionnc(PackedByteArray, encode_u64, _VariantCall::func_PackedByteArray_encode_u64, ("byte_offset", "value"), ());
	bind_functionnc(PackedByteArray, encode_s64, _VariantCall::func_PackedByteArray_encode_s64, ("byte_offset", "value"), ());
	bind_functionnc(PackedByteArray, encode_half, _VariantCall::func_PackedByteArray_encode_half, ("byte_offset", "value"), ());
	bind_functionnc(PackedByteArray, encode_float, _VariantCall::func_PackedByteArray_encode_float, ("byte_offset", "value"), ());
	bind_functionnc(PackedByteArray, encode_double, _VariantCall::func_PackedByteArray_encode_double, ("byte_offset", "value"), ());
	bind_functionnc(PackedByteArray, encode_var, _VariantCall::func_PackedByteArray_encode_var, ("byte_offset", "value", "allow_objects"), (false));

	/* Int32 Array */

	bind_method(PackedInt32Array, size, (), ());
	bind_method(PackedInt32Array, is_empty, (), ());
	bind_method(PackedInt32Array, push_back, ("value"), ());
	bind_method(PackedInt32Array, append, ("value"), ());
	bind_methodv(PackedInt32Array, append_array, vector_append_array<int32_t>, ("array"), ());
	bind_method(PackedInt32Array, remove_at, ("index"), ());
	bind_method(PackedInt32Array, insert, ("at_index", "value"), ());
	bind_method(PackedInt32Array, fill, ("value"), ());
	bind_methodv(PackedInt32Array, resize, &PackedInt32Array::resize_initialized, ("new_size"), ());
	bind_method(PackedInt32Array, clear, (), ());
	bind_method(PackedInt32Array, has, ("value"), ());
	bind_method(PackedInt32Array, reverse, (), ());
	bind_method(PackedInt32Array, slice, ("begin", "end"), (INT_MAX));
	bind_method(PackedInt32Array, to_byte_array, (), ());
	bind_method(PackedInt32Array, sort, (), ());
	bind_method(PackedInt32Array, bsearch, ("value", "before"), (true));
	bind_method(PackedInt32Array, duplicate, (), ());
	bind_method(PackedInt32Array, find, ("value", "from"), (0));
	bind_method(PackedInt32Array, rfind, ("value", "from"), (-1));
	bind_method(PackedInt32Array, count, ("value"), ());
	bind_method(PackedInt32Array, erase, ("value"), ());

	/* Int64 Array */

	bind_method(PackedInt64Array, size, (), ());
	bind_method(PackedInt64Array, is_empty, (), ());
	bind_method(PackedInt64Array, push_back, ("value"), ());
	bind_method(PackedInt64Array, append, ("value"), ());
	bind_methodv(PackedInt64Array, append_array, vector_append_array<int64_t>, ("array"), ());
	bind_method(PackedInt64Array, remove_at, ("index"), ());
	bind_method(PackedInt64Array, insert, ("at_index", "value"), ());
	bind_method(PackedInt64Array, fill, ("value"), ());
	bind_methodv(PackedInt64Array, resize, &PackedInt64Array::resize_initialized, ("new_size"), ());
	bind_method(PackedInt64Array, clear, (), ());
	bind_method(PackedInt64Array, has, ("value"), ());
	bind_method(PackedInt64Array, reverse, (), ());
	bind_method(PackedInt64Array, slice, ("begin", "end"), (INT_MAX));
	bind_method(PackedInt64Array, to_byte_array, (), ());
	bind_method(PackedInt64Array, sort, (), ());
	bind_method(PackedInt64Array, bsearch, ("value", "before"), (true));
	bind_method(PackedInt64Array, duplicate, (), ());
	bind_method(PackedInt64Array, find, ("value", "from"), (0));
	bind_method(PackedInt64Array, rfind, ("value", "from"), (-1));
	bind_method(PackedInt64Array, count, ("value"), ());
	bind_method(PackedInt64Array, erase, ("value"), ());

	/* Float32 Array */

	bind_method(PackedFloat32Array, size, (), ());
	bind_method(PackedFloat32Array, is_empty, (), ());
	bind_method(PackedFloat32Array, push_back, ("value"), ());
	bind_method(PackedFloat32Array, append, ("value"), ());
	bind_methodv(PackedFloat32Array, append_array, vector_append_array<float>, ("array"), ());
	bind_method(PackedFloat32Array, remove_at, ("index"), ());
	bind_method(PackedFloat32Array, insert, ("at_index", "value"), ());
	bind_method(PackedFloat32Array, fill, ("value"), ());
	bind_methodv(PackedFloat32Array, resize, &PackedFloat32Array::resize_initialized, ("new_size"), ());
	bind_method(PackedFloat32Array, clear, (), ());
	bind_method(PackedFloat32Array, has, ("value"), ());
	bind_method(PackedFloat32Array, reverse, (), ());
	bind_method(PackedFloat32Array, slice, ("begin", "end"), (INT_MAX));
	bind_method(PackedFloat32Array, to_byte_array, (), ());
	bind_method(PackedFloat32Array, sort, (), ());
	bind_method(PackedFloat32Array, bsearch, ("value", "before"), (true));
	bind_method(PackedFloat32Array, duplicate, (), ());
	bind_method(PackedFloat32Array, find, ("value", "from"), (0));
	bind_method(PackedFloat32Array, rfind, ("value", "from"), (-1));
	bind_method(PackedFloat32Array, count, ("value"), ());
	bind_method(PackedFloat32Array, erase, ("value"), ());

	/* Float64 Array */

	bind_method(PackedFloat64Array, size, (), ());
	bind_method(PackedFloat64Array, is_empty, (), ());
	bind_method(PackedFloat64Array, push_back, ("value"), ());
	bind_method(PackedFloat64Array, append, ("value"), ());
	bind_methodv(PackedFloat64Array, append_array, vector_append_array<double>, ("array"), ());
	bind_method(PackedFloat64Array, remove_at, ("index"), ());
	bind_method(PackedFloat64Array, insert, ("at_index", "value"), ());
	bind_method(PackedFloat64Array, fill, ("value"), ());
	bind_methodv(PackedFloat64Array, resize, &PackedFloat64Array::resize_initialized, ("new_size"), ());
	bind_method(PackedFloat64Array, clear, (), ());
	bind_method(PackedFloat64Array, has, ("value"), ());
	bind_method(PackedFloat64Array, reverse, (), ());
	bind_method(PackedFloat64Array, slice, ("begin", "end"), (INT_MAX));
	bind_method(PackedFloat64Array, to_byte_array, (), ());
	bind_method(PackedFloat64Array, sort, (), ());
	bind_method(PackedFloat64Array, bsearch, ("value", "before"), (true));
	bind_method(PackedFloat64Array, duplicate, (), ());
	bind_method(PackedFloat64Array, find, ("value", "from"), (0));
	bind_method(PackedFloat64Array, rfind, ("value", "from"), (-1));
	bind_method(PackedFloat64Array, count, ("value"), ());
	bind_method(PackedFloat64Array, erase, ("value"), ());

	/* String Array */

	bind_method(PackedStringArray, size, (), ());
	bind_method(PackedStringArray, is_empty, (), ());
	bind_method(PackedStringArray, push_back, ("value"), ());
	bind_method(PackedStringArray, append, ("value"), ());
	bind_methodv(PackedStringArray, append_array, vector_append_array<String>, ("array"), ());
	bind_method(PackedStringArray, remove_at, ("index"), ());
	bind_method(PackedStringArray, insert, ("at_index", "value"), ());
	bind_method(PackedStringArray, fill, ("value"), ());
	bind_methodv(PackedStringArray, resize, &PackedStringArray::resize_initialized, ("new_size"), ());
	bind_method(PackedStringArray, clear, (), ());
	bind_method(PackedStringArray, has, ("value"), ());
	bind_method(PackedStringArray, reverse, (), ());
	bind_method(PackedStringArray, slice, ("begin", "end"), (INT_MAX));
	bind_function(PackedStringArray, to_byte_array, _VariantCall::func_PackedStringArray_to_byte_array, (), ());
	bind_method(PackedStringArray, sort, (), ());
	bind_method(PackedStringArray, bsearch, ("value", "before"), (true));
	bind_method(PackedStringArray, duplicate, (), ());
	bind_method(PackedStringArray, find, ("value", "from"), (0));
	bind_method(PackedStringArray, rfind, ("value", "from"), (-1));
	bind_method(PackedStringArray, count, ("value"), ());
	bind_method(PackedStringArray, erase, ("value"), ());

	/* Vector2 Array */

	bind_method(PackedVector2Array, size, (), ());
	bind_method(PackedVector2Array, is_empty, (), ());
	bind_method(PackedVector2Array, push_back, ("value"), ());
	bind_method(PackedVector2Array, append, ("value"), ());
	bind_methodv(PackedVector2Array, append_array, vector_append_array<Vector2>, ("array"), ());
	bind_method(PackedVector2Array, remove_at, ("index"), ());
	bind_method(PackedVector2Array, insert, ("at_index", "value"), ());
	bind_method(PackedVector2Array, fill, ("value"), ());
	bind_methodv(PackedVector2Array, resize, &PackedVector2Array::resize_initialized, ("new_size"), ());
	bind_method(PackedVector2Array, clear, (), ());
	bind_method(PackedVector2Array, has, ("value"), ());
	bind_method(PackedVector2Array, reverse, (), ());
	bind_method(PackedVector2Array, slice, ("begin", "end"), (INT_MAX));
	bind_method(PackedVector2Array, to_byte_array, (), ());
	bind_method(PackedVector2Array, sort, (), ());
	bind_method(PackedVector2Array, bsearch, ("value", "before"), (true));
	bind_method(PackedVector2Array, duplicate, (), ());
	bind_method(PackedVector2Array, find, ("value", "from"), (0));
	bind_method(PackedVector2Array, rfind, ("value", "from"), (-1));
	bind_method(PackedVector2Array, count, ("value"), ());
	bind_method(PackedVector2Array, erase, ("value"), ());

	/* Vector3 Array */

	bind_method(PackedVector3Array, size, (), ());
	bind_method(PackedVector3Array, is_empty, (), ());
	bind_method(PackedVector3Array, push_back, ("value"), ());
	bind_method(PackedVector3Array, append, ("value"), ());
	bind_methodv(PackedVector3Array, append_array, vector_append_array<Vector3>, ("array"), ());
	bind_method(PackedVector3Array, remove_at, ("index"), ());
	bind_method(PackedVector3Array, insert, ("at_index", "value"), ());
	bind_method(PackedVector3Array, fill, ("value"), ());
	bind_methodv(PackedVector3Array, resize, &PackedVector3Array::resize_initialized, ("new_size"), ());
	bind_method(PackedVector3Array, clear, (), ());
	bind_method(PackedVector3Array, has, ("value"), ());
	bind_method(PackedVector3Array, reverse, (), ());
	bind_method(PackedVector3Array, slice, ("begin", "end"), (INT_MAX));
	bind_method(PackedVector3Array, to_byte_array, (), ());
	bind_method(PackedVector3Array, sort, (), ());
	bind_method(PackedVector3Array, bsearch, ("value", "before"), (true));
	bind_method(PackedVector3Array, duplicate, (), ());
	bind_method(PackedVector3Array, find, ("value", "from"), (0));
	bind_method(PackedVector3Array, rfind, ("value", "from"), (-1));
	bind_method(PackedVector3Array, count, ("value"), ());
	bind_method(PackedVector3Array, erase, ("value"), ());

	/* Color Array */

	bind_method(PackedColorArray, size, (), ());
	bind_method(PackedColorArray, is_empty, (), ());
	bind_method(PackedColorArray, push_back, ("value"), ());
	bind_method(PackedColorArray, append, ("value"), ());
	bind_methodv(PackedColorArray, append_array, vector_append_array<Color>, ("array"), ());
	bind_method(PackedColorArray, remove_at, ("index"), ());
	bind_method(PackedColorArray, insert, ("at_index", "value"), ());
	bind_method(PackedColorArray, fill, ("value"), ());
	bind_methodv(PackedColorArray, resize, &PackedColorArray::resize_initialized, ("new_size"), ());
	bind_method(PackedColorArray, clear, (), ());
	bind_method(PackedColorArray, has, ("value"), ());
	bind_method(PackedColorArray, reverse, (), ());
	bind_method(PackedColorArray, slice, ("begin", "end"), (INT_MAX));
	bind_method(PackedColorArray, to_byte_array, (), ());
	bind_method(PackedColorArray, sort, (), ());
	bind_method(PackedColorArray, bsearch, ("value", "before"), (true));
	bind_method(PackedColorArray, duplicate, (), ());
	bind_method(PackedColorArray, find, ("value", "from"), (0));
	bind_method(PackedColorArray, rfind, ("value", "from"), (-1));
	bind_method(PackedColorArray, count, ("value"), ());
	bind_method(PackedColorArray, erase, ("value"), ());

	/* Vector4 Array */

	bind_method(PackedVector4Array, size, (), ());
	bind_method(PackedVector4Array, is_empty, (), ());
	bind_method(PackedVector4Array, push_back, ("value"), ());
	bind_method(PackedVector4Array, append, ("value"), ());
	bind_methodv(PackedVector4Array, append_array, vector_append_array<Vector4>, ("array"), ());
	bind_method(PackedVector4Array, remove_at, ("index"), ());
	bind_method(PackedVector4Array, insert, ("at_index", "value"), ());
	bind_method(PackedVector4Array, fill, ("value"), ());
	bind_methodv(PackedVector4Array, resize, &PackedVector4Array::resize_initialized, ("new_size"), ());
	bind_method(PackedVector4Array, clear, (), ());
	bind_method(PackedVector4Array, has, ("value"), ());
	bind_method(PackedVector4Array, reverse, (), ());
	bind_method(PackedVector4Array, slice, ("begin", "end"), (INT_MAX));
	bind_method(PackedVector4Array, to_byte_array, (), ());
	bind_method(PackedVector4Array, sort, (), ());
	bind_method(PackedVector4Array, bsearch, ("value", "before"), (true));
	bind_method(PackedVector4Array, duplicate, (), ());
	bind_method(PackedVector4Array, find, ("value", "from"), (0));
	bind_method(PackedVector4Array, rfind, ("value", "from"), (-1));
	bind_method(PackedVector4Array, count, ("value"), ());
	bind_method(PackedVector4Array, erase, ("value"), ());
}

struct NamedConstant {
	const char *name;
	Variant value;
};

static void add_named_constants(Variant::Type in_type_arg, std::initializer_list<NamedConstant> in_constants) {
	for (const NamedConstant &constant : in_constants) {
		_VariantCall::add_variant_constant(in_type_arg, constant.name, constant.value);
	}
}

// A vector with every component set to one value.
template <typename V, typename Scalar>
static V vector_filled(Scalar in_value) {
	V result;
	for (int i = 0; i < V::AXIS_COUNT; i++) {
		result[i] = in_value;
	}
	return result;
}

// The Axis enum holds one entry per component, in x, y, z, w order.
template <typename V>
static void add_axis_enum(Variant::Type in_type_arg) {
	static const char *const axis_names[] = { "AXIS_X", "AXIS_Y", "AXIS_Z", "AXIS_W" };
	for (int i = 0; i < V::AXIS_COUNT; i++) {
		_VariantCall::add_enum_constant(in_type_arg, "Axis", axis_names[i], i);
	}
}

static void add_projection_constants() {
	static const char *const plane_names[] = { "PLANE_NEAR", "PLANE_FAR", "PLANE_LEFT", "PLANE_TOP", "PLANE_RIGHT", "PLANE_BOTTOM" };
	static const int planes[] = { Projection::PLANE_NEAR, Projection::PLANE_FAR, Projection::PLANE_LEFT, Projection::PLANE_TOP, Projection::PLANE_RIGHT, Projection::PLANE_BOTTOM };
	for (int i = 0; i < 6; i++) {
		_VariantCall::add_enum_constant(Variant::PROJECTION, "Planes", plane_names[i], planes[i]);
	}
	Projection matrix;
	add_named_constants(Variant::PROJECTION, { { "IDENTITY", matrix } });
	matrix.set_zero();
	add_named_constants(Variant::PROJECTION, { { "ZERO", matrix } });
}

static void _register_variant_builtin_constants() {
	const int named_colors = Color::get_named_color_count();
	for (int i = 0; i < named_colors; i++) {
		_VariantCall::add_variant_constant(Variant::COLOR, Color::get_named_color_name(i), Color::get_named_color(i));
	}

	add_axis_enum<Vector2>(Variant::VECTOR2);
	add_axis_enum<Vector2i>(Variant::VECTOR2I);
	add_axis_enum<Vector3>(Variant::VECTOR3);
	add_axis_enum<Vector3i>(Variant::VECTOR3I);
	add_axis_enum<Vector4>(Variant::VECTOR4);
	add_axis_enum<Vector4i>(Variant::VECTOR4I);

	add_named_constants(Variant::VECTOR2, { { "ZERO", Vector2() }, { "ONE", vector_filled<Vector2>(1) }, { "INF", vector_filled<Vector2>(Math::INF) }, { "LEFT", Vector2::LEFT }, { "RIGHT", Vector2::RIGHT }, { "UP", Vector2::UP }, { "DOWN", Vector2::DOWN } });
	add_named_constants(Variant::VECTOR2I, { { "ZERO", Vector2i() }, { "ONE", vector_filled<Vector2i>(1) }, { "MIN", vector_filled<Vector2i>(INT32_MIN) }, { "MAX", vector_filled<Vector2i>(INT32_MAX) }, { "LEFT", Vector2i::LEFT }, { "RIGHT", Vector2i::RIGHT }, { "UP", Vector2i::UP }, { "DOWN", Vector2i::DOWN } });
	add_named_constants(Variant::VECTOR3, { { "ZERO", Vector3() }, { "ONE", vector_filled<Vector3>(1) }, { "INF", vector_filled<Vector3>(Math::INF) }, { "LEFT", Vector3::LEFT }, { "RIGHT", Vector3::RIGHT }, { "UP", Vector3::UP }, { "DOWN", Vector3::DOWN }, { "FORWARD", Vector3::FORWARD }, { "BACK", Vector3::BACK }, { "MODEL_LEFT", Vector3::MODEL_LEFT }, { "MODEL_RIGHT", Vector3::MODEL_RIGHT }, { "MODEL_TOP", Vector3::MODEL_TOP }, { "MODEL_BOTTOM", Vector3::MODEL_BOTTOM }, { "MODEL_FRONT", Vector3::MODEL_FRONT }, { "MODEL_REAR", Vector3::MODEL_REAR } });
	add_named_constants(Variant::VECTOR3I, { { "ZERO", Vector3i() }, { "ONE", vector_filled<Vector3i>(1) }, { "MIN", vector_filled<Vector3i>(INT32_MIN) }, { "MAX", vector_filled<Vector3i>(INT32_MAX) }, { "LEFT", Vector3i::LEFT }, { "RIGHT", Vector3i::RIGHT }, { "UP", Vector3i::UP }, { "DOWN", Vector3i::DOWN }, { "FORWARD", Vector3i::FORWARD }, { "BACK", Vector3i::BACK } });
	add_named_constants(Variant::VECTOR4, { { "ZERO", Vector4() }, { "ONE", vector_filled<Vector4>(1) }, { "INF", vector_filled<Vector4>(Math::INF) } });
	add_named_constants(Variant::VECTOR4I, { { "ZERO", Vector4i() }, { "ONE", vector_filled<Vector4i>(1) }, { "MIN", vector_filled<Vector4i>(INT32_MIN) }, { "MAX", vector_filled<Vector4i>(INT32_MAX) } });

	add_named_constants(Variant::TRANSFORM2D, { { "IDENTITY", Transform2D() }, { "FLIP_X", Transform2D::FLIP_X }, { "FLIP_Y", Transform2D::FLIP_Y } });
	add_named_constants(Variant::TRANSFORM3D, { { "IDENTITY", Transform3D() }, { "FLIP_X", Transform3D::FLIP_X }, { "FLIP_Y", Transform3D::FLIP_Y }, { "FLIP_Z", Transform3D::FLIP_Z } });
	add_named_constants(Variant::BASIS, { { "IDENTITY", Basis() }, { "FLIP_X", Basis::FLIP_X }, { "FLIP_Y", Basis::FLIP_Y }, { "FLIP_Z", Basis::FLIP_Z } });
	add_named_constants(Variant::PLANE, { { "PLANE_YZ", Plane::PLANE_YZ }, { "PLANE_XZ", Plane::PLANE_XZ }, { "PLANE_XY", Plane::PLANE_XY } });
	add_named_constants(Variant::QUATERNION, { { "IDENTITY", Quaternion() } });
	add_projection_constants();
}

void Variant::_register_variant_methods() {
	_register_variant_builtin_methods_string();
	_register_variant_builtin_methods_math();
	_register_variant_builtin_methods_misc();
	_register_variant_builtin_methods_array();
	_register_variant_builtin_constants();
}

void Variant::_unregister_variant_methods() {
	//clear methods
	heap_delete_array(builtin_method_names);
	heap_delete_array(builtin_method_info);
	heap_delete_array(_VariantCall::variant_constants);
}
