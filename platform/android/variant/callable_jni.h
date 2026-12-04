/**************************************************************************/
/*  callable_jni.h                                                        */

#pragma once

#include <jni.h>

extern "C" {
JNIEXPORT jobject JNICALL Java_org_orblitengine_orblit_variant_Callable_nativeCall(JNIEnv *in_env, jclass in_clazz, jlong in_native_callable, jobjectArray in_parameters);
JNIEXPORT jobject JNICALL Java_org_orblitengine_orblit_variant_Callable_nativeCallObject(JNIEnv *in_env, jclass in_clazz, jlong in_object_id, jstring in_method_name, jobjectArray in_parameters);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_variant_Callable_nativeCallObjectDeferred(JNIEnv *in_env, jclass in_clazz, jlong in_object_id, jstring in_method_name, jobjectArray in_parameters);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_variant_Callable_releaseNativePointer(JNIEnv *in_env, jclass clazz, jlong in_native_pointer);
}
