/**************************************************************************/
/*  method_bind_common.h                                                  */

#pragma once

#include "core/object/method_bind.h"
#include "core/variant/binder_common.h"

DECLARE_VARIANT_BITFIELD(MethodFlags)

/**** VARIADIC TEMPLATES ****/

#ifndef TYPED_METHOD_BIND
class __UnexistingClass;
#define MB_T __UnexistingClass
#else
#define MB_T T
#endif

// no return, not const
#ifdef TYPED_METHOD_BIND
template <typename T, typename... P>
#else
template <typename... P>
#endif
class MethodBindT : public MethodBind {
	void (MB_T::*method)(P...);

protected:
	virtual Variant::Type _gen_argument_type(int in_arg) const override {
		if (in_arg >= 0 && in_arg < (int)sizeof...(P)) {
			return call_get_argument_type<P...>(in_arg);
		} else {
			return Variant::NIL;
		}
	}

	virtual PropertyInfo _gen_argument_type_info(int in_arg) const override {
		PropertyInfo pi;
		call_get_argument_type_info<P...>(in_arg, pi);
		return pi;
	}

public:
#ifdef DEBUG_ENABLED
	virtual OrblitTypeInfo::Metadata get_argument_meta(int in_arg) const override {
		return call_get_argument_metadata<P...>(in_arg);
	}

#endif // DEBUG_ENABLED
	virtual Variant call(Object *in_object, const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) const override {
#ifdef TOOLS_ENABLED
		RETURN_VALUE_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), Variant(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_variant_args_dv(static_cast<T *>(in_object), method, in_args, in_arg_count, out_error_arg, get_default_arguments());
#else
		call_with_variant_args_dv(reinterpret_cast<MB_T *>(in_object), method, in_args, in_arg_count, out_error_arg, get_default_arguments());
#endif
		return Variant();
	}

	virtual void validated_call(Object *in_object, const Variant **in_args, Variant *out_ret) const override {
#ifdef TOOLS_ENABLED
		RETURN_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_validated_object_instance_args(static_cast<T *>(in_object), method, in_args);
#else
		call_with_validated_object_instance_args(reinterpret_cast<MB_T *>(in_object), method, in_args);
#endif
	}

	virtual void ptrcall(Object *in_object, const void **in_args, void *out_ret) const override {
#ifdef TOOLS_ENABLED
		RETURN_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_ptr_args<T, P...>(static_cast<T *>(in_object), method, in_args);
#else
		call_with_ptr_args<MB_T, P...>(reinterpret_cast<MB_T *>(in_object), method, in_args);
#endif
	}

	MethodBindT(void (MB_T::*in_method)(P...)) {
		method = in_method;
		_generate_argument_types(sizeof...(P));
		set_argument_count(sizeof...(P));
	}
};

template <typename T, typename... P>
MethodBind *create_method_bind(void (T::*in_method)(P...)) {
#ifdef TYPED_METHOD_BIND
	MethodBind *a = heap_new((MethodBindT<T, P...>)(in_method));
#else
	MethodBind *a = heap_new((MethodBindT<P...>)(reinterpret_cast<void (MB_T::*)(P...)>(in_method)));
#endif
	a->set_instance_class(T::get_static_class_name());
	return a;
}

// no return, const

#ifdef TYPED_METHOD_BIND
template <typename T, typename... P>
#else
template <typename... P>
#endif
class MethodBindTC : public MethodBind {
	void (MB_T::*method)(P...) const;

protected:
	virtual Variant::Type _gen_argument_type(int in_arg) const override {
		if (in_arg >= 0 && in_arg < (int)sizeof...(P)) {
			return call_get_argument_type<P...>(in_arg);
		} else {
			return Variant::NIL;
		}
	}

	virtual PropertyInfo _gen_argument_type_info(int in_arg) const override {
		PropertyInfo pi;
		call_get_argument_type_info<P...>(in_arg, pi);
		return pi;
	}

public:
#ifdef DEBUG_ENABLED
	virtual OrblitTypeInfo::Metadata get_argument_meta(int in_arg) const override {
		return call_get_argument_metadata<P...>(in_arg);
	}

#endif // DEBUG_ENABLED
	virtual Variant call(Object *in_object, const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) const override {
#ifdef TOOLS_ENABLED
		RETURN_VALUE_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), Variant(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_variant_argsc_dv(static_cast<T *>(in_object), method, in_args, in_arg_count, out_error_arg, get_default_arguments());
#else
		call_with_variant_argsc_dv(reinterpret_cast<MB_T *>(in_object), method, in_args, in_arg_count, out_error_arg, get_default_arguments());
#endif
		return Variant();
	}

	virtual void validated_call(Object *in_object, const Variant **in_args, Variant *out_ret) const override {
#ifdef TOOLS_ENABLED
		RETURN_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_validated_object_instance_argsc(static_cast<T *>(in_object), method, in_args);
#else
		call_with_validated_object_instance_argsc(reinterpret_cast<MB_T *>(in_object), method, in_args);
#endif
	}

	virtual void ptrcall(Object *in_object, const void **in_args, void *out_ret) const override {
#ifdef TOOLS_ENABLED
		RETURN_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_ptr_argsc<T, P...>(static_cast<T *>(in_object), method, in_args);
#else
		call_with_ptr_argsc<MB_T, P...>(reinterpret_cast<MB_T *>(in_object), method, in_args);
#endif
	}

	MethodBindTC(void (MB_T::*in_method)(P...) const) {
		method = in_method;
		_set_const(true);
		_generate_argument_types(sizeof...(P));
		set_argument_count(sizeof...(P));
	}
};

template <typename T, typename... P>
MethodBind *create_method_bind(void (T::*in_method)(P...) const) {
#ifdef TYPED_METHOD_BIND
	MethodBind *a = heap_new((MethodBindTC<T, P...>)(in_method));
#else
	MethodBind *a = heap_new((MethodBindTC<P...>)(reinterpret_cast<void (MB_T::*)(P...) const>(in_method)));
#endif
	a->set_instance_class(T::get_static_class_name());
	return a;
}

// return, not const

#ifdef TYPED_METHOD_BIND
template <typename T, typename R, typename... P>
#else
template <typename R, typename... P>
#endif
class MethodBindTR : public MethodBind {
	R (MB_T::*method)(P...);

protected:
	virtual Variant::Type _gen_argument_type(int in_arg) const override {
		if (in_arg >= 0 && in_arg < (int)sizeof...(P)) {
			return call_get_argument_type<P...>(in_arg);
		} else {
			return GetTypeInfo<R>::VARIANT_TYPE;
		}
	}

	virtual PropertyInfo _gen_argument_type_info(int in_arg) const override {
		if (in_arg >= 0 && in_arg < (int)sizeof...(P)) {
			PropertyInfo pi;
			call_get_argument_type_info<P...>(in_arg, pi);
			return pi;
		} else {
			return GetTypeInfo<R>::get_class_info();
		}
	}

public:
#ifdef DEBUG_ENABLED
	virtual OrblitTypeInfo::Metadata get_argument_meta(int in_arg) const override {
		if (in_arg >= 0) {
			return call_get_argument_metadata<P...>(in_arg);
		} else {
			return GetTypeInfo<R>::METADATA;
		}
	}
#endif // DEBUG_ENABLED

	virtual Variant call(Object *in_object, const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) const override {
		Variant ret;
#ifdef TOOLS_ENABLED
		RETURN_VALUE_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), ret, vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_variant_args_ret_dv(static_cast<T *>(in_object), method, in_args, in_arg_count, ret, out_error_arg, get_default_arguments());
#else
		call_with_variant_args_ret_dv(reinterpret_cast<MB_T *>(in_object), method, in_args, in_arg_count, ret, out_error_arg, get_default_arguments());
#endif
		return ret;
	}

	virtual void validated_call(Object *in_object, const Variant **in_args, Variant *out_ret) const override {
#ifdef TOOLS_ENABLED
		RETURN_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_validated_object_instance_args_ret(static_cast<T *>(in_object), method, in_args, out_ret);
#else
		call_with_validated_object_instance_args_ret(reinterpret_cast<MB_T *>(in_object), method, in_args, out_ret);
#endif
	}

	virtual void ptrcall(Object *in_object, const void **in_args, void *out_ret) const override {
#ifdef TOOLS_ENABLED
		RETURN_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_ptr_args_ret<T, R, P...>(static_cast<T *>(in_object), method, in_args, out_ret);
#else
		call_with_ptr_args_ret<MB_T, R, P...>(reinterpret_cast<MB_T *>(in_object), method, in_args, out_ret);
#endif
	}

	MethodBindTR(R (MB_T::*in_method)(P...)) {
		method = in_method;
		_set_returns(true);
		_generate_argument_types(sizeof...(P));
		set_argument_count(sizeof...(P));
	}
};

template <typename T, typename R, typename... P>
MethodBind *create_method_bind(R (T::*in_method)(P...)) {
#ifdef TYPED_METHOD_BIND
	MethodBind *a = heap_new((MethodBindTR<T, R, P...>)(in_method));
#else
	MethodBind *a = heap_new((MethodBindTR<R, P...>)(reinterpret_cast<R (MB_T::*)(P...)>(in_method)));
#endif

	a->set_instance_class(T::get_static_class_name());
	return a;
}

// return, const

#ifdef TYPED_METHOD_BIND
template <typename T, typename R, typename... P>
#else
template <typename R, typename... P>
#endif
class MethodBindTRC : public MethodBind {
	R (MB_T::*method)(P...) const;

protected:
	virtual Variant::Type _gen_argument_type(int in_arg) const override {
		if (in_arg >= 0 && in_arg < (int)sizeof...(P)) {
			return call_get_argument_type<P...>(in_arg);
		} else {
			return GetTypeInfo<R>::VARIANT_TYPE;
		}
	}

	virtual PropertyInfo _gen_argument_type_info(int in_arg) const override {
		if (in_arg >= 0 && in_arg < (int)sizeof...(P)) {
			PropertyInfo pi;
			call_get_argument_type_info<P...>(in_arg, pi);
			return pi;
		} else {
			return GetTypeInfo<R>::get_class_info();
		}
	}

public:
#ifdef DEBUG_ENABLED
	virtual OrblitTypeInfo::Metadata get_argument_meta(int in_arg) const override {
		if (in_arg >= 0) {
			return call_get_argument_metadata<P...>(in_arg);
		} else {
			return GetTypeInfo<R>::METADATA;
		}
	}
#endif // DEBUG_ENABLED

	virtual Variant call(Object *in_object, const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) const override {
		Variant ret;
#ifdef TOOLS_ENABLED
		RETURN_VALUE_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), ret, vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_variant_args_retc_dv(static_cast<T *>(in_object), method, in_args, in_arg_count, ret, out_error_arg, get_default_arguments());
#else
		call_with_variant_args_retc_dv(reinterpret_cast<MB_T *>(in_object), method, in_args, in_arg_count, ret, out_error_arg, get_default_arguments());
#endif
		return ret;
	}

	virtual void validated_call(Object *in_object, const Variant **in_args, Variant *out_ret) const override {
#ifdef TOOLS_ENABLED
		RETURN_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_validated_object_instance_args_retc(static_cast<T *>(in_object), method, in_args, out_ret);
#else
		call_with_validated_object_instance_args_retc(reinterpret_cast<MB_T *>(in_object), method, in_args, out_ret);
#endif
	}

	virtual void ptrcall(Object *in_object, const void **in_args, void *out_ret) const override {
#ifdef TOOLS_ENABLED
		RETURN_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == get_instance_class(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
#ifdef TYPED_METHOD_BIND
		call_with_ptr_args_retc<T, R, P...>(static_cast<T *>(in_object), method, in_args, out_ret);
#else
		call_with_ptr_args_retc<MB_T, R, P...>(reinterpret_cast<MB_T *>(in_object), method, in_args, out_ret);
#endif
	}

	MethodBindTRC(R (MB_T::*in_method)(P...) const) {
		method = in_method;
		_set_returns(true);
		_set_const(true);
		_generate_argument_types(sizeof...(P));
		set_argument_count(sizeof...(P));
	}
};

template <typename T, typename R, typename... P>
MethodBind *create_method_bind(R (T::*in_method)(P...) const) {
#ifdef TYPED_METHOD_BIND
	MethodBind *a = heap_new((MethodBindTRC<T, R, P...>)(in_method));
#else
	MethodBind *a = heap_new((MethodBindTRC<R, P...>)(reinterpret_cast<R (MB_T::*)(P...) const>(in_method)));
#endif
	a->set_instance_class(T::get_static_class_name());
	return a;
}

/* STATIC BINDS */

// no return

template <typename... P>
class MethodBindTS : public MethodBind {
	void (*function)(P...);

protected:
	virtual Variant::Type _gen_argument_type(int in_arg) const override {
		if (in_arg >= 0 && in_arg < (int)sizeof...(P)) {
			return call_get_argument_type<P...>(in_arg);
		} else {
			return Variant::NIL;
		}
	}

	virtual PropertyInfo _gen_argument_type_info(int in_arg) const override {
		PropertyInfo pi;
		call_get_argument_type_info<P...>(in_arg, pi);
		return pi;
	}

public:
#ifdef DEBUG_ENABLED
	virtual OrblitTypeInfo::Metadata get_argument_meta(int in_arg) const override {
		return call_get_argument_metadata<P...>(in_arg);
	}

#endif // DEBUG_ENABLED
	virtual Variant call(Object *in_object, const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) const override {
		(void)in_object; // unused
		call_with_variant_args_static_dv(function, in_args, in_arg_count, out_error_arg, get_default_arguments());
		return Variant();
	}

	virtual void validated_call(Object *in_object, const Variant **in_args, Variant *out_ret) const override {
		call_with_validated_variant_args_static_method(function, in_args);
	}

	virtual void ptrcall(Object *in_object, const void **in_args, void *out_ret) const override {
		(void)in_object;
		(void)out_ret;
		call_with_ptr_args_static_method(function, in_args);
	}

	MethodBindTS(void (*in_function)(P...)) {
		function = in_function;
		_generate_argument_types(sizeof...(P));
		set_argument_count(sizeof...(P));
		_set_static(true);
	}
};

template <typename... P>
MethodBind *create_static_method_bind(void (*in_method)(P...)) {
	MethodBind *a = heap_new((MethodBindTS<P...>)(in_method));
	return a;
}

// return

template <typename R, typename... P>
class MethodBindTRS : public MethodBind {
	R (*function)(P...);

protected:
	virtual Variant::Type _gen_argument_type(int in_arg) const override {
		if (in_arg >= 0 && in_arg < (int)sizeof...(P)) {
			return call_get_argument_type<P...>(in_arg);
		} else {
			return GetTypeInfo<R>::VARIANT_TYPE;
		}
	}

	virtual PropertyInfo _gen_argument_type_info(int in_arg) const override {
		if (in_arg >= 0 && in_arg < (int)sizeof...(P)) {
			PropertyInfo pi;
			call_get_argument_type_info<P...>(in_arg, pi);
			return pi;
		} else {
			return GetTypeInfo<R>::get_class_info();
		}
	}

public:
#ifdef DEBUG_ENABLED
	virtual OrblitTypeInfo::Metadata get_argument_meta(int in_arg) const override {
		if (in_arg >= 0) {
			return call_get_argument_metadata<P...>(in_arg);
		} else {
			return GetTypeInfo<R>::METADATA;
		}
	}

#endif // DEBUG_ENABLED
	virtual Variant call(Object *in_object, const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) const override {
		Variant ret;
		call_with_variant_args_static_ret_dv(function, in_args, in_arg_count, ret, out_error_arg, get_default_arguments());
		return ret;
	}

	virtual void validated_call(Object *in_object, const Variant **in_args, Variant *out_ret) const override {
		call_with_validated_variant_args_static_method_ret(function, in_args, out_ret);
	}

	virtual void ptrcall(Object *in_object, const void **in_args, void *out_ret) const override {
		(void)in_object;
		call_with_ptr_args_static_method_ret(function, in_args, out_ret);
	}

	MethodBindTRS(R (*in_function)(P...)) {
		function = in_function;
		_generate_argument_types(sizeof...(P));
		set_argument_count(sizeof...(P));
		_set_static(true);
		_set_returns(true);
	}
};

template <typename R, typename... P>
MethodBind *create_static_method_bind(R (*in_method)(P...)) {
	MethodBind *a = heap_new((MethodBindTRS<R, P...>)(in_method));
	return a;
}
