/**************************************************************************/
/*  android_sdk_manager.h                                                 */

#pragma once

#include "scene/stage/http_request.h"
#include "scene/ui/dialogs.h"

class Label;
class ProgressBar;
class RichTextLabel;

const String DEFAULT_ANDROID_KEYSTORE_DEBUG_USER = "androiddebugkey";
const String DEFAULT_ANDROID_KEYSTORE_DEBUG_PASSWORD = "android";

class AndroidSDKManager : public AcceptDialog {
	ORBLIT_CLASS(AndroidSDKManager, AcceptDialog)

	enum SetupStatus {
		IDLE,
		PROMPTING_ANDROID_ONLINE_ACCESS,
		PROMPTING_ANDROID_SDK_SETUP,
		PROMPTING_JAVA_ONLINE_ACCESS,
		PROMPTING_JAVA_SDK_SETUP,
		DOWNLOADING_ANDROID_SDK,
		DOWNLOADING_JAVA_SDK,
		INSTALLING_ANDROID_SDK,
		INSTALLING_JAVA_SDK,
	};

	void _cancel_setup();
	void _on_download_completed(int in_result, int in_code_arg, const PackedStringArray &in_headers, const PackedByteArray &in_body);

	void _setup_android_sdk();
	void _download_android_cli();
	void _android_cli_downloaded(const PackedByteArray &in_body);
	void _install_android_sdk_packages();
	void _android_sdk_installed(int in_exit_code);

	void _setup_java_sdk();
	void _download_java_sdk();
	void _java_sdk_downloaded(const PackedByteArray &in_body);
	Error _extract_java_sdk(const String &in_file, const String &in_target_path);
	void _java_sdk_installed();

	void _show_setup_dialog(SetupStatus in_status);
	void _hide_setup_dialog(SetupStatus in_status);

	bool _is_online();
	void _force_online_mode();

	static bool _is_android_sdk_setup(const String &in_android_sdk_path, String *out_error_arg = nullptr);
	static bool _is_java_sdk_setup(const String &in_java_sdk_path, String *out_error_arg = nullptr);

	static String _get_keytool_path(const String &in_java_sdk_path);
	static String _get_java_path(const String &in_java_sdk_path);
	static String _get_adb_path(const String &in_android_sdk_path);

	static String get_android_cli_path();

	Callable on_setup_completed;
	Callable on_setup_cancelled;
	Dictionary setup_process_data;
	uint64_t install_android_sdk_time;
	Label *setup_label = nullptr;
	RichTextLabel *execute_outputs = nullptr;
	ProgressBar *setup_progress_bar = nullptr;
	HTTPRequest *downloader = nullptr;
	SetupStatus current_setup_status = IDLE;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	constexpr static const int DEFAULT_MIN_SDK_VERSION = 24; // Should match the value in 'platform/android/java/app/config.gradle#minSdk'.
	constexpr static const int VULKAN_MIN_SDK_VERSION = 29; // Minimum recommended sdk version for Vulkan 1.1 support. See https://developer.android.com/games/develop/vulkan/native-engine-support#recommendations.
	constexpr static const int DEFAULT_TARGET_SDK_VERSION = 36; // Should match the value in 'platform/android/java/app/config.gradle#targetSdk'.
	constexpr static const int DEFAULT_JAVA_VERSION = 17; // Should match the value in 'platform/android/java/app/config.gradle#javaVersion'.

	void run_setup(const Callable &in_on_setup_completed = Callable(), const Callable &in_on_setup_cancelled = Callable());

	/// Returns true if the Android SDK is set up.
	static bool is_android_sdk_setup(String *out_error_arg = nullptr);
	/// Returns true if the Java SDK is set up.
	static bool is_java_sdk_setup(String *out_error_arg = nullptr);

	static String get_keytool_path();
	static String get_java_path();
	static String get_adb_path();
	static String get_apksigner_path(int in_target_sdk = -1, bool in_check_executes = false);

	static void create_editor_debug_keystore_if_needed();

	AndroidSDKManager();
};
