/**************************************************************************/
/*  jni_singleton.h                                                       */

#pragma once

#include "java_class_wrapper.h"

#include "core/containers/rb_map.h"
#include "core/variant/variant.h"

class JNISingleton : public Object {
	ORBLIT_CLASS(JNISingleton, Object);

	struct MethodData {
		Variant::Type ret_type;
		Vector<Variant::Type> argtypes;
	};

	RBMap<StringName, MethodData> method_map;
	Ref<JavaObject> wrapped_object;

protected:
	static void register_members();
	bool _get(const StringName &in_name_arg, Variant &out_property) const;

public:
	virtual Variant callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) override;

	Ref<JavaObject> get_wrapped_object() const {
		return wrapped_object;
	}

	bool has_java_method(const StringName &in_method) const {
		return method_map.has(in_method);
	}

	void add_method(const StringName &in_name_arg, const Vector<Variant::Type> &in_args, Variant::Type in_ret_type);

	void add_signal(const StringName &in_name_arg, const Vector<Variant::Type> &in_args);

	JNISingleton() {}

	JNISingleton(const Ref<JavaObject> &in_wrapped_object) {
		wrapped_object = in_wrapped_object;
	}

	~JNISingleton() {
		method_map.clear();
		wrapped_object.unref();
	}
};
