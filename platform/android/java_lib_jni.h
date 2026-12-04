/**************************************************************************/
/*  java_lib_jni.h                                                        */

#pragma once

#include <android/log.h>
#include <jni.h>

// These functions can be called from within JAVA and are the means by which our JAVA implementation calls back into our C++ code.
// See java/src/org/orblitengine/orblit/OrblitLib.java for the JAVA side of this (yes that's why we have the long names)
extern "C" {
JNIEXPORT jboolean JNICALL Java_org_orblitengine_orblit_OrblitLib_initialize(JNIEnv *env, jclass clazz, jobject in_orblit_native_bridge, jobject in_asset_manager, jobject in_orblit_io, jobject in_net_utils, jobject in_directory_access_handler, jobject in_file_access_handler, jboolean in_use_apk_expansion);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_ondestroy(JNIEnv *env, jclass clazz);
JNIEXPORT jboolean JNICALL Java_org_orblitengine_orblit_OrblitLib_setup(JNIEnv *env, jclass clazz, jobjectArray in_cmdline, jobject in_orblit_tts);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_resize(JNIEnv *env, jclass clazz, jobject in_surface, jint in_width_arg, jint in_height_arg);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_newcontext(JNIEnv *env, jclass clazz, jobject in_surface);
JNIEXPORT jboolean JNICALL Java_org_orblitengine_orblit_OrblitLib_step(JNIEnv *env, jclass clazz);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_ttsCallback(JNIEnv *env, jclass clazz, jint event, jlong id, jint pos);
JNIEXPORT jboolean JNICALL Java_org_orblitengine_orblit_OrblitLib_createAccessKitAdapter(JNIEnv *env, jclass clazz, jlong in_window_id);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_freeAccessKitAdapter(JNIEnv *env, jclass clazz, jlong in_window_id);
JNIEXPORT jobject JNICALL Java_org_orblitengine_orblit_OrblitLib_createAccessibilityNodeInfo(JNIEnv *env, jclass clazz, jlong in_window_id, jobject in_host, jint in_virtual_view_id);
JNIEXPORT jobject JNICALL Java_org_orblitengine_orblit_OrblitLib_findAccessibilityFocus(JNIEnv *env, jclass clazz, jlong in_window_id, jobject in_host, jint in_focus_type);
JNIEXPORT jboolean JNICALL Java_org_orblitengine_orblit_OrblitLib_performAccessibilityAction(JNIEnv *env, jclass clazz, jlong in_window_id, jobject in_host, jint in_virtual_view_id, jint in_action_arg, jobject in_arguments);
JNIEXPORT jboolean JNICALL Java_org_orblitengine_orblit_OrblitLib_onAccessibilityHoverEvent(JNIEnv *env, jclass clazz, jlong in_window_id, jobject in_host, jint in_action_arg, jfloat in_x_arg, jfloat in_y_arg);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_back(JNIEnv *env, jclass clazz);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_dispatchMouseEvent(JNIEnv *env, jclass clazz, jint in_event_type, jint in_button_mask, jfloat in_x_arg, jfloat in_y_arg, jfloat in_delta_x, jfloat in_delta_y, jboolean in_double_click, jboolean in_source_mouse_relative, jfloat in_pressure, jfloat in_tilt_x, jfloat in_tilt_y, jboolean in_emulated);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_dispatchTouchEvent(JNIEnv *env, jclass clazz, jint ev, jint pointer, jint pointer_count, jfloatArray positions, jboolean in_double_tap, jboolean in_long_press);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_magnify(JNIEnv *env, jclass clazz, jfloat in_x_arg, jfloat in_y_arg, jfloat in_factor);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_pan(JNIEnv *env, jclass clazz, jfloat in_x_arg, jfloat in_y_arg, jfloat in_delta_x, jfloat in_delta_y);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_key(JNIEnv *env, jclass clazz, jint in_physical_keycode, jint in_unicode, jint in_key_label, jboolean in_pressed, jboolean in_echo);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_joybutton(JNIEnv *env, jclass clazz, jint in_device_arg, jint in_button, jboolean in_pressed);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_joyaxis(JNIEnv *env, jclass clazz, jint in_device_arg, jint in_axis, jfloat in_value);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_joyhat(JNIEnv *env, jclass clazz, jint in_device_arg, jint in_hat_x, jint in_hat_y);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_joyconnectionchanged(JNIEnv *env, jclass clazz, jint in_device_arg, jboolean in_connected, jstring in_name_arg);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_accelerometer(JNIEnv *env, jclass clazz, jfloat x, jfloat y, jfloat z);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_gravity(JNIEnv *env, jclass clazz, jfloat x, jfloat y, jfloat z);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_magnetometer(JNIEnv *env, jclass clazz, jfloat x, jfloat y, jfloat z);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_gyroscope(JNIEnv *env, jclass clazz, jfloat x, jfloat y, jfloat z);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_deviceOrientation(JNIEnv *env, jclass clazz, jfloat x, jfloat y, jfloat z, jfloat w);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_focusin(JNIEnv *env, jclass clazz);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_focusout(JNIEnv *env, jclass clazz);
JNIEXPORT jstring JNICALL Java_org_orblitengine_orblit_OrblitLib_getGlobal(JNIEnv *env, jclass clazz, jstring path);
JNIEXPORT jobjectArray JNICALL Java_org_orblitengine_orblit_OrblitLib_getRendererInfo(JNIEnv *env, jclass clazz, jboolean in_vulkan_requirements_met);
JNIEXPORT jstring JNICALL Java_org_orblitengine_orblit_OrblitLib_getEditorSetting(JNIEnv *env, jclass clazz, jstring in_setting_key);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_setEditorSetting(JNIEnv *env, jclass clazz, jstring in_key, jobject in_data_arg);
JNIEXPORT jobject JNICALL Java_org_orblitengine_orblit_OrblitLib_getEditorProjectMetadata(JNIEnv *env, jclass clazz, jstring in_section, jstring in_key, jobject in_default_value);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_setEditorProjectMetadata(JNIEnv *env, jclass clazz, jstring in_section, jstring in_key, jobject in_data_arg);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_setVirtualKeyboardHeight(JNIEnv *env, jclass clazz, jint in_height_arg);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_requestPermissionResult(JNIEnv *env, jclass clazz, jstring in_permission, jboolean in_result);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_onNightModeChanged(JNIEnv *env, jclass clazz);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_hardwareKeyboardConnected(JNIEnv *env, jclass clazz, jboolean in_connected);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_filePickerCallback(JNIEnv *env, jclass clazz, jboolean in_ok_arg, jobjectArray in_selected_paths);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_onRendererResumed(JNIEnv *env, jclass clazz);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_onRendererPaused(JNIEnv *env, jclass clazz);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_onOrientationChange(JNIEnv *env, jclass clazz, jint in_orientation);
JNIEXPORT jboolean JNICALL Java_org_orblitengine_orblit_OrblitLib_shouldDispatchInputToRenderThread(JNIEnv *env, jclass clazz);
JNIEXPORT jstring JNICALL Java_org_orblitengine_orblit_OrblitLib_getProjectResourceDir(JNIEnv *env, jclass clazz);
JNIEXPORT jboolean JNICALL Java_org_orblitengine_orblit_OrblitLib_isEditorHint(JNIEnv *env, jclass clazz);
JNIEXPORT jboolean JNICALL Java_org_orblitengine_orblit_OrblitLib_isProjectManagerHint(JNIEnv *env, jclass clazz);
JNIEXPORT jboolean JNICALL Java_org_orblitengine_orblit_OrblitLib_hasFeature(JNIEnv *env, jclass clazz, jstring in_feature);
JNIEXPORT void JNICALL Java_org_orblitengine_orblit_OrblitLib_onPictureInPictureModeChanged(JNIEnv *env, jclass clazz, jboolean in_is_in_picture_in_picture_mode);
}
