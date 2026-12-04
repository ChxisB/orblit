/**************************************************************************/
/*  java_class_wrapper.h                                                  */

#pragma once

#include "core/object/ref_counted.h"
#include "core/variant/typed_array.h"

#ifdef ANDROID_ENABLED
#include "core/containers/rb_map.h"

#include <android/log.h>
#include <jni.h>
#endif

#ifdef ANDROID_ENABLED
class JavaObject;
#endif

class JavaClass : public RefCounted {
	ORBLIT_CLASS(JavaClass, RefCounted);

#ifdef ANDROID_ENABLED
	enum ArgumentType {
		ARG_TYPE_VOID,
		ARG_TYPE_BOOLEAN,
		ARG_TYPE_BYTE,
		ARG_TYPE_CHAR,
		ARG_TYPE_SHORT,
		ARG_TYPE_INT,
		ARG_TYPE_LONG,
		ARG_TYPE_FLOAT,
		ARG_TYPE_DOUBLE,
		ARG_TYPE_STRING, //special case
		ARG_TYPE_CHARSEQUENCE,
		ARG_TYPE_CALLABLE,
		ARG_TYPE_CLASS,
		ARG_ARRAY_BIT = 1 << 16,
		ARG_NUMBER_CLASS_BIT = 1 << 17,
		ARG_TYPE_MASK = (1 << 16) - 1
	};

	struct MethodInfo {
		bool _public = false;
		bool _static = false;
		bool _constructor = false;
		Vector<uint32_t> param_types;
		Vector<StringName> param_sigs;
		uint32_t return_type = 0;
		jmethodID method = nullptr;
	};

	struct FieldInfo {
		bool _static = false;
		bool _final = false;
		uint32_t field_type = 0;
		StringName field_sig;
		jfieldID field = nullptr;
		Variant constant_value;
	};

	_FORCE_INLINE_ static void _convert_to_variant_type(int in_sig, Variant::Type &out_type_arg, float &likelihood) {
		likelihood = 1.0;
		out_type_arg = Variant::NIL;

		switch (in_sig) {
			case ARG_TYPE_VOID:
				out_type_arg = Variant::NIL;
				break;
			case ARG_TYPE_BOOLEAN | ARG_NUMBER_CLASS_BIT:
			case ARG_TYPE_BOOLEAN:
				out_type_arg = Variant::BOOL;
				break;
			case ARG_TYPE_BYTE | ARG_NUMBER_CLASS_BIT:
			case ARG_TYPE_BYTE:
				out_type_arg = Variant::INT;
				likelihood = 0.1;
				break;
			case ARG_TYPE_CHAR | ARG_NUMBER_CLASS_BIT:
			case ARG_TYPE_CHAR:
				out_type_arg = Variant::INT;
				likelihood = 0.2;
				break;
			case ARG_TYPE_SHORT | ARG_NUMBER_CLASS_BIT:
			case ARG_TYPE_SHORT:
				out_type_arg = Variant::INT;
				likelihood = 0.3;
				break;
			case ARG_TYPE_INT | ARG_NUMBER_CLASS_BIT:
			case ARG_TYPE_INT:
				out_type_arg = Variant::INT;
				likelihood = 1.0;
				break;
			case ARG_TYPE_LONG | ARG_NUMBER_CLASS_BIT:
			case ARG_TYPE_LONG:
				out_type_arg = Variant::INT;
				likelihood = 0.5;
				break;
			case ARG_TYPE_FLOAT | ARG_NUMBER_CLASS_BIT:
			case ARG_TYPE_FLOAT:
				out_type_arg = Variant::FLOAT;
				likelihood = 1.0;
				break;
			case ARG_TYPE_DOUBLE | ARG_NUMBER_CLASS_BIT:
			case ARG_TYPE_DOUBLE:
				out_type_arg = Variant::FLOAT;
				likelihood = 0.5;
				break;
			case ARG_TYPE_STRING:
			case ARG_TYPE_CHARSEQUENCE:
				out_type_arg = Variant::STRING;
				break;
			case ARG_TYPE_CALLABLE:
				out_type_arg = Variant::CALLABLE;
				break;
			case ARG_TYPE_CLASS:
				out_type_arg = Variant::OBJECT;
				break;
			case ARG_ARRAY_BIT | ARG_TYPE_VOID:
				out_type_arg = Variant::NIL;
				break;
			case ARG_ARRAY_BIT | ARG_TYPE_BOOLEAN:
				out_type_arg = Variant::ARRAY;
				break;
			case ARG_ARRAY_BIT | ARG_TYPE_BYTE:
				out_type_arg = Variant::PACKED_BYTE_ARRAY;
				likelihood = 1.0;
				break;
			case ARG_ARRAY_BIT | ARG_TYPE_CHAR:
				out_type_arg = Variant::PACKED_BYTE_ARRAY;
				likelihood = 0.5;
				break;
			case ARG_ARRAY_BIT | ARG_TYPE_SHORT:
				out_type_arg = Variant::PACKED_INT32_ARRAY;
				likelihood = 0.3;
				break;
			case ARG_ARRAY_BIT | ARG_TYPE_INT:
				out_type_arg = Variant::PACKED_INT32_ARRAY;
				likelihood = 1.0;
				break;
			case ARG_ARRAY_BIT | ARG_TYPE_LONG:
				out_type_arg = Variant::PACKED_INT32_ARRAY;
				likelihood = 0.5;
				break;
			case ARG_ARRAY_BIT | ARG_TYPE_FLOAT:
				out_type_arg = Variant::PACKED_FLOAT32_ARRAY;
				likelihood = 1.0;
				break;
			case ARG_ARRAY_BIT | ARG_TYPE_DOUBLE:
				out_type_arg = Variant::PACKED_FLOAT32_ARRAY;
				likelihood = 0.5;
				break;
			case ARG_ARRAY_BIT | ARG_TYPE_STRING:
			case ARG_ARRAY_BIT | ARG_TYPE_CHARSEQUENCE:
				out_type_arg = Variant::PACKED_STRING_ARRAY;
				break;
			case ARG_ARRAY_BIT | ARG_TYPE_CLASS:
			case ARG_ARRAY_BIT | ARG_TYPE_CALLABLE:
				out_type_arg = Variant::ARRAY;
				break;
		}
	}

	_FORCE_INLINE_ static bool _convert_object_to_variant(JNIEnv *env, jobject obj, Variant &var, uint32_t in_sig);
	_FORCE_INLINE_ static bool _convert_variant_to_jvalue(JNIEnv *in_env, const Variant &in_variant, uint32_t in_sig, const StringName &in_strsig, jvalue &out_ret);
	_FORCE_INLINE_ static bool _get_field_value(JNIEnv *in_env, jobject in_instance, jclass in_clazz, const JavaClass::FieldInfo &in_field_info, Variant &out_ret);
	_FORCE_INLINE_ static bool _set_field_value(JNIEnv *in_env, jobject in_instance, jclass in_clazz, const JavaClass::FieldInfo &in_field_info, const Variant &in_property);

	bool _call_method(JavaObject *in_instance, const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg, Variant &ret);

	bool _get_field(jobject in_instance, const StringName &in_name_arg, Variant &out_ret) const;
	bool _set_field(jobject in_instance, const StringName &in_name_arg, const Variant &in_property);

	friend class JavaClassWrapper;
	friend class JavaObject;
	String java_class_name;
	String java_constructor_name;
	HashMap<StringName, List<MethodInfo>> methods;
	HashMap<StringName, FieldInfo> fields;
	jclass _class;
	bool is_interface;
#endif

protected:
	static void register_members();
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	bool _set(const StringName &in_name_arg, const Variant &in_property);

public:
	virtual Variant callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) override;

	String get_java_class_name() const;
	TypedArray<Dictionary> get_java_method_list() const;
	Ref<JavaClass> get_java_parent_class() const;
	bool has_java_method(const StringName &in_method) const;

#ifdef ANDROID_ENABLED
	virtual String _to_string() override;
#endif

	JavaClass();
	~JavaClass();
};

class JavaObject : public RefCounted {
	ORBLIT_CLASS(JavaObject, RefCounted);

#ifdef ANDROID_ENABLED
	Ref<JavaClass> base_class;
	friend class JavaClass;

	jobject instance = nullptr;
#endif

protected:
	static void register_members();
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	bool _set(const StringName &in_name_arg, const Variant &in_property);

public:
	virtual Variant callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) override;

	Ref<JavaClass> get_java_class() const;
	bool has_java_method(const StringName &in_method) const;

#ifdef ANDROID_ENABLED
	virtual String _to_string() override;

	jobject get_instance() { return instance; }

	JavaObject();
	JavaObject(const Ref<JavaClass> &in_base, jobject in_instance);
	~JavaObject();
#endif
};

class JavaClassWrapper : public Object {
	ORBLIT_CLASS(JavaClassWrapper, Object);

#ifdef ANDROID_ENABLED
	RBMap<String, Ref<JavaClass>> class_cache;
	friend class JavaClass;
	jmethodID Class_getConstructors;
	jmethodID Class_getDeclaredMethods;
	jmethodID Class_getDeclaredFields;
	jmethodID Class_getInterfaces;
	jmethodID Class_getName;
	jmethodID Class_getSuperclass;
	jmethodID Class_isInterface;
	jmethodID Constructor_getParameterTypes;
	jmethodID Constructor_getModifiers;
	jmethodID Method_getParameterTypes;
	jmethodID Method_getReturnType;
	jmethodID Method_getModifiers;
	jmethodID Method_getName;
	jmethodID Field_getName;
	jmethodID Field_getModifiers;
	jmethodID Field_get;
	jmethodID Field_getType;
	jmethodID Boolean_booleanValue;
	jmethodID Byte_byteValue;
	jmethodID Character_characterValue;
	jmethodID Short_shortValue;
	jmethodID Integer_integerValue;
	jmethodID Long_longValue;
	jmethodID Float_floatValue;
	jmethodID Double_doubleValue;

	jclass proxy_class;
	jmethodID Proxy_isProxyClass;

	jclass android_runtime_class;
	jmethodID ARP_create_proxy_from_orblit_callable;
	jmethodID ARP_create_proxy_from_orblit_object_id;

	bool _is_proxy_class(JNIEnv *env, jclass in_class);
	bool _get_type_sig(JNIEnv *env, jobject obj, uint32_t &sig, String &strsig);
	bool _wrap_class_components(JNIEnv *in_env, const Ref<JavaClass> &in_java_class, jclass in_class, bool in_allow_non_public_methods_access);
#endif

	Ref<JavaObject> exception;

	Ref<JavaClass> _wrap(const String &in_class, bool in_allow_non_public_methods_access = false);

	static JavaClassWrapper *singleton;

protected:
	static void register_members();

public:
	static JavaClassWrapper *get_singleton() { return singleton; }

	Ref<JavaClass> wrap(const String &in_class) {
		return _wrap(in_class, false);
	}

	Ref<JavaObject> create_sam_callback(const String &in_sam_interface, const Callable &in_callable);
	Ref<JavaObject> create_proxy(const Object *in_object, const PackedStringArray &in_interfaces);

	Ref<JavaObject> get_exception() {
		return exception;
	}

#ifdef ANDROID_ENABLED
	Ref<JavaClass> wrap_jclass(jclass in_class, bool in_allow_non_public_methods_access = false);
#endif
	JavaClassWrapper();
};
