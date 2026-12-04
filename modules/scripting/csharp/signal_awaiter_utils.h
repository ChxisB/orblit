/**************************************************************************/
/*  signal_awaiter_utils.h                                                */

#pragma once

#include "dotnet_gc_handle.h"

#include "core/object/object_id.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"
#include "core/variant/callable.h"

Error dotnet_host_connect_signal_awaiter(Object *in_source, const StringName &in_signal, Object *in_target, GCHandleIntPtr in_awaiter_handle_ptr);

class BaseSignalCallable : public CallableCustom {
public:
	virtual StringName get_signal() const = 0;
};

class SignalAwaiterCallable : public BaseSignalCallable {
	ObjectID target_id;
	DotNetGCHandleData awaiter_handle;
	StringName signal;

public:
	static bool compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);
	static bool compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);

	static constexpr CompareEqualFunc compare_equal_func_ptr = &SignalAwaiterCallable::compare_equal;
	static constexpr CompareEqualFunc compare_less_func_ptr = &SignalAwaiterCallable::compare_less;

	uint32_t hash() const override;

	String get_as_text() const override;

	CompareEqualFunc get_compare_equal_func() const override;
	CompareLessFunc get_compare_less_func() const override;

	ObjectID get_object() const override;

	StringName get_signal() const override;

	void call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const override;

	SignalAwaiterCallable(Object *in_target, DotNetGCHandleData in_awaiter_handle, const StringName &in_signal);
	~SignalAwaiterCallable();
};

class EventSignalCallable : public BaseSignalCallable {
	Object *owner = nullptr;
	StringName event_signal_name;

public:
	static bool compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);
	static bool compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);

	static constexpr CompareEqualFunc compare_equal_func_ptr = &EventSignalCallable::compare_equal;
	static constexpr CompareEqualFunc compare_less_func_ptr = &EventSignalCallable::compare_less;

	uint32_t hash() const override;

	String get_as_text() const override;

	CompareEqualFunc get_compare_equal_func() const override;
	CompareLessFunc get_compare_less_func() const override;

	ObjectID get_object() const override;

	StringName get_signal() const override;

	void call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const override;

	EventSignalCallable(Object *in_owner, const StringName &in_event_signal_name);
};
