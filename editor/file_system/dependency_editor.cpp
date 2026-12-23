/**************************************************************************/
/*  dependency_editor.cpp                                                 */

#include "dependency_editor.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "scene/ui/box_container.h"
#include "scene/ui/item_list.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tree.h"

static void _setup_search_file_dialog(EditorFileDialog *in_dialog, const String &in_file, const String &in_type_arg) {
	in_dialog->set_title(vformat(TTR("Search Replacement For: %s"), in_file.get_file()));

	// Set directory to closest existing directory.
	in_dialog->set_current_dir(in_file.get_base_dir());

	in_dialog->clear_filters();
	List<String> ext;
	ResourceLoader::get_recognized_extensions_for_type(in_type_arg, &ext);
	for (const String &E : ext) {
		in_dialog->add_filter("*." + E);
	}
}

struct DependencyEditorSortByType {
	bool operator()(const String &in_a_arg, const String &in_b_arg) const {
		const String a_type = in_a_arg.contains("::") ? in_a_arg.get_slice("::", 1) : "Resource";
		const String b_type = in_b_arg.contains("::") ? in_b_arg.get_slice("::", 1) : "Resource";
		const String a_path = in_a_arg.contains("::") ? in_a_arg.get_slice("::", 2) : in_a_arg;
		const String b_path = in_b_arg.contains("::") ? in_b_arg.get_slice("::", 2) : in_b_arg;
		return a_type == b_type ? a_path < b_path : a_type < b_type;
	}
};

struct DependencyEditorSortByPath {
	bool operator()(const String &in_a_arg, const String &in_b_arg) const {
		const String a_path = in_a_arg.contains("::") ? in_a_arg.get_slice("::", 2) : in_a_arg;
		const String b_path = in_b_arg.contains("::") ? in_b_arg.get_slice("::", 2) : in_b_arg;
		return a_path < b_path;
	}
};

struct DependencyEditorSortByFile {
	bool operator()(const String &in_a_arg, const String &in_b_arg) const {
		const String a_path = in_a_arg.contains("::") ? in_a_arg.get_slice("::", 2) : in_a_arg;
		const String b_path = in_b_arg.contains("::") ? in_b_arg.get_slice("::", 2) : in_b_arg;
		const String a_file = a_path.get_file();
		const String b_file = b_path.get_file();
		return a_file == b_file ? a_path < b_path : a_file < b_file;
	}
};

void DependencyEditor::_searched(const String &in_path) {
	HashMap<String, String> dep_rename;
	dep_rename[replacing] = in_path;

	ResourceLoader::rename_dependencies(editing, dep_rename);

	_update_list();
	_update_file();
}

void DependencyEditor::_load_pressed(Object *in_item, int in_cell, int in_button, MouseButton in_mouse_button) {
	if (in_mouse_button != MouseButton::LEFT) {
		return;
	}
	TreeItem *ti = Object::cast_to<TreeItem>(in_item);
	replacing = ti->get_text((int)Column::PATH);

	_setup_search_file_dialog(search, replacing, ti->get_metadata(0));
	search->popup_file_dialog();
}

void DependencyEditor::_fix_and_find(EditorFileSystemDirectory *efsd, HashMap<String, HashMap<String, String>> &candidates) {
	for (int i = 0; i < efsd->get_subdir_count(); i++) {
		_fix_and_find(efsd->get_subdir(i), candidates);
	}

	for (int i = 0; i < efsd->get_file_count(); i++) {
		String file = efsd->get_file(i);
		if (!candidates.has(file)) {
			continue;
		}

		String path = efsd->get_file_path(i);

		for (KeyValue<String, String> &E : candidates[file]) {
			if (E.value.is_empty()) {
				E.value = path;
				continue;
			}

			//must match the best, using subdirs
			String existing = E.value.replace_first("res://", "");
			String current = path.replace_first("res://", "");
			String lost = E.key.replace_first("res://", "");

			Vector<String> existingv = existing.split("/");
			existingv.reverse();
			Vector<String> currentv = current.split("/");
			currentv.reverse();
			Vector<String> lostv = lost.split("/");
			lostv.reverse();

			int existing_score = 0;
			int current_score = 0;

			for (int j = 0; j < lostv.size(); j++) {
				if (j < existingv.size() && lostv[j] == existingv[j]) {
					existing_score++;
				}
				if (j < currentv.size() && lostv[j] == currentv[j]) {
					current_score++;
				}
			}

			if (current_score > existing_score) {
				//if it was the same, could track distance to new path but..

				E.value = path; //replace by more accurate
			}
		}
	}
}

void DependencyEditor::_fix_all() {
	if (!EditorFileSystem::get_singleton()->get_filesystem()) {
		return;
	}

	HashMap<String, HashMap<String, String>> candidates;

	for (const String &E : missing) {
		String base = E.get_file();
		if (!candidates.has(base)) {
			candidates[base] = HashMap<String, String>();
		}

		candidates[base][E] = "";
	}

	_fix_and_find(EditorFileSystem::get_singleton()->get_filesystem(), candidates);

	HashMap<String, String> remaps;

	for (KeyValue<String, HashMap<String, String>> &E : candidates) {
		for (const KeyValue<String, String> &F : E.value) {
			if (!F.value.is_empty()) {
				remaps[F.key] = F.value;
			}
		}
	}

	if (remaps.size()) {
		ResourceLoader::rename_dependencies(editing, remaps);

		_update_list();
		_update_file();
	}
}

void DependencyEditor::_update_file() {
	EditorFileSystem::get_singleton()->update_file(editing);
}

void DependencyEditor::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		warning_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color("warning_color", EditorStringName(Editor)));
		filter->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));
		menu_sort->set_button_icon(get_editor_theme_icon(CACHED_NAME("Sort")));
	}
}

static String _get_resolved_dep_path(const String &in_dep) {
	if (in_dep.get_slice_count("::") < 3) {
		return in_dep.get_slice("::", 0); // No UID, just return the path.
	}

	const String uid_text = in_dep.get_slice("::", 0);
	ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(uid_text);

	// Dependency is in UID format, obtain proper path.
	if (uid != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(uid)) {
		return ResourceUID::get_singleton()->get_id_path(uid);
	}

	// UID fallback path.
	return in_dep.get_slice("::", 2);
}

static String _get_stored_dep_path(const String &in_dep) {
	if (in_dep.get_slice_count("::") > 2) {
		return in_dep.get_slice("::", 2);
	}
	return in_dep.get_slice("::", 0);
}

List<String> DependencyEditor::_filter_deps(const List<String> &in_deps) {
	const String filter_text = filter->get_text();

	if (filter_text.is_empty()) {
		return List<String>(in_deps);
	}

	List<String> filtered;

	for (const String &item : in_deps) {
		const String path = item.contains("::") ? item.get_slice("::", 2) : item;

		if (path.containsn(filter_text)) {
			filtered.push_back(item);
		}
	}

	return filtered;
}

void DependencyEditor::_update_list() {
	List<String> deps;
	ResourceLoader::get_dependencies(editing, &deps, true);
	deps = _filter_deps(deps);

	switch (sort_by) {
		case DependencyEditorSortBy::TYPE:
			deps.sort_custom<DependencyEditorSortByType>();
			break;
		case DependencyEditorSortBy::TYPE_REVERSE:
			deps.sort_custom<DependencyEditorSortByType>();
			deps.reverse();
			break;
		case DependencyEditorSortBy::PATH:
			deps.sort_custom<DependencyEditorSortByPath>();
			break;
		case DependencyEditorSortBy::PATH_REVERSE:
			deps.sort_custom<DependencyEditorSortByPath>();
			deps.reverse();
			break;
		case DependencyEditorSortBy::NAME:
			deps.sort_custom<DependencyEditorSortByFile>();
			break;
		case DependencyEditorSortBy::NAME_REVERSE:
			deps.sort_custom<DependencyEditorSortByFile>();
			deps.reverse();
			break;
		default:
			break;
	}

	tree->clear();
	missing.clear();

	TreeItem *root = tree->create_item();

	Ref<Texture2D> folder = tree->get_theme_icon(CACHED_NAME("folder"), CACHED_NAME("FileDialog"));

	bool broken = false;

	for (const String &dep : deps) {
		TreeItem *item = tree->create_item(root);

		const String path = _get_resolved_dep_path(dep);
		if (FileAccess::exists(path)) {
			item->set_text((int)Column::NAME, path.get_file());
			item->set_text((int)Column::PATH, path);
		} else {
			const String &stored_path = _get_stored_dep_path(dep);
			item->set_text((int)Column::NAME, stored_path.get_file());
			item->set_text((int)Column::PATH, stored_path);
			item->set_custom_color((int)Column::PATH, Color(1, 0.4, 0.3));
			missing.push_back(stored_path);
			broken = true;
		}

		const String type = dep.contains("::") ? dep.get_slice("::", 1) : "Resource";
		String name = path.get_file();
		Ref<Texture2D> icon = EditorNode::get_singleton()->get_class_icon(type);
		item->set_icon((int)Column::TYPE, icon);
		item->set_metadata(0, type);
		item->set_text((int)Column::TYPE, type);
		item->set_text((int)Column::NAME, name);
		item->set_text((int)Column::PATH, path);
		item->add_button((int)Column::PATH, folder, 0);
	}

	fixdeps->set_disabled(!broken);
}

void DependencyEditor::edit(const String &in_path) {
	editing = in_path;
	set_title(TTR("Dependencies For:") + " " + in_path.get_file());

	filter->set_text("");

	_update_menu_sort();
	_update_list();

	if (EditorNode::get_singleton()->is_scene_open(in_path)) {
		warning_label->show();
		warning_label->set_text(vformat(TTR("Scene \"%s\" is currently being edited. Changes will only take effect when reloaded."), in_path.get_file()));
	} else if (ResourceCache::has(in_path)) {
		warning_label->show();
		warning_label->set_text(vformat(TTR("Resource \"%s\" is in use. Changes will only take effect when reloaded."), in_path.get_file()));
	} else {
		warning_label->hide();
	}
	popup_centered_ratio(0.4);
}

void DependencyEditor::_sort_option_selected(int in_id_arg) {
	sort_by = (DependencyEditorSortBy)in_id_arg;
	_update_menu_sort();
	_update_list();
}

void DependencyEditor::_update_menu_sort() {
	for (int i = 0; i != (int)DependencyEditorSortBy::MAX; i++) {
		menu_sort->get_popup()->set_item_checked(i, (i == (int)sort_by));
	}
}

DependencyEditor::DependencyEditor() {
	VBoxContainer *vb = heap_new(VBoxContainer);
	add_child(vb);

	tree = heap_new(Tree);
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_theme_type_variation("TreeTable");
	tree->set_hide_folding(true);
	tree->set_columns((int)Column::MAX);
	tree->set_column_titles_visible(true);
	tree->set_column_title((int)Column::TYPE, TTRC("Type"));
	tree->set_column_clip_content((int)Column::TYPE, true);
	tree->set_column_expand_ratio((int)Column::TYPE, 2);
	tree->set_column_title((int)Column::NAME, TTRC("Name"));
	tree->set_column_clip_content((int)Column::NAME, true);
	tree->set_column_expand_ratio((int)Column::NAME, 3);
	tree->set_column_title((int)Column::PATH, TTRC("Path"));
	tree->set_column_clip_content((int)Column::PATH, true);
	tree->set_column_expand_ratio((int)Column::PATH, 5);
	tree->set_hide_root(true);
	tree->connect("button_clicked", member_callable(this, &DependencyEditor::_load_pressed));

	HBoxContainer *hbc = heap_new(HBoxContainer);
	Label *label = heap_new(Label(TTR("Dependencies:")));
	label->set_theme_type_variation("HeaderSmall");

	hbc->add_child(label);
	hbc->add_spacer();
	fixdeps = heap_new(Button(TTR("Fix Broken")));
	hbc->add_child(fixdeps);
	fixdeps->connect(SCENE_NAME(pressed), member_callable(this, &DependencyEditor::_fix_all));

	vb->add_child(hbc);

	HBoxContainer *hbc_filter = heap_new(HBoxContainer);
	vb->add_child(hbc_filter);
	filter = heap_new(LineEdit);
	filter->set_accessibility_name(TTRC("Filter Dependencies"));
	filter->set_placeholder(TTRC("Filter Dependencies"));
	filter->set_clear_button_enabled(true);
	filter->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	filter->connect(SCENE_NAME(text_changed), member_callable(this, &DependencyEditor::_update_list).unbind(1));
	hbc_filter->add_child(filter);

	menu_sort = heap_new(MenuButton);
	menu_sort->set_flat(false);
	menu_sort->set_theme_type_variation("FlatMenuButton");
	menu_sort->set_tooltip_text(TTRC("Sort Dependencies"));
	menu_sort->set_accessibility_name(TTRC("Sort Dependencies"));

	PopupMenu *popup_sort = menu_sort->get_popup();
	popup_sort->connect(SCENE_NAME(id_pressed), member_callable(this, &DependencyEditor::_sort_option_selected));
	popup_sort->add_radio_check_item(TTRC("Sort by Type (Ascending)"), (int)DependencyEditorSortBy::TYPE);
	popup_sort->add_radio_check_item(TTRC("Sort by Type (Descending)"), (int)DependencyEditorSortBy::TYPE_REVERSE);
	popup_sort->add_radio_check_item(TTRC("Sort by Name (Ascending)"), (int)DependencyEditorSortBy::NAME);
	popup_sort->add_radio_check_item(TTRC("Sort by Name (Descending)"), (int)DependencyEditorSortBy::NAME_REVERSE);
	popup_sort->add_radio_check_item(TTRC("Sort by Path (Ascending)"), (int)DependencyEditorSortBy::PATH);
	popup_sort->add_radio_check_item(TTRC("Sort by Path (Descending)"), (int)DependencyEditorSortBy::PATH_REVERSE);
	popup_sort->set_item_checked((int)sort_by, true);

	hbc_filter->add_child(menu_sort);

	MarginContainer *mc = heap_new(MarginContainer);
	mc->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	mc->add_child(tree);
	vb->add_child(mc);

	warning_label = heap_new(Label);
	warning_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
	vb->add_child(warning_label);

	set_title(TTR("Dependency Editor"));
	search = heap_new(EditorFileDialog);
	search->connect("file_selected", member_callable(this, &DependencyEditor::_searched));
	search->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	add_child(search);
}

/////////////////////////////////////
void DependencyEditorOwners::_list_rmb_clicked(int in_item, const Vector2 &in_pos_arg, MouseButton in_mouse_button_index) {
	if (in_mouse_button_index != MouseButton::RIGHT) {
		return;
	}

	file_options->clear();
	file_options->reset_size();
	if (in_item >= 0) {
		PackedInt32Array selected_items = owners->get_selected_items();
		bool only_scenes_selected = true;

		for (int i = 0; i < selected_items.size(); i++) {
			int item_idx = selected_items[i];
			if (ResourceLoader::get_resource_type(owners->get_item_text(item_idx)) != "Prefab") {
				only_scenes_selected = false;
				break;
			}
		}

		if (only_scenes_selected) {
			file_options->add_icon_item(get_editor_theme_icon(CACHED_NAME("Load")), TPL(selected_items.size(), TTRC("Open Scene"), TTRC("Open Scenes")), FILE_MENU_OPEN);
		} else if (selected_items.size() == 1) {
			file_options->add_icon_item(get_editor_theme_icon(CACHED_NAME("Load")), TTR("Open"), FILE_MENU_OPEN);
		} else {
			return;
		}
	}

	file_options->set_position(owners->get_screen_position() + in_pos_arg);
	file_options->reset_size();
	file_options->popup();
}

void DependencyEditorOwners::_select_file(int in_idx_arg) {
	String fpath = owners->get_item_text(in_idx_arg);
	EditorNode::get_singleton()->load_scene_or_resource(fpath);

	hide();
	emit_signal(SCENE_NAME(confirmed));
}

void DependencyEditorOwners::_empty_clicked(const Vector2 &in_pos_arg, MouseButton in_mouse_button_index) {
	if (in_mouse_button_index != MouseButton::LEFT) {
		return;
	}

	owners->deselect_all();
}

void DependencyEditorOwners::_file_option(int in_option) {
	switch (in_option) {
		case FILE_MENU_OPEN: {
			PackedInt32Array selected_items = owners->get_selected_items();
			for (int i = 0; i < selected_items.size(); i++) {
				int item_idx = selected_items[i];
				if (item_idx < 0 || item_idx >= owners->get_item_count()) {
					break;
				}
				_select_file(item_idx);
			}
		} break;
	}
}

void DependencyEditorOwners::_fill_owners(EditorFileSystemDirectory *efsd) {
	if (!efsd) {
		return;
	}

	for (int i = 0; i < efsd->get_subdir_count(); i++) {
		_fill_owners(efsd->get_subdir(i));
	}

	for (int i = 0; i < efsd->get_file_count(); i++) {
		Vector<String> deps = efsd->get_file_deps(i);
		bool found = false;
		for (int j = 0; j < deps.size(); j++) {
			if (deps[j] == editing) {
				found = true;
				break;
			}
		}
		if (!found) {
			continue;
		}

		Ref<Texture2D> icon = EditorNode::get_singleton()->get_class_icon(efsd->get_file_type(i));

		owners->add_item(efsd->get_file_path(i), icon);
	}
}

void DependencyEditorOwners::show(const String &in_path) {
	editing = in_path;
	owners->clear();
	_fill_owners(EditorFileSystem::get_singleton()->get_filesystem());

	for (const StringName &setting : FileSystemDock::get_singleton()->get_path_project_settings()) {
		const String path = ResourceUID::ensure_path(GET_PROJECT_SETTING(setting));
		if (path == in_path) {
			owners->add_item(vformat(TTR("Project setting: %s"), setting));
			owners->set_item_icon(-1, get_editor_theme_icon(CACHED_NAME("ClassList")));
		}
	}

	int count = owners->get_item_count();
	if (count > 0) {
		empty->hide();
		owners_count->set_text(vformat(TTR("Owners of: %s (Total: %d)"), in_path.get_file(), count));
		owners_count->show();
		owners_mc->show();
	} else {
		owners_count->hide();
		owners_mc->hide();
		empty->set_text(vformat(TTR("No owners found for: %s"), in_path.get_file()));
		empty->show();
	}

	popup_centered_ratio(0.3);
}

DependencyEditorOwners::DependencyEditorOwners() {
	file_options = heap_new(PopupMenu);
	add_child(file_options);
	file_options->connect(SCENE_NAME(id_pressed), member_callable(this, &DependencyEditorOwners::_file_option));

	VBoxContainer *vbox = heap_new(VBoxContainer);
	add_child(vbox);

	owners_count = heap_new(Label);
	owners_count->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	owners_count->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	owners_count->set_custom_minimum_size(Size2(200 * EDSCALE, 0));
	vbox->add_child(owners_count);

	empty = heap_new(Label);
	empty->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	empty->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	empty->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	empty->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	empty->set_custom_minimum_size(Size2(200 * EDSCALE, 0));
	empty->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	empty->hide();
	vbox->add_child(empty);

	owners_mc = heap_new(MarginContainer);
	owners_mc->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	owners_mc->set_theme_type_variation("NoBorderHorizontalWindow");
	vbox->add_child(owners_mc);

	owners = heap_new(ItemList);
	owners->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	owners->set_select_mode(ItemList::SELECT_MULTI);
	owners->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_BOTH);
	owners->connect("item_clicked", member_callable(this, &DependencyEditorOwners::_list_rmb_clicked));
	owners->connect("item_activated", member_callable(this, &DependencyEditorOwners::_select_file));
	owners->connect("empty_clicked", member_callable(this, &DependencyEditorOwners::_empty_clicked));
	owners->set_allow_rmb_select(true);
	owners_mc->add_child(owners);

	set_title(TTRC("Owners List"));
}

///////////////////////

void DependencyRemoveDialog::_find_files_in_removed_folder(EditorFileSystemDirectory *efsd, const String &in_folder) {
	if (!efsd) {
		return;
	}

	for (int i = 0; i < efsd->get_subdir_count(); ++i) {
		_find_files_in_removed_folder(efsd->get_subdir(i), in_folder);
	}
	for (int i = 0; i < efsd->get_file_count(); i++) {
		String file = efsd->get_file_path(i);
		RETURN_IF(all_remove_files.has(file)); //We are deleting a directory which is contained in a directory we are deleting...
		all_remove_files[file] = in_folder; //Point the file to the ancestor directory we are deleting so we know what to parent it under in the tree.
	}
}

void DependencyRemoveDialog::_find_all_removed_dependencies(EditorFileSystemDirectory *efsd, Vector<RemovedDependency> &in_removed) {
	if (!efsd) {
		return;
	}

	for (int i = 0; i < efsd->get_subdir_count(); i++) {
		_find_all_removed_dependencies(efsd->get_subdir(i), in_removed);
	}

	for (int i = 0; i < efsd->get_file_count(); i++) {
		const String path = efsd->get_file_path(i);

		//It doesn't matter if a file we are about to delete will have some of its dependencies removed too
		if (all_remove_files.has(path)) {
			continue;
		}

		Vector<String> all_deps = efsd->get_file_deps(i);
		for (int j = 0; j < all_deps.size(); ++j) {
			if (all_remove_files.has(all_deps[j])) {
				RemovedDependency dep;
				dep.file = path;
				dep.file_type = efsd->get_file_type(i);
				dep.dependency = all_deps[j];
				dep.dependency_folder = all_remove_files[all_deps[j]];
				in_removed.push_back(dep);
			}
		}
	}
}

void DependencyRemoveDialog::_find_setting_owners_of_removed_files(Vector<RemovedDependency> &in_removed) {
	for (KeyValue<String, String> &files : all_remove_files) {
		const String &path = files.key;

		for (const StringName &setting : FileSystemDock::get_singleton()->get_path_project_settings()) {
			const String setting_path = ResourceUID::ensure_path(GET_PROJECT_SETTING(setting));
			if (setting_path == path) {
				RemovedDependency dep;
				dep.file = vformat(TTR("Project setting: %s"), setting);
				dep.file_type = "ClassList";
				dep.dependency = path;
				dep.dependency_folder = files.value;
				in_removed.push_back(dep);
			}
		}
	}
}

void DependencyRemoveDialog::_find_localization_remaps_of_removed_files(Vector<RemovedDependency> &in_removed) {
	for (KeyValue<String, String> &files : all_remove_files) {
		const String &path = files.key;

		// Look for dependencies in the translation remaps.
		if (ProjectSettings::get_singleton()->has_setting("internationalization/locale/translation_remaps")) {
			Dictionary remaps = GET_PROJECT_SETTING("internationalization/locale/translation_remaps");

			if (remaps.has(path)) {
				RemovedDependency dep;
				dep.file = TTR("Localization remap");
				dep.file_type = "";
				dep.dependency = path;
				dep.dependency_folder = files.value;
				in_removed.push_back(dep);
			}

			for (const KeyValue<Variant, Variant> &remap_kv : remaps) {
				PackedStringArray remapped_files = remap_kv.value;
				for (const String &remapped_file : remapped_files) {
					int splitter_pos = remapped_file.rfind_char(':');
					String res_path = remapped_file.substr(0, splitter_pos);
					if (res_path == path) {
						String locale_name = remapped_file.substr(splitter_pos + 1);

						RemovedDependency dep;
						dep.file = vformat(TTR("Localization remap for path '%s' and locale '%s'."), remap_kv.key, locale_name);
						dep.file_type = "";
						dep.dependency = path;
						dep.dependency_folder = files.value;
						in_removed.push_back(dep);
					}
				}
			}
		}
	}
}

void DependencyRemoveDialog::_build_removed_dependency_tree(const Vector<RemovedDependency> &in_removed) {
	owners->clear();
	owners->create_item(); // root

	HashMap<String, TreeItem *> tree_items;
	for (int i = 0; i < in_removed.size(); i++) {
		RemovedDependency rd = in_removed[i];

		//Ensure that the dependency is already in the tree
		if (!tree_items.has(rd.dependency)) {
			if (rd.dependency_folder.length() > 0) {
				//Ensure the ancestor folder is already in the tree
				if (!tree_items.has(rd.dependency_folder)) {
					TreeItem *folder_item = owners->create_item(owners->get_root());
					folder_item->set_text(0, rd.dependency_folder);
					folder_item->set_icon(0, owners->get_editor_theme_icon(CACHED_NAME("Folder")));
					tree_items[rd.dependency_folder] = folder_item;
				}
				TreeItem *dependency_item = owners->create_item(tree_items[rd.dependency_folder]);
				dependency_item->set_text(0, rd.dependency);
				dependency_item->set_icon(0, owners->get_editor_theme_icon(CACHED_NAME("Warning")));
				tree_items[rd.dependency] = dependency_item;
			} else {
				TreeItem *dependency_item = owners->create_item(owners->get_root());
				dependency_item->set_text(0, rd.dependency);
				dependency_item->set_icon(0, owners->get_editor_theme_icon(CACHED_NAME("Warning")));
				tree_items[rd.dependency] = dependency_item;
			}
		}

		//List this file under this dependency
		TreeItem *file_item = owners->create_item(tree_items[rd.dependency]);
		file_item->set_text(0, rd.file);
		if (!rd.file_type.is_empty()) {
			file_item->set_icon(0, EditorNode::get_singleton()->get_class_icon(rd.file_type));
		}
	}
}

void DependencyRemoveDialog::_show_files_to_delete_list() {
	files_to_delete_list->clear();

	for (const String &s : dirs_to_delete) {
		String t = s.trim_prefix("res://");
		files_to_delete_list->add_item(t, Ref<Texture2D>(), false);
	}

	for (const String &s : files_to_delete) {
		String t = s.trim_prefix("res://");
		files_to_delete_list->add_item(t, Ref<Texture2D>(), false);
	}
}

void DependencyRemoveDialog::show(const Vector<String> &in_folders, const Vector<String> &in_files_arg) {
	all_remove_files.clear();
	dirs_to_delete.clear();
	files_to_delete.clear();
	owners->clear();

	for (int i = 0; i < in_folders.size(); ++i) {
		String folder = in_folders[i].ends_with("/") ? in_folders[i] : (in_folders[i] + "/");
		_find_files_in_removed_folder(EditorFileSystem::get_singleton()->get_filesystem_path(folder), folder);
		dirs_to_delete.push_back(folder);
	}
	for (int i = 0; i < in_files_arg.size(); ++i) {
		all_remove_files[in_files_arg[i]] = String();
		files_to_delete.push_back(in_files_arg[i]);
	}

	_show_files_to_delete_list();

	Vector<RemovedDependency> removed_deps;
	_find_all_removed_dependencies(EditorFileSystem::get_singleton()->get_filesystem(), removed_deps);
	_find_setting_owners_of_removed_files(removed_deps);
	_find_localization_remaps_of_removed_files(removed_deps);
	removed_deps.sort();
	if (removed_deps.is_empty()) {
		vb_owners->hide();
		text->set_text(TTR("Remove the selected files from the project? (Cannot be undone.)\nDepending on your filesystem configuration, the files will either be moved to the system trash or deleted permanently."));
		reset_size();
		popup_centered();
	} else {
		_build_removed_dependency_tree(removed_deps);
		vb_owners->show();
		text->set_text(TTR("The files being removed are required by other resources in order for them to work.\nRemove them anyway? (Cannot be undone.)\nDepending on your filesystem configuration, the files will either be moved to the system trash or deleted permanently."));
		popup_centered(Size2(500, 350));
	}

	EditorFileSystem::get_singleton()->scan_changes();
}

void DependencyRemoveDialog::ok_pressed() {
	HashMap<String, StringName> setting_path_map;
	for (const StringName &setting : FileSystemDock::get_singleton()->get_path_project_settings()) {
		const String path = ResourceUID::ensure_path(GET_PROJECT_SETTING(setting));
		setting_path_map[path] = setting;
	}

	bool project_settings_modified = false;

	for (const KeyValue<String, String> &E : all_remove_files) {
		String file = E.key;

		if (ResourceCache::has(file)) {
			Ref<Resource> res = ResourceCache::get_ref(file);
			emit_signal(CACHED_NAME("resource_removed"), res);
			res->set_path("");
		}

		// If the file we are deleting for e.g. the main scene, default environment,
		// or audio bus layout, we must clear its definition in Project Settings.
		const StringName *setting_name = setting_path_map.getptr(file);
		if (setting_name) {
			ProjectSettings::get_singleton()->set(*setting_name, "");
			project_settings_modified = true;
		}
	}

	for (const String &file : files_to_delete) {
		const String path = OS::get_singleton()->get_resource_dir() + file.replace_first("res://", "/");
		print_verbose("Moving to trash: " + path);
		Error err = OS::get_singleton()->move_to_trash(path);
		if (err != OK) {
			EditorNode::get_singleton()->add_io_error(TTR("Cannot remove:") + "\n" + file + "\n");
		} else {
			emit_signal(CACHED_NAME("file_removed"), file);
		}
	}
	if (project_settings_modified) {
		ProjectSettings::get_singleton()->save();
	}

	if (dirs_to_delete.is_empty()) {
		// If we only deleted files we should only need to tell the file system about the files we touched.
		for (int i = 0; i < files_to_delete.size(); ++i) {
			EditorFileSystem::get_singleton()->update_file(files_to_delete[i]);
		}
	} else {
		for (int i = 0; i < dirs_to_delete.size(); ++i) {
			String path = OS::get_singleton()->get_resource_dir() + dirs_to_delete[i].replace_first("res://", "/");
			print_verbose("Moving to trash: " + path);
			Error err = OS::get_singleton()->move_to_trash(path);
			if (err != OK) {
				EditorNode::get_singleton()->add_io_error(TTR("Cannot remove:") + "\n" + dirs_to_delete[i] + "\n");
			} else {
				emit_signal(CACHED_NAME("folder_removed"), dirs_to_delete[i]);
			}
		}

		EditorFileSystem::get_singleton()->scan_changes();
	}

	// If some files/dirs would be deleted, favorite dirs need to be updated
	Vector<String> previous_favorites = EditorSettings::get_singleton()->get_favorites();
	Vector<String> new_favorites;

	for (int i = 0; i < previous_favorites.size(); ++i) {
		if (previous_favorites[i].ends_with("/")) {
			if (!dirs_to_delete.has(previous_favorites[i])) {
				new_favorites.push_back(previous_favorites[i]);
			}
		} else {
			if (!files_to_delete.has(previous_favorites[i])) {
				new_favorites.push_back(previous_favorites[i]);
			}
		}
	}

	if (new_favorites.size() < previous_favorites.size()) {
		EditorSettings::get_singleton()->set_favorites(new_favorites);
	}
}

void DependencyRemoveDialog::register_members() {
	ADD_SIGNAL(MethodInfo("resource_removed", PropertyInfo(Variant::OBJECT, "obj")));
	ADD_SIGNAL(MethodInfo("file_removed", PropertyInfo(Variant::STRING, "file")));
	ADD_SIGNAL(MethodInfo("folder_removed", PropertyInfo(Variant::STRING, "folder")));
}

DependencyRemoveDialog::DependencyRemoveDialog() {
	set_ok_button_text(TTR("Remove"));

	VBoxContainer *vb = heap_new(VBoxContainer);
	vb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	add_child(vb);

	text = heap_new(Label);
	text->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	vb->add_child(text);

	Label *files_to_delete_label = heap_new(Label);
	files_to_delete_label->set_theme_type_variation("HeaderSmall");
	files_to_delete_label->set_text(TTR("Files to be deleted:"));
	vb->add_child(files_to_delete_label);

	MarginContainer *mc = heap_new(MarginContainer);
	mc->set_theme_type_variation("NoBorderHorizontalWindow");
	mc->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(mc);

	files_to_delete_list = heap_new(ItemList);
	files_to_delete_list->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_BOTH);
	files_to_delete_list->set_custom_minimum_size(Size2(0, 94) * EDSCALE);
	files_to_delete_list->set_accessibility_name(TTRC("Files to be deleted:"));
	mc->add_child(files_to_delete_list);

	vb_owners = heap_new(VBoxContainer);
	vb_owners->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	vb_owners->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(vb_owners);

	Label *owners_label = heap_new(Label);
	owners_label->set_theme_type_variation("HeaderSmall");
	owners_label->set_text(TTR("Owners of files to be deleted:"));
	vb_owners->add_child(owners_label);

	mc = heap_new(MarginContainer);
	mc->set_theme_type_variation("NoBorderHorizontalWindow");
	mc->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vb_owners->add_child(mc);

	owners = heap_new(Tree);
	owners->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	owners->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
	owners->set_hide_root(true);
	owners->set_custom_minimum_size(Size2(0, 94) * EDSCALE);
	owners->set_accessibility_name(TTRC("Owners"));
	mc->add_child(owners);
	owners->set_v_size_flags(Control::SIZE_EXPAND_FILL);
}

//////////////
enum {
	BUTTON_ID_SEARCH,
	BUTTON_ID_OPEN_DEPS_EDITOR,
};

void DependencyErrorDialog::show(const String &in_for_file, const HashMap<String, HashSet<String>> &in_report) {
	for_file = in_for_file;

	// TRANSLATORS: The placeholder is a filename.
	set_title(vformat(TTR("Error loading: %s"), in_for_file.get_file()));

	HashMap<String, HashSet<String>> missing_to_owners;
	for (const KeyValue<String, HashSet<String>> &E : in_report) {
		for (const String &missing : E.value) {
			missing_to_owners[missing].insert(E.key);
		}
	}

	files->clear();
	TreeItem *root = files->create_item(nullptr);
	Ref<Texture2D> folder_icon = get_theme_icon(CACHED_NAME("folder"), CACHED_NAME("FileDialog"));

	for (const KeyValue<String, HashSet<String>> &E : missing_to_owners) {
		const String &missing_path = E.key.get_slice("::", 0);
		const String &missing_type = E.key.get_slice("::", 1);

		TreeItem *missing_ti = root->create_child();
		missing_ti->set_text(0, missing_path);
		missing_ti->set_metadata(0, E.key);
		missing_ti->set_auto_translate_mode(0, AUTO_TRANSLATE_MODE_DISABLED);
		missing_ti->set_icon(0, EditorNode::get_singleton()->get_class_icon(missing_type));
		missing_ti->set_icon(1, get_editor_theme_icon(icon_name_fail));
		missing_ti->add_button(1, folder_icon, BUTTON_ID_SEARCH, false, TTRC("Search"));
		missing_ti->set_collapsed(true);

		for (const String &owner_path : E.value) {
			TreeItem *owner_ti = missing_ti->create_child();
			// TRANSLATORS: The placeholder is a file path.
			owner_ti->set_text(0, vformat(TTR("Referenced by %s"), owner_path));
			owner_ti->set_metadata(0, owner_path);
			owner_ti->set_auto_translate_mode(0, AUTO_TRANSLATE_MODE_DISABLED);
			owner_ti->add_button(1, files->get_editor_theme_icon(CACHED_NAME("Edit")), BUTTON_ID_OPEN_DEPS_EDITOR, false, TTRC("Fix Dependencies"));
		}
	}

	set_ok_button_text(TTRC("Open Anyway"));
	popup_centered();
}

void DependencyErrorDialog::ok_pressed() {
	EditorNode::get_singleton()->load_scene_or_resource(for_file, !errors_fixed);
}

void DependencyErrorDialog::_on_files_button_clicked(TreeItem *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	switch (in_id_arg) {
		case BUTTON_ID_SEARCH: {
			const String &meta = in_item->get_metadata(0);
			const String &missing_path = meta.get_slice("::", 0);
			const String &missing_type = meta.get_slice("::", 1);
			if (replacement_file_dialog == nullptr) {
				replacement_file_dialog = heap_new(EditorFileDialog);
				replacement_file_dialog->connect("file_selected", member_callable(this, &DependencyErrorDialog::_on_replacement_file_selected));
				replacement_file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
				add_child(replacement_file_dialog);
			}
			replacing_item = in_item;
			_setup_search_file_dialog(replacement_file_dialog, missing_path, missing_type);
			replacement_file_dialog->popup_file_dialog();
		} break;

		case BUTTON_ID_OPEN_DEPS_EDITOR: {
			const String &owner_path = in_item->get_metadata(0);
			if (deps_editor == nullptr) {
				deps_editor = heap_new(DependencyEditor);
				deps_editor->connect(SCENE_NAME(visibility_changed), member_callable(this, &DependencyErrorDialog::_check_for_resolved));
				add_child(deps_editor);
			}
			deps_editor->edit(owner_path);
		} break;
	}
}

void DependencyErrorDialog::_on_replacement_file_selected(const String &in_path) {
	const String &missing_path = String(replacing_item->get_metadata(0)).get_slice("::", 0);

	for (TreeItem *owner_ti = replacing_item->get_first_child(); owner_ti; owner_ti = owner_ti->get_next()) {
		const String &owner_path = owner_ti->get_metadata(0);
		ResourceLoader::rename_dependencies(owner_path, { { missing_path, in_path } });
	}

	_check_for_resolved();
}

void DependencyErrorDialog::_check_for_resolved() {
	if (deps_editor && deps_editor->is_visible()) {
		return; // Only update when the dialog is closed.
	}

	errors_fixed = true;
	HashMap<String, LocalVector<String>> owner_deps;

	TreeItem *root = files->get_root();
	for (TreeItem *missing_ti = root->get_first_child(); missing_ti; missing_ti = missing_ti->get_next()) {
		bool all_owners_fixed = true;

		for (TreeItem *owner_ti = missing_ti->get_first_child(); owner_ti; owner_ti = owner_ti->get_next()) {
			const String &owner_path = owner_ti->get_metadata(0);

			if (!owner_deps.has(owner_path)) {
				List<String> deps;
				ResourceLoader::get_dependencies(owner_path, &deps);

				LocalVector<String> &stored_paths = owner_deps[owner_path];
				for (const String &dep : deps) {
					if (errors_fixed && !FileAccess::exists(_get_resolved_dep_path(dep))) {
						errors_fixed = false;
					}
					stored_paths.push_back(_get_stored_dep_path(dep));
				}
			}
			const LocalVector<String> &stored_paths = owner_deps[owner_path];
			const String &missing_path = String(missing_ti->get_metadata(0)).get_slice("::", 0);

			if (stored_paths.has(missing_path)) {
				all_owners_fixed = false;
				break;
			}
		}

		missing_ti->set_icon(1, get_editor_theme_icon(all_owners_fixed ? icon_name_check : icon_name_fail));
	}

	set_ok_button_text(errors_fixed ? TTRC("Open") : TTRC("Open Anyway"));
}

DependencyErrorDialog::DependencyErrorDialog() {
	icon_name_fail = StringName("ImportFail");
	icon_name_check = StringName("ImportCheck");

	VBoxContainer *vb = heap_new(VBoxContainer);
	add_child(vb);

	files = heap_new(Tree);
	files->set_hide_root(true);
	files->set_select_mode(Tree::SELECT_ROW);
	files->set_columns(2);
	files->set_column_expand(1, false);
	files->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	files->connect("button_clicked", member_callable(this, &DependencyErrorDialog::_on_files_button_clicked));
	vb->add_margin_child(TTRC("Load failed due to missing dependencies:"), files, true);

	set_min_size(Size2(500, 320) * EDSCALE);
	set_cancel_button_text(TTRC("Close"));

	Label *text = heap_new(Label(TTRC("Which action should be taken?")));
	text->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	vb->add_child(text);
}

//////////////////////////////////////////////////////////////////////

void OrphanResourcesDialog::ok_pressed() {
	paths.clear();

	_find_to_delete(files->get_root(), paths);
	if (paths.is_empty()) {
		return;
	}

	delete_confirm->set_text(vformat(TTR("Permanently delete %d item(s)? (No undo!)"), paths.size()));
	delete_confirm->popup_centered();
}

bool OrphanResourcesDialog::_fill_owners(EditorFileSystemDirectory *efsd, HashMap<String, int> &refs, TreeItem *in_parent) {
	if (!efsd) {
		return false;
	}

	bool has_children = false;

	for (int i = 0; i < efsd->get_subdir_count(); i++) {
		TreeItem *dir_item = nullptr;
		if (in_parent) {
			dir_item = files->create_item(in_parent);
			dir_item->set_text(0, efsd->get_subdir(i)->get_name());
			dir_item->set_icon(0, files->get_theme_icon(CACHED_NAME("folder"), CACHED_NAME("FileDialog")));
		}
		bool children = _fill_owners(efsd->get_subdir(i), refs, dir_item);

		if (in_parent) {
			if (!children) {
				heap_delete(dir_item);
			} else {
				has_children = true;
			}
		}
	}

	for (int i = 0; i < efsd->get_file_count(); i++) {
		if (!in_parent) {
			Vector<String> deps = efsd->get_file_deps(i);
			for (int j = 0; j < deps.size(); j++) {
				if (!refs.has(deps[j])) {
					refs[deps[j]] = 1;
				}
			}
		} else {
			String path = efsd->get_file_path(i);
			if (!refs.has(path)) {
				TreeItem *ti = files->create_item(in_parent);
				ti->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
				ti->set_text(0, efsd->get_file(i));
				ti->set_editable(0, true);

				String type = efsd->get_file_type(i);

				Ref<Texture2D> icon = EditorNode::get_singleton()->get_class_icon(type);
				ti->set_icon(0, icon);
				int ds = efsd->get_file_deps(i).size();
				ti->set_text(1, itos(ds));
				if (ds) {
					ti->add_button(1, files->get_editor_theme_icon(CACHED_NAME("GuiVisibilityVisible")), -1, false, TTR("Show Dependencies"));
				}
				ti->set_metadata(0, path);
				has_children = true;
			}
		}
	}

	return has_children;
}

void OrphanResourcesDialog::refresh() {
	HashMap<String, int> refs;
	_fill_owners(EditorFileSystem::get_singleton()->get_filesystem(), refs, nullptr);
	files->clear();
	TreeItem *root = files->create_item();
	_fill_owners(EditorFileSystem::get_singleton()->get_filesystem(), refs, root);
}

void OrphanResourcesDialog::show() {
	refresh();
	popup_centered_ratio(0.4);
}

void OrphanResourcesDialog::_find_to_delete(TreeItem *in_item, List<String> &out_paths) {
	while (in_item) {
		if (in_item->get_cell_mode(0) == TreeItem::CELL_MODE_CHECK && in_item->is_checked(0)) {
			out_paths.push_back(in_item->get_metadata(0));
		}

		if (in_item->get_first_child()) {
			_find_to_delete(in_item->get_first_child(), out_paths);
		}

		in_item = in_item->get_next();
	}
}

void OrphanResourcesDialog::_delete_confirm() {
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	for (const String &E : paths) {
		da->remove(E);
		EditorFileSystem::get_singleton()->update_file(E);
	}
	refresh();
}

void OrphanResourcesDialog::_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	if (in_button != MouseButton::LEFT) {
		return;
	}
	TreeItem *ti = Object::cast_to<TreeItem>(in_item);

	String path = ti->get_metadata(0);
	dep_edit->edit(path);
}

OrphanResourcesDialog::OrphanResourcesDialog() {
	set_title(TTR("Orphan Resource Explorer"));
	delete_confirm = heap_new(ConfirmationDialog);
	set_ok_button_text(TTR("Delete"));
	add_child(delete_confirm);
	dep_edit = heap_new(DependencyEditor);
	add_child(dep_edit);
	delete_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &OrphanResourcesDialog::_delete_confirm));
	set_hide_on_ok(false);

	VBoxContainer *vbc = heap_new(VBoxContainer);
	add_child(vbc);

	files = heap_new(Tree);
	files->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	files->set_theme_type_variation("TreeTable");
	files->set_columns(2);
	files->set_column_titles_visible(true);
	files->set_column_custom_minimum_width(1, 100 * EDSCALE);
	files->set_column_expand(0, true);
	files->set_column_clip_content(0, true);
	files->set_column_expand(1, false);
	files->set_column_clip_content(1, true);
	files->set_column_title(0, TTR("Resource"));
	files->set_column_title(1, TTR("Owns"));
	files->set_hide_root(true);
	files->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTTOM);
	files->connect("button_clicked", member_callable(this, &OrphanResourcesDialog::_button_pressed));

	MarginContainer *mc = vbc->add_margin_child(TTRC("Resources Without Explicit Ownership:"), files, true);
	mc->set_theme_type_variation("NoBorderHorizontalWindow");
	mc->set_v_size_flags(Control::SIZE_EXPAND_FILL);
}
