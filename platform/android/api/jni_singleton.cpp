/**************************************************************************/
/*  jni_singleton.cpp                                                     */

#include "jni_singleton.h"

#include "core/object/class_registry.h"

void JNISingleton::register_members() {
	ClassRegistry::bind_method(D_METHOD("has_java_method", "method"), &JNISingleton::has_java_method);
}

bool JNISingleton::_get(const StringName &in_name_arg, Variant &out_property) const {
	if (has_signal(in_name_arg)) {
		out_property = Signal(this, in_name_arg);
		return true;
	}

	return false;
}

Variant JNISingleton::callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	// Orblit methods take precedence.
	Variant ret = Object::callp(in_method, in_args, in_argcount, out_error_arg);
	if (out_error_arg.error == Callable::CallError::CALL_OK) {
		return ret;
	}

	// Check the method we're looking for is in the JNISingleton map.
	// This is done because JNISingletons register methods differently than wrapped JavaClass / JavaObject to allow
	// for access to private methods annotated with the @UsedByOrblit annotation.
	// In the future, we should remove access to private methods and require that JNISingletons' methods exposed to
	// scripts be all public, similarly to what we do for wrapped JavaClass / JavaObject methods. Doing so will
	// also allow dropping and deprecating the @UsedByOrblit annotation.
	RBMap<StringName, MethodData>::Element *E = method_map.find(in_method);
	if (E) {
		if (wrapped_object.is_valid()) {
			return wrapped_object->callp(in_method, in_args, in_argcount, out_error_arg);
		} else {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL;
		}
	}
	return Variant();
}

void JNISingleton::add_method(const StringName &in_name_arg, const Vector<Variant::Type> &in_args, Variant::Type in_ret_type) {
	MethodData md;
	md.argtypes = in_args;
	md.ret_type = in_ret_type;
	method_map[in_name_arg] = md;
}

void JNISingleton::add_signal(const StringName &in_name_arg, const Vector<Variant::Type> &in_args) {
	MethodInfo mi;
	mi.name = in_name_arg;
	for (int i = 0; i < in_args.size(); i++) {
		mi.arguments.push_back(PropertyInfo(in_args[i], "arg" + itos(i + 1)));
	}
	add_user_signal(mi);
}
