/**************************************************************************/
/*  java_io_wrapper.cpp                                                   */

#include "java_io_wrapper.h"

#include "jni_utils.h"
#include "thread_jandroid.h"

#include "core/math/rect2.h"
#include "core/variant/variant.h"

// JNIEnv is only valid within the thread it belongs to, in a multi threading environment
// we can't cache it.
// For OrblitIO we call all access methods from our thread and we thus get a valid JNIEnv
// from get_jni_env().

OrblitIOJavaWrapper::OrblitIOJavaWrapper(JNIEnv *in_env, jobject in_orblit_io_instance) {
	orblit_io_instance = in_env->NewGlobalRef(in_orblit_io_instance);
	if (orblit_io_instance) {
		cls = in_env->GetObjectClass(orblit_io_instance);
		if (cls) {
			cls = (jclass)in_env->NewGlobalRef(cls);
		} else {
			// this is a pretty serious fail.. bail... pointers will stay 0
			return;
		}

		_open_URI = in_env->GetMethodID(cls, "openURI", "(Ljava/lang/String;)I");
		_get_cache_dir = in_env->GetMethodID(cls, "getCacheDir", "()Ljava/lang/String;");
		_get_temp_dir = in_env->GetMethodID(cls, "getTempDir", "()Ljava/lang/String;");
		_get_data_dir = in_env->GetMethodID(cls, "getDataDir", "()Ljava/lang/String;");
		_get_display_cutouts = in_env->GetMethodID(cls, "getDisplayCutouts", "()[I"),
		_get_display_safe_area = in_env->GetMethodID(cls, "getDisplaySafeArea", "()[I"),
		_get_locale = in_env->GetMethodID(cls, "getLocale", "()Ljava/lang/String;");
		_get_model = in_env->GetMethodID(cls, "getModel", "()Ljava/lang/String;");
		_get_screen_DPI = in_env->GetMethodID(cls, "getScreenDPI", "()I");
		_get_scaled_density = in_env->GetMethodID(cls, "getScaledDensity", "()F");
		_get_screen_refresh_rate = in_env->GetMethodID(cls, "getScreenRefreshRate", "(D)D");
		_get_unique_id = in_env->GetMethodID(cls, "getUniqueID", "()Ljava/lang/String;");
		_show_keyboard = in_env->GetMethodID(cls, "showKeyboard", "(Ljava/lang/String;IIII)V");
		_hide_keyboard = in_env->GetMethodID(cls, "hideKeyboard", "()V");
		_has_hardware_keyboard = in_env->GetMethodID(cls, "hasHardwareKeyboard", "()Z");
		_set_screen_orientation = in_env->GetMethodID(cls, "setScreenOrientation", "(I)V");
		_get_screen_orientation = in_env->GetMethodID(cls, "getScreenOrientation", "()I");
		_get_system_dir = in_env->GetMethodID(cls, "getSystemDir", "(IZ)Ljava/lang/String;");
		_get_display_rotation = in_env->GetMethodID(cls, "getDisplayRotation", "()I");
	}
}

OrblitIOJavaWrapper::~OrblitIOJavaWrapper() {
	JNIEnv *env = get_jni_env();
	RETURN_IF_NULL(env);

	env->DeleteGlobalRef(cls);
	env->DeleteGlobalRef(orblit_io_instance);
}

jobject OrblitIOJavaWrapper::get_instance() {
	return orblit_io_instance;
}

Error OrblitIOJavaWrapper::open_uri(const String &in_uri) {
	if (_open_URI) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, ERR_UNAVAILABLE);
		jstring jStr = env->NewStringUTF(in_uri.utf8().get_data());
		Error result = env->CallIntMethod(orblit_io_instance, _open_URI, jStr) ? ERR_CANT_OPEN : OK;
		env->DeleteLocalRef(jStr);
		return result;
	} else {
		return ERR_UNAVAILABLE;
	}
}

String OrblitIOJavaWrapper::get_cache_dir() {
	if (_get_cache_dir) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, String());
		jstring s = (jstring)env->CallObjectMethod(orblit_io_instance, _get_cache_dir);
		return jstring_to_string(s, env);
	} else {
		return String();
	}
}

String OrblitIOJavaWrapper::get_temp_dir() {
	if (_get_temp_dir) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, String());
		jstring s = (jstring)env->CallObjectMethod(orblit_io_instance, _get_temp_dir);
		return jstring_to_string(s, env);
	} else {
		return String();
	}
}

String OrblitIOJavaWrapper::get_user_data_dir(const String &in_user_dir) {
	if (_get_data_dir) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, String());
		jstring s = (jstring)env->CallObjectMethod(orblit_io_instance, _get_data_dir);
		return jstring_to_string(s, env);
	} else {
		return String();
	}
}

String OrblitIOJavaWrapper::get_locale() {
	if (_get_locale) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, String());
		jstring s = (jstring)env->CallObjectMethod(orblit_io_instance, _get_locale);
		return jstring_to_string(s, env);
	} else {
		return String();
	}
}

String OrblitIOJavaWrapper::get_model() {
	if (_get_model) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, String());
		jstring s = (jstring)env->CallObjectMethod(orblit_io_instance, _get_model);
		return jstring_to_string(s, env);
	} else {
		return String();
	}
}

int OrblitIOJavaWrapper::get_screen_dpi() {
	if (_get_screen_DPI) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, 160);
		return env->CallIntMethod(orblit_io_instance, _get_screen_DPI);
	} else {
		return 160;
	}
}

float OrblitIOJavaWrapper::get_scaled_density() {
	if (_get_scaled_density) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, 1.0f);
		return env->CallFloatMethod(orblit_io_instance, _get_scaled_density);
	} else {
		return 1.0f;
	}
}

float OrblitIOJavaWrapper::get_screen_refresh_rate(float fallback) {
	if (_get_screen_refresh_rate) {
		JNIEnv *env = get_jni_env();
		if (env == nullptr) {
			PRINT_ERROR("An error occurred while trying to get screen refresh rate.");
			return fallback;
		}
		return (float)env->CallDoubleMethod(orblit_io_instance, _get_screen_refresh_rate, (double)fallback);
	}
	PRINT_ERROR("An error occurred while trying to get the screen refresh rate.");
	return fallback;
}

TypedArray<Rect2> OrblitIOJavaWrapper::get_display_cutouts() {
	TypedArray<Rect2> result;
	RETURN_VALUE_IF_NULL(_get_display_cutouts, result);
	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, result);
	jintArray returnArray = (jintArray)env->CallObjectMethod(orblit_io_instance, _get_display_cutouts);
	jint arrayLength = env->GetArrayLength(returnArray);
	jint *arrayBody = env->GetIntArrayElements(returnArray, JNI_FALSE);
	int cutouts = arrayLength / 4;
	for (int i = 0; i < cutouts; i++) {
		int x = arrayBody[i * 4];
		int y = arrayBody[i * 4 + 1];
		int width = arrayBody[i * 4 + 2];
		int height = arrayBody[i * 4 + 3];
		Rect2 cutout(x, y, width, height);
		result.append(cutout);
	}
	env->ReleaseIntArrayElements(returnArray, arrayBody, 0);
	return result;
}

Rect2i OrblitIOJavaWrapper::get_display_safe_area() {
	Rect2i result;
	RETURN_VALUE_IF_NULL(_get_display_safe_area, result);
	JNIEnv *env = get_jni_env();
	RETURN_VALUE_IF_NULL(env, result);
	jintArray returnArray = (jintArray)env->CallObjectMethod(orblit_io_instance, _get_display_safe_area);
	RETURN_VALUE_IF(env->GetArrayLength(returnArray) != 4, result);
	jint *arrayBody = env->GetIntArrayElements(returnArray, JNI_FALSE);
	result = Rect2i(arrayBody[0], arrayBody[1], arrayBody[2], arrayBody[3]);
	env->ReleaseIntArrayElements(returnArray, arrayBody, 0);
	return result;
}

String OrblitIOJavaWrapper::get_unique_id() {
	if (_get_unique_id) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, String());
		jstring s = (jstring)env->CallObjectMethod(orblit_io_instance, _get_unique_id);
		return jstring_to_string(s, env);
	} else {
		return String();
	}
}

bool OrblitIOJavaWrapper::has_vk() {
	return (_show_keyboard != nullptr) && (_hide_keyboard != nullptr);
}

bool OrblitIOJavaWrapper::has_hardware_keyboard() {
	if (_has_hardware_keyboard) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return env->CallBooleanMethod(orblit_io_instance, _has_hardware_keyboard);
	} else {
		return false;
	}
}

void OrblitIOJavaWrapper::show_vk(const String &in_existing, int in_type_arg, int in_max_input_length, int in_cursor_start, int in_cursor_end) {
	if (_show_keyboard) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		jstring jStr = env->NewStringUTF(in_existing.utf8().get_data());
		env->CallVoidMethod(orblit_io_instance, _show_keyboard, jStr, in_type_arg, in_max_input_length, in_cursor_start, in_cursor_end);
		env->DeleteLocalRef(jStr);
	}
}

void OrblitIOJavaWrapper::hide_vk() {
	if (_hide_keyboard) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		env->CallVoidMethod(orblit_io_instance, _hide_keyboard);
	}
}

void OrblitIOJavaWrapper::set_screen_orientation(int in_orient) {
	if (_set_screen_orientation) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		env->CallVoidMethod(orblit_io_instance, _set_screen_orientation, in_orient);
	}
}

int OrblitIOJavaWrapper::get_screen_orientation() {
	if (_get_screen_orientation) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, 0);
		return env->CallIntMethod(orblit_io_instance, _get_screen_orientation);
	} else {
		return 0;
	}
}

String OrblitIOJavaWrapper::get_system_dir(int in_dir_arg, bool in_shared_storage) {
	if (_get_system_dir) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, String("."));
		jstring s = (jstring)env->CallObjectMethod(orblit_io_instance, _get_system_dir, in_dir_arg, in_shared_storage);
		return jstring_to_string(s, env);
	} else {
		return String(".");
	}
}

int OrblitIOJavaWrapper::get_display_rotation() {
	if (_get_display_rotation) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, 0);
		return env->CallIntMethod(orblit_io_instance, _get_display_rotation);
	} else {
		return 0;
	}
}

// SafeNumeric because it can be changed from non-main thread and we need to
// ensure the change is immediately visible to other threads.
static SafeNumeric<int> virtual_keyboard_height;

int OrblitIOJavaWrapper::get_vk_height() {
	return virtual_keyboard_height.get();
}

void OrblitIOJavaWrapper::set_vk_height(int in_height_arg) {
	virtual_keyboard_height.set(in_height_arg);
}
