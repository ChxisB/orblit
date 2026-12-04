/**************************************************************************/
/*  managed_callable.h                                                    */

#pragma once

#include "dotnet_gc_handle.h"

#include "core/variant/callable.h"

#ifdef ORBLIT_CSHARP_HOT_RELOAD
#include "core/containers/rb_map.h"
#include "core/containers/self_list.h"
#include "core/os/mutex.h"
#endif

class ManagedCallable : public CallableCustom {
	friend class CSharpLanguage;
	GCHandleIntPtr delegate_handle;
	void *trampoline = nullptr;
	ObjectID object_id;

#ifdef ORBLIT_CSHARP_HOT_RELOAD
	SelfList<ManagedCallable> self_instance = this;
	static SelfList<ManagedCallable>::List instances;
	static RBMap<ManagedCallable *, Array> instances_pending_reload;
	static Mutex instances_mutex;
#endif

public:
	uint32_t hash() const override;
	String get_as_text() const override;
	CompareEqualFunc get_compare_equal_func() const override;
	CompareLessFunc get_compare_less_func() const override;
	ObjectID get_object() const override;
	int get_argument_count(bool &out_is_valid) const override;
	void call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const override;

	_FORCE_INLINE_ GCHandleIntPtr get_delegate() const { return delegate_handle; }
	_FORCE_INLINE_ void *get_trampoline() const { return trampoline; }

	static bool compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);
	static bool compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);

	static constexpr CompareEqualFunc compare_equal_func_ptr = &ManagedCallable::compare_equal;
	static constexpr CompareEqualFunc compare_less_func_ptr = &ManagedCallable::compare_less;

	void release_delegate_handle();

	ManagedCallable(GCHandleIntPtr in_delegate_handle, void *in_trampoline, ObjectID in_object_id);
	~ManagedCallable();
};
