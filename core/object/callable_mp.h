/**************************************************************************/
/*  member_callable.h                                                         */

#pragma once

#include "core/object/object.h"
#include "core/variant/binder_common.h"
#include "core/variant/callable.h"

#include <type_traits>

class CallableCustomMethodPointerBase : public CallableCustom {
	const void *comp_ptr = nullptr;
	uint32_t comp_size;
	uint32_t h;
#ifdef DEBUG_ENABLED
	const char *text = "";
#endif // DEBUG_ENABLED
	static bool compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);
	static bool compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);

protected:
	void _setup(const void *in_data_arg, uint32_t in_size_arg);

public:
	virtual StringName get_method() const {
#ifdef DEBUG_ENABLED
		return StringName(text);
#else
		return StringName();
#endif // DEBUG_ENABLED
	}

#ifdef DEBUG_ENABLED
	void set_text(const char *in_text) {
		text = in_text;
	}
	virtual String get_as_text() const {
		return text;
	}
#else
	virtual String get_as_text() const {
		return String();
	}
#endif // DEBUG_ENABLED
	virtual CompareEqualFunc get_compare_equal_func() const;
	virtual CompareLessFunc get_compare_less_func() const;

	virtual uint32_t hash() const;
};

template <typename T, typename R, typename... P>
class CallableCustomMethodPointer : public CallableCustomMethodPointerBase {
	struct Data {
		T *instance;
		uint64_t object_id;
		R (T::*method)(P...);
	} data;

public:
	virtual ObjectID get_object() const {
		if (ObjectRegistry::get_instance(ObjectID(data.object_id)) == nullptr) {
			return ObjectID();
		}
		return data.instance->get_instance_id();
	}

	virtual int get_argument_count(bool &out_is_valid) const {
		out_is_valid = true;
		return sizeof...(P);
	}

	virtual void call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const {
		RETURN_IF_NULL_MSG(ObjectRegistry::get_instance(ObjectID(data.object_id)), "Invalid Object id '" + uitos(data.object_id) + "', can't call method.");
		if constexpr (std::is_same<R, void>::value) {
			call_with_variant_args(data.instance, data.method, in_arguments, in_argcount, out_call_error);
		} else {
			call_with_variant_args_ret(data.instance, data.method, in_arguments, in_argcount, out_return_value, out_call_error);
		}
	}

	CallableCustomMethodPointer(T *in_instance, R (T::*in_method)(P...)) {
		memset(&data, 0, sizeof(Data)); // Clear beforehand, may have padding bytes.
		data.instance = in_instance;
		data.object_id = in_instance->get_instance_id();
		data.method = in_method;
		_setup(&data, sizeof(Data));
	}
};

template <typename T, typename... P>
Callable create_custom_callable_function_pointer(T *in_instance,
#ifdef DEBUG_ENABLED
		const char *in_func_text,
#endif // DEBUG_ENABLED
		void (T::*in_method)(P...)) {
	typedef CallableCustomMethodPointer<T, void, P...> CCMP; // Messes with heap_new otherwise.
	CCMP *ccmp = heap_new(CCMP(in_instance, in_method));
#ifdef DEBUG_ENABLED
	ccmp->set_text(in_func_text + 1); // Try to get rid of the ampersand.
#endif // DEBUG_ENABLED
	return Callable(ccmp);
}

template <typename T, typename R, typename... P>
Callable create_custom_callable_function_pointer(T *in_instance,
#ifdef DEBUG_ENABLED
		const char *in_func_text,
#endif // DEBUG_ENABLED
		R (T::*in_method)(P...)) {
	typedef CallableCustomMethodPointer<T, R, P...> CCMP; // Messes with heap_new otherwise.
	CCMP *ccmp = heap_new(CCMP(in_instance, in_method));
#ifdef DEBUG_ENABLED
	ccmp->set_text(in_func_text + 1); // Try to get rid of the ampersand.
#endif // DEBUG_ENABLED
	return Callable(ccmp);
}

// CONST VERSION

template <typename T, typename R, typename... P>
class CallableCustomMethodPointerC : public CallableCustomMethodPointerBase {
	struct Data {
		T *instance;
		uint64_t object_id;
		R (T::*method)(P...) const;
	} data;

public:
	virtual ObjectID get_object() const override {
		if (ObjectRegistry::get_instance(ObjectID(data.object_id)) == nullptr) {
			return ObjectID();
		}
		return data.instance->get_instance_id();
	}

	virtual int get_argument_count(bool &out_is_valid) const override {
		out_is_valid = true;
		return sizeof...(P);
	}

	virtual void call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const override {
		RETURN_IF_NULL_MSG(ObjectRegistry::get_instance(ObjectID(data.object_id)), "Invalid Object id '" + uitos(data.object_id) + "', can't call method.");
		if constexpr (std::is_same<R, void>::value) {
			call_with_variant_argsc(data.instance, data.method, in_arguments, in_argcount, out_call_error);
		} else {
			call_with_variant_args_retc(data.instance, data.method, in_arguments, in_argcount, out_return_value, out_call_error);
		}
	}

	CallableCustomMethodPointerC(T *in_instance, R (T::*in_method)(P...) const) {
		memset(&data, 0, sizeof(Data)); // Clear beforehand, may have padding bytes.
		data.instance = in_instance;
		data.object_id = in_instance->get_instance_id();
		data.method = in_method;
		_setup(&data, sizeof(Data));
	}
};

template <typename T, typename... P>
Callable create_custom_callable_function_pointer(T *in_instance,
#ifdef DEBUG_ENABLED
		const char *in_func_text,
#endif // DEBUG_ENABLED
		void (T::*in_method)(P...) const) {
	typedef CallableCustomMethodPointerC<T, void, P...> CCMP; // Messes with heap_new otherwise.
	CCMP *ccmp = heap_new(CCMP(in_instance, in_method));
#ifdef DEBUG_ENABLED
	ccmp->set_text(in_func_text + 1); // Try to get rid of the ampersand.
#endif // DEBUG_ENABLED
	return Callable(ccmp);
}

template <typename T, typename R, typename... P>
Callable create_custom_callable_function_pointer(T *in_instance,
#ifdef DEBUG_ENABLED
		const char *in_func_text,
#endif
		R (T::*in_method)(P...) const) {
	typedef CallableCustomMethodPointerC<T, R, P...> CCMP; // Messes with heap_new otherwise.
	CCMP *ccmp = heap_new(CCMP(in_instance, in_method));
#ifdef DEBUG_ENABLED
	ccmp->set_text(in_func_text + 1); // Try to get rid of the ampersand.
#endif // DEBUG_ENABLED
	return Callable(ccmp);
}

#ifdef DEBUG_ENABLED
#define member_callable(I, M) create_custom_callable_function_pointer(I, #M, M)
#else
#define member_callable(I, M) create_custom_callable_function_pointer(I, M)
#endif // DEBUG_ENABLED

// STATIC VERSIONS

template <typename R, typename... P>
class CallableCustomStaticMethodPointer : public CallableCustomMethodPointerBase {
	struct Data {
		R (*method)(P...);
	} data;

public:
	virtual bool is_valid() const override {
		return true;
	}

	virtual ObjectID get_object() const override {
		return ObjectID();
	}

	virtual int get_argument_count(bool &out_is_valid) const override {
		out_is_valid = true;
		return sizeof...(P);
	}

	virtual void call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const override {
		if constexpr (std::is_same<R, void>::value) {
			call_with_variant_args_static(data.method, in_arguments, in_argcount, out_call_error);
		} else {
			call_with_variant_args_static_ret(data.method, in_arguments, in_argcount, out_return_value, out_call_error);
		}
	}

	CallableCustomStaticMethodPointer(R (*in_method)(P...)) {
		memset(&data, 0, sizeof(Data)); // Clear beforehand, may have padding bytes.
		data.method = in_method;
		_setup(&data, sizeof(Data));
	}
};

template <typename... P>
Callable create_custom_callable_static_function_pointer(
#ifdef DEBUG_ENABLED
		const char *in_func_text,
#endif // DEBUG_ENABLED
		void (*in_method)(P...)) {
	typedef CallableCustomStaticMethodPointer<void, P...> CCMP; // Messes with heap_new otherwise.
	CCMP *ccmp = heap_new(CCMP(in_method));
#ifdef DEBUG_ENABLED
	ccmp->set_text(in_func_text + 1); // Try to get rid of the ampersand.
#endif // DEBUG_ENABLED
	return Callable(ccmp);
}

template <typename R, typename... P>
Callable create_custom_callable_static_function_pointer(
#ifdef DEBUG_ENABLED
		const char *in_func_text,
#endif // DEBUG_ENABLED
		R (*in_method)(P...)) {
	typedef CallableCustomStaticMethodPointer<R, P...> CCMP; // Messes with heap_new otherwise.
	CCMP *ccmp = heap_new(CCMP(in_method));
#ifdef DEBUG_ENABLED
	ccmp->set_text(in_func_text + 1); // Try to get rid of the ampersand.
#endif // DEBUG_ENABLED
	return Callable(ccmp);
}

#ifdef DEBUG_ENABLED
#define static_callable(M) create_custom_callable_static_function_pointer(#M, M)
#else
#define static_callable(M) create_custom_callable_static_function_pointer(M)
#endif
