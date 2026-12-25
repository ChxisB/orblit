/**************************************************************************/
/*  dependency_remove_dialog.cpp                                          */

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/file_system/dependency_dialog_support.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/item_list.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/tree.h"

namespace {

constexpr const char *TRANSLATION_REMAPS_SETTING = "internationalization/locale/translation_remaps";

void add_dependency_heading(VBoxContainer *in_rows, const String &in_text) {
	Label *heading = heap_new(Label);
	heading->set_theme_type_variation("HeaderSmall");
	heading->set_text(in_text);
	in_rows->add_child(heading);
}

// Adds one entry for each locale of a remapped source that swaps to the removed file.
void add_locale_owners(const KeyValue<Variant, Variant> &in_remap, const KeyValue<String, String> &in_removed, Vector<RemovedDependency> &r_broken) {
	const PackedStringArray targets = in_remap.value;
	for (const String &target : targets) {
		const DependencyRules::LocaleRemap entry = DependencyRules::split_locale_remap(target);
		if (entry.path == in_removed.key) {
			const String owner = vformat(TTR("Localization remap for path '%s' and locale '%s'."), in_remap.key, entry.locale);
			r_broken.push_back({ owner, "", in_removed.key, in_removed.value });
		}
	}
}

} // namespace

DependencyRemoveDialog::DependencyRemoveDialog() {
	set_ok_button_text(TTR("Remove"));

	VBoxContainer *rows = heap_new(VBoxContainer);
	rows->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(rows);

	text = heap_new(Label);
	text->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	rows->add_child(text);

	_add_file_list(rows);
	_add_owner_tree(rows);
}

void DependencyRemoveDialog::_add_file_list(VBoxContainer *in_rows) {
	add_dependency_heading(in_rows, TTR("Files to be deleted:"));

	files_to_delete_list = heap_new(ItemList);
	files_to_delete_list->set_accessibility_name(TTRC("Files to be deleted:"));
	files_to_delete_list->set_custom_minimum_size(Size2(0, 94) * EDSCALE);
	files_to_delete_list->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_BOTH);
	DependencyDialogs::add_borderless_margin(in_rows)->add_child(files_to_delete_list);
}

void DependencyRemoveDialog::_add_owner_tree(VBoxContainer *in_rows) {
	owners_box = heap_new(VBoxContainer);
	owners_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	owners_box->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	in_rows->add_child(owners_box);
	add_dependency_heading(owners_box, TTR("Owners of files to be deleted:"));

	owners = heap_new(Tree);
	owners->set_accessibility_name(TTRC("Owners"));
	owners->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	owners->set_custom_minimum_size(Size2(0, 94) * EDSCALE);
	owners->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	owners->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
	owners->set_hide_root(true);
	DependencyDialogs::add_borderless_margin(owners_box)->add_child(owners);
}

void DependencyRemoveDialog::register_members() {
	ADD_SIGNAL(MethodInfo("resource_removed", PropertyInfo(Variant::OBJECT, "obj")));
	ADD_SIGNAL(MethodInfo("file_removed", PropertyInfo(Variant::STRING, "file")));
	ADD_SIGNAL(MethodInfo("folder_removed", PropertyInfo(Variant::STRING, "folder")));
}

void DependencyRemoveDialog::show(const Vector<String> &in_folders, const Vector<String> &in_files) {
	all_remove_files.clear();
	dirs_to_delete.clear();
	files_to_delete.clear();
	owners->clear();

	for (const String &folder : in_folders) {
		const String root = folder.ends_with("/") ? folder : folder + "/";
		_register_removed_folder(EditorFileSystem::get_singleton()->get_filesystem_path(root), root);
		dirs_to_delete.push_back(root);
	}
	for (const String &file : in_files) {
		all_remove_files[file] = String();
		files_to_delete.push_back(file);
	}

	_list_targets();
	_show_prompt(_find_broken_dependencies());
	EditorFileSystem::get_singleton()->scan_changes();
}

void DependencyRemoveDialog::_register_removed_folder(EditorFileSystemDirectory *in_folder, const String &in_root) {
	if (!in_folder) {
		return;
	}
	for (int i = 0; i < in_folder->get_subdir_count(); i++) {
		_register_removed_folder(in_folder->get_subdir(i), in_root);
	}
	for (int i = 0; i < in_folder->get_file_count(); i++) {
		const String file = in_folder->get_file_path(i);
		// A folder inside another removed folder is already listed.
		RETURN_IF(all_remove_files.has(file));
		all_remove_files[file] = in_root;
	}
}

void DependencyRemoveDialog::_list_targets() {
	Vector<String> targets = dirs_to_delete;
	targets.append_array(files_to_delete);

	files_to_delete_list->clear();
	for (const String &target : targets) {
		files_to_delete_list->add_item(target.trim_prefix("res://"), Ref<Texture2D>(), false);
	}
}

Vector<RemovedDependency> DependencyRemoveDialog::_find_broken_dependencies() const {
	Vector<RemovedDependency> broken;
	_add_file_owners(broken);
	_add_setting_owners(broken);
	_add_remap_owners(broken);
	broken.sort();
	return broken;
}

void DependencyRemoveDialog::_add_file_owners(Vector<RemovedDependency> &r_broken) const {
	DependencyDialogs::for_each_file(EditorFileSystem::get_singleton()->get_filesystem(), [this, &r_broken](EditorFileSystemDirectory *in_folder, int in_index) {
		const String path = in_folder->get_file_path(in_index);
		// A file that goes too does not mind losing its dependencies.
		if (all_remove_files.has(path)) {
			return;
		}
		for (const String &dependency : in_folder->get_file_deps(in_index)) {
			const String *root = all_remove_files.getptr(dependency);
			if (root) {
				r_broken.push_back({ path, in_folder->get_file_type(in_index), dependency, *root });
			}
		}
	});
}

void DependencyRemoveDialog::_add_setting_owners(Vector<RemovedDependency> &r_broken) const {
	const LocalVector<DependencyDialogs::PathSetting> settings = DependencyDialogs::read_path_settings();
	for (const KeyValue<String, String> &removed : all_remove_files) {
		for (const DependencyDialogs::PathSetting &setting : settings) {
			if (setting.path == removed.key) {
				r_broken.push_back({ vformat(TTR("Project setting: %s"), setting.name), "ClassList", removed.key, removed.value });
			}
		}
	}
}

void DependencyRemoveDialog::_add_remap_owners(Vector<RemovedDependency> &r_broken) const {
	if (!ProjectSettings::get_singleton()->has_setting(TRANSLATION_REMAPS_SETTING)) {
		return;
	}
	const Dictionary remaps = GET_PROJECT_SETTING(TRANSLATION_REMAPS_SETTING);
	for (const KeyValue<String, String> &removed : all_remove_files) {
		if (remaps.has(removed.key)) {
			r_broken.push_back({ TTR("Localization remap"), "", removed.key, removed.value });
		}
		for (const KeyValue<Variant, Variant> &remap : remaps) {
			add_locale_owners(remap, removed, r_broken);
		}
	}
}

void DependencyRemoveDialog::_show_prompt(const Vector<RemovedDependency> &in_broken) {
	if (in_broken.is_empty()) {
		owners_box->hide();
		text->set_text(TTR("Remove the selected files from the project? (Cannot be undone.)\nDepending on your filesystem configuration, the files will either be moved to the system trash or deleted permanently."));
		reset_size();
		popup_centered();
		return;
	}
	_build_owner_tree(in_broken);
	owners_box->show();
	text->set_text(TTR("The files being removed are required by other resources in order for them to work.\nRemove them anyway? (Cannot be undone.)\nDepending on your filesystem configuration, the files will either be moved to the system trash or deleted permanently."));
	popup_centered(Size2(500, 350));
}

void DependencyRemoveDialog::_build_owner_tree(const Vector<RemovedDependency> &in_broken) {
	owners->clear();
	owners->create_item();

	HashMap<String, TreeItem *> items;
	for (const RemovedDependency &entry : in_broken) {
		if (!items.has(entry.dependency)) {
			_add_dependency_item(entry, items);
		}
		TreeItem *owner = owners->create_item(items[entry.dependency]);
		owner->set_text(0, entry.file);
		if (!entry.file_type.is_empty()) {
			owner->set_icon(0, EditorNode::get_singleton()->get_class_icon(entry.file_type));
		}
	}
}

void DependencyRemoveDialog::_add_dependency_item(const RemovedDependency &in_entry, HashMap<String, TreeItem *> &r_items) {
	TreeItem *root_item = owners->get_root();
	if (!in_entry.dependency_folder.is_empty()) {
		if (!r_items.has(in_entry.dependency_folder)) {
			r_items[in_entry.dependency_folder] = _add_icon_item(root_item, in_entry.dependency_folder, CACHED_NAME("Folder"));
		}
		root_item = r_items[in_entry.dependency_folder];
	}
	r_items[in_entry.dependency] = _add_icon_item(root_item, in_entry.dependency, CACHED_NAME("Warning"));
}

TreeItem *DependencyRemoveDialog::_add_icon_item(TreeItem *in_parent, const String &in_text, const StringName &in_icon) {
	TreeItem *item = owners->create_item(in_parent);
	item->set_text(0, in_text);
	item->set_icon(0, owners->get_editor_theme_icon(in_icon));
	return item;
}

void DependencyRemoveDialog::ok_pressed() {
	const HashMap<String, StringName> setting_of_path = _map_path_settings();
	bool settings_changed = false;
	for (const KeyValue<String, String> &removed : all_remove_files) {
		_release_resource(removed.key);
		// A main scene or default resource that is deleted must not stay configured.
		const StringName *setting = setting_of_path.getptr(removed.key);
		if (setting) {
			ProjectSettings::get_singleton()->set(*setting, "");
			settings_changed = true;
		}
	}

	_move_to_trash(files_to_delete, CACHED_NAME("file_removed"));
	if (settings_changed) {
		ProjectSettings::get_singleton()->save();
	}

	if (dirs_to_delete.is_empty()) {
		// Only the touched files need a rescan.
		for (const String &file : files_to_delete) {
			EditorFileSystem::get_singleton()->update_file(file);
		}
	} else {
		_move_to_trash(dirs_to_delete, CACHED_NAME("folder_removed"));
		EditorFileSystem::get_singleton()->scan_changes();
	}

	_forget_removed_favorites();
}

HashMap<String, StringName> DependencyRemoveDialog::_map_path_settings() const {
	// Only one setting per path is cleared. When two share a file, the last one wins.
	HashMap<String, StringName> setting_of_path;
	for (const DependencyDialogs::PathSetting &setting : DependencyDialogs::read_path_settings()) {
		setting_of_path[setting.path] = setting.name;
	}
	return setting_of_path;
}

void DependencyRemoveDialog::_release_resource(const String &in_path) {
	if (!ResourceCache::has(in_path)) {
		return;
	}
	const Ref<Resource> resource = ResourceCache::get_ref(in_path);
	emit_signal(CACHED_NAME("resource_removed"), resource);
	resource->set_path("");
}

void DependencyRemoveDialog::_move_to_trash(const Vector<String> &in_paths, const StringName &in_removed_signal) {
	for (const String &path : in_paths) {
		const String target = OS::get_singleton()->get_resource_dir() + path.replace_first("res://", "/");
		print_verbose("Moving to trash: " + target);
		if (OS::get_singleton()->move_to_trash(target) != OK) {
			EditorNode::get_singleton()->add_io_error(TTR("Cannot remove:") + "\n" + path + "\n");
		} else {
			emit_signal(in_removed_signal, path);
		}
	}
}

void DependencyRemoveDialog::_forget_removed_favorites() {
	const Vector<String> favorites = EditorSettings::get_singleton()->get_favorites();
	const Vector<String> kept = DependencyRules::keep_favorites(favorites, dirs_to_delete, files_to_delete);
	if (kept.size() < favorites.size()) {
		EditorSettings::get_singleton()->set_favorites(kept);
	}
}
