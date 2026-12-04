/**************************************************************************/
/*  managed_callable.cpp                                                  */

#include "managed_callable.h"

#include "csharp_script.h"
#include "host/dotnet_host_cache.h"

#ifdef ORBLIT_CSHARP_HOT_RELOAD
SelfList<ManagedCallable>::List ManagedCallable::instances;
RBMap<ManagedCallable *, Array> ManagedCallable::instances_pending_reload;
Mutex ManagedCallable::instances_mutex;
#endif

bool ManagedCallable::compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	const ManagedCallable *a = static_cast<const ManagedCallable *>(in_a_arg);
	const ManagedCallable *b = static_cast<const ManagedCallable *>(in_b_arg);

	if (a->delegate_handle.value == b->delegate_handle.value) {
		return true;
	}
	if (!a->delegate_handle.value || !b->delegate_handle.value) {
		return false;
	}

	// Call Delegate's 'Equals'
	return DotNetHostCache::managed_callbacks.DelegateUtils_DelegateEquals(
			a->delegate_handle, b->delegate_handle);
}

bool ManagedCallable::compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	if (compare_equal(in_a_arg, in_b_arg)) {
		return false;
	}
	return in_a_arg < in_b_arg;
}

uint32_t ManagedCallable::hash() const {
	return DotNetHostCache::managed_callbacks.DelegateUtils_DelegateHash(delegate_handle);
}

String ManagedCallable::get_as_text() const {
	return "Delegate::Invoke";
}

CallableCustom::CompareEqualFunc ManagedCallable::get_compare_equal_func() const {
	return compare_equal_func_ptr;
}

CallableCustom::CompareLessFunc ManagedCallable::get_compare_less_func() const {
	return compare_less_func_ptr;
}

ObjectID ManagedCallable::get_object() const {
	if (object_id != ObjectID()) {
		return object_id;
	}
	return CSharpLanguage::get_singleton()->get_managed_callable_middleman()->get_instance_id();
}

int ManagedCallable::get_argument_count(bool &out_is_valid) const {
	return DotNetHostCache::managed_callbacks.DelegateUtils_GetArgumentCount(delegate_handle, &out_is_valid);
}

void ManagedCallable::call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const {
	out_call_error.error = Callable::CallError::CALL_ERROR_INVALID_METHOD; // Can't find anything better
	out_return_value = Variant();

	RETURN_IF_NULL(delegate_handle.value);

	DotNetHostCache::managed_callbacks.DelegateUtils_InvokeWithVariantArgs(
			delegate_handle, trampoline, in_arguments, in_argcount, &out_return_value);

	out_call_error.error = Callable::CallError::CALL_OK;
}

void ManagedCallable::release_delegate_handle() {
	if (delegate_handle.value) {
		DotNetHostCache::managed_callbacks.GCHandleBridge_FreeGCHandle(delegate_handle);
		delegate_handle = { nullptr };
	}
}

// Why you do this clang-format...
/* clang-format off */
ManagedCallable::ManagedCallable(GCHandleIntPtr in_delegate_handle, void *in_trampoline, ObjectID in_object_id) :
		delegate_handle(in_delegate_handle), trampoline(in_trampoline), object_id(in_object_id) {
#ifdef ORBLIT_CSHARP_HOT_RELOAD
	{
		MutexLock lock(instances_mutex);
		instances.add(&self_instance);
	}
#endif
}
/* clang-format on */

ManagedCallable::~ManagedCallable() {
#ifdef ORBLIT_CSHARP_HOT_RELOAD
	{
		MutexLock lock(instances_mutex);
		instances.remove(&self_instance);
		instances_pending_reload.erase(this);
	}
#endif

	release_delegate_handle();
}
