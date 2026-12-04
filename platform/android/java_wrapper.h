/**************************************************************************/
/*  java_wrapper.h                                                        */

#pragma once

#include "java_view_wrapper.h"

#include "core/containers/list.h"
#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/variant/callable.h"

#include <jni.h>

// Class that makes functions in java/src/org/orblitengine/orblit/Orblit.kt callable from C++
class OrblitJavaWrapper {
private:
	jobject orblit_native_bridge;
	jclass orblit_native_bridge_class;

	OrblitJavaViewWrapper *orblit_view = nullptr;

	jmethodID _restart = nullptr;
	jmethodID _finish = nullptr;
	jmethodID _set_keep_screen_on = nullptr;
	jmethodID _alert = nullptr;
	jmethodID _is_dark_mode_supported = nullptr;
	jmethodID _is_dark_mode = nullptr;
	jmethodID _get_accent_color = nullptr;
	jmethodID _get_base_color = nullptr;
	jmethodID _get_clipboard = nullptr;
	jmethodID _set_clipboard = nullptr;
	jmethodID _has_clipboard = nullptr;
	jmethodID _show_dialog = nullptr;
	jmethodID _show_input_dialog = nullptr;
	jmethodID _show_file_picker = nullptr;
	jmethodID _request_permission = nullptr;
	jmethodID _request_permissions = nullptr;
	jmethodID _get_granted_permissions = nullptr;
	jmethodID _get_native_extension_list_config_file = nullptr;
	jmethodID _get_ca_certificates = nullptr;
	jmethodID _init_input_devices = nullptr;
	jmethodID _vibrate = nullptr;
	jmethodID _get_input_fallback_mapping = nullptr;
	jmethodID _on_orblit_setup_completed = nullptr;
	jmethodID _on_orblit_main_loop_started = nullptr;
	jmethodID _on_orblit_terminating = nullptr;
	jmethodID _create_new_instance = nullptr;
	jmethodID _get_render_view = nullptr;
	jmethodID _begin_benchmark_measure = nullptr;
	jmethodID _end_benchmark_measure = nullptr;
	jmethodID _dump_benchmark = nullptr;
	jmethodID _check_internal_feature_support = nullptr;
	jmethodID _sign_apk = nullptr;
	jmethodID _verify_apk = nullptr;
	jmethodID _enable_immersive_mode = nullptr;
	jmethodID _is_in_immersive_mode = nullptr;
	jmethodID _set_window_color = nullptr;
	jmethodID _on_editor_workspace_selected = nullptr;
	jmethodID _on_distraction_free_mode_changed = nullptr;
	jmethodID _show_editor_game_dock = nullptr;
	jmethodID _get_activity = nullptr;
	jmethodID _build_env_connect = nullptr;
	jmethodID _build_env_disconnect = nullptr;
	jmethodID _build_env_execute = nullptr;
	jmethodID _build_env_cancel = nullptr;
	jmethodID _build_env_clean_project = nullptr;
	jmethodID _is_pip_mode_supported = nullptr;
	jmethodID _is_in_pip_mode = nullptr;
	jmethodID _enter_pip_mode = nullptr;
	jmethodID _set_pip_mode_aspect_ratio = nullptr;
	jmethodID _set_auto_enter_pip_mode_on_background = nullptr;
	jmethodID _is_screen_reader_active = nullptr;
	jmethodID _is_high_contrast_active = nullptr;
	jmethodID _is_animation_disabled = nullptr;

public:
	OrblitJavaWrapper(JNIEnv *in_env, jobject in_orblit_native_bridge);
	~OrblitJavaWrapper();

	jobject get_activity();

	OrblitJavaViewWrapper *get_orblit_view();

	void on_orblit_setup_completed(JNIEnv *in_env = nullptr);
	void on_orblit_main_loop_started(JNIEnv *in_env = nullptr);
	void on_orblit_terminating(JNIEnv *in_env = nullptr);
	void restart(JNIEnv *in_env = nullptr);
	bool force_quit(JNIEnv *in_env = nullptr, int in_instance_id = 0);
	void set_keep_screen_on(bool in_enabled);
	void alert(const String &in_message, const String &in_title);
	bool is_dark_mode_supported();
	bool is_dark_mode();
	Color get_accent_color();
	Color get_base_color();
	bool has_get_clipboard();
	String get_clipboard();
	bool has_set_clipboard();
	void set_clipboard(const String &in_text);
	bool has_has_clipboard();
	bool has_clipboard();
	Error show_dialog(const String &in_title, const String &in_description, const Vector<String> &in_buttons);
	Error show_input_dialog(const String &in_title, const String &in_message, const String &in_existing_text);
	Error show_file_picker(const String &in_current_directory, const String &in_filename, int in_mode, const Vector<String> &in_filters);
	bool request_permission(const String &in_name_arg);
	bool request_permissions();
	Vector<String> get_granted_permissions() const;
	String get_ca_certificates() const;
	void init_input_devices();
	void vibrate(int in_duration_ms, float in_amplitude = -1.0);
	String get_input_fallback_mapping();
	int create_new_instance(const List<String> &args);
	void begin_benchmark_measure(const String &in_context_arg, const String &in_label);
	void end_benchmark_measure(const String &in_context_arg, const String &in_label);
	void dump_benchmark(const String &benchmark_file);
	bool is_screen_reader_active();
	bool is_high_contrast_active();
	bool is_animation_disabled();

	// Return the list of native_extensions config file.
	Vector<String> get_native_extension_list_config_file() const;

	// Return true if the given feature is supported.
	bool check_internal_feature_support(const String &in_feature) const;

	// Sign and verify apks
	Error sign_apk(const String &in_input_path, const String &in_output_path, const String &in_keystore_path, const String &in_keystore_user, const String &in_keystore_password);
	Error verify_apk(const String &in_apk_path);

	void enable_immersive_mode(bool in_enabled);
	bool is_in_immersive_mode();

	void set_window_color(const Color &in_color);

	void on_editor_workspace_selected(const String &in_workspace);
	void on_distraction_free_mode_changed(bool in_enabled);
	void show_editor_game_dock();

	bool build_env_connect(const Callable &in_callback);
	void build_env_disconnect();
	int build_env_execute(const String &in_build_tool, const List<String> &in_arguments, const String &in_project_path, const String &in_gradle_build_directory, const Callable &in_output_callback, const Callable &in_result_callback);
	void build_env_cancel(int in_job_id);
	void build_env_clean_project(const String &in_project_path, const String &in_gradle_build_directory, const Callable &in_callback);

	bool is_pip_mode_supported();
	bool is_in_pip_mode();
	void enter_pip_mode();
	void set_pip_mode_aspect_ratio(int in_numerator, int in_denominator);
	void set_auto_enter_pip_mode_on_background(bool in_auto_enter_on_background);
};
