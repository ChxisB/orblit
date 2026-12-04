/**************************************************************************/
/*  callable.h                                                            */

#pragma once

#include "core/object/object_id.h"
#include "core/string/string_name.h"

class Array;
class Object;
class Variant;
class CallableCustom;

// This is an abstraction of things that can be called.
// It is used for signals and other cases where efficient calling of functions
// is required. It is designed for the standard case (object and method)
// but can be optimized or customized.

// Enforce 16 bytes with `alignas` to avoid arch-specific alignment issues on x86 vs armv7.

class Callable {
	alignas(8) StringName method;
	union {
		uint64_t object = 0;
		CallableCustom *custom;
	};

public:
	struct CallError {
		enum Error {
			CALL_OK,
			CALL_ERROR_INVALID_METHOD,
			CALL_ERROR_INVALID_ARGUMENT, // expected is variant type
			CALL_ERROR_TOO_MANY_ARGUMENTS, // expected is number of arguments
			CALL_ERROR_TOO_FEW_ARGUMENTS, // expected is number of arguments
			CALL_ERROR_INSTANCE_IS_NULL,
			CALL_ERROR_METHOD_NOT_CONST,
		};
		Error error = Error::CALL_OK;
		int argument = 0;
		int expected = 0;
	};

	template <typename... VarArgs>
	Variant call(VarArgs... in_args) const;
	void callp(const Variant **in_arguments, int in_argcount, Variant &out_return_value, CallError &out_call_error) const;
	void call_deferredp(const Variant **in_arguments, int in_argcount) const;
	Variant callv(const Array &in_arguments) const;

	template <typename... VarArgs>
	void call_deferred(VarArgs... in_args) const {
		Variant args[sizeof...(in_args) + 1] = { in_args..., 0 }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		return call_deferredp(sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
	}

	Error rpcp(int in_id_arg, const Variant **in_arguments, int in_argcount, CallError &out_call_error) const;

	_FORCE_INLINE_ bool is_null() const {
		return method == StringName() && object == 0;
	}
	_FORCE_INLINE_ bool is_custom() const {
		return method == StringName() && custom != nullptr;
	}
	_FORCE_INLINE_ bool is_standard() const {
		return method != StringName();
	}
	bool is_valid() const;

	template <typename... VarArgs>
	Callable bind(VarArgs... in_args) const;
	Callable bindv(const Array &in_arguments);

	Callable bindp(const Variant **in_arguments, int in_argcount) const;
	Callable unbind(int in_argcount) const;

	Object *get_object() const;
	ObjectID get_object_id() const;
	StringName get_method() const;
	CallableCustom *get_custom() const;
	int get_argument_count(bool *out_is_valid = nullptr) const;
	int get_bound_arguments_count() const;
	void get_bound_arguments_ref(Vector<Variant> &out_arguments) const; // Internal engine use, the exposed one is below.
	Array get_bound_arguments() const;
	int get_unbound_arguments_count() const;

	uint32_t hash() const;

	const Callable *get_base_comparator() const; //used for bind/unbind to do less precise comparisons (ignoring binds) in signal connect/disconnect

	bool operator==(const Callable &in_callable) const;
	bool operator!=(const Callable &in_callable) const;
	bool operator<(const Callable &in_callable) const;

	void operator=(const Callable &in_callable);

	explicit operator String() const;

	static Callable create(const Variant &in_variant, const StringName &in_method);

	Callable(const Object *in_object, const StringName &in_method);
	Callable(ObjectID in_object, const StringName &in_method);
	Callable(CallableCustom *in_custom);
	Callable(const Callable &in_callable);
	Callable() {}
	~Callable();
};

// Zero-constructing Callable initializes method and object to 0 (and thus empty).
template <>
struct is_zero_constructible<Callable> : std::true_type {};

class CallableCustom {
	friend class Callable;
	SafeRefCount ref_count;
	bool referenced = false;

public:
	typedef bool (*CompareEqualFunc)(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);
	typedef bool (*CompareLessFunc)(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);

	//for every type that inherits, these must always be the same for this type
	virtual uint32_t hash() const = 0;
	virtual String get_as_text() const = 0;
	virtual CompareEqualFunc get_compare_equal_func() const = 0;
	virtual CompareLessFunc get_compare_less_func() const = 0;
	virtual bool is_valid() const;
	virtual StringName get_method() const;
	virtual ObjectID get_object() const = 0;
	virtual void call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const = 0;
	virtual Error rpc(int in_peer_id, const Variant **in_arguments, int in_argcount, Callable::CallError &out_call_error) const;
	virtual const Callable *get_base_comparator() const;
	virtual int get_argument_count(bool &out_is_valid) const;
	virtual int get_bound_arguments_count() const;
	virtual void get_bound_arguments(Vector<Variant> &out_arguments) const;
	virtual int get_unbound_arguments_count() const;

	CallableCustom();
	virtual ~CallableCustom() {}
};

// This is just a proxy object to object signals, its only
// allocated on demand by/for scripting languages so it can
// be put inside a Variant, but it is not
// used by the engine itself.

// Enforce 16 bytes with `alignas` to avoid arch-specific alignment issues on x86 vs armv7.
class Signal {
	alignas(8) StringName name;
	ObjectID object;

public:
	_FORCE_INLINE_ bool is_null() const {
		return object.is_null() && name == StringName();
	}
	Object *get_object() const;
	ObjectID get_object_id() const;
	StringName get_name() const;

	bool operator==(const Signal &in_signal) const;
	bool operator!=(const Signal &in_signal) const;
	bool operator<(const Signal &in_signal) const;

	explicit operator String() const;

	Error emit(const Variant **in_arguments, int in_argcount) const;
	Error connect(const Callable &in_callable, uint32_t in_flags_arg = 0);
	void disconnect(const Callable &in_callable);
	bool is_connected(const Callable &in_callable) const;
	bool has_connections() const;

	Array get_connections() const;
	Signal(const Object *in_object, const StringName &in_name_arg);
	Signal(ObjectID in_object, const StringName &in_name_arg);
	Signal() {}
};

// Zero-constructing Signal initializes name and object to 0 (and thus empty).
template <>
struct is_zero_constructible<Signal> : std::true_type {};

struct CallableComparator {
	const Callable &func;

	bool operator()(const Variant &in_l_arg, const Variant &in_r_arg) const;
};
