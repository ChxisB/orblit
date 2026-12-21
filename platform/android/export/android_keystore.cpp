/**************************************************************************/
/*  android_keystore.cpp                                                  */

#include "android_keystore.h"

#include "export_plugin.h"

#include "core/config/project_settings.h"
#include "editor/settings/editor_settings.h"

AndroidKeystore android_preset_keystore(const Ref<EditorExportPreset> &in_preset, bool in_debug) {
	const String kind = in_debug ? "debug" : "release";
	const String path_variable = in_debug ? ENV_ANDROID_KEYSTORE_DEBUG_PATH : ENV_ANDROID_KEYSTORE_RELEASE_PATH;
	const String user_variable = in_debug ? ENV_ANDROID_KEYSTORE_DEBUG_USER : ENV_ANDROID_KEYSTORE_RELEASE_USER;
	const String password_variable = in_debug ? ENV_ANDROID_KEYSTORE_DEBUG_PASS : ENV_ANDROID_KEYSTORE_RELEASE_PASS;

	AndroidKeystore keystore;
	const String configured = in_preset->get_or_env("keystore/" + kind, path_variable);
	keystore.path = ProjectSettings::get_singleton()->globalize_path(configured).simplify_path();
	keystore.user = in_preset->get_or_env("keystore/" + kind + "_user", user_variable);
	keystore.password = in_preset->get_or_env("keystore/" + kind + "_password", password_variable);
	return keystore;
}

AndroidKeystore android_signing_keystore(const Ref<EditorExportPreset> &in_preset, bool in_debug) {
	AndroidKeystore keystore = android_preset_keystore(in_preset, in_debug);
	if (in_debug && keystore.path.is_empty()) {
		keystore.path = GET_EDITOR_SETTING("export/android/debug_keystore");
		keystore.password = GET_EDITOR_SETTING("export/android/debug_keystore_pass");
		keystore.user = GET_EDITOR_SETTING("export/android/debug_keystore_user");
	}
	return keystore;
}
