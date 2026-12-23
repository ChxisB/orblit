/**************************************************************************/
/*  export_plugin_job.h                                                   */

#pragma once

#include "android_launcher_icons.h"
#include "export_plugin.h"

#include "editor/editor_node.h"

// Everything one export run shares between its steps.
struct EditorExportPlatformAndroid::ExportJob {
	Ref<EditorExportPreset> preset;
	String path;
	int format = EXPORT_FORMAT_APK;
	bool debug = false;
	bool sign = false;
	BitField<EditorExportPlatform::DebugFlags> flags;
	EditorProgress *progress = nullptr;
	AndroidLauncherImages images;
	Vector<uint8_t> command_line;
	Vector<ABI> abis;

	[[nodiscard]] bool wants_internet() const {
		return flags.has_flag(EditorExportPlatform::DEBUG_FLAG_DUMB_CLIENT) || flags.has_flag(EditorExportPlatform::DEBUG_FLAG_REMOTE_DEBUG);
	}

	// True when the user cancelled at this step of the progress dialog.
	[[nodiscard]] bool cancelled_at(const String &in_text, int in_step) const { return progress->step(in_text, in_step); }
};
