/**************************************************************************/
/*  callable_jni.cpp                                                      */

#include "callable_jni.h"

#include "jni_utils.h"

#include "core/error/error_macros.h"
#include "core/object/object.h"

static Callable _generate_callable(JNIEnv *in_env, jlong in_object_id, jstring in_method_name, jobjectArray in_parameters) {
	Object *obj = ObjectRegistry::get_instance(ObjectID(in_object_id));
	RETURN_VALUE_IF_NULL(obj, Callable());

	String str_method = jstring_to_string(in_method_name, in_env);

	int count = in_env->GetArrayLength(in_parameters);

	Variant *args = (Variant *)alloca(sizeof(Variant) * count);
	const Variant **argptrs = (const Variant **)alloca(sizeof(Variant *) * count);

	for (int i = 0; i < count; i++) {
		jobject jobj = in_env->GetObjectArrayElement(in_parameters, i);
		RETURN_VALUE_IF_NULL(jobj, Callable());
		heap_new_in_place(&args[i], Variant(_jobject_to_variant(in_env, jobj)));
		argptrs[i] = &args[i];
		in_env->DeleteLocalRef(jobj);
	}

	Callable ret = Callable(obj, str_method).bindp(argptrs, count);

	// Manually invoke the destructor to decrease the reference counts for the variant arguments.
	for (int i = 0; i < count; i++) {
		args[i].~Variant();
	}

	return ret;
}

extern "C" {
JNIEXPORT jobject JNICALL Java_org_orblitengine_orblit_variant_Callable_nativeCall(JNIEnv *in_env, jclass in_clazz, jlong in_native_callable, jobjectArray in_parameters) {
	const Variant *callable_variant = reinterpret_cast<const Variant *>(in_native_callable);
	RETURN_VALUE_IF_NULL(callable_variant, nullptr);
	if (callable_variant->get_type() != Variant::CALLABLE) {
		return nullptr;
	}

	int count = in_env->GetArrayLength(in_parameters);

	Variant *args = (Variant *)alloca(sizeof(Variant) * count);
	const Variant **argptrs = (const Variant **)alloca(sizeof(Variant *) * count);

	for (int i = 0; i < count; i++) {
		jobject jobj = in_env->GetObjectArrayElement(in_parameters, i);
		RETURN_VALUE_IF_NULL(jobj, nullptr);
		heap_new_in_place(&args[i], Variant(_jobject_to_variant(in_env, jobj)));
		argptrs[i] = &args[i];
		in_env->DeleteLocalRef(jobj);
	}

	Callable callable = *callable_variant;
	jobject ret = nullptr;
	if (callable.is_valid()) {
		Callable::CallError err;
		Variant result;
		callable.callp(argptrs, count, result, err);
		ret = _variant_to_jobject(in_env, result.get_type(), &result);
	}

	// Manually invoke the destructor to decrease the reference counts for the variant arguments.
	for (int i = 0; i < count; i++) {
		args[i].~Variant();
	}

	return ret;
}

JNIEXPORT jobject JNICALL Java_org_orblitengine_orblit_variant_Callable_nativeCallObject(JNIEnv *in_env, jclass in_clazz, jlong in_object_id, jstring in_method_name, jobjectArray in_parameters) {
	Callable callable = _generate_callable(in_env, in_object_id, in_method_name, in_parameters);
	if (callable.is_valid()) {
		Variant result = callable.call();
		return _variant_to_jobject(in_env, result.get_type(), &result);
	} else {
		return nullptr;
	}
}

JNIEXPORT void JNICALL Java_org_orblitengine_orblit_variant_Callable_nativeCallObjectDeferred(JNIEnv *in_env, jclass in_clazz, jlong in_object_id, jstring in_method_name, jobjectArray in_parameters) {
	Callable callable = _generate_callable(in_env, in_object_id, in_method_name, in_parameters);
	if (callable.is_valid()) {
		callable.call_deferred();
	}
}

JNIEXPORT void JNICALL
Java_org_orblitengine_orblit_variant_Callable_releaseNativePointer(JNIEnv *in_env, jclass clazz, jlong in_native_pointer) {
	Variant *variant = reinterpret_cast<Variant *>(in_native_pointer);
	RETURN_IF_NULL(variant);
	heap_delete(variant);
}
}
