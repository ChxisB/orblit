/**************************************************************************/
/*  export_android_sdk_row.h                                              */

#pragma once

#ifndef ANDROID_ENABLED

#include "editor/export/editor_export_preset.h"
#include "scene/ui/box_container.h"

class ExportDialogHost;
class LinkButton;

// Offers to set up the Java and Android SDKs when an Android preset lacks them.
class ExportAndroidSdkRow final : public HBoxContainer {
	ExportDialogHost *host = nullptr;
	LinkButton *setup_link = nullptr;

	void _sdk_installed();

public:
	void show_for(const Ref<EditorExportPreset> &in_preset);

	ExportAndroidSdkRow(ExportDialogHost *in_host, Entity *in_popup_parent);
};

#endif // ANDROID_ENABLED
