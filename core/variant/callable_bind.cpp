/**************************************************************************/
/*  callable_bind.cpp                                                     */

#include "callable_bind.h"

//////////////////////////////////

uint32_t CallableCustomBind::hash() const {
	return callable.hash();
}
String CallableCustomBind::get_as_text() const {
	return callable.operator String();
}

bool CallableCustomBind::_equal_func(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	const CallableCustomBind *a = static_cast<const CallableCustomBind *>(in_a_arg);
	const CallableCustomBind *b = static_cast<const CallableCustomBind *>(in_b_arg);

	if (a->callable != b->callable) {
		return false;
	}

	if (a->binds.size() != b->binds.size()) {
		return false;
	}

	return true;
}

bool CallableCustomBind::_less_func(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	const CallableCustomBind *a = static_cast<const CallableCustomBind *>(in_a_arg);
	const CallableCustomBind *b = static_cast<const CallableCustomBind *>(in_b_arg);

	if (a->callable < b->callable) {
		return true;
	} else if (b->callable < a->callable) {
		return false;
	}

	return a->binds.size() < b->binds.size();
}

CallableCustom::CompareEqualFunc CallableCustomBind::get_compare_equal_func() const {
	return _equal_func;
}

CallableCustom::CompareLessFunc CallableCustomBind::get_compare_less_func() const {
	return _less_func;
}

bool CallableCustomBind::is_valid() const {
	return callable.is_valid();
}

StringName CallableCustomBind::get_method() const {
	return callable.get_method();
}

ObjectID CallableCustomBind::get_object() const {
	return callable.get_object_id();
}

const Callable *CallableCustomBind::get_base_comparator() const {
	return callable.get_base_comparator();
}

int CallableCustomBind::get_argument_count(bool &out_is_valid) const {
	int ret = callable.get_argument_count(&out_is_valid);
	if (out_is_valid) {
		return ret - binds.size();
	}
	return 0;
}

int CallableCustomBind::get_bound_arguments_count() const {
	return callable.get_bound_arguments_count() + MAX(0, binds.size() - callable.get_unbound_arguments_count());
}

void CallableCustomBind::get_bound_arguments(Vector<Variant> &out_arguments) const {
	Vector<Variant> sub_bound_args;
	callable.get_bound_arguments_ref(sub_bound_args);
	int sub_bound_count = sub_bound_args.size();

	int sub_unbound_count = callable.get_unbound_arguments_count();

	if (sub_bound_count == 0 && sub_unbound_count == 0) {
		out_arguments = binds;
		return;
	}

	int added_count = MAX(0, binds.size() - sub_unbound_count);
	int new_count = sub_bound_count + added_count;

	if (added_count <= 0) {
		// All added arguments are consumed by `sub_unbound_count`.
		out_arguments = sub_bound_args;
		return;
	}

	out_arguments.resize(new_count);
	Variant *args = out_arguments.ptrw();
	for (int i = 0; i < added_count; i++) {
		args[i] = binds[i];
	}
	for (int i = 0; i < sub_bound_count; i++) {
		args[i + added_count] = sub_bound_args[i];
	}
}

int CallableCustomBind::get_unbound_arguments_count() const {
	return MAX(0, callable.get_unbound_arguments_count() - binds.size());
}

void CallableCustomBind::call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const {
	const Variant **args = (const Variant **)alloca(sizeof(Variant *) * (binds.size() + in_argcount));
	for (int i = 0; i < in_argcount; i++) {
		args[i] = (const Variant *)in_arguments[i];
	}
	for (int i = 0; i < binds.size(); i++) {
		args[i + in_argcount] = (const Variant *)&binds[i];
	}

	callable.callp(args, in_argcount + binds.size(), out_return_value, out_call_error);
}

Error CallableCustomBind::rpc(int in_peer_id, const Variant **in_arguments, int in_argcount, Callable::CallError &out_call_error) const {
	const Variant **args = (const Variant **)alloca(sizeof(Variant *) * (binds.size() + in_argcount));
	for (int i = 0; i < in_argcount; i++) {
		args[i] = (const Variant *)in_arguments[i];
	}
	for (int i = 0; i < binds.size(); i++) {
		args[i + in_argcount] = (const Variant *)&binds[i];
	}

	return callable.rpcp(in_peer_id, args, in_argcount + binds.size(), out_call_error);
}

CallableCustomBind::CallableCustomBind(const Callable &in_callable, const Vector<Variant> &in_binds) {
	callable = in_callable;
	binds = in_binds;
}

//////////////////////////////////

uint32_t CallableCustomUnbind::hash() const {
	return callable.hash();
}
String CallableCustomUnbind::get_as_text() const {
	return callable.operator String();
}

bool CallableCustomUnbind::_equal_func(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	const CallableCustomUnbind *a = static_cast<const CallableCustomUnbind *>(in_a_arg);
	const CallableCustomUnbind *b = static_cast<const CallableCustomUnbind *>(in_b_arg);

	if (a->callable != b->callable) {
		return false;
	}

	if (a->argcount != b->argcount) {
		return false;
	}

	return true;
}

bool CallableCustomUnbind::_less_func(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	const CallableCustomUnbind *a = static_cast<const CallableCustomUnbind *>(in_a_arg);
	const CallableCustomUnbind *b = static_cast<const CallableCustomUnbind *>(in_b_arg);

	if (a->callable < b->callable) {
		return true;
	} else if (b->callable < a->callable) {
		return false;
	}

	return a->argcount < b->argcount;
}

CallableCustom::CompareEqualFunc CallableCustomUnbind::get_compare_equal_func() const {
	return _equal_func;
}

CallableCustom::CompareLessFunc CallableCustomUnbind::get_compare_less_func() const {
	return _less_func;
}

bool CallableCustomUnbind::is_valid() const {
	return callable.is_valid();
}

StringName CallableCustomUnbind::get_method() const {
	return callable.get_method();
}

ObjectID CallableCustomUnbind::get_object() const {
	return callable.get_object_id();
}

const Callable *CallableCustomUnbind::get_base_comparator() const {
	return callable.get_base_comparator();
}

int CallableCustomUnbind::get_argument_count(bool &out_is_valid) const {
	int ret = callable.get_argument_count(&out_is_valid);
	if (out_is_valid) {
		return ret + argcount;
	}
	return 0;
}

int CallableCustomUnbind::get_bound_arguments_count() const {
	return callable.get_bound_arguments_count();
}

void CallableCustomUnbind::get_bound_arguments(Vector<Variant> &out_arguments) const {
	callable.get_bound_arguments_ref(out_arguments);
}

int CallableCustomUnbind::get_unbound_arguments_count() const {
	return callable.get_unbound_arguments_count() + argcount;
}

void CallableCustomUnbind::call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const {
	if (in_argcount < argcount) {
		out_call_error.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_call_error.expected = argcount;
		return;
	}
	callable.callp(in_arguments, in_argcount - argcount, out_return_value, out_call_error);
}

Error CallableCustomUnbind::rpc(int in_peer_id, const Variant **in_arguments, int in_argcount, Callable::CallError &out_call_error) const {
	if (in_argcount < argcount) {
		out_call_error.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_call_error.expected = argcount;
		return ERR_UNCONFIGURED;
	}
	return callable.rpcp(in_peer_id, in_arguments, in_argcount - argcount, out_call_error);
}

CallableCustomUnbind::CallableCustomUnbind(const Callable &in_callable, int in_argcount) {
	callable = in_callable;
	argcount = in_argcount;
}
