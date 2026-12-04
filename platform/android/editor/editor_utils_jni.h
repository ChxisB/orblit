/**************************************************************************/
/*  editor_utils_jni.h                                                    */

#pragma once

#include <jni.h>

extern "C" {
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_EditorUtils_runScene(JNIEnv *in_env, jclass, jstring in_scene_arg, jobjectArray in_scene_args);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_editor_utils_EditorUtils_orientationChanged(JNIEnv *in_env, jclass, jboolean in_portrait);
}
