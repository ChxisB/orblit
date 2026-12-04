/**************************************************************************/
/*  signal_awaiter_utils.cpp                                              */

#include "signal_awaiter_utils.h"

#include "csharp_script.h"
#include "host/dotnet_host_cache.h"

Error dotnet_host_connect_signal_awaiter(Object *in_source, const StringName &in_signal, Object *in_target, GCHandleIntPtr in_awaiter_handle_ptr) {
	RETURN_VALUE_IF_NULL(in_source, ERR_INVALID_DATA);
	RETURN_VALUE_IF_NULL(in_target, ERR_INVALID_DATA);

	// TODO: Use pooling for ManagedCallable instances.
	DotNetGCHandleData awaiter_handle(in_awaiter_handle_ptr, dotnet_host::GCHandleType::STRONG_HANDLE);
	SignalAwaiterCallable *awaiter_callable = heap_new(SignalAwaiterCallable(in_target, awaiter_handle, in_signal));
	Callable callable = Callable(awaiter_callable);

	return in_source->connect(in_signal, callable, Object::CONNECT_ONE_SHOT);
}

bool SignalAwaiterCallable::compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	// Only called if both instances are of type SignalAwaiterCallable. Static cast is safe.
	const SignalAwaiterCallable *a = static_cast<const SignalAwaiterCallable *>(in_a_arg);
	const SignalAwaiterCallable *b = static_cast<const SignalAwaiterCallable *>(in_b_arg);
	return a->awaiter_handle.handle.value == b->awaiter_handle.handle.value;
}

bool SignalAwaiterCallable::compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	if (compare_equal(in_a_arg, in_b_arg)) {
		return false;
	}
	return in_a_arg < in_b_arg;
}

uint32_t SignalAwaiterCallable::hash() const {
	uint32_t hash = signal.hash();
	return hash_murmur3_one_64(target_id, hash);
}

String SignalAwaiterCallable::get_as_text() const {
	Object *base = ObjectRegistry::get_instance(target_id);
	if (base) {
		String class_name = base->get_class();
		Ref<Script> script = base->get_script();
		if (script.is_valid() && script->get_path().is_resource_file()) {
			class_name += "(" + script->get_path().get_file() + ")";
		}
		return class_name + "::SignalAwaiterMiddleman::" + String(signal);
	} else {
		return "null::SignalAwaiterMiddleman::" + String(signal);
	}
}

CallableCustom::CompareEqualFunc SignalAwaiterCallable::get_compare_equal_func() const {
	return compare_equal_func_ptr;
}

CallableCustom::CompareLessFunc SignalAwaiterCallable::get_compare_less_func() const {
	return compare_less_func_ptr;
}

ObjectID SignalAwaiterCallable::get_object() const {
	return target_id;
}

StringName SignalAwaiterCallable::get_signal() const {
	return signal;
}

void SignalAwaiterCallable::call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const {
	out_call_error.error = Callable::CallError::CALL_ERROR_INVALID_METHOD; // Can't find anything better
	out_return_value = Variant();

#ifdef DEBUG_ENABLED
	RETURN_IF_MSG(target_id.is_valid() && !ObjectRegistry::get_instance(target_id),
			"Resumed after await, but class instance is gone.");
#endif

	bool awaiter_is_null = false;
	DotNetHostCache::managed_callbacks.SignalAwaiter_SignalCallback(awaiter_handle.get_intptr(), in_arguments, in_argcount, &awaiter_is_null);

	if (awaiter_is_null) {
		out_call_error.error = Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL;
		return;
	}

	out_call_error.error = Callable::CallError::CALL_OK;
}

SignalAwaiterCallable::SignalAwaiterCallable(Object *in_target, DotNetGCHandleData in_awaiter_handle, const StringName &in_signal) :
		target_id(in_target->get_instance_id()),
		awaiter_handle(in_awaiter_handle),
		signal(in_signal) {
}

SignalAwaiterCallable::~SignalAwaiterCallable() {
	awaiter_handle.release();
}

bool EventSignalCallable::compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	const EventSignalCallable *a = static_cast<const EventSignalCallable *>(in_a_arg);
	const EventSignalCallable *b = static_cast<const EventSignalCallable *>(in_b_arg);

	if (a->owner != b->owner) {
		return false;
	}

	if (a->event_signal_name != b->event_signal_name) {
		return false;
	}

	return true;
}

bool EventSignalCallable::compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	if (compare_equal(in_a_arg, in_b_arg)) {
		return false;
	}
	return in_a_arg < in_b_arg;
}

uint32_t EventSignalCallable::hash() const {
	uint32_t hash = event_signal_name.hash();
	return hash_murmur3_one_64(owner->get_instance_id(), hash);
}

String EventSignalCallable::get_as_text() const {
	String class_name = owner->get_class();
	Ref<Script> script = owner->get_script();
	if (script.is_valid() && script->get_path().is_resource_file()) {
		class_name += "(" + script->get_path().get_file() + ")";
	}
	return class_name + "::EventSignalMiddleman::" + String(event_signal_name);
}

CallableCustom::CompareEqualFunc EventSignalCallable::get_compare_equal_func() const {
	return compare_equal_func_ptr;
}

CallableCustom::CompareLessFunc EventSignalCallable::get_compare_less_func() const {
	return compare_less_func_ptr;
}

ObjectID EventSignalCallable::get_object() const {
	return owner->get_instance_id();
}

StringName EventSignalCallable::get_signal() const {
	return event_signal_name;
}

void EventSignalCallable::call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const {
	out_call_error.error = Callable::CallError::CALL_ERROR_INVALID_METHOD; // Can't find anything better
	out_return_value = Variant();

	CSharpInstance *csharp_instance = CAST_CSHARP_INSTANCE(owner->get_script_instance());
	RETURN_IF_NULL(csharp_instance);

	csharp_instance->raise_event_signal(event_signal_name, in_arguments, in_argcount, out_call_error);
}

EventSignalCallable::EventSignalCallable(Object *in_owner, const StringName &in_event_signal_name) :
		owner(in_owner),
		event_signal_name(in_event_signal_name) {
}
