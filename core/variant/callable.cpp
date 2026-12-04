/**************************************************************************/
/*  callable.cpp                                                          */

#include "callable.h"

#include "core/object/message_queue.h"
#include "core/object/object.h"
#include "core/object/ref_counted.h"
#include "core/object/script_language.h"
#include "core/variant/callable_bind.h"
#include "core/variant/variant_callable.h"

void Callable::call_deferredp(const Variant **in_arguments, int in_argcount) const {
	MessageQueue::get_singleton()->push_callablep(*this, in_arguments, in_argcount, true);
}

void Callable::callp(const Variant **in_arguments, int in_argcount, Variant &out_return_value, CallError &out_call_error) const {
	if (is_null()) {
		out_call_error.error = CallError::CALL_ERROR_INSTANCE_IS_NULL;
		out_call_error.argument = 0;
		out_call_error.expected = 0;
		out_return_value = Variant();
	} else if (is_custom()) {
		if (!is_valid()) {
			out_call_error.error = CallError::CALL_ERROR_INSTANCE_IS_NULL;
			out_call_error.argument = 0;
			out_call_error.expected = 0;
			out_return_value = Variant();
			return;
		}
		custom->call(in_arguments, in_argcount, out_return_value, out_call_error);
	} else {
		Object *obj = ObjectRegistry::get_instance(ObjectID(object));
		if (unlikely(!obj)) {
			out_call_error.error = CallError::CALL_ERROR_INSTANCE_IS_NULL;
			out_call_error.argument = 0;
			out_call_error.expected = 0;
			out_return_value = Variant();
			return;
		}
		out_return_value = obj->callp(method, in_arguments, in_argcount, out_call_error);
	}
}

Variant Callable::callv(const Array &in_arguments) const {
	int argcount = in_arguments.size();
	const Variant **argptrs = nullptr;
	if (argcount) {
		argptrs = (const Variant **)alloca(sizeof(Variant *) * argcount);
		for (int i = 0; i < argcount; i++) {
			argptrs[i] = &in_arguments[i];
		}
	}
	CallError ce;
	Variant ret;
	callp(argptrs, argcount, ret, ce);
	return ret;
}

Error Callable::rpcp(int in_id_arg, const Variant **in_arguments, int in_argcount, CallError &out_call_error) const {
	if (is_null()) {
		out_call_error.error = CallError::CALL_ERROR_INSTANCE_IS_NULL;
		out_call_error.argument = 0;
		out_call_error.expected = 0;
		return ERR_UNCONFIGURED;
	} else if (!is_custom()) {
		Object *obj = ObjectRegistry::get_instance(ObjectID(object));
#ifdef DEBUG_ENABLED
		if (!obj || !obj->is_class("Entity")) {
			out_call_error.error = CallError::CALL_ERROR_INSTANCE_IS_NULL;
			out_call_error.argument = 0;
			out_call_error.expected = 0;
			return ERR_UNCONFIGURED;
		}
#endif

		int argcount = in_argcount + 2;
		const Variant **argptrs = (const Variant **)alloca(sizeof(Variant *) * argcount);
		const Variant args[2] = { in_id_arg, method };

		argptrs[0] = &args[0];
		argptrs[1] = &args[1];
		for (int i = 0; i < in_argcount; ++i) {
			argptrs[i + 2] = in_arguments[i];
		}

		CallError tmp; // TODO: Check `tmp`?
		Error err = (Error)obj->callp(CACHED_NAME("rpc_id"), argptrs, argcount, tmp).operator int64_t();

		out_call_error.error = Callable::CallError::CALL_OK;
		return err;
	} else {
		return custom->rpc(in_id_arg, in_arguments, in_argcount, out_call_error);
	}
}

Callable Callable::bindp(const Variant **in_arguments, int in_argcount) const {
	Vector<Variant> args;
	args.resize(in_argcount);
	for (int i = 0; i < in_argcount; i++) {
		args.write[i] = *in_arguments[i];
	}
	return Callable(heap_new(CallableCustomBind(*this, args)));
}

Callable Callable::bindv(const Array &in_arguments) {
	if (in_arguments.is_empty()) {
		return *this; // No point in creating a new callable if nothing is bound.
	}

	Vector<Variant> args;
	args.resize(in_arguments.size());
	for (int i = 0; i < in_arguments.size(); i++) {
		args.write[i] = in_arguments[i];
	}
	return Callable(heap_new(CallableCustomBind(*this, args)));
}

Callable Callable::unbind(int in_argcount) const {
	RETURN_VALUE_IF_MSG(in_argcount <= 0, Callable(*this), "Amount of unbind() arguments must be 1 or greater.");
	return Callable(heap_new(CallableCustomUnbind(*this, in_argcount)));
}

bool Callable::is_valid() const {
	if (is_custom()) {
		return get_custom()->is_valid();
	} else {
		return get_object() && get_object()->has_method(get_method());
	}
}

Object *Callable::get_object() const {
	if (is_null()) {
		return nullptr;
	} else if (is_custom()) {
		return ObjectRegistry::get_instance(custom->get_object());
	} else {
		return ObjectRegistry::get_instance(ObjectID(object));
	}
}

ObjectID Callable::get_object_id() const {
	if (is_null()) {
		return ObjectID();
	} else if (is_custom()) {
		return custom->get_object();
	} else {
		return ObjectID(object);
	}
}

StringName Callable::get_method() const {
	if (is_custom()) {
		return get_custom()->get_method();
	}
	return method;
}

int Callable::get_argument_count(bool *out_is_valid) const {
	if (is_custom()) {
		bool valid = false;
		return custom->get_argument_count(out_is_valid ? *out_is_valid : valid);
	} else if (is_valid()) {
		return get_object()->get_method_argument_count(method, out_is_valid);
	} else {
		if (out_is_valid) {
			*out_is_valid = false;
		}
		return 0;
	}
}

int Callable::get_bound_arguments_count() const {
	if (!is_null() && is_custom()) {
		return custom->get_bound_arguments_count();
	} else {
		return 0;
	}
}

void Callable::get_bound_arguments_ref(Vector<Variant> &out_arguments) const {
	if (!is_null() && is_custom()) {
		custom->get_bound_arguments(out_arguments);
	} else {
		out_arguments.clear();
	}
}

Array Callable::get_bound_arguments() const {
	Vector<Variant> arr;
	get_bound_arguments_ref(arr);
	Array ret;
	ret.resize(arr.size());
	for (int i = 0; i < arr.size(); i++) {
		ret[i] = arr[i];
	}
	return ret;
}

int Callable::get_unbound_arguments_count() const {
	if (!is_null() && is_custom()) {
		return custom->get_unbound_arguments_count();
	} else {
		return 0;
	}
}

CallableCustom *Callable::get_custom() const {
	RETURN_VALUE_IF_MSG(!is_custom(), nullptr,
			vformat("Can't get custom on non-CallableCustom \"%s\".", operator String()));
	return custom;
}

const Callable *Callable::get_base_comparator() const {
	const Callable *comparator = nullptr;
	if (is_custom()) {
		comparator = custom->get_base_comparator();
	}
	if (comparator) {
		return comparator;
	} else {
		return this;
	}
}

uint32_t Callable::hash() const {
	if (is_custom()) {
		return custom->hash();
	} else {
		uint32_t hash = method.hash();
		hash = hash_murmur3_one_64(object, hash);
		return hash_fmix32(hash);
	}
}

bool Callable::operator==(const Callable &in_callable) const {
	bool custom_a = is_custom();
	bool custom_b = in_callable.is_custom();

	if (custom_a == custom_b) {
		if (custom_a) {
			if (custom == in_callable.custom) {
				return true; //same pointer, don't even compare
			}

			CallableCustom::CompareEqualFunc eq_a = custom->get_compare_equal_func();
			CallableCustom::CompareEqualFunc eq_b = in_callable.custom->get_compare_equal_func();
			if (eq_a == eq_b) {
				return eq_a(custom, in_callable.custom);
			} else {
				return false;
			}
		} else {
			return object == in_callable.object && method == in_callable.method;
		}
	} else {
		return false;
	}
}

bool Callable::operator!=(const Callable &in_callable) const {
	return !(*this == in_callable);
}

bool Callable::operator<(const Callable &in_callable) const {
	bool custom_a = is_custom();
	bool custom_b = in_callable.is_custom();

	if (custom_a == custom_b) {
		if (custom_a) {
			if (custom == in_callable.custom) {
				return false; //same pointer, don't even compare
			}

			CallableCustom::CompareLessFunc less_a = custom->get_compare_less_func();
			CallableCustom::CompareLessFunc less_b = in_callable.custom->get_compare_less_func();
			if (less_a == less_b) {
				return less_a(custom, in_callable.custom);
			} else {
				return (uintptr_t)less_a < (uintptr_t)less_b; //it's something..
			}

		} else {
			if (object == in_callable.object) {
				return method < in_callable.method;
			} else {
				return object < in_callable.object;
			}
		}
	} else {
		return int(custom_a ? 1 : 0) < int(custom_b ? 1 : 0);
	}
}

void Callable::operator=(const Callable &in_callable) {
	CallableCustom *cleanup_ref = nullptr;
	if (is_custom()) {
		if (in_callable.is_custom()) {
			if (custom == in_callable.custom) {
				return;
			}
		}
		cleanup_ref = custom;
		custom = nullptr;
	}

	if (in_callable.is_custom()) {
		method = StringName();
		object = 0;
		if (in_callable.custom->ref_count.ref()) {
			custom = in_callable.custom;
		}
	} else {
		method = in_callable.method;
		object = in_callable.object;
	}

	if (cleanup_ref != nullptr && cleanup_ref->ref_count.unref()) {
		heap_delete(cleanup_ref);
	}
	cleanup_ref = nullptr;
}

Callable::operator String() const {
	if (is_custom()) {
		return custom->get_as_text();
	} else {
		if (is_null()) {
			return "null::null";
		}

		Object *base = get_object();
		if (base) {
			String class_name = base->get_class();
			Ref<Script> script = base->get_script();
			if (script.is_valid()) {
				if (!script->get_global_name().is_empty()) {
					class_name += "(" + script->get_global_name() + ")";
				} else if (script->get_path().is_resource_file()) {
					class_name += "(" + script->get_path().get_file() + ")";
				}
			}
			return class_name + "::" + String(method);
		} else {
			return "null::" + String(method);
		}
	}
}

Callable Callable::create(const Variant &in_variant, const StringName &in_method) {
	RETURN_VALUE_IF_MSG(in_method == StringName(), Callable(), "Method argument to Callable::create method must be a non-empty string.");

	switch (in_variant.get_type()) {
		case Variant::NIL:
			return Callable(ObjectID(), in_method);
		case Variant::OBJECT:
			return Callable(in_variant.operator ObjectID(), in_method);
		default:
			return Callable(heap_new(VariantCallable(in_variant, in_method)));
	}
}

Callable::Callable(const Object *in_object, const StringName &in_method) {
	if (unlikely(in_method == StringName())) {
		object = 0;
		RETURN_AFTER_ERROR_MSG("Method argument to Callable constructor must be a non-empty string.");
	}
	if (unlikely(in_object == nullptr)) {
		object = 0;
		RETURN_AFTER_ERROR_MSG("Object argument to Callable constructor must be non-null.");
	}

	object = in_object->get_instance_id();
	method = in_method;
}

Callable::Callable(ObjectID in_object, const StringName &in_method) {
	if (unlikely(in_method == StringName())) {
		object = 0;
		RETURN_AFTER_ERROR_MSG("Method argument to Callable constructor must be a non-empty string.");
	}

	object = in_object;
	method = in_method;
}

Callable::Callable(CallableCustom *in_custom) {
	if (unlikely(in_custom->referenced)) {
		object = 0;
		RETURN_AFTER_ERROR_MSG("Callable custom is already referenced.");
	}
	in_custom->referenced = true;
	object = 0; //ensure object is all zero, since pointer may be 32 bits
	custom = in_custom;
}

Callable::Callable(const Callable &in_callable) {
	if (in_callable.is_custom()) {
		if (!in_callable.custom->ref_count.ref()) {
			object = 0;
		} else {
			object = 0;
			custom = in_callable.custom;
		}
	} else {
		method = in_callable.method;
		object = in_callable.object;
	}
}

Callable::~Callable() {
	if (is_custom()) {
		if (custom->ref_count.unref()) {
			heap_delete(custom);
			custom = nullptr;
		}
	}
}

bool CallableCustom::is_valid() const {
	// Sensible default implementation so most custom callables don't need their own.
	return ObjectRegistry::get_instance(get_object());
}

StringName CallableCustom::get_method() const {
	RETURN_VALUE_AFTER_ERROR_MSG(StringName(), vformat("Can't get method on CallableCustom \"%s\".", get_as_text()));
}

Error CallableCustom::rpc(int in_peer_id, const Variant **in_arguments, int in_argcount, Callable::CallError &out_call_error) const {
	out_call_error.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
	out_call_error.argument = 0;
	out_call_error.expected = 0;
	return ERR_UNCONFIGURED;
}

const Callable *CallableCustom::get_base_comparator() const {
	return nullptr;
}

int CallableCustom::get_argument_count(bool &out_is_valid) const {
	out_is_valid = false;
	return 0;
}

int CallableCustom::get_bound_arguments_count() const {
	return 0;
}

void CallableCustom::get_bound_arguments(Vector<Variant> &out_arguments) const {
	out_arguments.clear();
}

int CallableCustom::get_unbound_arguments_count() const {
	return 0;
}

CallableCustom::CallableCustom() {
	ref_count.init();
}

//////////////////////////////////

Object *Signal::get_object() const {
	return ObjectRegistry::get_instance(object);
}

ObjectID Signal::get_object_id() const {
	return object;
}

StringName Signal::get_name() const {
	return name;
}

bool Signal::operator==(const Signal &in_signal) const {
	return object == in_signal.object && name == in_signal.name;
}

bool Signal::operator!=(const Signal &in_signal) const {
	return object != in_signal.object || name != in_signal.name;
}

bool Signal::operator<(const Signal &in_signal) const {
	if (object == in_signal.object) {
		return name < in_signal.name;
	} else {
		return object < in_signal.object;
	}
}

Signal::operator String() const {
	Object *base = get_object();
	if (base) {
		String class_name = base->get_class();
		Ref<Script> script = base->get_script();
		if (script.is_valid() && script->get_path().is_resource_file()) {
			class_name += "(" + script->get_path().get_file() + ")";
		}
		return class_name + "::[signal]" + String(name);
	} else {
		return "null::[signal]" + String(name);
	}
}

Error Signal::emit(const Variant **in_arguments, int in_argcount) const {
	Object *obj = ObjectRegistry::get_instance(object);
	if (!obj) {
		return ERR_INVALID_DATA;
	}

	return obj->emit_signalp(name, in_arguments, in_argcount);
}

Error Signal::connect(const Callable &in_callable, uint32_t in_flags_arg) {
	Object *obj = get_object();
	RETURN_VALUE_IF_NULL(obj, ERR_UNCONFIGURED);

	return obj->connect(name, in_callable, in_flags_arg);
}

void Signal::disconnect(const Callable &in_callable) {
	Object *obj = get_object();
	RETURN_IF_NULL(obj);
	obj->disconnect(name, in_callable);
}

bool Signal::is_connected(const Callable &in_callable) const {
	Object *obj = get_object();
	RETURN_VALUE_IF_NULL(obj, false);

	return obj->is_connected(name, in_callable);
}

bool Signal::has_connections() const {
	Object *obj = get_object();
	RETURN_VALUE_IF_NULL(obj, false);

	return obj->has_connections(name);
}

Array Signal::get_connections() const {
	Object *obj = get_object();
	if (!obj) {
		return Array();
	}

	List<Object::Connection> connections;
	obj->get_signal_connection_list(name, &connections);

	Array arr;
	for (const Object::Connection &E : connections) {
		arr.push_back(E);
	}
	return arr;
}

Signal::Signal(const Object *in_object, const StringName &in_name_arg) {
	RETURN_IF_NULL_MSG(in_object, "Object argument to Signal constructor must be non-null.");

	object = in_object->get_instance_id();
	name = in_name_arg;
}

Signal::Signal(ObjectID in_object, const StringName &in_name_arg) {
	object = in_object;
	name = in_name_arg;
}

bool CallableComparator::operator()(const Variant &in_l_arg, const Variant &in_r_arg) const {
	const Variant *args[2] = { &in_l_arg, &in_r_arg };
	Callable::CallError err;
	Variant res;
	func.callp(args, 2, res, err);
	RETURN_VALUE_IF_MSG(err.error != Callable::CallError::CALL_OK, false,
			"Error calling compare method: " + Variant::get_callable_error_text(func, args, 2, err));
	return res;
}
