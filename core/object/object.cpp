/**************************************************************************/
/*  object.cpp                                                            */

#include "object.h"

#include "core/config/engine.h"
#include "core/io/resource.h"
#include "core/native_extension/native_extension_manager.h"
#include "core/object/class_registry.h"
#include "core/object/message_queue.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "core/string/translation_system.h"
#include "core/variant/typed_array.h"

#ifdef DEBUG_ENABLED

struct _ObjectDebugLock {
	ObjectID obj_id;

	_ObjectDebugLock(Object *in_obj) {
		obj_id = in_obj->get_instance_id();
		in_obj->_lock_index.ref();
	}
	~_ObjectDebugLock() {
		Object *obj_ptr = ObjectRegistry::get_instance(obj_id);
		if (likely(obj_ptr)) {
			obj_ptr->_lock_index.unref();
		}
	}
};

#define OBJ_DEBUG_LOCK _ObjectDebugLock _debug_lock(this);

#else

#define OBJ_DEBUG_LOCK

#endif

struct ObjectSignalLock {
	Mutex *mutex1 = nullptr;
	Mutex *mutex2 = nullptr;

	ObjectSignalLock(const Object *in_obj1, const Object *in_obj2 = nullptr) {
		mutex1 = in_obj1->signal_mutex;

		if (in_obj2 != nullptr) {
			mutex2 = in_obj2->signal_mutex;

			if (mutex2 < mutex1) {
				// We must always lock two locks in the same order.
				SWAP(mutex1, mutex2);
			} else if (unlikely(mutex2 == mutex1)) {
				// No point locking the same lock twice.
				mutex2 = nullptr;
			}
		}

		if (mutex1) {
			mutex1->lock();
		}

		if (mutex2) {
			mutex2->lock();
		}
	}

	~ObjectSignalLock() {
		if (mutex2) {
			mutex2->unlock();
		}

		if (mutex1) {
			mutex1->unlock();
		}
	}
};

Object::Connection::operator Variant() const {
	Dictionary d;
	d["signal"] = signal;
	d["callable"] = callable;
	d["flags"] = flags;
	return d;
}

bool Object::Connection::operator<(const Connection &in_conn) const {
	if (signal == in_conn.signal) {
		return callable < in_conn.callable;
	} else {
		return signal < in_conn.signal;
	}
}

Object::Connection::Connection(const Variant &in_variant) {
	Dictionary d = in_variant;
	if (d.has("signal")) {
		signal = d["signal"];
	}
	if (d.has("callable")) {
		callable = d["callable"];
	}
	if (d.has("flags")) {
		flags = d["flags"];
	}
}

bool Object::_predelete() {
	_predelete_ok = true;
	notification(NOTIFICATION_PREDELETE, true);
	if (!_predelete_ok) {
		return false;
	}

	_class_descriptor_ptr = nullptr; // Must restore, so constructors/destructors have proper class name access at each stage.
	notification(NOTIFICATION_PREDELETE_CLEANUP, true);

	// Destruction order starts with the most derived class, and progresses towards the base Object class:
	// Script subclasses -> NativeExtension subclasses -> C++ subclasses -> Object
	heap_delete(script_instance);
	script_instance = nullptr;

	if (_extension) {
#ifdef TOOLS_ENABLED
		if (_extension->untrack_instance) {
			_extension->untrack_instance(_extension->tracking_userdata, this);
		}
#endif
		if (_extension->free_instance) {
			_extension->free_instance(_extension->class_userdata, _extension_instance);
		}
		_extension = nullptr;
		_extension_instance = nullptr;
		// _class_descriptor_ptr = nullptr; // The pointer already set to nullptr above, no need to do it again.
	}
#ifdef TOOLS_ENABLED
	else if (_instance_bindings != nullptr) {
		Engine *engine = Engine::get_singleton();
		NativeExtensionManager *native_extension_manager = NativeExtensionManager::get_singleton();
		if (engine && native_extension_manager && engine->is_extension_reloading_enabled()) {
			for (uint32_t i = 0; i < _instance_binding_count; i++) {
				native_extension_manager->untrack_instance_binding(_instance_bindings[i].token, this);
			}
		}
	}
#endif

	return true;
}

void Object::cancel_free() {
	_predelete_ok = false;
}

void Object::_initialize() {
	// Cache the class name in the object for quick reference.
	_class_descriptor_ptr = &_get_typev();
	_initialize_classv();
}

void Object::_postinitialize() {
	if (_uses_signal_mutex()) {
		signal_mutex = heap_new(Mutex);
	}
	notification(NOTIFICATION_POSTINITIALIZE);
}

void Object::set(const StringName &in_name_arg, const Variant &in_value, bool *out_valid) {
#ifdef TOOLS_ENABLED

	_edited = true;
#endif

	if (script_instance) {
		if (script_instance->set(in_name_arg, in_value)) {
			if (out_valid) {
				*out_valid = true;
			}
			return;
		}
	}

	if (_extension && _extension->set) {
		if (_extension->set(_extension_instance, (NativeExtensionConstStringNamePtr)&in_name_arg, (NativeExtensionConstVariantPtr)&in_value)) {
			if (out_valid) {
				*out_valid = true;
			}
			return;
		}
	}

	// Try built-in setter.
	if (set_native(in_name_arg, in_value, out_valid)) {
		return;
	}

	if (in_name_arg == CoreStringName(script)) {
		set_script(in_value);
		if (out_valid) {
			*out_valid = true;
		}
		return;

	} else {
		if (in_name_arg.string().begins_with("metadata/")) {
			set_meta(in_name_arg.string().substr(strlen("metadata/")), in_value);
			if (out_valid) {
				*out_valid = true;
			}
			return;
		}
	}

#ifdef TOOLS_ENABLED
	if (script_instance) {
		bool valid;
		script_instance->property_set_fallback(in_name_arg, in_value, &valid);
		if (valid) {
			if (out_valid) {
				*out_valid = true;
			}
			return;
		}
	}
#endif

	// Something inside the object... :|
	bool success = _setv(in_name_arg, in_value);
	if (success) {
		if (out_valid) {
			*out_valid = true;
		}
		return;
	}

	if (out_valid) {
		*out_valid = false;
	}
}

Variant Object::get(const StringName &in_name_arg, bool *out_valid) const {
	Variant ret;

	if (script_instance) {
		if (script_instance->get(in_name_arg, ret)) {
			if (out_valid) {
				*out_valid = true;
			}
			return ret;
		}
	}
	if (_extension && _extension->get) {
		if (_extension->get(_extension_instance, (NativeExtensionConstStringNamePtr)&in_name_arg, (NativeExtensionVariantPtr)&ret)) {
			if (out_valid) {
				*out_valid = true;
			}
			return ret;
		}
	}

	// Try built-in getter.
	if (Variant value; get_native(in_name_arg, value, out_valid)) {
		return value;
	}

	if (in_name_arg == CoreStringName(script)) {
		ret = get_script();
		if (out_valid) {
			*out_valid = true;
		}
		return ret;
	}

	if (in_name_arg.string().begins_with("metadata/")) {
		const StringName meta_key = in_name_arg.string().substr(strlen("metadata/"));
		const Variant *V = metadata.getptr(meta_key);
		if (V) {
			ret = *V;
			if (out_valid) {
				*out_valid = true;
			}
			return ret;
		} else {
			if (out_valid) {
				*out_valid = false;
			}
			return Variant();
		}

	} else {
#ifdef TOOLS_ENABLED
		if (script_instance) {
			bool valid;
			ret = script_instance->property_get_fallback(in_name_arg, &valid);
			if (valid) {
				if (out_valid) {
					*out_valid = true;
				}
				return ret;
			}
		}
#endif
		// Something inside the object... :|
		bool success = _getv(in_name_arg, ret);
		if (success) {
			if (out_valid) {
				*out_valid = true;
			}
			return ret;
		}

		if (out_valid) {
			*out_valid = false;
		}
		return Variant();
	}
}

bool Object::set_native(const StringName &in_name_arg, const Variant &in_value, bool *out_valid) {
	const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_name_arg);
	if (member) {
		switch (member->type) {
			case ClassDescriptor::Member::Type::PROPERTY: {
				const ClassDescriptor::Member::Property &psg = member->payload.property;
				if (!psg.setter) {
					if (out_valid) {
						*out_valid = false;
					}
					return true;
				}

				Callable::CallError ce;

				if (psg.index >= 0) {
					Variant index = psg.index;
					const Variant *arg[2] = { &index, &in_value };
					//in_object->call(psg->setter,arg,2,ce);
					psg.setter->call(this, arg, 2, ce);
				} else {
					const Variant *arg[1] = { &in_value };
					psg.setter->call(this, arg, 1, ce);
				}

				if (out_valid) {
					*out_valid = ce.error == Callable::CallError::CALL_OK;
				}
				return true;
			}
			case ClassDescriptor::Member::Type::INTEGER_CONSTANT:
			case ClassDescriptor::Member::Type::METHOD:
			case ClassDescriptor::Member::Type::ENUM:
			case ClassDescriptor::Member::Type::SIGNAL: {
				// All other properties are unsettable.
				if (out_valid) {
					*out_valid = false;
				}
				return true;
			}
		}
	}

	return false;
}

bool Object::get_native(const StringName &in_name_arg, Variant &out_value_arg, bool *out_valid) const {
	const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_name_arg);
	if (member) {
		switch (member->type) {
			case ClassDescriptor::Member::Type::PROPERTY: {
				const ClassDescriptor::Member::Property &psg = member->payload.property;
				if (!psg.getter) {
					if (out_valid) {
						*out_valid = true; // Set to true for compat reasons.
					}
					out_value_arg = Variant();
					return true;
				}

				Callable::CallError ce;
				if (psg.index >= 0) {
					Variant index = psg.index;
					const Variant *arg[1] = { &index };
					out_value_arg = psg.getter->call(const_cast<Object *>(this), arg, 1, ce);
				} else {
					out_value_arg = psg.getter->call(const_cast<Object *>(this), nullptr, 0, ce);
				}

				if (ce.error != Callable::CallError::CALL_OK) {
					if (out_valid) {
						*out_valid = false;
					}
					out_value_arg = Variant();
				} else if (out_valid) {
					*out_valid = true;
				}
				return true;
			}
			case ClassDescriptor::Member::Type::INTEGER_CONSTANT: {
				if (out_valid) {
					*out_valid = true;
				}
				out_value_arg = member->payload.integer_constant.value;
				return true;
			}
			case ClassDescriptor::Member::Type::METHOD: {
				if (out_valid) {
					*out_valid = true;
				}
				out_value_arg = Callable(this, in_name_arg);
				return true;
			}
			case ClassDescriptor::Member::Type::SIGNAL: {
				if (out_valid) {
					*out_valid = true;
				}
				out_value_arg = Signal(this, in_name_arg);
				return true;
			}
			case ClassDescriptor::Member::Type::ENUM: {
				if (out_valid) {
					*out_valid = false;
				}
				out_value_arg = Variant();
				return true;
			}
		}
	}

	// The "free()" method is special, so we assume it exists and return a Callable.
	if (in_name_arg == CoreStringName(free_)) {
		if (out_valid) {
			*out_valid = true;
		}

		out_value_arg = Callable(this, in_name_arg);
		return true;
	}

	if (out_valid) {
		*out_valid = false;
	}
	return false;
}

void Object::set_indexed(const Vector<StringName> &in_names, const Variant &in_value, bool *out_valid) {
	if (in_names.is_empty()) {
		if (out_valid) {
			*out_valid = false;
		}
		return;
	}
	if (in_names.size() == 1) {
		set(in_names[0], in_value, out_valid);
		return;
	}

	bool valid = false;
	if (!out_valid) {
		out_valid = &valid;
	}

	List<Variant> value_stack;

	value_stack.push_back(get(in_names[0], out_valid));

	if (!*out_valid) {
		value_stack.clear();
		return;
	}

	for (int i = 1; i < in_names.size() - 1; i++) {
		value_stack.push_back(value_stack.back()->get().get_named(in_names[i], valid));
		if (out_valid) {
			*out_valid = valid;
		}

		if (!valid) {
			value_stack.clear();
			return;
		}
	}

	value_stack.push_back(in_value); // in_names[in_names.size() - 1]

	for (int i = in_names.size() - 1; i > 0; i--) {
		value_stack.back()->prev()->get().set_named(in_names[i], value_stack.back()->get(), valid);
		value_stack.pop_back();

		if (out_valid) {
			*out_valid = valid;
		}
		if (!valid) {
			value_stack.clear();
			return;
		}
	}

	set(in_names[0], value_stack.back()->get(), out_valid);
	value_stack.pop_back();

	RETURN_IF(!value_stack.is_empty());
}

Variant Object::get_indexed(const Vector<StringName> &in_names, bool *out_valid) const {
	if (in_names.is_empty()) {
		if (out_valid) {
			*out_valid = false;
		}
		return Variant();
	}
	bool valid = false;

	Variant current_value = get(in_names[0], &valid);
	for (int i = 1; i < in_names.size(); i++) {
		current_value = current_value.get_named(in_names[i], valid);

		if (!valid) {
			break;
		}
	}
	if (out_valid) {
		*out_valid = valid;
	}

	return current_value;
}

void Object::get_property_list(List<PropertyInfo> *in_list_arg, bool in_reversed) const {
	if (script_instance && in_reversed) {
		script_instance->get_property_list(in_list_arg);
	}

	if (_extension) {
		const ObjectNativeExtension *current_extension = _extension;
		while (current_extension) {
			in_list_arg->push_back(PropertyInfo(Variant::NIL, current_extension->class_name, PROPERTY_HINT_NONE, current_extension->class_name, PROPERTY_USAGE_CATEGORY));

			ClassRegistry::get_property_list(current_extension->class_name, in_list_arg, true, this);

			if (current_extension->get_property_list) {
#ifdef TOOLS_ENABLED
				// If this is a placeholder, we can't call into the NativeExtension on the parent class,
				// because we don't have a real instance of the class to give it.
				if (likely(!_extension->is_placeholder)) {
#endif
					uint32_t pcount;
					const NativeExtensionPropertyInfo *pinfo = current_extension->get_property_list(_extension_instance, &pcount);
					for (uint32_t i = 0; i < pcount; i++) {
						in_list_arg->push_back(PropertyInfo(pinfo[i]));
					}
					if (current_extension->free_property_list2) {
						current_extension->free_property_list2(_extension_instance, pinfo, pcount);
					}
#ifdef TOOLS_ENABLED
				}
#endif
			}

			current_extension = current_extension->parent;
		}
	}

	_get_property_listv(in_list_arg, in_reversed);

	const uint32_t base_script_usage = is_class(Script::get_static_class_name()) ? PROPERTY_USAGE_NO_EDITOR : PROPERTY_USAGE_DEFAULT;
	in_list_arg->push_back(PropertyInfo(Variant::OBJECT, "script", PROPERTY_HINT_RESOURCE_TYPE, Script::get_static_class_name(), base_script_usage | PROPERTY_USAGE_INTERNAL | PROPERTY_USAGE_NEVER_DUPLICATE));

	if (script_instance && !in_reversed) {
		script_instance->get_property_list(in_list_arg);
	}

	for (const KeyValue<StringName, Variant> &K : metadata) {
		PropertyInfo pi = PropertyInfo(K.value.get_type(), "metadata/" + K.key.string());
		if (K.value.get_type() == Variant::OBJECT) {
			pi.hint = PROPERTY_HINT_RESOURCE_TYPE;
			Object *obj = K.value;
			if (Object::cast_to<Script>(obj)) {
				pi.hint_string = Script::get_static_class_name();
				pi.usage |= PROPERTY_USAGE_NEVER_DUPLICATE;
			} else {
				pi.hint_string = Resource::get_static_class_name();
			}
		}
		in_list_arg->push_back(pi);
	}
}

void Object::validate_property(PropertyInfo &in_property) const {
	_validate_propertyv(in_property);

	if (_extension && _extension->validate_property) {
		// NativeExtension uses a StringName rather than a String for property name.
		StringName prop_name = in_property.name;
		NativeExtensionPropertyInfo gdext_prop = {
			(NativeExtensionVariantType)in_property.type,
			&prop_name,
			&in_property.class_name,
			(uint32_t)in_property.hint,
			&in_property.hint_string,
			in_property.usage,
		};
		if (_extension->validate_property(_extension_instance, &gdext_prop)) {
			in_property.type = (Variant::Type)gdext_prop.type;
			in_property.name = *reinterpret_cast<StringName *>(gdext_prop.name);
			in_property.class_name = *reinterpret_cast<StringName *>(gdext_prop.class_name);
			in_property.hint = (PropertyHint)gdext_prop.hint;
			in_property.hint_string = *reinterpret_cast<String *>(gdext_prop.hint_string);
			in_property.usage = gdext_prop.usage;
		};
	}

	if (script_instance) { // Call it last to allow user altering already validated properties.
		script_instance->validate_property(in_property);
	}
}

bool Object::property_can_revert(const StringName &in_name_arg) const {
	if (script_instance) {
		if (script_instance->property_can_revert(in_name_arg)) {
			return true;
		}
	}

	if (_extension && _extension->property_can_revert) {
		if (_extension->property_can_revert(_extension_instance, (NativeExtensionConstStringNamePtr)&in_name_arg)) {
			return true;
		}
	}

	return _property_can_revertv(in_name_arg);
}

Variant Object::property_get_revert(const StringName &in_name_arg) const {
	Variant ret;

	if (script_instance) {
		if (script_instance->property_get_revert(in_name_arg, ret)) {
			return ret;
		}
	}

	if (_extension && _extension->property_get_revert) {
		if (_extension->property_get_revert(_extension_instance, (NativeExtensionConstStringNamePtr)&in_name_arg, (NativeExtensionVariantPtr)&ret)) {
			return ret;
		}
	}

	if (_property_get_revertv(in_name_arg, ret)) {
		return ret;
	}
	return Variant();
}

void Object::get_method_list(List<MethodInfo> *in_list_arg) const {
	ClassRegistry::get_method_list(get_class_name(), in_list_arg);
	if (script_instance) {
		script_instance->get_method_list(in_list_arg);
	}
}

Variant Object::_call_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (in_argcount < 1) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 1;
		return Variant();
	}

	if (!in_args[0]->is_string()) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 0;
		out_error_arg.expected = Variant::STRING_NAME;
		return Variant();
	}

	StringName method = *in_args[0];

	return callp(method, &in_args[1], in_argcount - 1, out_error_arg);
}

Variant Object::_call_deferred_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (in_argcount < 1) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 1;
		return Variant();
	}

	if (!in_args[0]->is_string()) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 0;
		out_error_arg.expected = Variant::STRING_NAME;
		return Variant();
	}

	out_error_arg.error = Callable::CallError::CALL_OK;

	StringName method = *in_args[0];

	MessageQueue::get_singleton()->push_callp(get_instance_id(), method, &in_args[1], in_argcount - 1, true);

	return Variant();
}

bool Object::has_method(const StringName &in_method) const {
	if (in_method == CoreStringName(free_)) {
		return true;
	}

	if (script_instance && script_instance->has_method(in_method)) {
		return true;
	}

	const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_method);
	if (member != nullptr && member->type == ClassDescriptor::Member::Type::METHOD) {
		return true;
	}

	const Script *scr = Object::cast_to<Script>(this);
	if (scr != nullptr) {
		return scr->has_static_method(in_method);
	}

	return false;
}

int Object::_get_method_argument_count_bind(const StringName &in_method) const {
	return get_method_argument_count(in_method);
}

int Object::get_method_argument_count(const StringName &in_method, bool *out_is_valid) const {
	if (in_method == CoreStringName(free_)) {
		if (out_is_valid) {
			*out_is_valid = true;
		}
		return 0;
	}

	if (script_instance) {
		bool valid = false;
		int ret = script_instance->get_method_argument_count(in_method, &valid);
		if (valid) {
			if (out_is_valid) {
				*out_is_valid = true;
			}
			return ret;
		}
	}

	{
		bool valid = false;
		int ret = ClassRegistry::get_method_argument_count(get_class_name(), in_method, &valid);
		if (valid) {
			if (out_is_valid) {
				*out_is_valid = true;
			}
			return ret;
		}
	}

	const Script *scr = Object::cast_to<Script>(this);
	while (scr != nullptr) {
		bool valid = false;
		int ret = scr->get_script_method_argument_count(in_method, &valid);
		if (valid) {
			if (out_is_valid) {
				*out_is_valid = true;
			}
			return ret;
		}
		scr = scr->get_base_script().ptr();
	}

	if (out_is_valid) {
		*out_is_valid = false;
	}
	return 0;
}

Variant Object::getvar(const Variant &in_key, bool *out_valid) const {
	if (out_valid) {
		*out_valid = false;
	}

	if (in_key.is_string()) {
		return get(in_key, out_valid);
	}
	return Variant();
}

void Object::setvar(const Variant &in_key, const Variant &in_value, bool *out_valid) {
	if (out_valid) {
		*out_valid = false;
	}
	if (in_key.is_string()) {
		return set(in_key, in_value, out_valid);
	}
}

Variant Object::callv(const StringName &in_method, const Array &in_args) {
	const Variant **argptrs = nullptr;

	if (in_args.size() > 0) {
		argptrs = (const Variant **)alloca(sizeof(Variant *) * in_args.size());
		for (int i = 0; i < in_args.size(); i++) {
			argptrs[i] = &in_args[i];
		}
	}

	Callable::CallError ce;
	const Variant ret = callp(in_method, argptrs, in_args.size(), ce);
	if (ce.error != Callable::CallError::CALL_OK) {
		RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat("Error calling method from 'callv': %s.", Variant::get_call_error_text(this, in_method, argptrs, in_args.size(), ce)));
	}
	return ret;
}

Variant Object::callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	out_error_arg.error = Callable::CallError::CALL_OK;

	if (in_method == CoreStringName(free_)) {
//free must be here, before anything, always ready
#ifdef DEBUG_ENABLED
		if (in_argcount != 0) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
			out_error_arg.expected = 0;
			return Variant();
		}
		if (is_ref_counted()) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), "Can't free a RefCounted object.");
		}

		if (_lock_index.get() > 1) {
			out_error_arg.argument = 0;
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), "Object is locked and can't be freed.");
		}

#endif
		//must be here, must be before everything,
		heap_delete(this);
		out_error_arg.error = Callable::CallError::CALL_OK;
		return Variant();
	}

	OBJ_DEBUG_LOCK

	if (script_instance) {
		Variant ret = script_instance->callp(in_method, in_args, in_argcount, out_error_arg);
		// Force jump table.
		switch (out_error_arg.error) {
			case Callable::CallError::CALL_OK:
				return ret;
			case Callable::CallError::CALL_ERROR_INVALID_METHOD:
				break;
			case Callable::CallError::CALL_ERROR_INVALID_ARGUMENT:
			case Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS:
			case Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS:
			case Callable::CallError::CALL_ERROR_METHOD_NOT_CONST:
				return ret;
			case Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL: {
			}
		}
	}

	//extension does not need this, because all methods are registered in MethodBind

	const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_method);
	if (!member || member->type != ClassDescriptor::Member::Type::METHOD) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		return Variant();
	}

	const MethodBind *method = member->payload.method;
	return method->call(this, in_args, in_argcount, out_error_arg);
}

Variant Object::call_const(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	out_error_arg.error = Callable::CallError::CALL_OK;

	if (in_method == CoreStringName(free_)) {
		// Free is not const, so fail.
		out_error_arg.error = Callable::CallError::CALL_ERROR_METHOD_NOT_CONST;
		return Variant();
	}

	OBJ_DEBUG_LOCK

	if (script_instance) {
		Variant ret = script_instance->call_const(in_method, in_args, in_argcount, out_error_arg);
		//force jumptable
		switch (out_error_arg.error) {
			case Callable::CallError::CALL_OK:
				return ret;
			case Callable::CallError::CALL_ERROR_INVALID_METHOD:
				break;
			case Callable::CallError::CALL_ERROR_METHOD_NOT_CONST:
				break;
			case Callable::CallError::CALL_ERROR_INVALID_ARGUMENT:
			case Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS:
			case Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS:
				return ret;
			case Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL: {
			}
		}
	}

	//extension does not need this, because all methods are registered in MethodBind

	const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_method);
	if (!member || member->type != ClassDescriptor::Member::Type::METHOD) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		return Variant();
	}

	const MethodBind *method = member->payload.method;

	if (!method->is_const()) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_METHOD_NOT_CONST;
		return Variant();
	}

	return method->call(this, in_args, in_argcount, out_error_arg);
}

void Object::_orblit_virtual_init_method_ptr(uint32_t in_method_hash, void *&out_fn_ptr, const StringName &in_fn_name) const {
	void *fn_ptr = nullptr;
	if (_extension->get_virtual_call_data2 && _extension->call_virtual_with_data) {
		fn_ptr = _extension->get_virtual_call_data2(_extension->class_userdata, &in_fn_name, in_method_hash);
	} else if (_extension->get_virtual2) {
		fn_ptr = (void *)_extension->get_virtual2(_extension->class_userdata, &in_fn_name, in_method_hash);
	}
#ifdef TOOLS_ENABLED
	if (_extension->reloadable) {
		VirtualMethodTracker *tracker = heap_new(VirtualMethodTracker);
		tracker->method = (void **)&out_fn_ptr;
		tracker->next = virtual_method_list;
		virtual_method_list = tracker;
	}
#endif
	if (fn_ptr == nullptr) {
		fn_ptr = reinterpret_cast<void *>(_INVALID_ORBLIT_VIRTUAL_FUNC_ADDR);
	}
	out_fn_ptr = fn_ptr;
}

void Object::_notification_forward(int in_notification) {
	// Notify classes starting with Object and ending with most derived subclass.
	// e.g. Object -> Entity -> Entity3D
	_notification_forwardv(in_notification);

	if (_extension) {
		if (_extension->notification2) {
			_extension->notification2(_extension_instance, in_notification, static_cast<NativeExtensionBool>(false));
		}
	}

	if (script_instance) {
		script_instance->notification(in_notification, false);
	}
}

void Object::_notification_backward(int in_notification) {
	if (script_instance) {
		script_instance->notification(in_notification, true);
	}

	if (_extension) {
		if (_extension->notification2) {
			_extension->notification2(_extension_instance, in_notification, static_cast<NativeExtensionBool>(true));
		}
	}

	// Notify classes starting with most derived subclass and ending in Object.
	// e.g. Entity3D -> Entity -> Object
	_notification_backwardv(in_notification);
}

String Object::to_string() {
	// Keep this method in sync with `Entity::to_string`.
	if (script_instance) {
		bool valid;
		String ret = script_instance->to_string(&valid);
		if (valid) {
			return ret;
		}
	}
	if (_extension && _extension->to_string) {
		String ret;
		NativeExtensionBool is_valid;
		_extension->to_string(_extension_instance, &is_valid, &ret);
		if (is_valid) {
			return ret;
		}
	}
	return _to_string();
}

void Object::set_script(const Variant &in_script) {
	if (get_script() == in_script) {
		return;
	}

	Ref<Script> s = in_script;
	if (!in_script.is_null()) {
		RETURN_IF_MSG(s.is_null(), "Cannot set object script. Parameter should be null or a reference to a valid script.");
		RETURN_IF_MSG(s->is_abstract(), vformat("Cannot set object script. Script '%s' should not be abstract.", s->get_path()));
	}

	if (script_instance) {
		heap_delete(script_instance);
		script_instance = nullptr;
	}

	if (s.is_valid()) {
		if (s->can_instantiate()) {
			OBJ_DEBUG_LOCK
			script_instance = s->instance_create(this);
		} else if (Engine::get_singleton()->is_editor_hint()) {
			OBJ_DEBUG_LOCK
			script_instance = s->placeholder_instance_create(this);
		}
	}

	notify_property_list_changed(); //scripts may add variables, so refresh is desired
	emit_signal(CoreStringName(script_changed));
}

void Object::set_script_instance(ScriptInstance *in_instance) {
	if (script_instance == in_instance) {
		return;
	}

	heap_delete(script_instance);

	script_instance = in_instance;
}

Variant Object::get_script() const {
	return script_instance ? Variant(Ref<Script>(script_instance->get_script())) : Variant();
}

bool Object::has_meta(const StringName &in_name_arg) const {
	return metadata.has(in_name_arg);
}

void Object::set_meta(const StringName &in_name_arg, const Variant &in_value) {
	if (in_value.get_type() == Variant::NIL) {
		if (metadata.has(in_name_arg)) {
			metadata.erase(in_name_arg);

			const String &sname = in_name_arg;
			if (!sname.begins_with("_")) {
				// Metadata starting with _ don't show up in the inspector, so no need to update.
				notify_property_list_changed();
			}
		}
		return;
	}

	HashMap<StringName, Variant>::Iterator E = metadata.find(in_name_arg);
	if (E) {
		E->value = in_value;
	} else {
		RETURN_IF_MSG(!in_name_arg.string().is_valid_unicode_identifier(), vformat("Invalid metadata identifier: '%s'.", in_name_arg));
		metadata.insert(in_name_arg, in_value);

		const String &sname = in_name_arg;
		if (!sname.begins_with("_")) {
			notify_property_list_changed();
		}
	}
}

Variant Object::get_meta(const StringName &in_name_arg, const Variant &in_default) const {
	if (!metadata.has(in_name_arg)) {
		if (in_default != Variant()) {
			return in_default;
		} else {
			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat("The object does not have any 'meta' values with the key '%s'.", in_name_arg));
		}
	}
	return metadata[in_name_arg];
}

void Object::remove_meta(const StringName &in_name_arg) {
	set_meta(in_name_arg, Variant());
}

void Object::merge_meta_from(const Object *in_src) {
	List<StringName> meta_keys;
	in_src->get_meta_list(&meta_keys);
	for (const StringName &key : meta_keys) {
		set_meta(key, in_src->get_meta(key));
	}
}

TypedArray<Dictionary> Object::_get_property_list_bind() const {
	List<PropertyInfo> lpi;
	get_property_list(&lpi);
	return convert_property_list(&lpi);
}

TypedArray<Dictionary> Object::_get_method_list_bind() const {
	List<MethodInfo> ml;
	get_method_list(&ml);
	TypedArray<Dictionary> ret;

	for (const MethodInfo &mi : ml) {
		Dictionary d = mi;
		//va.push_back(d);
		ret.push_back(d);
	}

	return ret;
}

TypedArray<StringName> Object::_get_meta_list_bind() const {
	TypedArray<StringName> _metaret;

	for (const KeyValue<StringName, Variant> &K : metadata) {
		_metaret.push_back(K.key);
	}

	return _metaret;
}

void Object::get_meta_list(List<StringName> *in_list_arg) const {
	for (const KeyValue<StringName, Variant> &K : metadata) {
		in_list_arg->push_back(K.key);
	}
}

void Object::add_user_signal(const MethodInfo &in_signal) {
	RETURN_IF_MSG(in_signal.name.is_empty(), "Signal name cannot be empty.");
	RETURN_IF_MSG(get_class_descriptor().members().has(in_signal.name), vformat("User signal's name conflicts with a built-in member of '%s'.", get_class_name()));

	ObjectSignalLock signal_lock(this);

	RETURN_IF_MSG(signal_map.has(in_signal.name), vformat("Trying to add already existing signal '%s'.", in_signal.name));
	SignalData s;
	s.user = in_signal;
	signal_map[in_signal.name] = s;
}

bool Object::_has_user_signal(const StringName &in_name_arg) const {
	ObjectSignalLock signal_lock(this);

	if (!signal_map.has(in_name_arg)) {
		return false;
	}
	return signal_map[in_name_arg].user.name.length() > 0;
}

void Object::_remove_user_signal(const StringName &in_name_arg) {
	HashMap<Callable, Object::SignalData::Slot> slots_to_disconnect;

	{
		ObjectSignalLock signal_lock(this);

		SignalData *s = signal_map.getptr(in_name_arg);
		RETURN_IF_NULL_MSG(s, "Provided signal does not exist.");
		RETURN_IF_MSG(!s->removable, "Signal is not removable (not added with add_user_signal).");

		slots_to_disconnect = std::move(s->slot_map);
		signal_map.erase(in_name_arg);
	}

	for (const KeyValue<Callable, SignalData::Slot> &slot_kv : slots_to_disconnect) {
		Object *target = slot_kv.key.get_object();
		if (likely(target)) {
			ObjectSignalLock signal_lock(target);
			target->connections.erase(slot_kv.value.cE);
		}
	}
}

Error Object::_emit_signal(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (unlikely(in_argcount < 1)) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 1;
		RETURN_VALUE_AFTER_ERROR(Error::ERR_INVALID_PARAMETER);
	}

	if (unlikely(!in_args[0]->is_string())) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 0;
		out_error_arg.expected = Variant::STRING_NAME;
		RETURN_VALUE_AFTER_ERROR(Error::ERR_INVALID_PARAMETER);
	}

	out_error_arg.error = Callable::CallError::CALL_OK;

	StringName signal = *in_args[0];

	const Variant **args = nullptr;

	int argc = in_argcount - 1;
	if (argc) {
		args = &in_args[1];
	}

	return emit_signalp(signal, args, argc);
}

Error Object::emit_signalp(const StringName &in_name_arg, const Variant **in_args, int in_argcount) {
	if (_block_signals) {
		return ERR_CANT_ACQUIRE_RESOURCE; //no emit, signals blocked
	}

	constexpr int MAX_SLOTS_ON_STACK = 5;
	// Don't default initialize the Callable objects on the stack, just reserve the space - we'll heap_new_in_place() them later.
	alignas(Callable) uint8_t slot_callable_stack[sizeof(Callable) * MAX_SLOTS_ON_STACK];
	uint32_t slot_flags_stack[MAX_SLOTS_ON_STACK];

	Callable *slot_callables = (Callable *)slot_callable_stack;
	uint32_t *slot_flags = slot_flags_stack;
	uint32_t slot_count = 0;

	{
		ObjectSignalLock signal_lock(this);

		SignalData *s = signal_map.getptr(in_name_arg);
		if (!s) {
#ifdef DEBUG_ENABLED
			const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_name_arg);
			bool signal_is_valid = member && member->type == ClassDescriptor::Member::Type::SIGNAL;
			//check in script
			RETURN_VALUE_IF_MSG(!signal_is_valid && script_instance && !script_instance->get_script()->has_script_signal(in_name_arg), ERR_UNAVAILABLE, vformat("Can't emit non-existing signal \"%s\".", in_name_arg));
#endif
			//not connected? just return
			return ERR_UNAVAILABLE;
		}

		if (s->slot_map.size() > MAX_SLOTS_ON_STACK) {
			slot_callables = (Callable *)heap_alloc(sizeof(Callable) * s->slot_map.size());
			slot_flags = (uint32_t *)heap_alloc(sizeof(uint32_t) * s->slot_map.size());
		}

		// Ensure that disconnecting the signal or even deleting the object
		// will not affect the signal calling.
		for (const KeyValue<Callable, SignalData::Slot> &slot_kv : s->slot_map) {
			heap_new_in_place(&slot_callables[slot_count], Callable(slot_kv.value.conn.callable));
			slot_flags[slot_count] = slot_kv.value.conn.flags;
			++slot_count;
		}

		ASSERT_IN_DEV_BUILD(slot_count == s->slot_map.size());
	}

	// Disconnect all one-shot connections before emitting to prevent recursion.
	for (uint32_t i = 0; i < slot_count; ++i) {
		bool disconnect = slot_flags[i] & CONNECT_ONE_SHOT;
#ifdef TOOLS_ENABLED
		if (disconnect && (slot_flags[i] & CONNECT_PERSIST) && Engine::get_singleton()->is_editor_hint()) {
			// This signal was connected from the editor, and is being edited. Just don't disconnect for now.
			disconnect = false;
		}
#endif
		if (disconnect) {
			_disconnect(in_name_arg, slot_callables[i]);
		}
	}

	OBJ_DEBUG_LOCK

	Error err = OK;

	LocalVector<const Variant *> append_source_mem;
	// If this is a ref-counted object, `source` also prevents it from being destroyed during
	// signal emission, which is needed in certain edge cases; e.g., GH-73889 and GH-109471.
	Variant source = this;

	for (uint32_t i = 0; i < slot_count; ++i) {
		const Callable &callable = slot_callables[i];
		const uint32_t &flags = slot_flags[i];

		if (!callable.is_valid()) {
			// Target might have been deleted during signal callback, this is expected and OK.
			continue;
		}

		const Variant **args = in_args;
		int argc = in_argcount;

		if (flags & CONNECT_APPEND_SOURCE_OBJECT) {
			// Source is being appended regardless of unbinds.
			// Implemented by inserting before the first to-be-unbinded arg.
			int source_index = in_argcount - callable.get_unbound_arguments_count();
			if (source_index >= 0) {
				append_source_mem.resize(in_argcount + 1);
				const Variant **args_mem = append_source_mem.ptr();

				for (int j = 0; j < source_index; j++) {
					args_mem[j] = in_args[j];
				}
				args_mem[source_index] = &source;
				for (int j = source_index; j < in_argcount; j++) {
					args_mem[j + 1] = in_args[j];
				}

				args = args_mem;
				argc = in_argcount + 1;
			} else {
				// More args unbound than provided, call will fail.
				// Since appended source is non-unbindable, the error
				// about too many unbinds should be correct as is.
			}
		}

		if (flags & CONNECT_DEFERRED) {
			MessageQueue::get_singleton()->push_callablep(callable, args, argc, true);
		} else {
			Callable::CallError ce;
			_emitting = true;
			Variant ret;
			callable.callp(args, argc, ret, ce);
			_emitting = false;

			if (ce.error != Callable::CallError::CALL_OK) {
				Object *target = callable.get_object();
#ifdef DEBUG_ENABLED
				if (target && flags & CONNECT_PERSIST && Engine::get_singleton()->is_editor_hint()) {
					Ref<Script> other_scr = target->get_script();
					if (other_scr.is_valid() && !other_scr->is_tool()) {
						// Trying to call not-tool method in editor, just ignore it.
						continue;
					}
				}
#endif
				if (ce.error == Callable::CallError::CALL_ERROR_INVALID_METHOD && target && !ClassRegistry::class_exists(target->get_class_name())) {
					// Most likely object is not initialized yet, do not throw error.
				} else {
					PRINT_ERROR(vformat("Error calling from signal '%s' to callable: %s.", String(in_name_arg), Variant::get_callable_error_text(callable, args, argc, ce)));
					err = ERR_METHOD_NOT_FOUND;
				}
			}
		}
	}

	for (uint32_t i = 0; i < slot_count; ++i) {
		slot_callables[i].~Callable();
	}

	if (slot_callables != (Callable *)slot_callable_stack) {
		heap_free(slot_callables);
		heap_free(slot_flags);
	}

	(void)source; // Ensure it's scoped to the function so it lives up to the end.

	return err;
}

void Object::_reset_class_descriptor() const {
	if (_extension) {
		// Set to extension's type.
		_class_descriptor_ptr = _extension->class_descriptor;
	} else {
		// Reset to internal type.
		_class_descriptor_ptr = &_get_typev();
	}
}

void Object::autorelease_class_descriptor(ClassDescriptor **out_type_arg) {
	// Two classes can create their descriptors on two threads at once.
	static BinaryMutex pool_mutex;
	MutexLock lock(pool_mutex);
	ClassRegistry::class_descriptor_autorelease_pool.push_back(out_type_arg);
}

void Object::_add_user_signal(const String &in_name_arg, const Array &in_args) {
	// this version of add_user_signal is meant to be used from scripts or external apis
	// without access to ADD_SIGNAL in register_members
	// added events are per instance, as opposed to the other ones, which are global

	ObjectSignalLock signal_lock(this);

	MethodInfo mi;
	mi.name = in_name_arg;

	for (const Variant &arg : in_args) {
		Dictionary d = arg;
		PropertyInfo param;

		if (d.has("name")) {
			param.name = d["name"];
		}
		if (d.has("type")) {
			param.type = (Variant::Type)(int)d["type"];
		}

		mi.arguments.push_back(param);
	}

	add_user_signal(mi);

	if (signal_map.has(in_name_arg)) {
		signal_map.getptr(in_name_arg)->removable = true;
	}
}

TypedArray<Dictionary> Object::_get_signal_list() const {
	List<MethodInfo> signal_list;
	get_signal_list(&signal_list);

	TypedArray<Dictionary> ret;
	for (const MethodInfo &E : signal_list) {
		ret.push_back(Dictionary(E));
	}

	return ret;
}

TypedArray<Dictionary> Object::_get_signal_connection_list(const StringName &in_signal) const {
	List<Connection> conns;
	get_all_signal_connections(&conns);

	TypedArray<Dictionary> ret;

	for (const Connection &c : conns) {
		if (c.signal.get_name() == in_signal) {
			ret.push_back(c);
		}
	}

	return ret;
}

TypedArray<Dictionary> Object::_get_incoming_connections() const {
	ObjectSignalLock signal_lock(this);

	TypedArray<Dictionary> ret;
	for (const Object::Connection &connection : connections) {
		ret.push_back(connection);
	}

	return ret;
}

bool Object::has_signal(const StringName &in_name_arg) const {
	if (script_instance && script_instance->get_script()->has_script_signal(in_name_arg)) {
		return true;
	}

	const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_name_arg);
	if (member && member->type == ClassDescriptor::Member::Type::SIGNAL) {
		return true;
	}

	if (_has_user_signal(in_name_arg)) {
		return true;
	}

	return false;
}

void Object::get_signal_list(List<MethodInfo> *in_signals) const {
	ObjectSignalLock signal_lock(this);

	if (script_instance) {
		script_instance->get_script()->get_script_signal_list(in_signals);
	}

	ClassRegistry::get_signal_list(get_class_name(), in_signals);
	//find maybe usersignals?

	for (const KeyValue<StringName, SignalData> &E : signal_map) {
		if (!E.value.user.name.is_empty()) {
			//user signal
			in_signals->push_back(E.value.user);
		}
	}
}

void Object::get_all_signal_connections(List<Connection> *in_connections) const {
	ObjectSignalLock signal_lock(this);

	for (const KeyValue<StringName, SignalData> &E : signal_map) {
		const SignalData *s = &E.value;

		for (const KeyValue<Callable, SignalData::Slot> &slot_kv : s->slot_map) {
			in_connections->push_back(slot_kv.value.conn);
		}
	}
}

void Object::get_signal_connection_list(const StringName &in_signal, List<Connection> *in_connections) const {
	ObjectSignalLock signal_lock(this);

	const SignalData *s = signal_map.getptr(in_signal);
	if (!s) {
		return; //nothing
	}

	for (const KeyValue<Callable, SignalData::Slot> &slot_kv : s->slot_map) {
		in_connections->push_back(slot_kv.value.conn);
	}
}

int Object::get_persistent_signal_connection_count() const {
	ObjectSignalLock signal_lock(this);
	int count = 0;

	for (const KeyValue<StringName, SignalData> &E : signal_map) {
		const SignalData *s = &E.value;

		for (const KeyValue<Callable, SignalData::Slot> &slot_kv : s->slot_map) {
			if (slot_kv.value.conn.flags & CONNECT_PERSIST) {
				count += 1;
			}
		}
	}

	return count;
}

uint32_t Object::get_signal_connection_flags(const StringName &in_name_arg, const Callable &in_callable) const {
	ObjectSignalLock signal_lock(this);
	const SignalData *signal_data = signal_map.getptr(in_name_arg);
	if (signal_data) {
		const SignalData::Slot *slot = signal_data->slot_map.getptr(in_callable);
		if (slot) {
			return slot->conn.flags;
		}
	}
	return 0;
}

void Object::get_signals_connected_to_this(List<Connection> *in_connections) const {
	ObjectSignalLock signal_lock(this);

	for (const Connection &E : connections) {
		in_connections->push_back(E);
	}
}

Error Object::connect(const StringName &in_signal, const Callable &in_callable, uint32_t in_flags_arg) {
	RETURN_VALUE_IF_MSG(in_callable.is_null(), ERR_INVALID_PARAMETER, vformat("Cannot connect to '%s': the provided callable is null.", in_signal));
	Object *target_object = in_callable.get_object();
	ObjectSignalLock signal_lock(this, target_object);

	if (in_callable.is_standard()) {
		// FIXME: This branch should probably removed in favor of the `is_valid()` branch, but there exist some classes
		// that call `connect()` before they are fully registered with ClassRegistry. Until all such classes can be found
		// and registered soon enough this branch is needed to allow `connect()` to succeed.
		RETURN_VALUE_IF_NULL_MSG(target_object, ERR_INVALID_PARAMETER, vformat("Cannot connect to '%s' to callable '%s': the callable object is null.", in_signal, in_callable));
	} else {
		RETURN_VALUE_IF_MSG(!in_callable.is_valid(), ERR_INVALID_PARAMETER, vformat("Cannot connect to '%s': the provided callable is not valid: '%s'.", in_signal, in_callable));
	}

	SignalData *s = signal_map.getptr(in_signal);
	if (!s) {
		const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_signal);
		bool signal_is_valid = member && member->type == ClassDescriptor::Member::Type::SIGNAL;
		//check in script
		if (!signal_is_valid && script_instance) {
			if (script_instance->get_script()->has_script_signal(in_signal)) {
				signal_is_valid = true;
			}
#ifdef TOOLS_ENABLED
			else {
				//allow connecting signals anyway if script is invalid, see issue #17070
				if (!script_instance->get_script()->is_script_valid()) {
					signal_is_valid = true;
				}
			}
#endif
		}

		RETURN_VALUE_IF_MSG(!signal_is_valid, ERR_INVALID_PARAMETER, vformat("In Object of type '%s': Attempt to connect nonexistent signal '%s' to callable '%s'.", String(get_class()), in_signal, in_callable));

		signal_map[in_signal] = SignalData();
		s = &signal_map[in_signal];
	}

	//compare with the base callable, so binds can be ignored
	if (s->slot_map.has(*in_callable.get_base_comparator())) {
		if (in_flags_arg & CONNECT_REFERENCE_COUNTED) {
			s->slot_map[*in_callable.get_base_comparator()].reference_count++;
			return OK;
		} else {
			RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_PARAMETER, vformat("Signal '%s' is already connected to given callable '%s' in that object.", in_signal, in_callable));
		}
	}

	SignalData::Slot slot;

	Connection conn;
	conn.callable = in_callable;
	conn.signal = ::Signal(this, in_signal);
	conn.flags = in_flags_arg;
	slot.conn = conn;
	if (target_object) {
		slot.cE = target_object->connections.push_back(conn);
	}
	if (in_flags_arg & CONNECT_REFERENCE_COUNTED) {
		slot.reference_count = 1;
	}

	//use callable version as key, so binds can be ignored
	s->slot_map[*in_callable.get_base_comparator()] = slot;

	return OK;
}

bool Object::is_connected(const StringName &in_signal, const Callable &in_callable) const {
	RETURN_VALUE_IF_MSG(in_callable.is_null(), false, vformat("Cannot determine if connected to '%s': the provided callable is null.", in_signal)); // Should use `is_null`, see note in `connect` about the use of `is_valid`.
	ObjectSignalLock signal_lock(this);

	const SignalData *s = signal_map.getptr(in_signal);
	if (!s) {
		const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_signal);
		if (member && member->type == ClassDescriptor::Member::Type::SIGNAL) {
			return false;
		}

		if (script_instance && script_instance->get_script()->has_script_signal(in_signal)) {
			return false;
		}

		RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Nonexistent signal: '%s'.", in_signal));
	}

	return s->slot_map.has(*in_callable.get_base_comparator());
}

bool Object::has_connections(const StringName &in_signal) const {
	ObjectSignalLock signal_lock(this);

	const SignalData *s = signal_map.getptr(in_signal);
	if (!s) {
		const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_signal);
		if (member && member->type == ClassDescriptor::Member::Type::SIGNAL) {
			return false;
		}

		if (script_instance && script_instance->get_script()->has_script_signal(in_signal)) {
			return false;
		}

		RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Nonexistent signal: '%s'.", in_signal));
	}

	return !s->slot_map.is_empty();
}

void Object::disconnect(const StringName &in_signal, const Callable &in_callable) {
	_disconnect(in_signal, in_callable);
}

bool Object::_disconnect(const StringName &in_signal, const Callable &in_callable, bool in_force) {
	RETURN_VALUE_IF_MSG(in_callable.is_null(), false, vformat("Cannot disconnect from '%s': the provided callable is null.", in_signal)); // Should use `is_null`, see note in `connect` about the use of `is_valid`.
	Object *target_object = in_callable.get_object();
	ObjectSignalLock signal_lock(this, target_object);

	SignalData *s = signal_map.getptr(in_signal);
	if (!s) {
		const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_signal);
		bool signal_is_valid = (member && member->type == ClassDescriptor::Member::Type::SIGNAL) ||
				(script_instance && script_instance->get_script()->has_script_signal(in_signal));
		RETURN_VALUE_IF_MSG(signal_is_valid, false, vformat("Attempt to disconnect a nonexistent connection from '%s'. Signal: '%s', callable: '%s'.", to_string(), in_signal, in_callable));
	}
	RETURN_VALUE_IF_NULL_MSG(s, false, vformat("Disconnecting nonexistent signal '%s' in '%s'.", in_signal, to_string()));

	RETURN_VALUE_IF_MSG(!s->slot_map.has(*in_callable.get_base_comparator()), false, vformat("Attempt to disconnect a nonexistent connection from '%s'. Signal: '%s', callable: '%s'.", to_string(), in_signal, in_callable));

	SignalData::Slot *slot = &s->slot_map[*in_callable.get_base_comparator()];

	if (!in_force) {
		slot->reference_count--; // by default is zero, if it was not referenced it will go below it
		if (slot->reference_count > 0) {
			return false;
		}
	}

	if (likely(target_object)) {
		target_object->connections.erase(slot->cE);
	}

	s->slot_map.erase(*in_callable.get_base_comparator());

	const ClassDescriptor::Member *member = get_class_descriptor().members().getptr(in_signal);
	if (s->slot_map.is_empty() && member && member->type == ClassDescriptor::Member::Type::SIGNAL) {
		//not user signal, delete
		signal_map.erase(in_signal);
	}

	return true;
}

bool Object::_uses_signal_mutex() const {
	return true;
}

String Object::_get_locale() const {
	TranslationSystem *ts = TranslationSystem::get_singleton();
	const StringName domain_name = get_translation_domain();
	if (ts->has_domain(domain_name)) {
		const Ref<TranslationDomain> domain = ts->get_or_add_domain(domain_name);
		const String &overridden = domain->get_locale_override();
		if (!overridden.is_empty()) {
			return overridden;
		}
	}
	return ts->get_locale();
}

void Object::_set_bind(const StringName &in_set_arg, const Variant &in_value) {
	set(in_set_arg, in_value);
}

Variant Object::_get_bind(const StringName &in_name_arg) const {
	return get(in_name_arg);
}

void Object::_set_indexed_bind(const EntityPath &in_name_arg, const Variant &in_value) {
	set_indexed(in_name_arg.get_as_property_path().get_subnames(), in_value);
}

Variant Object::_get_indexed_bind(const EntityPath &in_name_arg) const {
	return get_indexed(in_name_arg.get_as_property_path().get_subnames());
}

void Object::initialize_class() {
	// A local static runs its initializer once and makes other threads wait for it.
	[[maybe_unused]] static const bool initialized = [] {
		_add_class_to_registry(get_class_descriptor_static_mutable(), nullptr);
		get_class_descriptor_static_mutable().initialize();
		register_members();
		return true;
	}();
}

StringName Object::get_translation_domain() const {
	return _translation_domain;
}

void Object::set_translation_domain(const StringName &in_domain) {
	_translation_domain = in_domain;
}

String Object::tr(const StringName &in_message, const StringName &in_context_arg) const {
	if (!_can_translate || !TranslationSystem::get_singleton()) {
		return in_message;
	}

	const Ref<TranslationDomain> domain = TranslationSystem::get_singleton()->get_or_add_domain(get_translation_domain());
	return domain->translate(in_message, in_context_arg);
}

String Object::tr_n(const StringName &in_message, const StringName &in_message_plural, int in_n, const StringName &in_context_arg) const {
	if (!_can_translate || !TranslationSystem::get_singleton()) {
		// Return message based on English plural rule if translation is not possible.
		if (in_n == 1) {
			return in_message;
		}
		return in_message_plural;
	}

	const Ref<TranslationDomain> domain = TranslationSystem::get_singleton()->get_or_add_domain(get_translation_domain());
	return domain->translate_plural(in_message, in_message_plural, in_n, in_context_arg);
}

void Object::_clear_internal_resource_paths(const Variant &in_var_arg) {
	switch (in_var_arg.get_type()) {
		case Variant::OBJECT: {
			Ref<Resource> r = in_var_arg;
			if (r.is_null()) {
				return;
			}

			if (!r->is_built_in()) {
				return; //not an internal resource
			}

			Object *object = in_var_arg;
			if (!object) {
				return;
			}

			r->set_path("");
			r->clear_internal_resource_paths();
		} break;
		case Variant::ARRAY: {
			Array a = in_var_arg;
			for (const Variant &var : a) {
				_clear_internal_resource_paths(var);
			}

		} break;
		case Variant::DICTIONARY: {
			Dictionary d = in_var_arg;

			for (const KeyValue<Variant, Variant> &kv : d) {
				_clear_internal_resource_paths(kv.key);
				_clear_internal_resource_paths(kv.value);
			}
		} break;
		default: {
		}
	}
}

void Object::_add_class_to_registry(ClassDescriptor &in_type_arg, const ClassDescriptor *in_inherits) {
	ClassRegistry::_add_class(in_type_arg, in_inherits);
}

void Object::_get_property_list_from_registry(const StringName &in_class, List<PropertyInfo> *in_list_arg, bool in_no_inheritance, const Object *in_validator) {
	ClassRegistry::get_property_list(in_class, in_list_arg, in_no_inheritance, in_validator);
}

#ifdef TOOLS_ENABLED
void Object::editor_set_section_unfold(const String &in_section, bool in_unfolded, bool in_initializing) {
	if (!in_initializing) {
		set_edited(true);
	}

	if (in_unfolded) {
		editor_section_folding.insert(in_section);
	} else {
		editor_section_folding.erase(in_section);
	}
}

bool Object::editor_is_section_unfolded(const String &in_section) {
	return editor_section_folding.has(in_section);
}

#endif

void Object::clear_internal_resource_paths() {
	List<PropertyInfo> pinfo;

	get_property_list(&pinfo);

	for (const PropertyInfo &E : pinfo) {
		_clear_internal_resource_paths(get(E.name));
	}
}

void Object::notify_property_list_changed() {
	emit_signal(CoreStringName(property_list_changed));
}

String Object::_to_string() {
	return "<" + get_class() + "#" + itos(get_instance_id()) + ">";
}

void Object::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_class"), &Object::get_class);
	ClassRegistry::bind_method(D_METHOD("is_class", "class"), &Object::is_class);
	ClassRegistry::bind_method(D_METHOD("set", "property", "value"), &Object::_set_bind);
	ClassRegistry::bind_method(D_METHOD("get", "property"), &Object::_get_bind);
	ClassRegistry::bind_method(D_METHOD("set_indexed", "property_path", "value"), &Object::_set_indexed_bind);
	ClassRegistry::bind_method(D_METHOD("get_indexed", "property_path"), &Object::_get_indexed_bind);
	ClassRegistry::bind_method(D_METHOD("get_property_list"), &Object::_get_property_list_bind);
	ClassRegistry::bind_method(D_METHOD("get_method_list"), &Object::_get_method_list_bind);
	ClassRegistry::bind_method(D_METHOD("property_can_revert", "property"), &Object::property_can_revert);
	ClassRegistry::bind_method(D_METHOD("property_get_revert", "property"), &Object::property_get_revert);
	ClassRegistry::bind_method(D_METHOD("notification", "what", "reversed"), &Object::notification, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("to_string"), &Object::to_string);
	ClassRegistry::bind_method(D_METHOD("get_instance_id"), &Object::get_instance_id);

	ClassRegistry::bind_method(D_METHOD("set_script", "script"), &Object::set_script);
	ClassRegistry::bind_method(D_METHOD("get_script"), &Object::get_script);

	ClassRegistry::bind_method(D_METHOD("set_meta", "name", "value"), &Object::set_meta);
	ClassRegistry::bind_method(D_METHOD("remove_meta", "name"), &Object::remove_meta);
	ClassRegistry::bind_method(D_METHOD("get_meta", "name", "default"), &Object::get_meta, DEFVAL(Variant()));
	ClassRegistry::bind_method(D_METHOD("has_meta", "name"), &Object::has_meta);
	ClassRegistry::bind_method(D_METHOD("get_meta_list"), &Object::_get_meta_list_bind);

	ClassRegistry::bind_method(D_METHOD("add_user_signal", "signal", "arguments"), &Object::_add_user_signal, DEFVAL(Array()));
	ClassRegistry::bind_method(D_METHOD("has_user_signal", "signal"), &Object::_has_user_signal);
	ClassRegistry::bind_method(D_METHOD("remove_user_signal", "signal"), &Object::_remove_user_signal);

	{
		MethodInfo mi;
		mi.name = "emit_signal";
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "signal"));

		ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "emit_signal", &Object::_emit_signal, mi, varray(), false);
	}

	{
		MethodInfo mi;
		mi.name = "call";
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "method"));

		ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "call", &Object::_call_bind, mi);
	}

	{
		MethodInfo mi;
		mi.name = "call_deferred";
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "method"));

		ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "call_deferred", &Object::_call_deferred_bind, mi, varray(), false);
	}

	ClassRegistry::bind_method(D_METHOD("set_deferred", "property", "value"), &Object::set_deferred);

	ClassRegistry::bind_method(D_METHOD("callv", "method", "arg_array"), &Object::callv);

	ClassRegistry::bind_method(D_METHOD("has_method", "method"), &Object::has_method);

	ClassRegistry::bind_method(D_METHOD("get_method_argument_count", "method"), &Object::_get_method_argument_count_bind);

	ClassRegistry::bind_method(D_METHOD("has_signal", "signal"), &Object::has_signal);
	ClassRegistry::bind_method(D_METHOD("get_signal_list"), &Object::_get_signal_list);
	ClassRegistry::bind_method(D_METHOD("get_signal_connection_list", "signal"), &Object::_get_signal_connection_list);
	ClassRegistry::bind_method(D_METHOD("get_incoming_connections"), &Object::_get_incoming_connections);

	ClassRegistry::bind_method(D_METHOD("connect", "signal", "callable", "flags"), &Object::connect, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("disconnect", "signal", "callable"), &Object::disconnect);
	ClassRegistry::bind_method(D_METHOD("is_connected", "signal", "callable"), &Object::is_connected);
	ClassRegistry::bind_method(D_METHOD("has_connections", "signal"), &Object::has_connections);

	ClassRegistry::bind_method(D_METHOD("set_block_signals", "enable"), &Object::set_block_signals);
	ClassRegistry::bind_method(D_METHOD("is_blocking_signals"), &Object::is_blocking_signals);
	ClassRegistry::bind_method(D_METHOD("notify_property_list_changed"), &Object::notify_property_list_changed);

	ClassRegistry::bind_method(D_METHOD("set_message_translation", "enable"), &Object::set_message_translation);
	ClassRegistry::bind_method(D_METHOD("can_translate_messages"), &Object::can_translate_messages);
	ClassRegistry::bind_method(D_METHOD("tr", "message", "context"), &Object::tr, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("tr_n", "message", "plural_message", "n", "context"), &Object::tr_n, DEFVAL(StringName()));
	ClassRegistry::bind_method(D_METHOD("get_translation_domain"), &Object::get_translation_domain);
	ClassRegistry::bind_method(D_METHOD("set_translation_domain", "domain"), &Object::set_translation_domain);

	ClassRegistry::bind_method(D_METHOD("is_queued_for_deletion"), &Object::is_queued_for_deletion);
	ClassRegistry::bind_method(D_METHOD("cancel_free"), &Object::cancel_free);

	ClassRegistry::add_virtual_method("Object", MethodInfo("free"), false);

	ADD_SIGNAL(MethodInfo("script_changed"));
	ADD_SIGNAL(MethodInfo("property_list_changed"));

#define BIND_OBJ_CORE_METHOD(m_method) \
	::ClassRegistry::add_virtual_method(get_static_class_name(), m_method, true, Vector<String>(), true);

	BIND_OBJ_CORE_METHOD(MethodInfo("_init"));

	BIND_OBJ_CORE_METHOD(MethodInfo(Variant::STRING, "_to_string"));

	{
		MethodInfo mi("_notification");
		mi.arguments.push_back(PropertyInfo(Variant::INT, "what"));
		mi.arguments_metadata.push_back(OrblitTypeInfo::Metadata::METADATA_INT_IS_INT32);
		BIND_OBJ_CORE_METHOD(mi);
	}

	{
		MethodInfo mi("_set");
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "property"));
		mi.arguments.push_back(PropertyInfo(Variant::NIL, "value", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_NIL_IS_VARIANT));
		mi.return_val.type = Variant::BOOL;
		BIND_OBJ_CORE_METHOD(mi);
	}

#ifdef TOOLS_ENABLED
	{
		MethodInfo mi("_get");
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "property"));
		mi.return_val.usage |= PROPERTY_USAGE_NIL_IS_VARIANT;
		BIND_OBJ_CORE_METHOD(mi);
	}

	{
		MethodInfo mi("_get_property_list");
		mi.return_val.type = Variant::ARRAY;
		mi.return_val.hint = PROPERTY_HINT_ARRAY_TYPE;
		mi.return_val.hint_string = "Dictionary";
		BIND_OBJ_CORE_METHOD(mi);
	}

	BIND_OBJ_CORE_METHOD(MethodInfo(Variant::NIL, "_validate_property", PropertyInfo(Variant::DICTIONARY, "property")));

	BIND_OBJ_CORE_METHOD(MethodInfo(Variant::BOOL, "_property_can_revert", PropertyInfo(Variant::STRING_NAME, "property")));

	{
		MethodInfo mi("_property_get_revert");
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "property"));
		mi.return_val.usage |= PROPERTY_USAGE_NIL_IS_VARIANT;
		BIND_OBJ_CORE_METHOD(mi);
	}

	// These are actually `Variant` methods, but that doesn't matter since scripts can't inherit built-in types.

	BIND_OBJ_CORE_METHOD(MethodInfo(Variant::BOOL, "_iter_init", PropertyInfo(Variant::ARRAY, "iter")));

	BIND_OBJ_CORE_METHOD(MethodInfo(Variant::BOOL, "_iter_next", PropertyInfo(Variant::ARRAY, "iter")));

	{
		MethodInfo mi("_iter_get");
		mi.arguments.push_back(PropertyInfo(Variant::NIL, "iter", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_NIL_IS_VARIANT));
		mi.return_val.usage |= PROPERTY_USAGE_NIL_IS_VARIANT;
		BIND_OBJ_CORE_METHOD(mi);
	}
#endif

	BIND_CONSTANT(NOTIFICATION_POSTINITIALIZE);
	BIND_CONSTANT(NOTIFICATION_PREDELETE);
	BIND_CONSTANT(NOTIFICATION_EXTENSION_RELOADED);

	BIND_FLAG_VALUE(CONNECT_DEFERRED);
	BIND_FLAG_VALUE(CONNECT_PERSIST);
	BIND_FLAG_VALUE(CONNECT_ONE_SHOT);
	BIND_FLAG_VALUE(CONNECT_REFERENCE_COUNTED);
	BIND_FLAG_VALUE(CONNECT_APPEND_SOURCE_OBJECT);
}

void Object::_get_property_list_inner(List<PropertyInfo> *in_list_arg, const StringName &in_class_name) const {
	in_list_arg->push_back(PropertyInfo(Variant::NIL, in_class_name, PROPERTY_HINT_NONE, in_class_name, PROPERTY_USAGE_CATEGORY));
	_get_property_list_from_registry(in_class_name, in_list_arg, true, this);
}

void Object::call_deferredp(const StringName &in_method, const Variant **in_args, int in_argcount, bool in_show_error) {
	MessageQueue::get_singleton()->push_callp(this, in_method, in_args, in_argcount);
}

void Object::set_deferred(const StringName &in_property, const Variant &in_value) {
	MessageQueue::get_singleton()->push_set(this, in_property, in_value);
}

void Object::set_block_signals(bool in_block_arg) {
	_block_signals = in_block_arg;
}

bool Object::is_blocking_signals() const {
	return _block_signals;
}

Variant::Type Object::get_static_property_type(const StringName &in_property, bool *out_valid) const {
	bool valid;
	Variant::Type t = ClassRegistry::get_property_type(get_class_name(), in_property, &valid);
	if (valid) {
		if (out_valid) {
			*out_valid = true;
		}
		return t;
	}

	if (get_script_instance()) {
		return get_script_instance()->get_property_type(in_property, out_valid);
	}
	if (out_valid) {
		*out_valid = false;
	}

	return Variant::NIL;
}

Variant::Type Object::get_static_property_type_indexed(const Vector<StringName> &in_path, bool *out_valid) const {
	if (in_path.is_empty()) {
		if (out_valid) {
			*out_valid = false;
		}

		return Variant::NIL;
	}

	bool valid = false;
	Variant::Type t = get_static_property_type(in_path[0], &valid);
	if (!valid) {
		if (out_valid) {
			*out_valid = false;
		}

		return Variant::NIL;
	}

	Callable::CallError ce;
	Variant check;
	Variant::construct(t, check, nullptr, 0, ce);

	for (int i = 1; i < in_path.size(); i++) {
		if (check.get_type() == Variant::OBJECT || check.get_type() == Variant::DICTIONARY || check.get_type() == Variant::ARRAY) {
			// We cannot be sure about the type of properties this type can have
			if (out_valid) {
				*out_valid = false;
			}
			return Variant::NIL;
		}

		check = check.get_named(in_path[i], valid);

		if (!valid) {
			if (out_valid) {
				*out_valid = false;
			}
			return Variant::NIL;
		}
	}

	if (out_valid) {
		*out_valid = true;
	}

	return check.get_type();
}

bool Object::is_queued_for_deletion() const {
	return _is_queued_for_deletion;
}

#ifdef TOOLS_ENABLED
void Object::set_edited(bool in_edited) {
	_edited = in_edited;
	_edited_version++;
}

bool Object::is_edited() const {
	return _edited;
}

uint32_t Object::get_edited_version() const {
	return _edited_version;
}
#endif

const ClassDescriptor &Object::get_class_descriptor() const {
	if (unlikely(!_class_descriptor_ptr)) {
		// While class is initializing / deinitializing, constructors and destructors
		// need access to the proper type at the proper stage.
		return _get_typev();
	}
	return *_class_descriptor_ptr;
}

bool Object::is_class(const StringName &in_class) const {
	return get_class_descriptor().get_name_hierarchy().has(in_class);
}

const StringName &Object::get_class_name() const {
	return get_class_descriptor().get_name();
}

StringName Object::get_class_name_for_extension(const NativeExtension *in_library) const {
#ifdef TOOLS_ENABLED
	// If this is the library this extension comes from and it's a placeholder, we
	// have to return the closest native parent's class name, so that it doesn't try to
	// use this like the real object.
	if (unlikely(_extension && _extension->library == in_library && _extension->is_placeholder)) {
		return get_class_name();
	}
#endif

	// Only return the class name per the extension if it matches the given in_library.
	if (_extension && _extension->library == in_library) {
		return _extension->class_name;
	}

	// Extensions only have wrapper classes for classes exposed in ClassRegistry.
	const StringName &class_name = get_class_name();
	if (ClassRegistry::is_class_exposed(class_name)) {
		return class_name;
	}

	// Find the nearest parent class that's exposed.
	StringName parent_class = ClassRegistry::get_parent_class(class_name);
	while (parent_class != StringName()) {
		if (ClassRegistry::is_class_exposed(parent_class)) {
			return parent_class;
		}
		parent_class = ClassRegistry::get_parent_class(parent_class);
	}

	return CACHED_NAME("Object");
}

void Object::set_instance_binding(void *in_token, void *in_binding, const NativeExtensionInstanceBindingCallbacks *in_callbacks) {
	// This is only meant to be used on creation by the binder, but we also
	// need to account for reloading (where the 'binding' will be cleared).
	RETURN_IF(_instance_bindings != nullptr && _instance_bindings[0].binding != nullptr);
	if (_instance_bindings == nullptr) {
		_instance_bindings = (InstanceBinding *)heap_alloc(sizeof(InstanceBinding));
		_instance_binding_count = 1;
	}
	_instance_bindings[0].binding = in_binding;
	_instance_bindings[0].free_callback = in_callbacks->free_callback;
	_instance_bindings[0].reference_callback = in_callbacks->reference_callback;
	_instance_bindings[0].token = in_token;
}

void *Object::get_instance_binding(void *in_token, const NativeExtensionInstanceBindingCallbacks *in_callbacks) {
	void *binding = nullptr;
	MutexLock instance_binding_lock(_instance_binding_mutex);
	for (uint32_t i = 0; i < _instance_binding_count; i++) {
		if (_instance_bindings[i].token == in_token) {
			binding = _instance_bindings[i].binding;
			break;
		}
	}
	if (unlikely(!binding && in_callbacks)) {
		uint32_t current_size = Math::next_power_of_2(_instance_binding_count);
		uint32_t new_size = Math::next_power_of_2(_instance_binding_count + 1);

		if (current_size == 0 || new_size > current_size) {
			_instance_bindings = (InstanceBinding *)heap_realloc(_instance_bindings, new_size * sizeof(InstanceBinding));
		}

		_instance_bindings[_instance_binding_count].free_callback = in_callbacks->free_callback;
		_instance_bindings[_instance_binding_count].reference_callback = in_callbacks->reference_callback;
		_instance_bindings[_instance_binding_count].token = in_token;

		binding = in_callbacks->create_callback(in_token, this);
		_instance_bindings[_instance_binding_count].binding = binding;

#ifdef TOOLS_ENABLED
		if (!_extension && Engine::get_singleton()->is_extension_reloading_enabled()) {
			NativeExtensionManager::get_singleton()->track_instance_binding(in_token, this);
		}
#endif

		_instance_binding_count++;
	}

	return binding;
}

bool Object::has_instance_binding(void *in_token) {
	bool found = false;
	MutexLock instance_binding_lock(_instance_binding_mutex);
	for (uint32_t i = 0; i < _instance_binding_count; i++) {
		if (_instance_bindings[i].token == in_token) {
			found = true;
			break;
		}
	}

	return found;
}

void Object::free_instance_binding(void *in_token) {
	bool found = false;
	MutexLock instance_binding_lock(_instance_binding_mutex);
	for (uint32_t i = 0; i < _instance_binding_count; i++) {
		if (!found && _instance_bindings[i].token == in_token) {
			if (_instance_bindings[i].free_callback) {
				_instance_bindings[i].free_callback(_instance_bindings[i].token, this, _instance_bindings[i].binding);
			}
			found = true;
		}
		if (found) {
			if (i + 1 < _instance_binding_count) {
				_instance_bindings[i] = _instance_bindings[i + 1];
			} else {
				_instance_bindings[i] = { nullptr };
			}
		}
	}
	if (found) {
		_instance_binding_count--;
	}
}

#ifdef TOOLS_ENABLED
void Object::clear_internal_extension() {
	RETURN_IF_NULL(_extension);

	// Free the instance inside the NativeExtension.
	if (_extension->free_instance) {
		_extension->free_instance(_extension->class_userdata, _extension_instance);
	}
	_extension = nullptr;
	_extension_instance = nullptr;
	// Reset ClassDescriptor to internal type.
	_class_descriptor_ptr = &_get_typev();

	// Clear the instance bindings.
	_instance_binding_mutex.lock();
	if (_instance_bindings) {
		if (_instance_bindings[0].free_callback) {
			_instance_bindings[0].free_callback(_instance_bindings[0].token, this, _instance_bindings[0].binding);
		}
		_instance_bindings[0].binding = nullptr;
		_instance_bindings[0].token = nullptr;
		_instance_bindings[0].free_callback = nullptr;
		_instance_bindings[0].reference_callback = nullptr;
	}
	_instance_binding_mutex.unlock();

	// Clear the virtual methods.
	while (virtual_method_list) {
		(*virtual_method_list->method) = nullptr;
		virtual_method_list = virtual_method_list->next;
	}
}

void Object::reset_internal_extension(ObjectNativeExtension *in_extension) {
	RETURN_IF(_extension != nullptr);

	if (in_extension) {
		_extension_instance = in_extension->recreate_instance ? in_extension->recreate_instance(in_extension->class_userdata, (NativeExtensionObjectPtr)this) : nullptr;
		RETURN_IF_NULL_MSG(_extension_instance, "Unable to recreate NativeExtension instance - does this extension support hot reloading?");
		_extension = in_extension;
		_class_descriptor_ptr = in_extension->class_descriptor;
	}
}
#endif

void Object::_construct_object(bool in_reference) {
	_block_signals = false;
	_can_translate = true;
	_emitting = false;
	_is_queued_for_deletion = false;
	_predelete_ok = false;

	// ObjectRegistry::add_instance relies on AncestralClass::REF_COUNTED
	// being already set in the case of references.
	_ancestry = in_reference ? (uint32_t)AncestralClass::REF_COUNTED : 0;

	_instance_id = ObjectRegistry::add_instance(this);

#ifdef TOOLS_ENABLED
	_edited = false;
#endif

#ifdef DEBUG_ENABLED
	_lock_index.init(1);
#endif
}

Object::Object(bool in_reference) {
	_construct_object(in_reference);
}

Object::Object() {
	_construct_object(false);
}

void Object::detach_from_registry() {
	if (_instance_id != ObjectID()) {
		ObjectRegistry::remove_instance(this);
		_instance_id = ObjectID();
	}
}

Object::~Object() {
	if (_emitting) {
		//@todo this may need to actually reach the debugger prioritarily somehow because it may crash before
		PRINT_ERROR(vformat("Object '%s' was freed or unreferenced while a signal is being emitted from it. Try connecting to the signal using 'CONNECT_DEFERRED' flag, or use queue_destroy() to free the object (if this object is a Entity) to avoid this error and potential crashes.", to_string()));
	}

	// Drop all connections to the signals of this object.
	while (signal_map.size()) {
		// Avoid regular iteration so erasing is safe.
		KeyValue<StringName, SignalData> &E = *signal_map.begin();
		SignalData *s = &E.value;

		for (const KeyValue<Callable, SignalData::Slot> &slot_kv : s->slot_map) {
			Object *target = slot_kv.value.conn.callable.get_object();
			if (likely(target)) {
				ObjectSignalLock signal_lock(this, target);
				target->connections.erase(slot_kv.value.cE);
			}
		}

		signal_map.erase(E.key);
	}

	// Disconnect signals that connect to this object.
	while (connections.size()) {
		Connection c = connections.front()->get();
		bool disconnected = c.signal.get_object()->_disconnect(c.signal.get_name(), c.callable, true);
		if (unlikely(!disconnected)) {
			// If the disconnect has failed, abandon the connection to avoid getting trapped in an infinite loop here.
			connections.pop_front();
		}
	}

	if (_instance_id != ObjectID()) {
		ObjectRegistry::remove_instance(this);
		_instance_id = ObjectID();
	}
	_predelete_ok = true;

	if (_instance_bindings != nullptr) {
		for (uint32_t i = 0; i < _instance_binding_count; i++) {
			if (_instance_bindings[i].free_callback) {
				_instance_bindings[i].free_callback(_instance_bindings[i].token, this, _instance_bindings[i].binding);
			}
		}
		heap_free(_instance_bindings);
	}

	heap_delete(signal_mutex);
}

bool predelete_handler(Object *in_object) {
	return in_object->_predelete();
}

void postinitialize_handler(Object *in_object) {
	in_object->_initialize();
	in_object->_postinitialize();
}

void ObjectRegistry::debug_objects(DebugFunc in_func_arg, void *in_user_data) {
	spin_lock.lock();

	for (uint32_t i = 0, count = slot_count; i < slot_max && count != 0; i++) {
		if (object_slots[i].validator) {
			in_func_arg(object_slots[i].object, in_user_data);
			count--;
		}
	}
	spin_lock.unlock();
}

#ifdef TOOLS_ENABLED
void Object::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String pf = in_function;
	if (in_idx_arg == 0) {
		if (pf == "connect" || pf == "is_connected" || pf == "disconnect" || pf == "emit_signal" || pf == "has_signal") {
			List<MethodInfo> signals;
			get_signal_list(&signals);
			for (const MethodInfo &E : signals) {
				out_options->push_back(E.name.quote());
			}
		} else if (pf == "call" || pf == "call_deferred" || pf == "callv" || pf == "has_method") {
			List<MethodInfo> methods;
			get_method_list(&methods);
			for (const MethodInfo &E : methods) {
				if (E.name.begins_with("_") && !(E.flags & METHOD_FLAG_VIRTUAL)) {
					continue;
				}
				out_options->push_back(E.name.quote());
			}
		} else if (pf == "set" || pf == "set_deferred" || pf == "get") {
			List<PropertyInfo> properties;
			get_property_list(&properties);
			for (const PropertyInfo &E : properties) {
				if (E.usage & PROPERTY_USAGE_DEFAULT && !(E.usage & PROPERTY_USAGE_INTERNAL)) {
					out_options->push_back(E.name.quote());
				}
			}
		} else if (pf == "set_meta" || pf == "get_meta" || pf == "has_meta" || pf == "remove_meta") {
			for (const KeyValue<StringName, Variant> &K : metadata) {
				out_options->push_back(String(K.key).quote());
			}
		}
	} else if (in_idx_arg == 2) {
		if (pf == "connect") {
			// Ideally, the constants should be inferred by the parameter.
			// But a parameter's PropertyInfo does not store the enum they come from, so this will do for now.
			List<StringName> constants;
			ClassRegistry::get_enum_constants("Object", "ConnectFlags", &constants);
			for (const StringName &E : constants) {
				out_options->push_back(String(E));
			}
		}
	}
}
#endif

SpinLock ObjectRegistry::spin_lock;
uint32_t ObjectRegistry::slot_count = 0;
uint32_t ObjectRegistry::slot_max = 0;
ObjectRegistry::ObjectSlot *ObjectRegistry::object_slots = nullptr;
uint64_t ObjectRegistry::validator_counter = 0;

int ObjectRegistry::get_object_count() {
	spin_lock.lock();
	const int count = slot_count;
	spin_lock.unlock();
	return count;
}

ObjectID ObjectRegistry::add_instance(Object *in_object) {
	spin_lock.lock();
	if (unlikely(slot_count == slot_max)) {
		CRASH_IF(slot_count == (1 << OBJECT_REGISTRY_SLOT_MAX_COUNT_BITS));

		uint32_t new_slot_max = slot_max > 0 ? slot_max * 2 : 1;
		object_slots = (ObjectSlot *)heap_realloc(object_slots, sizeof(ObjectSlot) * new_slot_max);
		for (uint32_t i = slot_max; i < new_slot_max; i++) {
			object_slots[i].object = nullptr;
			object_slots[i].is_ref_counted = false;
			object_slots[i].next_free = i;
			object_slots[i].validator = 0;
		}
		slot_max = new_slot_max;
	}

	uint32_t slot = object_slots[slot_count].next_free;
	if (object_slots[slot].object != nullptr) {
		spin_lock.unlock();
		RETURN_VALUE_IF(object_slots[slot].object != nullptr, ObjectID());
	}
	object_slots[slot].object = in_object;
	object_slots[slot].is_ref_counted = in_object->is_ref_counted();
	validator_counter = (validator_counter + 1) & OBJECT_REGISTRY_VALIDATOR_MASK;
	if (unlikely(validator_counter == 0)) {
		validator_counter = 1;
	}
	object_slots[slot].validator = validator_counter;

	uint64_t id = validator_counter;
	id <<= OBJECT_REGISTRY_SLOT_MAX_COUNT_BITS;
	id |= uint64_t(slot);

	if (in_object->is_ref_counted()) {
		id |= OBJECT_REGISTRY_REFERENCE_BIT;
	}

	slot_count++;

	spin_lock.unlock();

	return ObjectID(id);
}

void ObjectRegistry::remove_instance(Object *in_object) {
	uint64_t t = in_object->get_instance_id();
	uint32_t slot = t & OBJECT_REGISTRY_SLOT_MAX_COUNT_MASK; //slot is always valid on valid object

	spin_lock.lock();

#ifdef DEBUG_ENABLED

	if (object_slots[slot].object != in_object) {
		spin_lock.unlock();
		RETURN_IF(object_slots[slot].object != in_object);
	}
	{
		uint64_t validator = (t >> OBJECT_REGISTRY_SLOT_MAX_COUNT_BITS) & OBJECT_REGISTRY_VALIDATOR_MASK;
		if (object_slots[slot].validator != validator) {
			spin_lock.unlock();
			RETURN_IF(object_slots[slot].validator != validator);
		}
	}

#endif
	//decrease slot count
	slot_count--;
	//set the free slot properly
	object_slots[slot_count].next_free = slot;
	//invalidate, so checks against it fail
	object_slots[slot].validator = 0;
	object_slots[slot].is_ref_counted = false;
	object_slots[slot].object = nullptr;

	spin_lock.unlock();
}

void ObjectRegistry::setup() {
	//nothing to do now
}

void ObjectRegistry::cleanup() {
	spin_lock.lock();

	if (slot_count > 0) {
		PRINT_WARNING(vformat("%d ObjectRegistry %s leaked at exit (run with `--verbose` for details).", slot_count, slot_count == 1 ? "instance was" : "instances were"));
		if (OS::get_singleton()->is_stdout_verbose()) {
			// Ensure calling the native classes because if a leaked instance has a script
			// that overrides any of those methods, it'd not be OK to call them at this point,
			// now the scripting languages have already been terminated.
			const MethodBind *node_get_path = ClassRegistry::get_method("Entity", "get_path");
			const MethodBind *resource_get_path = ClassRegistry::get_method("Resource", "get_path");
			Callable::CallError call_error;

			for (uint32_t i = 0, count = slot_count; i < slot_max && count != 0; i++) {
				if (object_slots[i].validator) {
					Object *obj = object_slots[i].object;

					String extra_info;
					if (obj->is_class("Entity")) {
						extra_info = " - Entity path: " + String(node_get_path->call(obj, nullptr, 0, call_error));
					}
					if (obj->is_class("Resource")) {
						extra_info = " - Resource path: " + String(resource_get_path->call(obj, nullptr, 0, call_error));
					}
					if (obj->is_class("RefCounted")) {
						extra_info = " - Reference count: " + itos((static_cast<RefCounted *>(obj))->get_reference_count());
					}

					uint64_t id = uint64_t(i) | (uint64_t(object_slots[i].validator) << OBJECT_REGISTRY_SLOT_MAX_COUNT_BITS) | (object_slots[i].is_ref_counted ? OBJECT_REGISTRY_REFERENCE_BIT : 0);
					ASSERT_IN_DEV_BUILD(id == (uint64_t)obj->get_instance_id()); // We could just use the id from the object, but this check may help catching memory corruption catastrophes.
					print_line("Leaked instance: " + String(obj->get_class()) + ":" + uitos(id) + extra_info);

					count--;
				}
			}
			print_line("Hint: Leaked instances typically happen when nodes are removed from the scene tree (with `remove_child()`) but not freed (with `free()` or `queue_destroy()`).");
		}
	}

	if (object_slots) {
		heap_free(object_slots);
		object_slots = nullptr;
	}
	slot_count = 0;
	slot_max = 0;
	spin_lock.unlock();
}
