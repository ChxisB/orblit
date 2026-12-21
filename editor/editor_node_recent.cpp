/**************************************************************************/
/*  editor_node_recent.cpp                                                */

#include "core/io/resource_loader.h"
#include "editor/editor_node.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/popup_menu.h"

namespace {
constexpr int RECENT_SCENE_LIMIT = 10;

Array read_recent_scenes() {
	return EditorSettings::get_singleton()->get_project_metadata("recent_files", "scenes", Array());
}

void write_recent_scenes(const Array &in_scenes) {
	EditorSettings::get_singleton()->set_project_metadata("recent_files", "scenes", in_scenes);
}
} // namespace

void EditorNode::_update_prev_closed_scenes(const String &in_scene_path, bool in_add_scene) {
	if (in_scene_path.is_empty()) {
		return;
	}
	const String uid = ResourceUID::path_to_uid(in_scene_path);
	if (in_add_scene) {
		prev_closed_scenes.push_back(uid);
	} else {
		prev_closed_scenes.erase(uid);
	}
	file_menu->set_item_disabled(file_menu->get_item_index(SCENE_OPEN_PREV), prev_closed_scenes.is_empty());
}

void EditorNode::_add_to_recent_scenes(const String &in_scene_arg) {
	Array recent = read_recent_scenes();
	const String uid = ResourceUID::path_to_uid(in_scene_arg);

	// The newest scene goes to the front and shows up once.
	if (recent.has(uid)) {
		recent.erase(uid);
	}
	recent.push_front(uid);
	if (recent.size() > RECENT_SCENE_LIMIT) {
		recent.resize(RECENT_SCENE_LIMIT);
	}
	write_recent_scenes(recent);
}

void EditorNode::_open_recent_scene(int in_idx_arg) {
	// The last entry of the menu clears the list.
	if (in_idx_arg == recent_scenes->get_item_count() - 1) {
		write_recent_scenes(Array());
		return;
	}

	Array recent = read_recent_scenes();
	RETURN_IF_BAD_INDEX(in_idx_arg, recent.size());
	if (open_scene(recent[in_idx_arg]) != OK) {
		recent.remove_at(in_idx_arg);
		write_recent_scenes(recent);
	}
}

void EditorNode::_update_recent_scenes() {
	const Array recent = read_recent_scenes();
	recent_scenes->clear();

	if (recent.is_empty()) {
		recent_scenes->add_item(TTRC("No Recent Scenes"), -1);
		recent_scenes->set_item_disabled(-1, true);
	} else {
		Array still_there;
		for (int i = 0; i < recent.size(); i++) {
			const String path = ResourceUID::ensure_path_nocheck(recent[i]);
			if (path.is_empty() || !ResourceLoader::exists(path)) {
				continue;
			}
			recent_scenes->add_item(path.trim_prefix("res://"), i);
			still_there.push_back(recent[i]);
		}

		recent_scenes->add_separator();
		recent_scenes->add_shortcut(ED_SHORTCUT("editor/clear_recent", TTRC("Clear Recent Scenes")));

		// Scenes that were deleted or moved drop out of the stored list as well.
		if (still_there.size() != recent.size()) {
			write_recent_scenes(still_there);
		}
	}
	recent_scenes->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_ALWAYS);
	recent_scenes->reset_size();
}

void EditorNode::_quick_opened(const String &in_file_path) {
	load_scene_or_resource(in_file_path);
}
