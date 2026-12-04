/**************************************************************************/
/*  editor_scene_save_rules.cpp                                           */

#include "editor/editor_scene_save_rules.h"

#include "core/variant/variant.h"

namespace EditorSceneSaveRules {

String get_suggested_path(const String &in_scene_path, const String &in_root_name, const List<String> &in_extensions) {
	if (in_scene_path.is_empty()) {
		return in_extensions.is_empty() ? String() : in_root_name + "." + in_extensions.front()->get().to_lower();
	}

	const String extension = in_scene_path.get_extension().to_lower();
	const String renamed = in_scene_path.get_base_dir().path_join(in_root_name + "." + extension);
	const bool saver_knows_extension = in_extensions.is_empty() || in_extensions.find(extension) != nullptr;
	return saver_knows_extension ? renamed : renamed.replacen("." + extension, "." + in_extensions.front()->get());
}

String describe_elapsed_seconds(uint64_t in_seconds) {
	if (in_seconds < 120) {
		return vformat(TTRN("%d second ago", "%d seconds ago", in_seconds), in_seconds);
	}
	if (in_seconds < 7200) {
		return vformat(TTRN("%d minute ago", "%d minutes ago", in_seconds / 60), in_seconds / 60);
	}
	return vformat(TTRN("%d hour ago", "%d hours ago", in_seconds / 3600), in_seconds / 3600);
}

String describe_unsaved_scene(const String &in_scene_path, uint64_t in_seconds_since_change, bool in_opened_after_save) {
	const String elapsed = describe_elapsed_seconds(in_seconds_since_change);
	const String last_action = vformat(in_opened_after_save ? TTR("Scene opened: %s.") : TTR("Last saved: %s."), elapsed);
	return vformat(TTR("Scene \"%s\" has unsaved changes.\n%s"), in_scene_path, last_action);
}

} //namespace EditorSceneSaveRules
