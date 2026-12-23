/**************************************************************************/
/*  filesystem_dock_search.cpp                                            */

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_node.h"
#include "editor/script/script_create_dialog.h"
#include "editor/shader/shader_create_dialog.h"
#include "editor/widgets/create_dialog.h"
#include "scene/resources/prefab.h"
#include "scene/ui/line_edit.h"

namespace {

// A search text with a uid names exactly one file. False when it names none.
[[nodiscard]] bool find_uid_path(const String &in_query, String &out_path) {
	if (!in_query.begins_with("uid://")) {
		return false;
	}
	ResourceUID *uids = ResourceUID::get_singleton();
	const ResourceUID::ID id = uids->text_to_id(in_query);
	if (id == ResourceUID::INVALID_ID || !uids->has_id(id)) {
		return false;
	}
	out_path = uids->get_id_path(id);
	return true;
}

} // namespace

void FileSystemDock::_search_changed(const String &in_text, const Control *in_from) {
	// The folders that are open now come back when the search ends.
	if (searched_tokens.is_empty()) {
		uncollapsed_paths_before_search = get_uncollapsed_paths();
	}

	const String query = in_text.to_lower();
	String uid_path;
	if (find_uid_path(query, uid_path)) {
		navigate_to_path(uid_path);
		return;
	}

	searched_tokens = query.split(" ", false);
	// Both search boxes show the same text.
	LineEdit *other_box = in_from == tree_search_box ? file_list_search_box : tree_search_box;
	other_box->set_text(query);

	_update_filtered_items();
	if (display_mode != DISPLAY_MODE_TREE_ONLY) {
		_update_file_list(false);
	}
	if (searched_tokens.is_empty()) {
		_navigate_to_path(current_path);
	}
}

bool FileSystemDock::_matches_all_search_tokens(const String &in_text) {
	if (searched_tokens.is_empty()) {
		return false;
	}
	const String lowered = in_text.to_lower();
	for (const String &token : searched_tokens) {
		if (!lowered.contains(token) && !lowered.matchn(token)) {
			return false;
		}
	}
	return true;
}

void FileSystemDock::_search(EditorFileSystemDirectory *in_path, List<FileInfo> *matches, int in_max_items) {
	if (matches->size() > in_max_items) {
		return;
	}
	for (int i = 0; i < in_path->get_subdir_count(); i++) {
		_search(in_path->get_subdir(i), matches, in_max_items);
	}

	for (int i = 0; i < in_path->get_file_count(); i++) {
		const String file = in_path->get_file(i);
		if (!_matches_all_search_tokens(file)) {
			continue;
		}

		FileInfo info;
		info.name = file;
		info.type = in_path->get_file_type(i);
		info.path = in_path->get_file_path(i);
		info.import_broken = !in_path->get_file_import_is_valid(i);
		info.modified_time = in_path->get_file_modified_time(i);
		// A type that the feature profile hides does not show up in the results.
		if (_is_file_type_disabled_by_feature_profile(info.type)) {
			continue;
		}

		matches->push_back(info);
		if (matches->size() > in_max_items) {
			return;
		}
	}
}

MenuButton *FileSystemDock::_create_file_menu_button() {
	struct SortRow {
		const char *label;
		FileSortOption option;
	};
	static const SortRow sort_rows[] = {
		{ TTRC("Sort by Name (Ascending)"), FileSortOption::FILE_SORT_NAME },
		{ TTRC("Sort by Name (Descending)"), FileSortOption::FILE_SORT_NAME_REVERSE },
		{ TTRC("Sort by Type (Ascending)"), FileSortOption::FILE_SORT_TYPE },
		{ TTRC("Sort by Type (Descending)"), FileSortOption::FILE_SORT_TYPE_REVERSE },
		{ TTRC("Sort by Last Modified"), FileSortOption::FILE_SORT_MODIFIED_TIME },
		{ TTRC("Sort by First Modified"), FileSortOption::FILE_SORT_MODIFIED_TIME_REVERSE },
	};

	MenuButton *button = heap_new(MenuButton);
	button->set_flat(false);
	button->set_theme_type_variation("FlatMenuButton");
	button->set_tooltip_text(TTRC("Sort Files"));
	button->set_accessibility_name(TTRC("Sort Files"));

	PopupMenu *popup = button->get_popup();
	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &FileSystemDock::_file_sort_popup));
	for (const SortRow &row : sort_rows) {
		popup->add_radio_check_item(row.label, int(row.option));
	}
	popup->set_item_checked(int(file_sort), true);
	return button;
}

void FileSystemDock::set_file_sort(FileSortOption in_file_sort) {
	for (int i = 0; i < int(FileSortOption::FILE_SORT_MAX); i++) {
		const bool is_chosen = i == int(in_file_sort);
		tree_button_sort->get_popup()->set_item_checked(i, is_chosen);
		file_list_button_sort->get_popup()->set_item_checked(i, is_chosen);
	}
	file_sort = in_file_sort;
	update_all();
}

void FileSystemDock::_resource_created() {
	String directory = current_path;
	if (!directory.ends_with("/")) {
		directory = directory.get_base_dir();
	}

	// A shader asks for its file name first, as does a script.
	struct ShaderPrompt {
		const char *type_name;
		const char *file_name;
	};
	static const ShaderPrompt shader_prompts[] = {
		{ "Shader", "new_shader" },
		{ "ShaderInclude", "new_shader_include" },
		{ "VisualShader", "new_shader" },
	};
	const String type_name = new_resource_dialog->get_selected_type();
	for (const ShaderPrompt &prompt : shader_prompts) {
		if (type_name == prompt.type_name) {
			make_shader_dialog->config(directory.path_join(prompt.file_name), false, false, type_name);
			make_shader_dialog->popup_centered();
			return;
		}
	}
	if (ClassRegistry::is_parent_class(type_name, "Script")) {
		make_script_dialog->config("Entity", directory.path_join("new_script"), false, false);
		make_script_dialog->popup_centered();
		return;
	}

	const Variant instance = new_resource_dialog->instantiate_selected();
	RETURN_IF(!instance);
	Resource *resource = Object::cast_to<Resource>(instance);
	RETURN_IF_NULL(resource);

	// A new scene starts with one root entity.
	Prefab *scene = Object::cast_to<Prefab>(resource);
	if (scene) {
		Entity *root = heap_new(Entity);
		root->set_name("Entity");
		scene->pack(root);
		heap_delete(root);
	}

	EditorNode::get_singleton()->push_item(resource);
	EditorNode::get_singleton()->save_resource_as(Ref<Resource>(resource), directory);
}
