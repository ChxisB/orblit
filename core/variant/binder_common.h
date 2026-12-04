/**************************************************************************/
/*  binder_common.h                                                       */

#pragma once

#include "core/typedefs.h"
#include "core/variant/method_ptrcall.h"
#include "core/variant/type_info.h"
#include "core/variant/variant.h"
#include "core/variant/variant_caster.h"
#include "core/variant/variant_internal.h"

#include <cstdio>

template <>
struct PtrToArg<char32_t> {
	_FORCE_INLINE_ static char32_t convert(const void *in_ptr_arg) {
		return char32_t(*reinterpret_cast<const int64_t *>(in_ptr_arg));
	}
	typedef int64_t EncodeT;
	_FORCE_INLINE_ static void encode(char32_t in_val, const void *in_ptr_arg) {
		*(int64_t *)in_ptr_arg = in_val;
	}
};

template <typename T, typename... P, size_t... Is>
void call_with_variant_args_helper(T *in_instance, void (T::*in_method)(P...), const Variant **in_args, Callable::CallError &out_error_arg, IndexSequence<Is...>) {
	out_error_arg.error = Callable::CallError::CALL_OK;

#ifdef DEBUG_ENABLED
	(in_instance->*in_method)(VariantCasterAndValidate<P>::cast(in_args, Is, out_error_arg)...);
#else
	(in_instance->*in_method)(VariantCaster<P>::cast(*in_args[Is])...);
#endif // DEBUG_ENABLED
	(void)(in_args); //avoid warning
}

template <typename T, typename... P, size_t... Is>
void call_with_variant_argsc_helper(T *in_instance, void (T::*in_method)(P...) const, const Variant **in_args, Callable::CallError &out_error_arg, IndexSequence<Is...>) {
	out_error_arg.error = Callable::CallError::CALL_OK;

#ifdef DEBUG_ENABLED
	(in_instance->*in_method)(VariantCasterAndValidate<P>::cast(in_args, Is, out_error_arg)...);
#else
	(in_instance->*in_method)(VariantCaster<P>::cast(*in_args[Is])...);
#endif // DEBUG_ENABLED
	(void)(in_args); //avoid warning
}

template <typename T, typename... P, size_t... Is>
void call_with_ptr_args_helper(T *in_instance, void (T::*in_method)(P...), const void **in_args, IndexSequence<Is...>) {
	(in_instance->*in_method)(PtrToArg<P>::convert(in_args[Is])...);
}

template <typename T, typename... P, size_t... Is>
void call_with_ptr_argsc_helper(T *in_instance, void (T::*in_method)(P...) const, const void **in_args, IndexSequence<Is...>) {
	(in_instance->*in_method)(PtrToArg<P>::convert(in_args[Is])...);
}

template <typename T, typename R, typename... P, size_t... Is>
void call_with_ptr_args_ret_helper(T *in_instance, R (T::*in_method)(P...), const void **in_args, void *out_ret, IndexSequence<Is...>) {
	PtrToArg<R>::encode((in_instance->*in_method)(PtrToArg<P>::convert(in_args[Is])...), out_ret);
}

template <typename T, typename R, typename... P, size_t... Is>
void call_with_ptr_args_retc_helper(T *in_instance, R (T::*in_method)(P...) const, const void **in_args, void *out_ret, IndexSequence<Is...>) {
	PtrToArg<R>::encode((in_instance->*in_method)(PtrToArg<P>::convert(in_args[Is])...), out_ret);
}

template <typename T, typename... P, size_t... Is>
void call_with_ptr_args_static_helper(T *in_instance, void (*in_method)(T *, P...), const void **in_args, IndexSequence<Is...>) {
	in_method(in_instance, PtrToArg<P>::convert(in_args[Is])...);
}

template <typename T, typename R, typename... P, size_t... Is>
void call_with_ptr_args_static_retc_helper(T *in_instance, R (*in_method)(T *, P...), const void **in_args, void *out_ret, IndexSequence<Is...>) {
	PtrToArg<R>::encode(in_method(in_instance, PtrToArg<P>::convert(in_args[Is])...), out_ret);
}

template <typename R, typename... P, size_t... Is>
void call_with_ptr_args_static_method_ret_helper(R (*in_method)(P...), const void **in_args, void *out_ret, IndexSequence<Is...>) {
	PtrToArg<R>::encode(in_method(PtrToArg<P>::convert(in_args[Is])...), out_ret);
}

template <typename... P, size_t... Is>
void call_with_ptr_args_static_method_helper(void (*in_method)(P...), const void **in_args, IndexSequence<Is...>) {
	in_method(PtrToArg<P>::convert(in_args[Is])...);
}

template <typename T, typename... P, size_t... Is>
void call_with_validated_variant_args_helper(T *in_instance, void (T::*in_method)(P...), const Variant **in_args, IndexSequence<Is...>) {
	(in_instance->*in_method)((VariantInternalAccessor<std::decay_t<P>>::get(in_args[Is]))...);
}

template <typename T, typename... P, size_t... Is>
void call_with_validated_variant_argsc_helper(T *in_instance, void (T::*in_method)(P...) const, const Variant **in_args, IndexSequence<Is...>) {
	(in_instance->*in_method)((VariantInternalAccessor<std::decay_t<P>>::get(in_args[Is]))...);
}

template <typename T, typename R, typename... P, size_t... Is>
void call_with_validated_variant_args_ret_helper(T *in_instance, R (T::*in_method)(P...), const Variant **in_args, Variant *out_ret, IndexSequence<Is...>) {
	VariantInternalAccessor<std::decay_t<R>>::set(out_ret, (in_instance->*in_method)((VariantInternalAccessor<std::decay_t<P>>::get(in_args[Is]))...));
}

template <typename T, typename R, typename... P, size_t... Is>
void call_with_validated_variant_args_retc_helper(T *in_instance, R (T::*in_method)(P...) const, const Variant **in_args, Variant *out_ret, IndexSequence<Is...>) {
	VariantInternalAccessor<std::decay_t<R>>::set(out_ret, (in_instance->*in_method)((VariantInternalAccessor<std::decay_t<P>>::get(in_args[Is]))...));
}

template <typename T, typename R, typename... P, size_t... Is>
void call_with_validated_variant_args_static_retc_helper(T *in_instance, R (*in_method)(T *, P...), const Variant **in_args, Variant *out_ret, IndexSequence<Is...>) {
	VariantInternalAccessor<std::decay_t<R>>::set(out_ret, in_method(in_instance, (VariantInternalAccessor<std::decay_t<P>>::get(in_args[Is]))...));
}

template <typename T, typename... P, size_t... Is>
void call_with_validated_variant_args_static_helper(T *in_instance, void (*in_method)(T *, P...), const Variant **in_args, IndexSequence<Is...>) {
	in_method(in_instance, (VariantInternalAccessor<std::decay_t<P>>::get(in_args[Is]))...);
}

template <typename R, typename... P, size_t... Is>
void call_with_validated_variant_args_static_method_ret_helper(R (*in_method)(P...), const Variant **in_args, Variant *out_ret, IndexSequence<Is...>) {
	VariantInternalAccessor<std::decay_t<R>>::set(out_ret, in_method((VariantInternalAccessor<std::decay_t<P>>::get(in_args[Is]))...));
}

template <typename... P, size_t... Is>
void call_with_validated_variant_args_static_method_helper(void (*in_method)(P...), const Variant **in_args, IndexSequence<Is...>) {
	in_method((VariantInternalAccessor<std::decay_t<P>>::get(in_args[Is]))...);
}

template <typename T, typename... P>
void call_with_variant_args(T *in_instance, void (T::*in_method)(P...), const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}

	if ((size_t)in_argcount < sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED
	call_with_variant_args_helper<T, P...>(in_instance, in_method, in_args, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename... P>
void call_with_variant_args_dv(T *in_instance, void (T::*in_method)(P...), const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg, const Vector<Variant> &in_default_values) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	int32_t missing = (int32_t)sizeof...(P) - (int32_t)in_argcount;

	int32_t dvs = in_default_values.size();
#ifdef DEBUG_ENABLED
	if (missing > dvs) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	const Variant *args[sizeof...(P) == 0 ? 1 : sizeof...(P)]; //avoid zero sized array
	for (int32_t i = 0; i < (int32_t)sizeof...(P); i++) {
		if (i < in_argcount) {
			args[i] = in_args[i];
		} else {
			args[i] = &in_default_values[i - in_argcount + (dvs - missing)];
		}
	}

	call_with_variant_args_helper(in_instance, in_method, args, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename... P>
void call_with_variant_argsc(T *in_instance, void (T::*in_method)(P...) const, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}

	if ((size_t)in_argcount < sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED
	call_with_variant_argsc_helper<T, P...>(in_instance, in_method, in_args, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename... P>
void call_with_variant_argsc_dv(T *in_instance, void (T::*in_method)(P...) const, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg, const Vector<Variant> &in_default_values) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	int32_t missing = (int32_t)sizeof...(P) - (int32_t)in_argcount;

	int32_t dvs = in_default_values.size();
#ifdef DEBUG_ENABLED
	if (missing > dvs) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	const Variant *args[sizeof...(P) == 0 ? 1 : sizeof...(P)]; //avoid zero sized array
	for (int32_t i = 0; i < (int32_t)sizeof...(P); i++) {
		if (i < in_argcount) {
			args[i] = in_args[i];
		} else {
			args[i] = &in_default_values[i - in_argcount + (dvs - missing)];
		}
	}

	call_with_variant_argsc_helper(in_instance, in_method, args, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_variant_args_ret_dv(T *in_instance, R (T::*in_method)(P...), const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg, const Vector<Variant> &in_default_values) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	int32_t missing = (int32_t)sizeof...(P) - (int32_t)in_argcount;

	int32_t dvs = in_default_values.size();
#ifdef DEBUG_ENABLED
	if (missing > dvs) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	const Variant *args[sizeof...(P) == 0 ? 1 : sizeof...(P)]; //avoid zero sized array
	for (int32_t i = 0; i < (int32_t)sizeof...(P); i++) {
		if (i < in_argcount) {
			args[i] = in_args[i];
		} else {
			args[i] = &in_default_values[i - in_argcount + (dvs - missing)];
		}
	}

	call_with_variant_args_ret_helper(in_instance, in_method, args, out_ret, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_variant_args_retc_dv(T *in_instance, R (T::*in_method)(P...) const, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg, const Vector<Variant> &in_default_values) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	int32_t missing = (int32_t)sizeof...(P) - (int32_t)in_argcount;

	int32_t dvs = in_default_values.size();
#ifdef DEBUG_ENABLED
	if (missing > dvs) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	const Variant *args[sizeof...(P) == 0 ? 1 : sizeof...(P)]; //avoid zero sized array
	for (int32_t i = 0; i < (int32_t)sizeof...(P); i++) {
		if (i < in_argcount) {
			args[i] = in_args[i];
		} else {
			args[i] = &in_default_values[i - in_argcount + (dvs - missing)];
		}
	}

	call_with_variant_args_retc_helper(in_instance, in_method, args, out_ret, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename... P>
void call_with_ptr_args(T *in_instance, void (T::*in_method)(P...), const void **in_args) {
	call_with_ptr_args_helper<T, P...>(in_instance, in_method, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename... P>
void call_with_ptr_argsc(T *in_instance, void (T::*in_method)(P...) const, const void **in_args) {
	call_with_ptr_argsc_helper<T, P...>(in_instance, in_method, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_ptr_args_ret(T *in_instance, R (T::*in_method)(P...), const void **in_args, void *out_ret) {
	call_with_ptr_args_ret_helper<T, R, P...>(in_instance, in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_ptr_args_retc(T *in_instance, R (T::*in_method)(P...) const, const void **in_args, void *out_ret) {
	call_with_ptr_args_retc_helper<T, R, P...>(in_instance, in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename... P>
void call_with_ptr_args_static(T *in_instance, void (*in_method)(T *, P...), const void **in_args) {
	call_with_ptr_args_static_helper<T, P...>(in_instance, in_method, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_ptr_args_static_retc(T *in_instance, R (*in_method)(T *, P...), const void **in_args, void *out_ret) {
	call_with_ptr_args_static_retc_helper<T, R, P...>(in_instance, in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename R, typename... P>
void call_with_ptr_args_static_method_ret(R (*in_method)(P...), const void **in_args, void *out_ret) {
	call_with_ptr_args_static_method_ret_helper<R, P...>(in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename... P>
void call_with_ptr_args_static_method(void (*in_method)(P...), const void **in_args) {
	call_with_ptr_args_static_method_helper<P...>(in_method, in_args, BuildIndexSequence<sizeof...(P)>{});
}

// Validated

template <typename T, typename... P>
void call_with_validated_variant_args(Variant *in_base, void (T::*in_method)(P...), const Variant **in_args) {
	call_with_validated_variant_args_helper<T, P...>(&VariantInternalAccessor<T>::get(in_base), in_method, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_validated_variant_args_ret(Variant *in_base, R (T::*in_method)(P...), const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_ret_helper<T, R, P...>(&VariantInternalAccessor<T>::get(in_base), in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_validated_variant_args_retc(Variant *in_base, R (T::*in_method)(P...) const, const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_retc_helper<T, R, P...>(&VariantInternalAccessor<T>::get(in_base), in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename... P>
void call_with_validated_variant_args_static(Variant *in_base, void (*in_method)(T *, P...), const Variant **in_args) {
	call_with_validated_variant_args_static_helper<T, P...>(&VariantInternalAccessor<T>::get(in_base), in_method, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_validated_variant_args_static_retc(Variant *in_base, R (*in_method)(T *, P...), const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_static_retc_helper<T, R, P...>(&VariantInternalAccessor<T>::get(in_base), in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename... P>
void call_with_validated_variant_args_static_method(void (*in_method)(P...), const Variant **in_args) {
	call_with_validated_variant_args_static_method_helper<P...>(in_method, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename R, typename... P>
void call_with_validated_variant_args_static_method_ret(R (*in_method)(P...), const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_static_method_ret_helper<R, P...>(in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

// Validated Object

template <typename T, typename... P>
void call_with_validated_object_instance_args(T *in_base, void (T::*in_method)(P...), const Variant **in_args) {
	call_with_validated_variant_args_helper<T, P...>(in_base, in_method, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename... P>
void call_with_validated_object_instance_argsc(T *in_base, void (T::*in_method)(P...) const, const Variant **in_args) {
	call_with_validated_variant_argsc_helper<T, P...>(in_base, in_method, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_validated_object_instance_args_ret(T *in_base, R (T::*in_method)(P...), const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_ret_helper<T, R, P...>(in_base, in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_validated_object_instance_args_retc(T *in_base, R (T::*in_method)(P...) const, const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_retc_helper<T, R, P...>(in_base, in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename... P>
void call_with_validated_object_instance_args_static(T *in_base, void (*in_method)(T *, P...), const Variant **in_args) {
	call_with_validated_variant_args_static_helper<T, P...>(in_base, in_method, in_args, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_validated_object_instance_args_static_retc(T *in_base, R (*in_method)(T *, P...), const Variant **in_args, Variant *out_ret) {
	call_with_validated_variant_args_static_retc_helper<T, R, P...>(in_base, in_method, in_args, out_ret, BuildIndexSequence<sizeof...(P)>{});
}

// GCC raises "parameter 'in_args' set but not used" when P = {},
// it's not clever enough to treat other P values as making this branch valid.
ORBLIT_GCC_WARNING_PUSH_AND_IGNORE("-Wunused-but-set-parameter")

template <typename Q>
void call_get_argument_type_helper(int in_arg, int &out_index_arg, Variant::Type &out_type_arg) {
	if (in_arg == out_index_arg) {
		out_type_arg = GetTypeInfo<Q>::VARIANT_TYPE;
	}
	out_index_arg++;
}

template <typename... P>
Variant::Type call_get_argument_type(int in_arg) {
	Variant::Type type = Variant::NIL;
	int index = 0;
	// I think rocket science is simpler than modern C++.
	using expand_type = int[];
	expand_type a{ 0, (call_get_argument_type_helper<P>(in_arg, index, type), 0)... };
	(void)a; // Suppress (valid, but unavoidable) -Wunused-variable warning.
	(void)index; // Suppress GCC warning.
	return type;
}

template <typename Q>
void call_get_argument_type_info_helper(int in_arg, int &out_index_arg, PropertyInfo &out_info_arg) {
	if (in_arg == out_index_arg) {
		out_info_arg = GetTypeInfo<Q>::get_class_info();
	}
	out_index_arg++;
}

template <typename... P>
void call_get_argument_type_info(int in_arg, PropertyInfo &out_info_arg) {
	int index = 0;
	// I think rocket science is simpler than modern C++.
	using expand_type = int[];
	expand_type a{ 0, (call_get_argument_type_info_helper<P>(in_arg, index, out_info_arg), 0)... };
	(void)a; // Suppress (valid, but unavoidable) -Wunused-variable warning.
	(void)index; // Suppress GCC warning.
}

#ifdef DEBUG_ENABLED
template <typename Q>
void call_get_argument_metadata_helper(int in_arg, int &out_index_arg, OrblitTypeInfo::Metadata &out_metadata) {
	if (in_arg == out_index_arg) {
		out_metadata = GetTypeInfo<Q>::METADATA;
	}
	out_index_arg++;
}

template <typename... P>
OrblitTypeInfo::Metadata call_get_argument_metadata(int in_arg) {
	OrblitTypeInfo::Metadata md = OrblitTypeInfo::METADATA_NONE;

	int index = 0;
	// I think rocket science is simpler than modern C++.
	using expand_type = int[];
	expand_type a{ 0, (call_get_argument_metadata_helper<P>(in_arg, index, md), 0)... };
	(void)a; // Suppress (valid, but unavoidable) -Wunused-variable warning.
	(void)index;
	return md;
}

#endif // DEBUG_ENABLED

//////////////////////

template <typename T, typename R, typename... P, size_t... Is>
void call_with_variant_args_ret_helper(T *in_instance, R (T::*in_method)(P...), const Variant **in_args, Variant &out_ret, Callable::CallError &out_error_arg, IndexSequence<Is...>) {
	out_error_arg.error = Callable::CallError::CALL_OK;

#ifdef DEBUG_ENABLED
	out_ret = VariantInternal::make((in_instance->*in_method)(VariantCasterAndValidate<P>::cast(in_args, Is, out_error_arg)...));
#else
	out_ret = VariantInternal::make((in_instance->*in_method)(VariantCaster<P>::cast(*in_args[Is])...));
#endif
}

template <typename R, typename... P, size_t... Is>
void call_with_variant_args_static_ret(R (*in_method)(P...), const Variant **in_args, Variant &out_ret, Callable::CallError &out_error_arg, IndexSequence<Is...>) {
	out_error_arg.error = Callable::CallError::CALL_OK;

#ifdef DEBUG_ENABLED
	out_ret = VariantInternal::make((in_method)(VariantCasterAndValidate<P>::cast(in_args, Is, out_error_arg)...));
#else
	out_ret = VariantInternal::make((in_method)(VariantCaster<P>::cast(*in_args[Is])...));
#endif // DEBUG_ENABLED
}

template <typename... P, size_t... Is>
void call_with_variant_args_static(void (*in_method)(P...), const Variant **in_args, Callable::CallError &out_error_arg, IndexSequence<Is...>) {
	out_error_arg.error = Callable::CallError::CALL_OK;

#ifdef DEBUG_ENABLED
	(in_method)(VariantCasterAndValidate<P>::cast(in_args, Is, out_error_arg)...);
#else
	(in_method)(VariantCaster<P>::cast(*in_args[Is])...);
#endif // DEBUG_ENABLED
}

template <typename T, typename R, typename... P>
void call_with_variant_args_ret(T *in_instance, R (T::*in_method)(P...), const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}

	if ((size_t)in_argcount < sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED
	call_with_variant_args_ret_helper<T, R, P...>(in_instance, in_method, in_args, out_ret, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P, size_t... Is>
void call_with_variant_args_retc_helper(T *in_instance, R (T::*in_method)(P...) const, const Variant **in_args, Variant &out_ret, Callable::CallError &out_error_arg, IndexSequence<Is...>) {
	out_error_arg.error = Callable::CallError::CALL_OK;

#ifdef DEBUG_ENABLED
	out_ret = VariantInternal::make((in_instance->*in_method)(VariantCasterAndValidate<P>::cast(in_args, Is, out_error_arg)...));
#else
	out_ret = VariantInternal::make((in_instance->*in_method)(VariantCaster<P>::cast(*in_args[Is])...));
#endif // DEBUG_ENABLED
	(void)in_args;
}

template <typename R, typename... P>
void call_with_variant_args_static_ret(R (*in_method)(P...), const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}

	if ((size_t)in_argcount < sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED
	call_with_variant_args_static_ret<R, P...>(in_method, in_args, out_ret, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename... P>
void call_with_variant_args_static(void (*in_method)(P...), const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}

	if ((size_t)in_argcount < sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED
	call_with_variant_args_static<P...>(in_method, in_args, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P>
void call_with_variant_args_retc(T *in_instance, R (T::*in_method)(P...) const, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}

	if ((size_t)in_argcount < sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED
	call_with_variant_args_retc_helper<T, R, P...>(in_instance, in_method, in_args, out_ret, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename R, typename... P, size_t... Is>
void call_with_variant_args_retc_static_helper(T *in_instance, R (*in_method)(T *, P...), const Variant **in_args, Variant &out_ret, Callable::CallError &out_error_arg, IndexSequence<Is...>) {
	out_error_arg.error = Callable::CallError::CALL_OK;

#ifdef DEBUG_ENABLED
	out_ret = VariantInternal::make((in_method)(in_instance, VariantCasterAndValidate<P>::cast(in_args, Is, out_error_arg)...));
#else
	out_ret = VariantInternal::make((in_method)(in_instance, VariantCaster<P>::cast(*in_args[Is])...));
#endif // DEBUG_ENABLED

	(void)in_args;
}

template <typename T, typename R, typename... P>
void call_with_variant_args_retc_static_helper_dv(T *in_instance, R (*in_method)(T *, P...), const Variant **in_args, int in_argcount, Variant &out_ret, const Vector<Variant> &in_default_values, Callable::CallError &out_error_arg) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	int32_t missing = (int32_t)sizeof...(P) - (int32_t)in_argcount;

	int32_t dvs = in_default_values.size();
#ifdef DEBUG_ENABLED
	if (missing > dvs) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	const Variant *args[sizeof...(P) == 0 ? 1 : sizeof...(P)]; //avoid zero sized array
	for (int32_t i = 0; i < (int32_t)sizeof...(P); i++) {
		if (i < in_argcount) {
			args[i] = in_args[i];
		} else {
			args[i] = &in_default_values[i - in_argcount + (dvs - missing)];
		}
	}

	call_with_variant_args_retc_static_helper(in_instance, in_method, args, out_ret, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename T, typename... P, size_t... Is>
void call_with_variant_args_static_helper(T *in_instance, void (*in_method)(T *, P...), const Variant **in_args, Callable::CallError &out_error_arg, IndexSequence<Is...>) {
	out_error_arg.error = Callable::CallError::CALL_OK;

#ifdef DEBUG_ENABLED
	(in_method)(in_instance, VariantCasterAndValidate<P>::cast(in_args, Is, out_error_arg)...);
#else
	(in_method)(in_instance, VariantCaster<P>::cast(*in_args[Is])...);
#endif // DEBUG_ENABLED

	(void)in_args;
}

template <typename T, typename... P>
void call_with_variant_args_static_helper_dv(T *in_instance, void (*in_method)(T *, P...), const Variant **in_args, int in_argcount, const Vector<Variant> &in_default_values, Callable::CallError &out_error_arg) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	int32_t missing = (int32_t)sizeof...(P) - (int32_t)in_argcount;

	int32_t dvs = in_default_values.size();
#ifdef DEBUG_ENABLED
	if (missing > dvs) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	const Variant *args[sizeof...(P) == 0 ? 1 : sizeof...(P)]; //avoid zero sized array
	for (int32_t i = 0; i < (int32_t)sizeof...(P); i++) {
		if (i < in_argcount) {
			args[i] = in_args[i];
		} else {
			args[i] = &in_default_values[i - in_argcount + (dvs - missing)];
		}
	}

	call_with_variant_args_static_helper(in_instance, in_method, args, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename R, typename... P>
void call_with_variant_args_static_ret_dv(R (*in_method)(P...), const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg, const Vector<Variant> &in_default_values) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	int32_t missing = (int32_t)sizeof...(P) - (int32_t)in_argcount;

	int32_t dvs = in_default_values.size();
#ifdef DEBUG_ENABLED
	if (missing > dvs) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	const Variant *args[sizeof...(P) == 0 ? 1 : sizeof...(P)]; //avoid zero sized array
	for (int32_t i = 0; i < (int32_t)sizeof...(P); i++) {
		if (i < in_argcount) {
			args[i] = in_args[i];
		} else {
			args[i] = &in_default_values[i - in_argcount + (dvs - missing)];
		}
	}

	call_with_variant_args_static_ret(in_method, args, out_ret, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

template <typename... P>
void call_with_variant_args_static_dv(void (*in_method)(P...), const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg, const Vector<Variant> &in_default_values) {
#ifdef DEBUG_ENABLED
	if ((size_t)in_argcount > sizeof...(P)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	int32_t missing = (int32_t)sizeof...(P) - (int32_t)in_argcount;

	int32_t dvs = in_default_values.size();
#ifdef DEBUG_ENABLED
	if (missing > dvs) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = sizeof...(P);
		return;
	}
#endif // DEBUG_ENABLED

	const Variant *args[sizeof...(P) == 0 ? 1 : sizeof...(P)]; //avoid zero sized array
	for (int32_t i = 0; i < (int32_t)sizeof...(P); i++) {
		if (i < in_argcount) {
			args[i] = in_args[i];
		} else {
			args[i] = &in_default_values[i - in_argcount + (dvs - missing)];
		}
	}

	call_with_variant_args_static(in_method, args, out_error_arg, BuildIndexSequence<sizeof...(P)>{});
}

ORBLIT_GCC_WARNING_POP
