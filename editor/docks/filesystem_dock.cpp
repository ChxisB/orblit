/**************************************************************************/
/*  filesystem_dock.cpp                                                   */

#include "filesystem_dock.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/filesystem_breadcrumbs.h"
#include "editor/docks/filesystem_foot.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/inspector/editor_resource_tooltip_plugins.h"
#include "editor/scene/scene_create_dialog.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog.h"
#include "scene/ui/line_edit.h"

void FileSystemDock::set_display_mode(DisplayMode in_display_mode) {
	display_mode = in_display_mode;
	_update_display_mode(false);
}

String FileSystemDock::get_current_path() const {
	return current_path;
}

String FileSystemDock::get_current_directory() const {
	return current_path.ends_with("/") ? current_path : current_path.get_base_dir();
}

// The path row names a folder, so a picked file shows the folder it is in.
void FileSystemDock::_update_path_row() {
	const bool is_file = current_path != "Favorites" && !current_path.ends_with("/") && FileAccess::exists(current_path);
	breadcrumbs->set_folder(is_file ? current_path.get_base_dir() : current_path);
}

void FileSystemDock::_update_foot() {
	const bool lists_parent = files->get_item_count() > 0 && files->get_item_text(0) == "..";
	foot->set_item_count(files->get_item_count() - (lists_parent ? 1 : 0));

	const Vector<String> selected = _file_list_get_selected();
	if (selected.is_empty()) {
		foot->set_file(String(), String());
		return;
	}
	const String path = selected[0];
	if (path.ends_with("/")) {
		foot->set_file(path, TTR("Folder"), get_editor_theme_icon(CACHED_NAME("Folder")));
		return;
	}
	const String type = EditorFileSystem::get_singleton()->get_file_type(path);
	const String kind = type.is_empty() ? TTR("File") : EditorInspectorCategory::get_plain_name(type);
	foot->set_file(path, kind, _get_tree_item_icon(true, type, String()));
}

// The choices a right click on empty space gives, for the folder on show.
void FileSystemDock::_open_new_menu() {
	// Neither Favorites nor a click on empty tree space names a folder.
	if (current_path.is_empty() || current_path == "Favorites") {
		_navigate_to_path("res://");
	}
	file_list_popup->clear();
	_add_create_options(file_list_popup, String(), current_path.get_base_dir());
	file_list_popup->set_position(button_new->get_screen_position() + Point2(0, button_new->get_size().y));
	file_list_popup->reset_size();
	file_list_popup->popup();
}

void FileSystemDock::select_path(const String &in_path) {
	file_list_search_box->clear();
	_navigate_to_path(in_path, false, is_visible_in_stage());
	_refresh_import_dock();
}

void FileSystemDock::navigate_to_path(const String &in_path) {
	// The user asked to see the path, so a pinned bottom panel gives way.
	EditorDockManager::get_singleton()->force_focus_dock(this);
	select_path(in_path);
}

void FileSystemDock::_file_list_thumbnail_done(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_index, const String &in_filename) {
	if (in_preview.is_valid()) {
		if (in_index < files->get_item_count() && files->get_item_text(in_index) == in_filename && files->get_item_metadata(in_index) == in_path) {
			Ref<Texture2D> thumbnail;

			if (file_list_display_mode == FILE_LIST_DISPLAY_LIST) {
				thumbnail = in_small_preview;
			} else {
				thumbnail = in_preview;
			}

			if (thumbnail.is_valid()) {
				files->set_item_icon(in_index, _apply_thumbnail_filter(thumbnail, in_path));
			}
		}
	}
}

void FileSystemDock::_tree_thumbnail_done(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_update_id, ObjectID in_item) {
	TreeItem *item = ObjectRegistry::get_instance<TreeItem>(in_item);
	if (item && tree_update_id == in_update_id && in_small_preview.is_valid()) {
		item->set_icon(0, _apply_thumbnail_filter(in_small_preview, in_path));
	}
}

Ref<Texture2D> FileSystemDock::_apply_thumbnail_filter(const Ref<Texture2D> &in_thumbnail, const String &in_file_path) const {
	if (!in_file_path.is_empty()) {
		int index;
		EditorFileSystemDirectory *dir = EditorFileSystem::get_singleton()->find_file(in_file_path, &index);

		if (dir) {
			if (dir->get_file_import_is_valid(index)) {
				const StringName &file_type = dir->get_file_type(index);

				if (file_type == CACHED_NAME("CompressedTexture2D") || file_type == CACHED_NAME("Image")) {
					const String extension = in_file_path.get_extension();

					if (extension != "svg" && extension != "svgz") {
						Ref<CanvasTexture> thumbnail_wrapped;
						thumbnail_wrapped.instantiate();
						thumbnail_wrapped->set_diffuse_texture(in_thumbnail);
						thumbnail_wrapped->set_texture_filter(CanvasItem::TextureFilter::TEXTURE_FILTER_NEAREST_WITH_MIPMAPS);
						return thumbnail_wrapped;
					}
				}
			}
		}
	}

	return in_thumbnail;
}

void FileSystemDock::_toggle_file_display() {
	_set_file_display(file_list_display_mode != FILE_LIST_DISPLAY_LIST);
	emit_signal(CACHED_NAME("display_mode_changed"));
}

void FileSystemDock::_set_file_display(bool in_active) {
	if (in_active) {
		file_list_display_mode = FILE_LIST_DISPLAY_LIST;
		button_file_list_display_mode->set_button_icon(get_editor_theme_icon(CACHED_NAME("FileThumbnail")));
		button_file_list_display_mode->set_tooltip_text(TTRC("View items as a grid of thumbnails."));
	} else {
		file_list_display_mode = FILE_LIST_DISPLAY_THUMBNAILS;
		button_file_list_display_mode->set_button_icon(get_editor_theme_icon(CACHED_NAME("FileList")));
		button_file_list_display_mode->set_tooltip_text(TTRC("View items as a list."));
	}

	_update_file_list(true);
}

bool FileSystemDock::_is_file_type_disabled_by_feature_profile(const StringName &in_class) {
	Ref<EditorFeatureProfile> profile = EditorFeatureProfileManager::get_singleton()->get_current_profile();
	if (profile.is_null() || !ClassRegistry::class_exists(in_class)) {
		return false;
	}

	StringName class_name = in_class;

	while (class_name != StringName()) {
		if (profile->is_class_disabled(class_name)) {
			return true;
		}
		class_name = ClassRegistry::get_parent_class(class_name);
	}

	return false;
}

void FileSystemDock::_file_list_activate_file(int in_idx_arg) {
	_select_file(files->get_item_metadata(in_idx_arg));
}

void FileSystemDock::_preview_invalidated(const String &in_path) {
	if (file_list_display_mode == FILE_LIST_DISPLAY_THUMBNAILS && in_path.get_base_dir() == current_path && searched_tokens.is_empty() && file_list_vb->is_visible_in_stage()) {
		for (int i = 0; i < files->get_item_count(); i++) {
			if (files->get_item_metadata(i) == in_path) {
				// Re-request preview.
				EditorResourcePreview::get_singleton()->queue_resource_preview(in_path, member_callable(this, &FileSystemDock::_file_list_thumbnail_done).bind(i, files->get_item_text(i)));
				break;
			}
		}
	}
}

void FileSystemDock::_step_history(int in_step) {
	history_pos = CLAMP(history_pos + in_step, 0, history.size() - 1);
	_update_history();
}

void FileSystemDock::_fw_history() {
	_step_history(1);
}

void FileSystemDock::_bw_history() {
	_step_history(-1);
}

void FileSystemDock::_get_all_items_in_dir(EditorFileSystemDirectory *in_efsd, Vector<String> &out_files_arg, Vector<String> &out_folders) const {
	if (in_efsd == nullptr) {
		return;
	}

	for (int i = 0; i < in_efsd->get_subdir_count(); i++) {
		out_folders.push_back(in_efsd->get_subdir(i)->get_path());
		_get_all_items_in_dir(in_efsd->get_subdir(i), out_files_arg, out_folders);
	}
	for (int i = 0; i < in_efsd->get_file_count(); i++) {
		out_files_arg.push_back(in_efsd->get_file_path(i));
	}
}

void FileSystemDock::_find_file_owners(EditorFileSystemDirectory *in_efsd, const HashSet<String> &in_renames, HashSet<String> &out_file_owners) const {
	for (int i = 0; i < in_efsd->get_subdir_count(); i++) {
		_find_file_owners(in_efsd->get_subdir(i), in_renames, out_file_owners);
	}
	for (int i = 0; i < in_efsd->get_file_count(); i++) {
		Vector<String> deps = in_efsd->get_file_deps(i);
		for (int j = 0; j < deps.size(); j++) {
			if (in_renames.has(deps[j])) {
				out_file_owners.insert(in_efsd->get_file_path(i));
				break;
			}
		}
	}
}

void FileSystemDock::_make_scene_confirm() {
	EditorNode *editor = EditorNode::get_singleton();
	const String scene_path = make_scene_dialog->get_scene_path();

	// The new scene gets its path first, so saving it afterwards writes to that file.
	EditorNode::get_editor_data().set_scene_path(editor->new_scene(), scene_path);
	editor->set_edited_scene(make_scene_dialog->create_scene_root());
	editor->save_scene_if_open(scene_path);
}

void FileSystemDock::_resource_removed(const Ref<Resource> &in_resource) {
	const Ref<Script> &scr = in_resource;
	if (scr.is_valid()) {
		ScriptSystem::remove_global_class_by_path(scr->get_path());
		EditorNode::get_editor_data().script_class_save_global_classes();
		EditorFileSystem::get_singleton()->emit_signal(CACHED_NAME("script_classes_updated"));
	}
	emit_signal(CACHED_NAME("resource_removed"), in_resource);
}

Dictionary FileSystemDock::_get_context_data(const PackedStringArray &in_selected_files) {
	EditorContextMenuPlugin::OptionsData context_data;
	context_data["selected_files"] = in_selected_files;
	return context_data;
}

Dictionary FileSystemDock::_get_context_data_for_create(const String &in_base_dir, bool in_needs_prefix) {
	EditorContextMenuPlugin::OptionsData context_data;
	context_data["base_directory"] = in_base_dir;
	context_data["needs_prefix"] = in_needs_prefix;
	return context_data;
}

void FileSystemDock::_script_or_shader_created(const Ref<Resource> &in_resource) {
	if (Object::cast_to<Script>(in_resource.ptr()) && !GET_EDITOR_SETTING("docks/filesystem/automatically_open_created_scripts").operator bool()) {
		return;
	}
	EditorNode::get_singleton()->push_item(in_resource.ptr());
}

void FileSystemDock::_rescan() {
	// The scan hides the panels, so the focus goes back to the one that had it.
	if (tree->has_focus() || files->has_focus()) {
		had_focus = tree->has_focus() ? static_cast<Control *>(tree) : static_cast<Control *>(files);
	}

	_set_scanning_mode();
	EditorFileSystem::get_singleton()->scan();
}

void FileSystemDock::_change_split_mode() {
	// The modes cycle: tree only, vertical split, horizontal split.
	DisplayMode next_mode = DISPLAY_MODE_TREE_ONLY;
	switch (display_mode) {
		case DISPLAY_MODE_TREE_ONLY:
			next_mode = DISPLAY_MODE_VSPLIT;
			break;
		case DISPLAY_MODE_VSPLIT:
			next_mode = DISPLAY_MODE_HSPLIT;
			break;
		case DISPLAY_MODE_HSPLIT:
			break;
	}
	set_display_mode(next_mode);
	emit_signal(CACHED_NAME("display_mode_changed"));
}

void FileSystemDock::_split_dragged(int in_offset_arg) {
	if (split_box->is_vertical()) {
		split_box_offset_v = in_offset_arg;
	} else {
		split_box_offset_h = in_offset_arg;
	}
}

void FileSystemDock::fix_dependencies(const String &in_for_file) {
	deps_editor->edit(in_for_file);
}

void FileSystemDock::update_all() {
	if (tree->is_visible()) {
		_update_tree(get_uncollapsed_paths(), false, false);
	}

	if (file_list_vb->is_visible()) {
		_update_file_list(true);
	}
}

void FileSystemDock::focus_on_path() {
	breadcrumbs->start_typing();
}

void FileSystemDock::focus_on_filter() {
	// Typing must not go to a search box behind another tab.
	EditorDockManager::get_singleton()->force_focus_dock(this);

	LineEdit *search_box = display_mode == DISPLAY_MODE_TREE_ONLY ? tree_search_box : file_list_search_box;
	if (search_box) {
		search_box->grab_focus();
		search_box->select_all();
	}
}

void FileSystemDock::create_directory(const String &in_path, const String &in_base_dir) {
	String trimmed_path = in_path;
	if (!in_base_dir.is_empty()) {
		// Trims off the joining '/' if the base didn't end with one. If the base did have it
		// and there's two slashes, the empty directory is safe to trim off anyways.
		trimmed_path = trimmed_path.trim_prefix(in_base_dir).trim_prefix("/");
	}
	Error err = EditorFileSystem::get_singleton()->make_dir_recursive(trimmed_path, in_base_dir);
	if (err != OK) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Could not create folder: %s"), TTR(error_names[err])));
	}
}

ScriptCreateDialog *FileSystemDock::get_script_create_dialog() const {
	return make_script_dialog;
}

void FileSystemDock::set_file_list_display_mode(FileListDisplayMode in_mode) {
	if (in_mode == file_list_display_mode) {
		return;
	}

	_toggle_file_display();
}

void FileSystemDock::add_resource_tooltip_plugin(const Ref<EditorResourceTooltipPlugin> &in_plugin) {
	tooltip_plugins.push_back(in_plugin);
}

void FileSystemDock::remove_resource_tooltip_plugin(const Ref<EditorResourceTooltipPlugin> &in_plugin) {
	int index = tooltip_plugins.find(in_plugin);
	RETURN_IF_MSG(index == -1, "Can't remove plugin that wasn't registered.");
	tooltip_plugins.remove_at(index);
}

String FileSystemDock::get_folder_path_at_mouse_position() const {
	TreeItem *item = tree->get_item_at_position(tree->get_local_mouse_position());
	return item ? String(item->get_metadata(0)).get_base_dir() : String();
}

Control *FileSystemDock::create_tooltip_for_path(const String &in_path) const {
	if (in_path == "Favorites") {
		// No tooltip for the "Favorites" group.
		return nullptr;
	}
	if (DirAccess::exists(in_path)) {
		// No tooltip for directory.
		return nullptr;
	}
	RETURN_VALUE_IF(!FileAccess::exists(in_path), nullptr);

	const String type = ResourceLoader::get_resource_type(in_path);
	Control *tooltip = EditorResourceTooltipPlugin::make_default_tooltip(in_path);

	for (const Ref<EditorResourceTooltipPlugin> &plugin : tooltip_plugins) {
		if (plugin->handles(type)) {
			tooltip = plugin->make_tooltip_for_path(in_path, EditorResourcePreview::get_singleton()->get_preview_metadata(in_path), tooltip);
		}
	}
	return tooltip;
}

void FileSystemDock::_update_folder_colors_setting() {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	// The setting is created with the first color and cleared again with the last one.
	if (!settings->has_setting("file_customization/folder_colors")) {
		settings->set_setting("file_customization/folder_colors", assigned_folder_colors);
	} else if (assigned_folder_colors.is_empty()) {
		settings->set_setting("file_customization/folder_colors", Variant());
	}
	settings->save();
}

void FileSystemDock::_thumbnail_size_changed(float in_value) {
	thumbnail_size_setting = in_value;
	if (file_list_vb->is_visible()) {
		_update_file_list(true);
	}

	thumbnail_debounce_timer->start();
}

void FileSystemDock::_thumbnail_size_timeout() {
	// The setting is written once the slider has stopped moving.
	EditorSettings *settings = EditorSettings::get_singleton();
	settings->set_setting("docks/filesystem/thumbnail_size", thumbnail_size_setting);
	settings->notify_changes();
	settings->save();
}

void FileSystemDock::select_file(const String &in_file) {
	_navigate_to_path(in_file);
}

void FileSystemDock::_tree_mouse_exited() {
	if (holding_branch) {
		_reselect_items_selected_on_drag_begin();
	}
}

void FileSystemDock::_feature_profile_changed() {
	_update_display_mode(true);
}

void FileSystemDock::_project_settings_changed() {
	assigned_folder_colors = ProjectSettings::get_singleton()->get_setting("file_customization/folder_colors");

	const String &current_main_scene_path = ResourceUID::ensure_path(GET_PROJECT_SETTING("application/run/main_scene"));
	if (main_scene_path != current_main_scene_path || project_label != FileSystemBreadcrumbs::get_project_label()) {
		main_scene_path = current_main_scene_path;
		update_all();
	}
}

void FileSystemDock::_file_sort_popup(int in_id_arg) {
	set_file_sort((FileSortOption)in_id_arg);
}

// TODO: Could use a unit test.
Color FileSystemDock::get_dir_icon_color(const String &in_dir_path, const Color &in_default) {
	if (!singleton) { // This method can be called from the project manager.
		return in_default;
	}

	// A folder without a color of its own takes the color of the closest parent that has one.
	String directory = ProjectSettings::get_singleton()->localize_path(in_dir_path);
	while (!directory.is_empty() && directory != "res://") {
		const String key = directory.ends_with("/") ? directory : directory + "/";
		const String color_name = singleton->assigned_folder_colors.get(key, String());
		if (!color_name.is_empty() && singleton->folder_colors.has(color_name)) {
			return singleton->folder_colors[color_name];
		}
		directory = key.trim_suffix("/").get_base_dir();
	}
	return in_default;
}

const HashMap<String, Color> &FileSystemDock::get_folder_colors() const {
	return folder_colors;
}

Dictionary FileSystemDock::get_assigned_folder_colors() const {
	return assigned_folder_colors;
}

void FileSystemDock::_on_open_editor_settings_file_exts() {
	unrecognized_ext_dialog->hide();

	// The settings of this dock are among the advanced ones, so advanced mode must be on first.
	EditorSettingsDialog *dialog = EditorNode::get_singleton()->editor_settings_dialog;
	dialog->set_advanced_mode_enabled(true);
	dialog->popup_edit_settings();
	dialog->set_current_section("docks/filesystem");
}

void FileSystemDock::register_members() {
	ClassRegistry::bind_method(D_METHOD("navigate_to_path", "path"), &FileSystemDock::navigate_to_path);

	ClassRegistry::bind_method(D_METHOD("add_resource_tooltip_plugin", "plugin"), &FileSystemDock::add_resource_tooltip_plugin);
	ClassRegistry::bind_method(D_METHOD("remove_resource_tooltip_plugin", "plugin"), &FileSystemDock::remove_resource_tooltip_plugin);

	ADD_SIGNAL(MethodInfo("inherit", PropertyInfo(Variant::STRING, "file")));
	ADD_SIGNAL(MethodInfo("instantiate", PropertyInfo(Variant::PACKED_STRING_ARRAY, "files")));

	ADD_SIGNAL(MethodInfo("resource_removed", PropertyInfo(Variant::OBJECT, "resource", PROPERTY_HINT_RESOURCE_TYPE, Resource::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("file_removed", PropertyInfo(Variant::STRING, "file")));
	ADD_SIGNAL(MethodInfo("folder_removed", PropertyInfo(Variant::STRING, "folder")));
	ADD_SIGNAL(MethodInfo("files_moved", PropertyInfo(Variant::STRING, "old_file"), PropertyInfo(Variant::STRING, "new_file")));
	ADD_SIGNAL(MethodInfo("folder_moved", PropertyInfo(Variant::STRING, "old_folder"), PropertyInfo(Variant::STRING, "new_folder")));
	ADD_SIGNAL(MethodInfo("folder_color_changed"));
	ADD_SIGNAL(MethodInfo("selection_changed"));

	ADD_SIGNAL(MethodInfo("display_mode_changed"));
}
