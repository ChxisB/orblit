/**************************************************************************/
/*  method_bind.h                                                         */

#pragma once

#include "core/variant/type_info.h"
#include "core/variant/variant.h"

// some helpers

class MethodBind {
	int method_id;
	uint32_t hint_flags = METHOD_FLAGS_DEFAULT;
	StringName name;
	StringName instance_class;
	Vector<Variant> default_arguments;
	int default_argument_count = 0;
	int argument_count = 0;

	bool _static = false;
	bool _const = false;
	bool _returns = false;
	bool _returns_raw_obj_ptr = false;

protected:
	Variant::Type *argument_types = nullptr;
#ifdef DEBUG_ENABLED
	Vector<StringName> arg_names;
#endif // DEBUG_ENABLED
	void _set_const(bool in_const);
	void _set_static(bool in_static);
	void _set_returns(bool in_returns);
	virtual Variant::Type _gen_argument_type(int in_arg) const = 0;
	virtual PropertyInfo _gen_argument_type_info(int in_arg) const = 0;
	void _generate_argument_types(int in_count);

	void set_argument_count(int in_count) { argument_count = in_count; }

public:
	_FORCE_INLINE_ const Vector<Variant> &get_default_arguments() const { return default_arguments; }
	_FORCE_INLINE_ int get_default_argument_count() const { return default_argument_count; }

	_FORCE_INLINE_ Variant has_default_argument(int in_arg) const {
		int idx = in_arg - (argument_count - default_arguments.size());

		if (idx < 0 || idx >= default_arguments.size()) {
			return false;
		} else {
			return true;
		}
	}

	_FORCE_INLINE_ Variant get_default_argument(int in_arg) const {
		int idx = in_arg - (argument_count - default_arguments.size());

		if (idx < 0 || idx >= default_arguments.size()) {
			return Variant();
		} else {
			return default_arguments[idx];
		}
	}

	_FORCE_INLINE_ Variant::Type get_argument_type(int in_argument) const {
		RETURN_VALUE_IF(in_argument < -1 || in_argument >= argument_count, Variant::NIL);
		return argument_types[in_argument + 1];
	}

	PropertyInfo get_argument_info(int in_argument) const;
	PropertyInfo get_return_info() const;

#ifdef DEBUG_ENABLED
	void set_argument_names(const Vector<StringName> &in_names); // Set by ClassRegistry, can't be inferred otherwise.
	Vector<StringName> get_argument_names() const;

	virtual OrblitTypeInfo::Metadata get_argument_meta(int in_arg) const = 0;
#endif // DEBUG_ENABLED

	void set_hint_flags(uint32_t in_hint) { hint_flags = in_hint; }
	uint32_t get_hint_flags() const { return hint_flags | (is_const() ? METHOD_FLAG_CONST : 0) | (is_vararg() ? METHOD_FLAG_VARARG : 0) | (is_static() ? METHOD_FLAG_STATIC : 0); }
	_FORCE_INLINE_ StringName get_instance_class() const { return instance_class; }
	_FORCE_INLINE_ void set_instance_class(const StringName &in_class) { instance_class = in_class; }

	_FORCE_INLINE_ int get_argument_count() const { return argument_count; }

#ifdef TOOLS_ENABLED
	virtual bool is_valid() const { return true; }
#endif

	virtual Variant call(Object *in_object, const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) const = 0;
	virtual void validated_call(Object *in_object, const Variant **in_args, Variant *out_ret) const = 0;

	virtual void ptrcall(Object *in_object, const void **in_args, void *out_ret) const = 0;

	StringName get_name() const;
	void set_name(const StringName &in_name_arg);
	_FORCE_INLINE_ int get_method_id() const { return method_id; }
	_FORCE_INLINE_ bool is_const() const { return _const; }
	_FORCE_INLINE_ bool is_static() const { return _static; }
	_FORCE_INLINE_ bool has_return() const { return _returns; }
	virtual bool is_vararg() const { return false; }

	_FORCE_INLINE_ bool is_return_type_raw_object_ptr() { return _returns_raw_obj_ptr; }
	_FORCE_INLINE_ void set_return_type_is_raw_object_ptr(bool in_returns_raw_obj) { _returns_raw_obj_ptr = in_returns_raw_obj; }

	void set_default_arguments(const Vector<Variant> &in_defargs);

	uint32_t get_hash() const;

	// No-inline to save on binary space with LTO.
	_NO_INLINE_ MethodBind();
	virtual ~MethodBind();
};

// MethodBindVarArg base CRTP
template <typename Derived, typename T, typename R, bool should_returns>
class MethodBindVarArgBase : public MethodBind {
protected:
	R (T::*method)(const Variant **, int, Callable::CallError &);
	MethodInfo method_info;

public:
	virtual PropertyInfo _gen_argument_type_info(int in_arg) const override {
		if (in_arg < 0) {
			return _gen_return_type_info();
		} else if (in_arg < method_info.arguments.size()) {
			return method_info.arguments[in_arg];
		} else {
			return PropertyInfo(Variant::NIL, "arg_" + itos(in_arg), PROPERTY_HINT_NONE, String(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_NIL_IS_VARIANT);
		}
	}

	virtual Variant::Type _gen_argument_type(int in_arg) const override {
		return _gen_argument_type_info(in_arg).type;
	}

#ifdef DEBUG_ENABLED
	virtual OrblitTypeInfo::Metadata get_argument_meta(int) const override {
		return OrblitTypeInfo::METADATA_NONE;
	}
#endif // DEBUG_ENABLED

	virtual void validated_call(Object *in_object, const Variant **in_args, Variant *out_ret) const override {
		RETURN_AFTER_ERROR_MSG("Validated call can't be used with vararg methods. This is a bug.");
	}

	virtual void ptrcall(Object *in_object, const void **in_args, void *out_ret) const override {
		RETURN_AFTER_ERROR_MSG("ptrcall can't be used with vararg methods. This is a bug.");
	}

	virtual bool is_const() const { return false; }

	virtual bool is_vararg() const override { return true; }

	MethodBindVarArgBase(
			R (T::*in_method)(const Variant **, int, Callable::CallError &),
			const MethodInfo &in_method_info,
			bool in_return_nil_is_variant) :
			method(in_method), method_info(in_method_info) {
		set_argument_count(method_info.arguments.size());
		Variant::Type *at = heap_new_array(Variant::Type, method_info.arguments.size() + 1);
		at[0] = _gen_return_type_info().type;
		if (method_info.arguments.size()) {
#ifdef DEBUG_ENABLED
			Vector<StringName> names;
			names.resize(method_info.arguments.size());
#endif // DEBUG_ENABLED
			for (int64_t i = 0; i < method_info.arguments.size(); ++i) {
				at[i + 1] = method_info.arguments[i].type;
#ifdef DEBUG_ENABLED
				names.write[i] = method_info.arguments[i].name;
#endif // DEBUG_ENABLED
			}

#ifdef DEBUG_ENABLED
			set_argument_names(names);
#endif // DEBUG_ENABLED
		}
		argument_types = at;
		if (in_return_nil_is_variant) {
			method_info.return_val.usage |= PROPERTY_USAGE_NIL_IS_VARIANT;
		}

		_set_returns(should_returns);
	}

private:
	PropertyInfo _gen_return_type_info() const {
		return Derived::_gen_return_type_info_impl();
	}
};

// variadic, no return
template <typename T>
class MethodBindVarArgT : public MethodBindVarArgBase<MethodBindVarArgT<T>, T, void, false> {
	friend class MethodBindVarArgBase<MethodBindVarArgT<T>, T, void, false>;

public:
	virtual Variant call(Object *in_object, const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) const override {
#ifdef TOOLS_ENABLED
		RETURN_VALUE_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == MethodBind::get_instance_class(), Variant(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
		(static_cast<T *>(in_object)->*MethodBindVarArgBase<MethodBindVarArgT<T>, T, void, false>::method)(in_args, in_arg_count, out_error_arg);
		return {};
	}

	MethodBindVarArgT(
			void (T::*in_method)(const Variant **, int, Callable::CallError &),
			const MethodInfo &in_method_info,
			bool in_return_nil_is_variant) :
			MethodBindVarArgBase<MethodBindVarArgT<T>, T, void, false>(in_method, in_method_info, in_return_nil_is_variant) {
	}

private:
	static PropertyInfo _gen_return_type_info_impl() {
		return {};
	}
};

template <typename T>
MethodBind *create_vararg_method_bind(void (T::*in_method)(const Variant **, int, Callable::CallError &), const MethodInfo &in_info, bool in_return_nil_is_variant) {
	MethodBind *a = heap_new((MethodBindVarArgT<T>)(in_method, in_info, in_return_nil_is_variant));
	a->set_instance_class(T::get_static_class_name());
	return a;
}

// variadic, return
template <typename T, typename R>
class MethodBindVarArgTR : public MethodBindVarArgBase<MethodBindVarArgTR<T, R>, T, R, true> {
	friend class MethodBindVarArgBase<MethodBindVarArgTR<T, R>, T, R, true>;

public:
	ORBLIT_GCC_WARNING_PUSH_AND_IGNORE("-Wmaybe-uninitialized") // Workaround GH-66343 raised only with UBSAN, seems to be a false positive.

	virtual Variant call(Object *in_object, const Variant **in_args, int in_arg_count, Callable::CallError &out_error_arg) const override {
#ifdef TOOLS_ENABLED
		RETURN_VALUE_IF_MSG(in_object && in_object->is_extension_placeholder() && in_object->get_class_name() == MethodBind::get_instance_class(), Variant(), vformat("Cannot call method bind '%s' on placeholder instance.", MethodBind::get_name()));
#endif
		return (static_cast<T *>(in_object)->*MethodBindVarArgBase<MethodBindVarArgTR<T, R>, T, R, true>::method)(in_args, in_arg_count, out_error_arg);
	}

	ORBLIT_GCC_WARNING_POP

	MethodBindVarArgTR(
			R (T::*in_method)(const Variant **, int, Callable::CallError &),
			const MethodInfo &in_info,
			bool in_return_nil_is_variant) :
			MethodBindVarArgBase<MethodBindVarArgTR<T, R>, T, R, true>(in_method, in_info, in_return_nil_is_variant) {
	}

private:
	static PropertyInfo _gen_return_type_info_impl() {
		return GetTypeInfo<R>::get_class_info();
	}
};

template <typename T, typename R>
MethodBind *create_vararg_method_bind(R (T::*in_method)(const Variant **, int, Callable::CallError &), const MethodInfo &in_info, bool in_return_nil_is_variant) {
	MethodBind *a = heap_new((MethodBindVarArgTR<T, R>)(in_method, in_info, in_return_nil_is_variant));
	a->set_instance_class(T::get_static_class_name());
	return a;
}
