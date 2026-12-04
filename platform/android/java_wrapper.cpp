/**************************************************************************/
/*  java_wrapper.cpp                                                      */

#include "java_wrapper.h"

#include "jni_utils.h"

// JNIEnv is only valid within the thread it belongs to, in a multi threading environment
// we can't cache it.
// For Orblit we call most access methods from our thread and we thus get a valid JNIEnv
// from get_jni_env(). For one or two we expect to pass the environment

// TODO we could probably create a base class for this...

OrblitJavaWrapper::OrblitJavaWrapper(JNIEnv *in_env, jobject in_orblit_native_bridge) {
	orblit_native_bridge = in_env->NewGlobalRef(in_orblit_native_bridge);

	// get info about our Orblit class so we can get pointers and stuff...
	orblit_native_bridge_class = jni_find_class(in_env, "org/orblitengine/orblit/nativeapi/OrblitNativeBridge");
	if (orblit_native_bridge_class) {
		orblit_native_bridge_class = (jclass)in_env->NewGlobalRef(orblit_native_bridge_class);
	} else {
		// this is a pretty serious fail.. bail... pointers will stay 0
		return;
	}

	// get some Orblit method pointers...
	_restart = in_env->GetMethodID(orblit_native_bridge_class, "restart", "()V");
	_finish = in_env->GetMethodID(orblit_native_bridge_class, "forceQuit", "(I)Z");
	_set_keep_screen_on = in_env->GetMethodID(orblit_native_bridge_class, "setKeepScreenOn", "(Z)V");
	_alert = in_env->GetMethodID(orblit_native_bridge_class, "alert", "(Ljava/lang/String;Ljava/lang/String;)V");
	_is_dark_mode_supported = in_env->GetMethodID(orblit_native_bridge_class, "isDarkModeSupported", "()Z");
	_is_dark_mode = in_env->GetMethodID(orblit_native_bridge_class, "isDarkMode", "()Z");
	_get_accent_color = in_env->GetMethodID(orblit_native_bridge_class, "getAccentColor", "()I");
	_get_base_color = in_env->GetMethodID(orblit_native_bridge_class, "getBaseColor", "()I");
	_get_clipboard = in_env->GetMethodID(orblit_native_bridge_class, "getClipboard", "()Ljava/lang/String;");
	_set_clipboard = in_env->GetMethodID(orblit_native_bridge_class, "setClipboard", "(Ljava/lang/String;)V");
	_has_clipboard = in_env->GetMethodID(orblit_native_bridge_class, "hasClipboard", "()Z");
	_show_dialog = in_env->GetMethodID(orblit_native_bridge_class, "showDialog", "(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;)V");
	_show_input_dialog = in_env->GetMethodID(orblit_native_bridge_class, "showInputDialog", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
	_show_file_picker = in_env->GetMethodID(orblit_native_bridge_class, "showFilePicker", "(Ljava/lang/String;Ljava/lang/String;I[Ljava/lang/String;)V");
	_request_permission = in_env->GetMethodID(orblit_native_bridge_class, "requestPermission", "(Ljava/lang/String;)Z");
	_request_permissions = in_env->GetMethodID(orblit_native_bridge_class, "requestPermissions", "()Z");
	_get_granted_permissions = in_env->GetMethodID(orblit_native_bridge_class, "getGrantedPermissions", "()[Ljava/lang/String;");
	_get_ca_certificates = in_env->GetMethodID(orblit_native_bridge_class, "getCACertificates", "()Ljava/lang/String;");
	_init_input_devices = in_env->GetMethodID(orblit_native_bridge_class, "initInputDevices", "()V");
	_vibrate = in_env->GetMethodID(orblit_native_bridge_class, "vibrate", "(II)V");
	_get_input_fallback_mapping = in_env->GetMethodID(orblit_native_bridge_class, "getInputFallbackMapping", "()Ljava/lang/String;");
	_on_orblit_setup_completed = in_env->GetMethodID(orblit_native_bridge_class, "onOrblitSetupCompleted", "()V");
	_on_orblit_main_loop_started = in_env->GetMethodID(orblit_native_bridge_class, "onOrblitMainLoopStarted", "()V");
	_on_orblit_terminating = in_env->GetMethodID(orblit_native_bridge_class, "onOrblitTerminating", "()V");
	_create_new_instance = in_env->GetMethodID(orblit_native_bridge_class, "createNewOrblitInstance", "([Ljava/lang/String;)I");
	_get_render_view = in_env->GetMethodID(orblit_native_bridge_class, "getRenderView", "()Lorg/orblitengine/orblit/OrblitRenderView;");
	_begin_benchmark_measure = in_env->GetMethodID(orblit_native_bridge_class, "nativeBeginBenchmarkMeasure", "(Ljava/lang/String;Ljava/lang/String;)V");
	_end_benchmark_measure = in_env->GetMethodID(orblit_native_bridge_class, "nativeEndBenchmarkMeasure", "(Ljava/lang/String;Ljava/lang/String;)V");
	_dump_benchmark = in_env->GetMethodID(orblit_native_bridge_class, "nativeDumpBenchmark", "(Ljava/lang/String;)V");
	_get_native_extension_list_config_file = in_env->GetMethodID(orblit_native_bridge_class, "getNativeExtensionConfigFiles", "()[Ljava/lang/String;");
	_check_internal_feature_support = in_env->GetMethodID(orblit_native_bridge_class, "checkInternalFeatureSupport", "(Ljava/lang/String;)Z");
	_sign_apk = in_env->GetMethodID(orblit_native_bridge_class, "nativeSignApk", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)I");
	_verify_apk = in_env->GetMethodID(orblit_native_bridge_class, "nativeVerifyApk", "(Ljava/lang/String;)I");
	_enable_immersive_mode = in_env->GetMethodID(orblit_native_bridge_class, "nativeEnableImmersiveMode", "(Z)V");
	_is_in_immersive_mode = in_env->GetMethodID(orblit_native_bridge_class, "isInImmersiveMode", "()Z");
	_set_window_color = in_env->GetMethodID(orblit_native_bridge_class, "setWindowColor", "(Ljava/lang/String;)V");
	_on_editor_workspace_selected = in_env->GetMethodID(orblit_native_bridge_class, "nativeOnEditorWorkspaceSelected", "(Ljava/lang/String;)V");
	_on_distraction_free_mode_changed = in_env->GetMethodID(orblit_native_bridge_class, "nativeOnDistractionFreeModeChanged", "(Z)V");
	_show_editor_game_dock = in_env->GetMethodID(orblit_native_bridge_class, "nativeShowEditorGameDock", "()V");
	_get_activity = in_env->GetMethodID(orblit_native_bridge_class, "getActivity", "()Landroid/app/Activity;");
	_build_env_connect = in_env->GetMethodID(orblit_native_bridge_class, "nativeBuildEnvConnect", "(Lorg/orblitengine/orblit/variant/Callable;)Z");
	_build_env_disconnect = in_env->GetMethodID(orblit_native_bridge_class, "nativeBuildEnvDisconnect", "()V");
	_build_env_execute = in_env->GetMethodID(orblit_native_bridge_class, "nativeBuildEnvExecute", "(Ljava/lang/String;[Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lorg/orblitengine/orblit/variant/Callable;Lorg/orblitengine/orblit/variant/Callable;)I");
	_build_env_cancel = in_env->GetMethodID(orblit_native_bridge_class, "nativeBuildEnvCancel", "(I)V");
	_build_env_clean_project = in_env->GetMethodID(orblit_native_bridge_class, "nativeBuildEnvCleanProject", "(Ljava/lang/String;Ljava/lang/String;Lorg/orblitengine/orblit/variant/Callable;)V");
	_is_screen_reader_active = in_env->GetMethodID(orblit_native_bridge_class, "isScreenReaderActive", "()Z");
	_is_high_contrast_active = in_env->GetMethodID(orblit_native_bridge_class, "isHighContrastActive", "()Z");
	_is_animation_disabled = in_env->GetMethodID(orblit_native_bridge_class, "isAnimationDisabled", "()Z");

	// PiP mode method ids.
	_is_pip_mode_supported = in_env->GetMethodID(orblit_native_bridge_class, "nativeIsPiPModeSupported", "()Z");
	_is_in_pip_mode = in_env->GetMethodID(orblit_native_bridge_class, "nativeIsInPiPMode", "()Z");
	_enter_pip_mode = in_env->GetMethodID(orblit_native_bridge_class, "nativeEnterPiPMode", "()V");
	_set_pip_mode_aspect_ratio = in_env->GetMethodID(orblit_native_bridge_class, "nativeSetPiPModeAspectRatio", "(II)V");
	_set_auto_enter_pip_mode_on_background = in_env->GetMethodID(orblit_native_bridge_class, "nativeSetAutoEnterPiPModeOnBackground", "(Z)V");
}

OrblitJavaWrapper::~OrblitJavaWrapper() {
	if (orblit_view) {
		delete orblit_view;
	}

	JNIEnv *env = get_jni_env();
	RETURN_IF_NULL(env);
	env->DeleteGlobalRef(orblit_native_bridge);
	env->DeleteGlobalRef(orblit_native_bridge_class);
}

jobject OrblitJavaWrapper::get_activity() {
	if (_get_activity) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, nullptr);
		jobject activity = env->CallObjectMethod(orblit_native_bridge, _get_activity);
		return activity;
	}
	return nullptr;
}

OrblitJavaViewWrapper *OrblitJavaWrapper::get_orblit_view() {
	if (orblit_view != nullptr) {
		return orblit_view;
	}
	if (_get_render_view) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, nullptr);
		jobject orblit_render_view = env->CallObjectMethod(orblit_native_bridge, _get_render_view);
		if (!env->IsSameObject(orblit_render_view, nullptr)) {
			orblit_view = new OrblitJavaViewWrapper(orblit_render_view);
		}
	}
	return orblit_view;
}

void OrblitJavaWrapper::on_orblit_setup_completed(JNIEnv *in_env) {
	if (_on_orblit_setup_completed) {
		if (in_env == nullptr) {
			in_env = get_jni_env();
		}
		in_env->CallVoidMethod(orblit_native_bridge, _on_orblit_setup_completed);
	}
}

void OrblitJavaWrapper::on_orblit_main_loop_started(JNIEnv *in_env) {
	if (_on_orblit_main_loop_started) {
		if (in_env == nullptr) {
			in_env = get_jni_env();
		}
		RETURN_IF_NULL(in_env);
		in_env->CallVoidMethod(orblit_native_bridge, _on_orblit_main_loop_started);
	}
}

void OrblitJavaWrapper::on_orblit_terminating(JNIEnv *in_env) {
	if (_on_orblit_terminating) {
		if (in_env == nullptr) {
			in_env = get_jni_env();
		}
		RETURN_IF_NULL(in_env);
		in_env->CallVoidMethod(orblit_native_bridge, _on_orblit_terminating);
	}
}

void OrblitJavaWrapper::restart(JNIEnv *in_env) {
	if (_restart) {
		if (in_env == nullptr) {
			in_env = get_jni_env();
		}
		RETURN_IF_NULL(in_env);
		in_env->CallVoidMethod(orblit_native_bridge, _restart);
	}
}

bool OrblitJavaWrapper::force_quit(JNIEnv *in_env, int in_instance_id) {
	if (_finish) {
		if (in_env == nullptr) {
			in_env = get_jni_env();
		}
		RETURN_VALUE_IF_NULL(in_env, false);
		return in_env->CallBooleanMethod(orblit_native_bridge, _finish, in_instance_id);
	}
	return false;
}

void OrblitJavaWrapper::set_keep_screen_on(bool in_enabled) {
	if (_set_keep_screen_on) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		env->CallVoidMethod(orblit_native_bridge, _set_keep_screen_on, in_enabled);
	}
}

void OrblitJavaWrapper::alert(const String &in_message, const String &in_title) {
	if (_alert) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		jstring jStrMessage = env->NewStringUTF(in_message.utf8().get_data());
		jstring jStrTitle = env->NewStringUTF(in_title.utf8().get_data());
		env->CallVoidMethod(orblit_native_bridge, _alert, jStrMessage, jStrTitle);
		env->DeleteLocalRef(jStrMessage);
		env->DeleteLocalRef(jStrTitle);
	}
}

bool OrblitJavaWrapper::is_dark_mode_supported() {
	if (_is_dark_mode_supported) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return env->CallBooleanMethod(orblit_native_bridge, _is_dark_mode_supported);
	} else {
		return false;
	}
}

bool OrblitJavaWrapper::is_dark_mode() {
	if (_is_dark_mode) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return env->CallBooleanMethod(orblit_native_bridge, _is_dark_mode);
	} else {
		return false;
	}
}

// Convert ARGB to RGBA.
static Color _argb_to_rgba(int in_color) {
	int alpha = (in_color >> 24) & 0xFF;
	int red = (in_color >> 16) & 0xFF;
	int green = (in_color >> 8) & 0xFF;
	int blue = in_color & 0xFF;
	return Color(red / 255.0f, green / 255.0f, blue / 255.0f, alpha / 255.0f);
}

Color OrblitJavaWrapper::get_accent_color() {
	if (_get_accent_color) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, Color(0, 0, 0, 0));
		int accent_color = env->CallIntMethod(orblit_native_bridge, _get_accent_color);
		return _argb_to_rgba(accent_color);
	} else {
		return Color(0, 0, 0, 0);
	}
}

Color OrblitJavaWrapper::get_base_color() {
	if (_get_base_color) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, Color(0, 0, 0, 0));
		int base_color = env->CallIntMethod(orblit_native_bridge, _get_base_color);
		return _argb_to_rgba(base_color);
	} else {
		return Color(0, 0, 0, 0);
	}
}

bool OrblitJavaWrapper::has_get_clipboard() {
	return _get_clipboard != nullptr;
}

String OrblitJavaWrapper::get_clipboard() {
	String clipboard;
	if (_get_clipboard) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, String());
		jstring s = (jstring)env->CallObjectMethod(orblit_native_bridge, _get_clipboard);
		clipboard = jstring_to_string(s, env);
		env->DeleteLocalRef(s);
	}
	return clipboard;
}

String OrblitJavaWrapper::get_input_fallback_mapping() {
	String input_fallback_mapping;
	if (_get_input_fallback_mapping) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, String());
		jstring fallback_mapping = (jstring)env->CallObjectMethod(orblit_native_bridge, _get_input_fallback_mapping);
		input_fallback_mapping = jstring_to_string(fallback_mapping, env);
		env->DeleteLocalRef(fallback_mapping);
	}
	return input_fallback_mapping;
}

bool OrblitJavaWrapper::has_set_clipboard() {
	return _set_clipboard != nullptr;
}

void OrblitJavaWrapper::set_clipboard(const String &in_text) {
	if (_set_clipboard) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		jstring jStr = env->NewStringUTF(in_text.utf8().get_data());
		env->CallVoidMethod(orblit_native_bridge, _set_clipboard, jStr);
		env->DeleteLocalRef(jStr);
	}
}

bool OrblitJavaWrapper::has_has_clipboard() {
	return _has_clipboard != nullptr;
}

bool OrblitJavaWrapper::has_clipboard() {
	if (_has_clipboard) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return env->CallBooleanMethod(orblit_native_bridge, _has_clipboard);
	} else {
		return false;
	}
}

Error OrblitJavaWrapper::show_dialog(const String &in_title, const String &in_description, const Vector<String> &in_buttons) {
	if (_show_input_dialog) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, ERR_UNCONFIGURED);
		jstring j_title = env->NewStringUTF(in_title.utf8().get_data());
		jstring j_description = env->NewStringUTF(in_description.utf8().get_data());
		jobjectArray j_buttons = env->NewObjectArray(in_buttons.size(), jni_find_class(env, "java/lang/String"), nullptr);
		for (int i = 0; i < in_buttons.size(); ++i) {
			jstring j_button = env->NewStringUTF(in_buttons[i].utf8().get_data());
			env->SetObjectArrayElement(j_buttons, i, j_button);
			env->DeleteLocalRef(j_button);
		}
		env->CallVoidMethod(orblit_native_bridge, _show_dialog, j_title, j_description, j_buttons);
		env->DeleteLocalRef(j_title);
		env->DeleteLocalRef(j_description);
		env->DeleteLocalRef(j_buttons);
		return OK;
	} else {
		return ERR_UNCONFIGURED;
	}
}

Error OrblitJavaWrapper::show_input_dialog(const String &in_title, const String &in_message, const String &in_existing_text) {
	if (_show_input_dialog) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, ERR_UNCONFIGURED);
		jstring jStrTitle = env->NewStringUTF(in_title.utf8().get_data());
		jstring jStrMessage = env->NewStringUTF(in_message.utf8().get_data());
		jstring jStrExistingText = env->NewStringUTF(in_existing_text.utf8().get_data());
		env->CallVoidMethod(orblit_native_bridge, _show_input_dialog, jStrTitle, jStrMessage, jStrExistingText);
		env->DeleteLocalRef(jStrTitle);
		env->DeleteLocalRef(jStrMessage);
		env->DeleteLocalRef(jStrExistingText);
		return OK;
	} else {
		return ERR_UNCONFIGURED;
	}
}

Error OrblitJavaWrapper::show_file_picker(const String &in_current_directory, const String &in_filename, int in_mode, const Vector<String> &in_filters) {
	if (_show_file_picker) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, ERR_UNCONFIGURED);
		jstring j_current_directory = env->NewStringUTF(in_current_directory.utf8().get_data());
		jstring j_filename = env->NewStringUTF(in_filename.utf8().get_data());
		jint j_mode = in_mode;
		Vector<String> filters;
		for (const String &E : in_filters) {
			filters.append_array(E.get_slicec(';', 0).split(",")); // Add extensions.
			filters.append_array(E.get_slicec(';', 2).split(",")); // Add MIME types.
		}
		jobjectArray j_filters = env->NewObjectArray(filters.size(), jni_find_class(env, "java/lang/String"), nullptr);
		for (int i = 0; i < filters.size(); ++i) {
			jstring j_filter = env->NewStringUTF(filters[i].utf8().get_data());
			env->SetObjectArrayElement(j_filters, i, j_filter);
			env->DeleteLocalRef(j_filter);
		}
		env->CallVoidMethod(orblit_native_bridge, _show_file_picker, j_current_directory, j_filename, j_mode, j_filters);
		env->DeleteLocalRef(j_current_directory);
		env->DeleteLocalRef(j_filename);
		env->DeleteLocalRef(j_filters);
		return OK;
	} else {
		return ERR_UNCONFIGURED;
	}
}

bool OrblitJavaWrapper::request_permission(const String &in_name_arg) {
	if (_request_permission) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		jstring jStrName = env->NewStringUTF(in_name_arg.utf8().get_data());
		bool result = env->CallBooleanMethod(orblit_native_bridge, _request_permission, jStrName);
		env->DeleteLocalRef(jStrName);
		return result;
	} else {
		return false;
	}
}

bool OrblitJavaWrapper::request_permissions() {
	if (_request_permissions) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return env->CallBooleanMethod(orblit_native_bridge, _request_permissions);
	} else {
		return false;
	}
}

Vector<String> OrblitJavaWrapper::get_granted_permissions() const {
	Vector<String> permissions_list;
	if (_get_granted_permissions) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, permissions_list);
		jobject permissions_object = env->CallObjectMethod(orblit_native_bridge, _get_granted_permissions);
		jobjectArray *arr = reinterpret_cast<jobjectArray *>(&permissions_object);

		jsize len = env->GetArrayLength(*arr);
		for (int i = 0; i < len; i++) {
			jstring jstr = (jstring)env->GetObjectArrayElement(*arr, i);
			String str = jstring_to_string(jstr, env);
			permissions_list.push_back(str);
			env->DeleteLocalRef(jstr);
		}
	}
	return permissions_list;
}

Vector<String> OrblitJavaWrapper::get_native_extension_list_config_file() const {
	Vector<String> config_file_list;
	if (_get_native_extension_list_config_file) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, config_file_list);
		jobject config_file_list_object = env->CallObjectMethod(orblit_native_bridge, _get_native_extension_list_config_file);
		jobjectArray *arr = reinterpret_cast<jobjectArray *>(&config_file_list_object);

		jsize len = env->GetArrayLength(*arr);
		for (int i = 0; i < len; i++) {
			jstring j_config_file = (jstring)env->GetObjectArrayElement(*arr, i);
			String config_file = jstring_to_string(j_config_file, env);
			config_file_list.push_back(config_file);
			env->DeleteLocalRef(j_config_file);
		}
	}
	return config_file_list;
}

String OrblitJavaWrapper::get_ca_certificates() const {
	String ca_certificates;
	if (_get_ca_certificates) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, String());
		jstring s = (jstring)env->CallObjectMethod(orblit_native_bridge, _get_ca_certificates);
		ca_certificates = jstring_to_string(s, env);
		env->DeleteLocalRef(s);
	}
	return ca_certificates;
}

void OrblitJavaWrapper::init_input_devices() {
	if (_init_input_devices) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		env->CallVoidMethod(orblit_native_bridge, _init_input_devices);
	}
}

void OrblitJavaWrapper::vibrate(int in_duration_ms, float in_amplitude) {
	if (_vibrate) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);

		int j_amplitude = -1.0;

		if (in_amplitude != -1.0) {
			j_amplitude = CLAMP(int(in_amplitude * 255), 1, 255);
		}

		env->CallVoidMethod(orblit_native_bridge, _vibrate, in_duration_ms, j_amplitude);
	}
}

int OrblitJavaWrapper::create_new_instance(const List<String> &args) {
	if (_create_new_instance) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, 0);
		jobjectArray jargs = env->NewObjectArray(args.size(), jni_find_class(env, "java/lang/String"), env->NewStringUTF(""));
		int i = 0;
		for (List<String>::ConstIterator itr = args.begin(); itr != args.end(); ++itr, ++i) {
			jstring j_arg = env->NewStringUTF(itr->utf8().get_data());
			env->SetObjectArrayElement(jargs, i, j_arg);
			env->DeleteLocalRef(j_arg);
		}
		return env->CallIntMethod(orblit_native_bridge, _create_new_instance, jargs);
	} else {
		return 0;
	}
}

void OrblitJavaWrapper::begin_benchmark_measure(const String &in_context_arg, const String &in_label) {
	if (_begin_benchmark_measure) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		jstring j_context = env->NewStringUTF(in_context_arg.utf8().get_data());
		jstring j_label = env->NewStringUTF(in_label.utf8().get_data());
		env->CallVoidMethod(orblit_native_bridge, _begin_benchmark_measure, j_context, j_label);
		env->DeleteLocalRef(j_context);
		env->DeleteLocalRef(j_label);
	}
}

void OrblitJavaWrapper::end_benchmark_measure(const String &in_context_arg, const String &in_label) {
	if (_end_benchmark_measure) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		jstring j_context = env->NewStringUTF(in_context_arg.utf8().get_data());
		jstring j_label = env->NewStringUTF(in_label.utf8().get_data());
		env->CallVoidMethod(orblit_native_bridge, _end_benchmark_measure, j_context, j_label);
		env->DeleteLocalRef(j_context);
		env->DeleteLocalRef(j_label);
	}
}

void OrblitJavaWrapper::dump_benchmark(const String &benchmark_file) {
	if (_dump_benchmark) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		jstring j_benchmark_file = env->NewStringUTF(benchmark_file.utf8().get_data());
		env->CallVoidMethod(orblit_native_bridge, _dump_benchmark, j_benchmark_file);
		env->DeleteLocalRef(j_benchmark_file);
	}
}

bool OrblitJavaWrapper::is_screen_reader_active() {
	if (_is_screen_reader_active) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return env->CallBooleanMethod(orblit_native_bridge, _is_screen_reader_active);
	} else {
		return false;
	}
}

bool OrblitJavaWrapper::is_animation_disabled() {
	if (_is_animation_disabled) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return env->CallBooleanMethod(orblit_native_bridge, _is_animation_disabled);
	} else {
		return false;
	}
}

bool OrblitJavaWrapper::is_high_contrast_active() {
	if (_is_high_contrast_active) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return env->CallBooleanMethod(orblit_native_bridge, _is_high_contrast_active);
	} else {
		return false;
	}
}

bool OrblitJavaWrapper::check_internal_feature_support(const String &in_feature) const {
	if (_check_internal_feature_support) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);

		jstring j_feature = env->NewStringUTF(in_feature.utf8().get_data());
		bool result = env->CallBooleanMethod(orblit_native_bridge, _check_internal_feature_support, j_feature);
		env->DeleteLocalRef(j_feature);
		return result;
	} else {
		return false;
	}
}

Error OrblitJavaWrapper::sign_apk(const String &in_input_path, const String &in_output_path, const String &in_keystore_path, const String &in_keystore_user, const String &in_keystore_password) {
	if (_sign_apk) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, ERR_UNCONFIGURED);

		jstring j_input_path = env->NewStringUTF(in_input_path.utf8().get_data());
		jstring j_output_path = env->NewStringUTF(in_output_path.utf8().get_data());
		jstring j_keystore_path = env->NewStringUTF(in_keystore_path.utf8().get_data());
		jstring j_keystore_user = env->NewStringUTF(in_keystore_user.utf8().get_data());
		jstring j_keystore_password = env->NewStringUTF(in_keystore_password.utf8().get_data());

		int result = env->CallIntMethod(orblit_native_bridge, _sign_apk, j_input_path, j_output_path, j_keystore_path, j_keystore_user, j_keystore_password);

		env->DeleteLocalRef(j_input_path);
		env->DeleteLocalRef(j_output_path);
		env->DeleteLocalRef(j_keystore_path);
		env->DeleteLocalRef(j_keystore_user);
		env->DeleteLocalRef(j_keystore_password);

		return static_cast<Error>(result);
	} else {
		return ERR_UNCONFIGURED;
	}
}

Error OrblitJavaWrapper::verify_apk(const String &in_apk_path) {
	if (_verify_apk) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, ERR_UNCONFIGURED);

		jstring j_apk_path = env->NewStringUTF(in_apk_path.utf8().get_data());
		int result = env->CallIntMethod(orblit_native_bridge, _verify_apk, j_apk_path);
		env->DeleteLocalRef(j_apk_path);
		return static_cast<Error>(result);
	} else {
		return ERR_UNCONFIGURED;
	}
}

void OrblitJavaWrapper::enable_immersive_mode(bool in_enabled) {
	if (_enable_immersive_mode) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		env->CallVoidMethod(orblit_native_bridge, _enable_immersive_mode, in_enabled);
	}
}

bool OrblitJavaWrapper::is_in_immersive_mode() {
	if (_is_in_immersive_mode) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return env->CallBooleanMethod(orblit_native_bridge, _is_in_immersive_mode);
	} else {
		return false;
	}
}

void OrblitJavaWrapper::set_window_color(const Color &in_color) {
	if (_set_window_color) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		String color = "#" + in_color.to_html(false);
		jstring jStrColor = env->NewStringUTF(color.utf8().get_data());
		env->CallVoidMethod(orblit_native_bridge, _set_window_color, jStrColor);
	}
}

void OrblitJavaWrapper::on_editor_workspace_selected(const String &in_workspace) {
	if (_on_editor_workspace_selected) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);

		jstring j_workspace = env->NewStringUTF(in_workspace.utf8().get_data());
		env->CallVoidMethod(orblit_native_bridge, _on_editor_workspace_selected, j_workspace);
	}
}

void OrblitJavaWrapper::on_distraction_free_mode_changed(bool in_enabled) {
	if (_on_distraction_free_mode_changed) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);

		env->CallVoidMethod(orblit_native_bridge, _on_distraction_free_mode_changed, in_enabled);
	}
}

void OrblitJavaWrapper::show_editor_game_dock() {
	if (_show_editor_game_dock) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);

		env->CallVoidMethod(orblit_native_bridge, _show_editor_game_dock);
	}
}

bool OrblitJavaWrapper::build_env_connect(const Callable &in_callback) {
	if (_build_env_connect) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);

		jobject j_callback = callable_to_jcallable(env, in_callback);
		jboolean result = env->CallBooleanMethod(orblit_native_bridge, _build_env_connect, j_callback);
		env->DeleteLocalRef(j_callback);

		return result;
	}

	return false;
}

void OrblitJavaWrapper::build_env_disconnect() {
	if (_build_env_disconnect) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);

		env->CallVoidMethod(orblit_native_bridge, _build_env_disconnect);
	}
}

int OrblitJavaWrapper::build_env_execute(const String &in_build_tool, const List<String> &in_arguments, const String &in_project_path, const String &in_gradle_build_directory, const Callable &in_output_callback, const Callable &in_result_callback) {
	if (_build_env_execute) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, -1);

		jstring j_build_tool = env->NewStringUTF(in_build_tool.utf8().get_data());
		jobjectArray j_args = env->NewObjectArray(in_arguments.size(), env->FindClass("java/lang/String"), nullptr);
		for (int i = 0; i < in_arguments.size(); i++) {
			jstring j_arg = env->NewStringUTF(in_arguments.get(i).utf8().get_data());
			env->SetObjectArrayElement(j_args, i, j_arg);
			env->DeleteLocalRef(j_arg);
		}
		jstring j_project_path = env->NewStringUTF(in_project_path.utf8().get_data());
		jstring j_gradle_build_directory = env->NewStringUTF(in_gradle_build_directory.utf8().get_data());
		jobject j_output_callback = callable_to_jcallable(env, in_output_callback);
		jobject j_result_callback = callable_to_jcallable(env, in_result_callback);

		jint result = env->CallIntMethod(orblit_native_bridge, _build_env_execute, j_build_tool, j_args, j_project_path, j_gradle_build_directory, j_output_callback, j_result_callback);

		env->DeleteLocalRef(j_build_tool);
		env->DeleteLocalRef(j_args);
		env->DeleteLocalRef(j_project_path);
		env->DeleteLocalRef(j_gradle_build_directory);
		env->DeleteLocalRef(j_output_callback);
		env->DeleteLocalRef(j_result_callback);

		return result;
	}

	return -1;
}

void OrblitJavaWrapper::build_env_cancel(int in_job_id) {
	if (_build_env_cancel) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		env->CallVoidMethod(orblit_native_bridge, _build_env_cancel, in_job_id);
	}
}

void OrblitJavaWrapper::build_env_clean_project(const String &in_project_path, const String &in_gradle_build_directory, const Callable &in_callback) {
	if (_build_env_clean_project) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);

		jstring j_project_path = env->NewStringUTF(in_project_path.utf8().get_data());
		jstring j_gradle_build_directory = env->NewStringUTF(in_gradle_build_directory.utf8().get_data());
		jobject j_callback = callable_to_jcallable(env, in_callback);

		env->CallVoidMethod(orblit_native_bridge, _build_env_clean_project, j_project_path, j_gradle_build_directory, j_callback);

		env->DeleteLocalRef(j_project_path);
		env->DeleteLocalRef(j_gradle_build_directory);
		env->DeleteLocalRef(j_callback);
	}
}

bool OrblitJavaWrapper::is_pip_mode_supported() {
	if (_is_pip_mode_supported) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return env->CallBooleanMethod(orblit_native_bridge, _is_pip_mode_supported);
	} else {
		return false;
	}
}

bool OrblitJavaWrapper::is_in_pip_mode() {
	if (_is_in_pip_mode) {
		JNIEnv *env = get_jni_env();
		RETURN_VALUE_IF_NULL(env, false);
		return env->CallBooleanMethod(orblit_native_bridge, _is_in_pip_mode);
	} else {
		return false;
	}
}

void OrblitJavaWrapper::enter_pip_mode() {
	if (_enter_pip_mode) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		env->CallVoidMethod(orblit_native_bridge, _enter_pip_mode);
	}
}

void OrblitJavaWrapper::set_pip_mode_aspect_ratio(int in_numerator, int in_denominator) {
	if (_set_pip_mode_aspect_ratio) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		env->CallVoidMethod(orblit_native_bridge, _set_pip_mode_aspect_ratio, in_numerator, in_denominator);
	}
}

void OrblitJavaWrapper::set_auto_enter_pip_mode_on_background(bool in_auto_enter_on_background) {
	if (_set_auto_enter_pip_mode_on_background) {
		JNIEnv *env = get_jni_env();
		RETURN_IF_NULL(env);
		env->CallVoidMethod(orblit_native_bridge, _set_auto_enter_pip_mode_on_background, in_auto_enter_on_background);
	}
}
