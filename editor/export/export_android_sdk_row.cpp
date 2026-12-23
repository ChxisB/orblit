/**************************************************************************/
/*  export_android_sdk_row.cpp                                            */

#include "export_android_sdk_row.h"

#ifndef ANDROID_ENABLED

#include "core/object/callable_mp.h"
#include "editor/export/android_sdk_manager.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/export_dialog_host.h"
#include "scene/ui/link_button.h"

ExportAndroidSdkRow::ExportAndroidSdkRow(ExportDialogHost *in_host, Entity *in_popup_parent) {
	host = in_host;

	AndroidSDKManager *manager = heap_new(AndroidSDKManager);
	in_popup_parent->add_child(manager);
	manager->connect("java_sdk_installed", member_callable(this, &ExportAndroidSdkRow::_sdk_installed));
	manager->connect("android_sdk_installed", member_callable(this, &ExportAndroidSdkRow::_sdk_installed));

	setup_link = heap_new(LinkButton);
	setup_link->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	setup_link->connect(SCENE_NAME(pressed), member_callable(manager, &AndroidSDKManager::run_setup).bind(Callable(), Callable()));
	add_child(setup_link);
}

void ExportAndroidSdkRow::show_for(const Ref<EditorExportPreset> &in_preset) {
	if (!in_preset->get_platform()->is_class("EditorExportPlatformAndroid")) {
		hide();
		return;
	}

	const bool has_java = AndroidSDKManager::is_java_sdk_setup();
	const bool has_android = AndroidSDKManager::is_android_sdk_setup();
	if (has_java && has_android) {
		hide();
		return;
	}
	if (!has_java && !has_android) {
		setup_link->set_text(TTRC("Setup Android Build"));
	} else if (!has_java) {
		setup_link->set_text(TTRC("Setup Java SDK"));
	} else {
		setup_link->set_text(TTRC("Setup Android SDK"));
	}
	show();
}

void ExportAndroidSdkRow::_sdk_installed() {
	if (is_visible() && (AndroidSDKManager::is_android_sdk_setup() || AndroidSDKManager::is_java_sdk_setup())) {
		host->reload_current_preset();
	}
}

#endif // ANDROID_ENABLED
