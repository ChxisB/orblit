/**************************************************************************/
/*  thread_jandroid.h                                                     */

#pragma once

#include <jni.h>

void init_thread_jandroid(JavaVM *in_jvm, JNIEnv *in_env);

void setup_android_thread();
JNIEnv *get_jni_env();
