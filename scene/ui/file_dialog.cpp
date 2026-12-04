/**************************************************************************/
/*  file_dialog.cpp                                                       */

#include "file_dialog.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_box.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/item_list.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"
#include "systems/display/display_system.h"

// Appends the patterns of a "*.a, *.b ; description ; mime" filter.
static void append_filter_patterns(const String &in_filter, LocalVector<String> &r_patterns) {
	const String patterns = in_filter.get_slicec(';', 0);
	for (int i = 0; i < patterns.get_slice_count(","); i++) {
		r_patterns.push_back(patterns.get_slicec(',', i).strip_edges());
	}
}

static const String *find_matching_pattern(const LocalVector<String> &in_patterns, const String &in_name) {
	for (const String &pattern : in_patterns) {
		if (in_name.matchn(pattern)) {
			return &pattern;
		}
	}
	return nullptr;
}

// Joins one ';' separated part of the first filters, leaving out the blank ones.
static String join_filter_part(const Vector<String> &in_filters, int in_part, int in_count, const char *in_separator) {
	String joined;
	for (int i = 0; i < in_count; i++) {
		const String value = in_filters[i].get_slicec(';', in_part).strip_edges();
		if (!joined.is_empty() && !value.is_empty()) {
			joined += in_separator;
		}
		joined += value;
	}
	return joined;
}

// Asks a callback set by the host for a texture to show for a file.
static Ref<Texture2D> texture_from_callback(const Callable &in_callback, const String &in_path, const char *in_kind) {
	if (!in_callback.is_valid()) {
		return Ref<Texture2D>();
	}
	const Variant argument = in_path;
	const Variant *arguments[1] = { &argument };
	Variant result;
	Callable::CallError error;
	in_callback.callp(arguments, 1, result, error);
	if (unlikely(error.error != Callable::CallError::CALL_OK)) {
		PRINT_ERROR(vformat("Error calling FileDialog's %s callback: %s.", in_kind, Variant::get_callable_error_text(in_callback, arguments, 1, error)));
	}
	return result;
}

static Dictionary make_row_metadata(const String &in_name, bool in_is_folder, bool in_is_bundle) {
	Dictionary metadata;
	metadata["name"] = in_name;
	metadata["dir"] = in_is_folder;
	metadata["bundle"] = in_is_bundle;
	return metadata;
}

static Dictionary make_drive_metadata(int in_drive, const String &in_path, const String &in_name) {
	Dictionary metadata;
	metadata["index"] = in_drive;
	metadata["path"] = in_path;
	metadata["name"] = in_name;
	return metadata;
}

static String with_trailing_slash(const String &in_folder) {
	return in_folder.ends_with("/") ? in_folder : in_folder + "/";
}

// The name of a favorite or recent folder in the sidebar.
static String get_folder_label(const String &in_folder) {
	if (in_folder == "res://" || in_folder == "user://") {
		return "/";
	}
	return in_folder.trim_suffix("/").get_file();
}

// Favorite and recent folders are stored the same way, so both lists go through these two.
static void store_folders(LocalVector<String> &r_folders, const PackedStringArray &in_paths) {
	r_folders.clear();
	r_folders.reserve(in_paths.size());
	for (const String &path : in_paths) {
		r_folders.push_back(with_trailing_slash(path));
	}
}

static PackedStringArray copy_folders(const LocalVector<String> &in_folders) {
	PackedStringArray paths;
	paths.resize(in_folders.size());
	String *write = paths.ptrw();
	for (uint32_t i = 0; i < in_folders.size(); i++) {
		write[i] = in_folders[i];
	}
	return paths;
}

// A checkbox has two states. A list has one for each value.
static int clamp_option_default(const Vector<String> &in_values, int in_index) {
	return CLAMP(in_index, 0, in_values.is_empty() ? 1 : in_values.size() - 1);
}

static void discard_children(Entity *in_parent) {
	while (in_parent->get_child_count() > 0) {
		Entity *child = in_parent->get_child(0);
		in_parent->remove_child(child);
		child->queue_destroy();
	}
}

// A borderless button. Its icon comes with the theme.
static Button *add_flat_button(Entity *in_parent, const String &in_tooltip) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_tooltip_text(in_tooltip);
	in_parent->add_child(button);
	return button;
}

static Label *add_label(Entity *in_parent, const String &in_text) {
	Label *label = heap_new(Label(in_text));
	in_parent->add_child(label);
	return label;
}

// A list of paths. Names in it are never translated.
static ItemList *add_path_list(Entity *in_parent, const String &in_accessibility_name) {
	ItemList *list = heap_new(ItemList);
	list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	list->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	list->set_theme_type_variation("ItemListSecondary");
	list->set_accessibility_name(in_accessibility_name);
	in_parent->add_child(list);
	return list;
}

static LineEdit *add_path_field(Entity *in_parent, const String &in_accessibility_name) {
	LineEdit *field = heap_new(LineEdit);
	field->set_accessibility_name(in_accessibility_name);
	field->set_structured_text_bidi_override(TextSystem::STRUCTURED_TEXT_FILE);
	field->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_parent->add_child(field);
	return field;
}

void FileDialog::popup_file_dialog() {
	popup_centered_clamped(Vector2(1050, 700) * get_theme_default_base_scale(), 0.8f);
	_focus_file_text();
}

// Selects the name without its extension, ready to be typed over.
void FileDialog::_focus_file_text() {
	const int dot = filename_edit->get_text().rfind_char('.');
	if (dot == -1) {
		return;
	}
	filename_edit->select(0, dot);
	if (filename_edit->is_inside_stage() && !is_part_of_edited_scene()) {
		filename_edit->grab_focus();
	}
}

// The folder that a native dialog may not leave. Empty for the whole disk.
String FileDialog::_get_native_root() const {
	if (!root_prefix.is_empty()) {
		return ProjectSettings::get_singleton()->globalize_path(root_prefix);
	}
	if (access == ACCESS_RESOURCES) {
		return ProjectSettings::get_singleton()->get_resource_path();
	}
	if (access == ACCESS_USERDATA) {
		return OS::get_singleton()->get_user_data_dir();
	}
	return String();
}

// A native dialog hangs off the nearest window that outlives any popup.
DisplaySystemEnums::WindowID FileDialog::_get_native_parent_id() const {
	Window *parent_node = (is_transient() || is_transient_to_focused()) ? get_parent_visible_window() : nullptr;
	while (parent_node && parent_node->get_flag(FLAG_POPUP) && parent_node->get_parent_visible_window()) {
		parent_node = parent_node->get_parent_visible_window();
	}
	return parent_node ? parent_node->get_window_id() : DisplaySystemEnums::INVALID_WINDOW_ID;
}

void FileDialog::_native_popup() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	const String folder = ProjectSettings::get_singleton()->globalize_path(full_dir);
	const String file = filename_edit->get_text().get_file();
	const DisplaySystemEnums::FileDialogMode dialog_mode = DisplaySystemEnums::FileDialogMode(mode);

	if (display->has_feature(DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_EXTRA)) {
		display->file_dialog_with_options_show(get_displayed_title(), folder, _get_native_root(), file, show_hidden_files, dialog_mode, processed_filters, _get_options(), member_callable(this, &FileDialog::_native_dialog_cb_with_options), _get_native_parent_id());
	} else {
		display->file_dialog_show(get_displayed_title(), folder, file, show_hidden_files, dialog_mode, processed_filters, member_callable(this, &FileDialog::_native_dialog_cb), _get_native_parent_id());
	}
}

// Resource and user paths, and the extra options, need the extended native dialog.
bool FileDialog::_can_use_native_popup() const {
	const bool needs_extra = access != ACCESS_FILESYSTEM || options.size() > 0;
	return DisplaySystem::get_singleton()->has_feature(needs_extra ? DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_EXTRA : DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE);
}

Vector2i FileDialog::_get_list_mode_icon_size() const {
	return theme_cache.file->get_size();
}

// A dialog that is being edited in a scene is always drawn as a widget.
void FileDialog::_popup_base(const Rect2i &in_screen_rect) {
	if (!is_part_of_edited_scene() && _should_use_native_popup()) {
		_native_popup();
	} else {
		ConfirmationDialog::_popup_base(in_screen_rect);
	}
}

void FileDialog::_clear_changed_status() {
	favorites_changed = false;
	recents_changed = false;
}

void FileDialog::set_visible(bool in_visible) {
	if (in_visible) {
		_update_option_controls();
	}

	if (is_part_of_edited_scene() || !_should_use_native_popup()) {
		ConfirmationDialog::set_visible(in_visible);
	} else if (in_visible) {
		_native_popup();
	}
}

// Swaps a dialog that is already on screen for the native one.
void FileDialog::_switch_to_native_popup() {
	if (is_part_of_edited_scene() || !is_inside_stage() || !is_visible() || !_should_use_native_popup()) {
		return;
	}
	ConfirmationDialog::set_visible(false);
	_native_popup();
}

void FileDialog::_native_dialog_cb(bool in_ok, const Vector<String> &in_files, int in_filter) {
	_native_dialog_cb_with_options(in_ok, in_files, in_filter, Dictionary());
}

void FileDialog::_native_dialog_cb_with_options(bool in_ok, const Vector<String> &in_files, int in_filter, const Dictionary &in_selected_options) {
	if (!in_ok) {
		filename_edit->set_text("");
		emit_signal(CACHED_NAME("canceled"));
		return;
	}
	if (in_files.is_empty()) {
		return;
	}

	Vector<String> files = in_files;
	if (access != ACCESS_FILESYSTEM) {
		for (String &file : files) {
			file = ProjectSettings::get_singleton()->localize_path(file);
		}
	}
	selected_options = in_selected_options;

	// The widgets follow the native choice, so reading them back gives the same answer.
	const String path = files[0];
	filter->select(in_filter);
	directory_edit->set_text(path.get_base_dir());
	filename_edit->set_text(path.get_file());
	_change_dir(path.get_base_dir());

	if (mode == FILE_MODE_OPEN_FILES) {
		emit_signal(CACHED_NAME("files_selected"), files);
	} else {
		_accept_native_path(path, in_filter);
	}
}

void FileDialog::_accept_native_path(String in_path, int in_option) {
	if (mode == FILE_MODE_SAVE_FILE) {
		if (!_try_fit_to_filter(in_path, in_option)) {
			// A filter with no pattern has no extension to add.
			const LocalVector<String> patterns = _get_patterns(_get_filter_range(in_option));
			if (!patterns.is_empty()) {
				in_path += "." + patterns[0].get_extension();
			}
		}
		emit_signal(CACHED_NAME("file_selected"), in_path);
	} else if ((mode == FILE_MODE_OPEN_ANY || mode == FILE_MODE_OPEN_FILE) && dir_access->file_exists(in_path)) {
		emit_signal(CACHED_NAME("file_selected"), in_path);
	} else if (mode == FILE_MODE_OPEN_ANY || mode == FILE_MODE_OPEN_DIR) {
		emit_signal(CACHED_NAME("dir_selected"), in_path);
	}
}

FileDialog::FilterRange FileDialog::_get_filter_range(int in_option) const {
	if (in_option == filter->get_item_count() - 1) {
		return FilterRange();
	}
	// With more than one filter the list starts with "All Recognized".
	const bool has_all_recognized = filters.size() > 1;
	if (has_all_recognized && in_option == 0) {
		return FilterRange{ 0, int(filters.size()) };
	}
	const int index = in_option - (has_all_recognized ? 1 : 0);
	return index >= 0 && index < filters.size() ? FilterRange{ index, 1 } : FilterRange();
}

LocalVector<String> FileDialog::_get_patterns(const FilterRange &in_range) const {
	LocalVector<String> patterns;
	for (int i = 0; i < in_range.count; i++) {
		append_filter_patterns(filters[in_range.first + i], patterns);
	}
	return patterns;
}

// Whether a save path suits a filter. A single filter gives a path that does not fit its first extension.
bool FileDialog::_try_fit_to_filter(String &r_path, int in_option) {
	const FilterRange range = _get_filter_range(in_option);
	const LocalVector<String> patterns = _get_patterns(range);
	if (range.count == 0 || find_matching_pattern(patterns, r_path)) {
		return true;
	}
	if (range.count > 1 || patterns.is_empty()) {
		return false;
	}
	r_path += patterns[0].substr(1);
	filename_edit->set_text(r_path.get_file());
	return true;
}

bool FileDialog::_should_use_native_popup() const {
	return _can_use_native_popup() && (use_native_dialog || OS::get_singleton()->is_sandboxed());
}

void FileDialog::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "dialog_text") {
		// A dialog cannot have both a text and a layout of its own.
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void FileDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			_switch_to_native_popup();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				_update_favorite_list();
				_update_recent_list();
				invalidate(); // Here so that the editor previews it too.
			} else {
				member_callable(this, &FileDialog::_clear_changed_status).call_deferred();
			}
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			update_filters();
			[[fallthrough]];
		}

		case Control::NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			_update_history_icons();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;

		case NOTIFICATION_WM_WINDOW_FOCUS_IN: {
			if (is_visible()) {
				_leave_removed_folder();
			}
		} break;
	}
}

// Back and forward trade arrows when the layout runs right to left.
void FileDialog::_update_history_icons() {
	const bool rtl = main_vbox->is_layout_rtl();
	_set_toolbar_icon(dir_prev, rtl ? theme_cache.forward_folder : theme_cache.back_folder);
	_set_toolbar_icon(dir_next, rtl ? theme_cache.back_folder : theme_cache.forward_folder);
}

void FileDialog::_apply_theme() {
	const Vector2 sidebar_size(128 * get_theme_default_base_scale(), 0);
	favorite_list->set_custom_minimum_size(sidebar_size);
	recent_list->set_custom_minimum_size(sidebar_size);

	_update_history_icons();
	_set_toolbar_icon(dir_up, theme_cache.parent_folder);
	_set_toolbar_icon(refresh_button, theme_cache.reload);
	_set_toolbar_icon(favorite_button, theme_cache.favorite);
	_set_toolbar_icon(make_dir_button, theme_cache.create_folder);
	_set_toolbar_icon(show_hidden, theme_cache.toggle_hidden);
	_set_toolbar_icon(thumbnail_mode_button, theme_cache.thumbnail_mode);
	_set_toolbar_icon(list_mode_button, theme_cache.list_mode);
	_set_toolbar_icon(show_filename_filter_button, theme_cache.toggle_filename_filter);
	_set_toolbar_icon(file_sort_button, theme_cache.sort);
	_set_toolbar_icon(fav_up_button, theme_cache.favorite_up);
	_set_toolbar_icon(fav_down_button, theme_cache.favorite_down);
	invalidate();
}

// The folder on show may be deleted while the window is in the background.
void FileDialog::_leave_removed_folder() {
	const String start = get_current_dir();
	while (!dir_access->dir_exists(get_current_dir())) {
		_go_up();
		if (get_current_dir() == start) {
			// There is nowhere further up, so the user data folder stands in.
			_dir_submitted(OS::get_singleton()->get_user_data_dir());
			break;
		}
	}
}

void FileDialog::shortcut_input(const Ref<InputEvent> &in_event) {
	if (in_event.is_null() || in_event->is_released() || in_event->is_echo()) {
		return;
	}

	for (const KeyValue<ItemMenu, Ref<Shortcut>> &action : action_shortcuts) {
		if (action.value->matches_event(in_event)) {
			_item_menu_id_pressed(action.key);
			set_input_as_handled();
			break;
		}
	}
}

Vector<String> FileDialog::get_selected_files() const {
	const String folder = dir_access->get_current_dir();
	Vector<String> paths;
	for (int row : file_list->get_selected_items()) {
		paths.push_back(folder.path_join(file_list->get_item_text(row)));
	}
	return paths;
}

void FileDialog::update_dir() {
	full_dir = dir_access->get_current_dir();
	const String shown = dir_access->get_current_dir(false);
	directory_edit->set_text(root_prefix.is_empty() ? shown : shown.trim_prefix(root_prefix).trim_prefix("/"));

	if (drives->is_visible()) {
		_show_current_drive();
	}
	// With nothing selected the OK button offers the folder itself.
	deselect_all();
}

void FileDialog::_show_current_drive() {
	if (dir_access->get_current_dir().is_network_share_path()) {
		_add_network_drive();
		return;
	}
	PopupMenu *menu = drives->get_popup();
	const int current = dir_access->get_current_drive();
	for (int i = 0; i < menu->get_item_count(); i++) {
		const Dictionary entry_meta = menu->get_item_metadata(i);
		if (entry_meta["index"].operator int() == current) {
			drives->set_text(entry_meta["name"]);
			selected_drive = i;
			break;
		}
	}
}

// A network share is on no drive, so the list gets a grayed entry that says so.
void FileDialog::_add_network_drive() {
	_update_drives(false);
	PopupMenu *menu = drives->get_popup();
	menu->add_item(ETR("Network"));
	menu->set_item_metadata(-1, make_drive_metadata(-1, String(), ETR("Network")));
	menu->set_item_disabled(-1, true);
	drives->set_text(ETR("Network"));
	selected_drive = menu->get_item_count() - 1;
}

void FileDialog::_dir_submitted(String in_dir_arg) {
	String new_dir = OS::get_singleton()->expand_path(in_dir_arg);
#ifdef WINDOWS_ENABLED
	if (root_prefix.is_empty() && drives->is_visible() && !new_dir.is_network_share_path() && new_dir.is_absolute_path() && new_dir.find(":/") == -1 && new_dir.find(":\\") == -1) {
		// Non network path without X:/ prefix on Windows, add drive letter.
		new_dir = drives->get_popup()->get_item_metadata(selected_drive).operator Dictionary()["path"].operator String().path_join(new_dir);
	}
#endif
	if (!root_prefix.is_empty()) {
		new_dir = root_prefix.path_join(new_dir);
	}
	_enter_folder(new_dir);
}

// Moves into a folder the user picked. A typed save name stays.
void FileDialog::_enter_folder(const String &in_folder) {
	_change_dir(in_folder);
	if (mode != FILE_MODE_SAVE_FILE) {
		filename_edit->set_text("");
	}
	_push_history();
}

// Takes what the user chose as the answer of the dialog.
void FileDialog::_confirm_choice(const StringName &in_signal, const Variant &in_choice) {
	_save_to_recent();
	hide();
	emit_signal(in_signal, in_choice);
}

void FileDialog::_save_confirm_pressed() {
	_confirm_choice(CACHED_NAME("file_selected"), dir_access->get_current_dir().path_join(filename_edit->get_text()));
}

void FileDialog::_post_popup() {
	ConfirmationDialog::_post_popup();
	if (mode == FILE_MODE_SAVE_FILE) {
		filename_edit->grab_focus(true);
	} else {
		file_list->grab_focus(true);
	}

	// Opening a folder starts with nothing selected and needs no file name.
	if (mode == FILE_MODE_OPEN_DIR) {
		deselect_all();
	}
	file_box->set_visible(mode != FILE_MODE_OPEN_DIR);

	local_history.clear();
	local_history_pos = -1;
	_push_history();
}

void FileDialog::_update_history_buttons() {
	dir_prev->set_disabled(local_history_pos == 0);
	dir_next->set_disabled(local_history_pos == local_history.size() - 1);
}

// Records the folder on show and drops whatever was ahead of it.
void FileDialog::_push_history() {
	local_history.resize(local_history_pos + 1);
	const String folder = dir_access->get_current_dir();
	if (!local_history.is_empty() && folder == local_history[local_history_pos]) {
		return;
	}
	local_history.push_back(folder);
	local_history_pos++;
	_update_history_buttons();
}

void FileDialog::_action_pressed() {
	if (_is_choice_blocked()) {
		return;
	}

	if (mode == FILE_MODE_OPEN_FILES) {
		const Vector<String> files = get_selected_files();
		if (!files.is_empty()) {
			_confirm_choice(CACHED_NAME("files_selected"), files);
		}
		return;
	}

	const String typed = OS::get_singleton()->expand_path(filename_edit->get_text());
	const String path = typed.is_absolute_path() ? typed : dir_access->get_current_dir().path_join(typed);

	if ((mode == FILE_MODE_OPEN_ANY || mode == FILE_MODE_OPEN_FILE) && (dir_access->file_exists(path) || dir_access->is_bundle(path))) {
		_confirm_choice(CACHED_NAME("file_selected"), path);
	} else if (mode == FILE_MODE_OPEN_ANY || mode == FILE_MODE_OPEN_DIR) {
		_confirm_choice(CACHED_NAME("dir_selected"), _get_chosen_folder());
	}

	if (mode == FILE_MODE_SAVE_FILE) {
		_save_typed_path(typed, path);
	}
}

// The selected folder, or the one on show when the selection is not a folder.
String FileDialog::_get_chosen_folder() const {
	const String folder = dir_access->get_current_dir().replace_char('\\', '/');
	const int row = _get_selected_file_idx();
	if (row == -1) {
		return folder;
	}
	const Dictionary entry_meta = file_list->get_item_metadata(row);
	return entry_meta["dir"] && entry_meta["name"] != ".." ? folder.path_join(entry_meta["name"]) : folder;
}

void FileDialog::_save_typed_path(const String &in_typed, String in_path) {
	const bool fits = _try_fit_to_filter(in_path, filter->get_selected());
	if (!fits || in_typed.strip_edges().get_file().is_empty()) {
		exterr->popup_centered(Size2(250, 80));
	} else if (customization_flags[CUSTOMIZATION_OVERWRITE_WARNING] && (dir_access->file_exists(in_path) || dir_access->is_bundle(in_path))) {
		confirm_save->set_text(vformat(atr(ETR("File \"%s\" already exists.\nDo you want to overwrite it?")), in_path));
		confirm_save->popup_centered(Size2(250, 80));
	} else {
		_confirm_choice(CACHED_NAME("file_selected"), in_path);
	}
}

void FileDialog::_cancel_pressed() {
	filename_edit->set_text("");
	hide();
}

// Whether the selection is of the wrong kind for the mode.
bool FileDialog::_is_choice_blocked() const {
	if (mode == FILE_MODE_OPEN_ANY || mode == FILE_MODE_SAVE_FILE) {
		return false;
	}

	const Vector<int> rows = file_list->get_selected_items();
	if (rows.is_empty()) {
		// Opening a folder with nothing selected picks the one on show.
		return mode != FILE_MODE_OPEN_DIR;
	}

	const bool wants_folder = mode == FILE_MODE_OPEN_DIR;
	for (const int row : rows) {
		const Dictionary entry_meta = file_list->get_item_metadata(row);
		if (bool(entry_meta["dir"]) != wants_folder) {
			return true;
		}
	}
	return false;
}

void FileDialog::_go_up() {
	_change_dir(get_current_dir().trim_suffix("/").get_base_dir());
	_push_history();
}

void FileDialog::_go_back() {
	if (local_history_pos > 0) {
		_show_history_entry(local_history_pos - 1);
	}
}

void FileDialog::_go_forward() {
	if (local_history_pos < local_history.size() - 1) {
		_show_history_entry(local_history_pos + 1);
	}
}

void FileDialog::_show_history_entry(int in_position) {
	local_history_pos = in_position;
	_change_dir(local_history[in_position]);
	_update_history_buttons();
}

void FileDialog::deselect_all() {
	file_list->deselect_all();
	get_ok_button()->set_disabled(_is_choice_blocked());
	_apply_mode_ok_text();
}

void FileDialog::_apply_mode_ok_text() {
	switch (mode) {
		case FILE_MODE_OPEN_FILE:
		case FILE_MODE_OPEN_FILES:
		case FILE_MODE_OPEN_ANY:
			set_default_ok_text(ETR("Open"));
			break;
		case FILE_MODE_OPEN_DIR:
			set_default_ok_text(ETR("Select Current Folder"));
			break;
		case FILE_MODE_SAVE_FILE:
			set_default_ok_text(ETR("Save"));
			break;
	}
}

String FileDialog::_get_mode_title() const {
	switch (mode) {
		case FILE_MODE_OPEN_FILE:
			return ETR("Open a File");
		case FILE_MODE_OPEN_FILES:
			return ETR("Open File(s)");
		case FILE_MODE_OPEN_DIR:
			return ETR("Open a Directory");
		case FILE_MODE_OPEN_ANY:
			return ETR("Open a File or Directory");
		case FILE_MODE_SAVE_FILE:
			break;
	}
	return ETR("Save a File");
}

int FileDialog::_get_selected_file_idx() const {
	const PackedInt32Array selected = file_list->get_selected_items();
	return selected.is_empty() ? -1 : selected[0];
}

String FileDialog::_get_item_path(int in_idx_arg) const {
	const Dictionary entry_meta = file_list->get_item_metadata(in_idx_arg);
	return ProjectSettings::get_singleton()->globalize_path(dir_access->get_current_dir().path_join(entry_meta["name"]));
}

void FileDialog::_file_list_multi_selected(int in_item, bool in_selected) {
	if (in_selected) {
		_file_list_selected(in_item);
	} else {
		get_ok_button()->set_disabled(_is_choice_blocked());
	}
}

void FileDialog::_file_list_selected(int in_item) {
	const Dictionary entry_meta = file_list->get_item_metadata(in_item);

	if (!entry_meta["dir"]) {
		filename_edit->set_text(entry_meta["name"]);
		set_default_ok_text(mode == FILE_MODE_SAVE_FILE ? ETR("Save") : ETR("Open"));
	} else if (mode != FILE_MODE_SAVE_FILE) {
		filename_edit->set_text("");
		if (mode == FILE_MODE_OPEN_DIR || mode == FILE_MODE_OPEN_ANY) {
			set_default_ok_text(ETR("Select This Folder"));
		}
	}

	get_ok_button()->set_disabled(_is_choice_blocked());
}

void FileDialog::_file_list_item_activated(int in_item) {
	const Dictionary entry_meta = file_list->get_item_metadata(in_item);
	if (entry_meta["dir"]) {
		_enter_folder(entry_meta["name"]);
	} else {
		_action_pressed();
	}
}

// Gives the typed name the extension of the filter that was picked.
void FileDialog::update_file_name() {
	const FilterRange range = _get_filter_range(filter->get_selected());
	if (range.count != 1) {
		return;
	}
	const String extension = filters[range.first].get_slicec(';', 0).get_slicec(',', 0).strip_edges().get_extension().to_lower();
	if (!extension.is_empty()) {
		filename_edit->set_text(filename_edit->get_text().get_basename() + "." + extension);
	}
}

void FileDialog::_show_in_file_manager(int in_row) {
	const String path = in_row > -1 ? _get_item_path(in_row) : ProjectSettings::get_singleton()->globalize_path(dir_access->get_current_dir());
	OS::get_singleton()->shell_show_in_file_manager(path, true);
}

// A package is a folder that the list shows as a file.
void FileDialog::_open_package(int in_row) {
	if (in_row > -1) {
		const Dictionary entry_meta = file_list->get_item_metadata(in_row);
		_enter_folder(entry_meta["name"]);
	}
}

void FileDialog::_item_menu_id_pressed(int in_option) {
	const int row = _get_selected_file_idx();
	switch (in_option) {
		case ITEM_MENU_COPY_PATH:
			if (row > -1) {
				DisplaySystem::get_singleton()->clipboard_set(_get_item_path(row));
			}
			break;
		case ITEM_MENU_DELETE:
			if (row > -1) {
				delete_dialog->popup_centered(Size2(250, 80));
			}
			break;
		case ITEM_MENU_REFRESH:
			invalidate();
			break;
		case ITEM_MENU_NEW_FOLDER:
			_make_dir();
			break;
		case ITEM_MENU_SHOW_IN_EXPLORER:
			_show_in_file_manager(row);
			break;
		case ITEM_MENU_SHOW_BUNDLE_CONTENT:
			_open_package(row);
			break;
		case ITEM_MENU_GO_UP:
			_dir_submitted("..");
			break;
		case ITEM_MENU_TOGGLE_HIDDEN:
			set_show_hidden_files(!show_hidden_files);
			break;
		case ITEM_MENU_FIND:
			show_filename_filter_button->set_pressed(!show_filename_filter_button->is_pressed());
			break;
		case ITEM_MENU_FOCUS_PATH:
			directory_edit->grab_focus();
			directory_edit->select_all();
			break;
	}
}

void FileDialog::_empty_clicked(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button == MouseButton::RIGHT) {
		_popup_menu(in_pos_arg, -1);
	} else if (in_button == MouseButton::LEFT) {
		deselect_all();
	}
}

void FileDialog::_item_clicked(int in_item, const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button == MouseButton::RIGHT) {
		_popup_menu(in_pos_arg, in_item);
	}
}

void FileDialog::_add_menu_item(const String &in_label, ItemMenu in_action, const Ref<Texture2D> &in_icon) {
	item_menu->add_item(in_label, in_action);
	item_menu->set_item_icon(-1, in_icon);
}

// Actions on the row that was clicked.
void FileDialog::_add_row_menu_items() {
	_add_menu_item(ETR("Copy Path"), ITEM_MENU_COPY_PATH, theme_cache.menu_copy_path);
	if (customization_flags[CUSTOMIZATION_DELETE]) {
		_add_menu_item(ETR("Delete"), ITEM_MENU_DELETE, theme_cache.menu_delete);
		item_menu->set_item_shortcut(-1, action_shortcuts[ITEM_MENU_DELETE]);
	}
}

// Actions on the folder itself, for a click on empty space.
void FileDialog::_add_folder_menu_items() {
	if (can_create_folders) {
		_add_menu_item(ETR("New Folder..."), ITEM_MENU_NEW_FOLDER, theme_cache.menu_new_folder);
	}
	_add_menu_item(ETR("Refresh"), ITEM_MENU_REFRESH, theme_cache.menu_refresh);
	item_menu->set_item_shortcut(-1, action_shortcuts[ITEM_MENU_REFRESH]);
}

void FileDialog::_add_file_manager_menu_items(int in_row) {
	item_menu->add_separator();

	const Dictionary entry_meta = in_row > -1 ? Dictionary(file_list->get_item_metadata(in_row)) : Dictionary();
	const bool is_folder = in_row == -1 || entry_meta["dir"];
	const OS::PlatformString label = is_folder ? OS::PLATFORM_STRING_FILE_MANAGER_OPEN : OS::PLATFORM_STRING_FILE_MANAGER_SHOW;
	_add_menu_item(OS::get_singleton()->get_platform_string(label), ITEM_MENU_SHOW_IN_EXPLORER, theme_cache.menu_show_in_file_manager);
	if (bool(entry_meta.get("bundle", false))) {
		_add_menu_item(ETR("Show Package Contents"), ITEM_MENU_SHOW_BUNDLE_CONTENT, theme_cache.menu_open_bundle);
	}
}

void FileDialog::_popup_menu(const Vector2 &in_pos_arg, int in_for_item) {
	item_menu->clear();

	if (in_for_item > -1) {
		_add_row_menu_items();
	} else {
		_add_folder_menu_items();
	}
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
	// The Android and web editors cannot open a system file manager.
	_add_file_manager_menu_items(in_for_item);
#endif

	if (item_menu->get_item_count() == 0) {
		return;
	}
	item_menu->set_position(file_list->get_screen_position() + in_pos_arg);
	item_menu->reset_size();
	item_menu->popup();
}

void FileDialog::_apply_list_layout() {
	if (display_mode == DISPLAY_THUMBNAILS) {
		const int thumbnail_size = theme_cache.thumbnail_size * get_theme_default_base_scale();
		file_list->set_max_columns(0);
		file_list->set_icon_mode(ItemList::ICON_MODE_TOP);
		file_list->set_fixed_column_width(thumbnail_size * 3 / 2);
		file_list->set_max_text_lines(2);
		file_list->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
		file_list->set_fixed_icon_size(Size2(thumbnail_size, thumbnail_size));
		file_list->set_fixed_tag_icon_size(_get_list_mode_icon_size());
	} else {
		file_list->set_icon_mode(ItemList::ICON_MODE_LEFT);
		file_list->set_max_columns(1);
		file_list->set_max_text_lines(1);
		file_list->set_fixed_column_width(0);
		file_list->set_fixed_icon_size(_get_list_mode_icon_size());
	}
}

// Splits the folder into subfolders and files, leaving out what is hidden.
void FileDialog::_read_folder(LocalVector<String> &r_folders, LocalVector<String> &r_files) {
	dir_access->list_dir_begin();
	if (dir_access->is_readable(dir_access->get_current_dir())) {
		message->hide();
	} else {
		message->set_text(ETR("You don't have permission to access contents of this folder."));
		message->show();
	}

	for (String item = dir_access->get_next(); !item.is_empty(); item = dir_access->get_next()) {
		if (item == "." || item == "..") {
			continue;
		}
		if (!show_hidden_files && (dir_access->current_is_hidden() || _should_hide_file(item))) {
			continue;
		}
		(dir_access->current_is_dir() ? r_folders : r_files).push_back(item);
	}
}

bool FileDialog::_is_sorting_by_time() const {
	return file_sort == FileSortOption::MODIFIED_TIME || file_sort == FileSortOption::MODIFIED_TIME_REVERSE;
}

// Folders have no type, so they go by name unless the order is by time.
void FileDialog::_sort_folders(LocalVector<Entry> &r_entries) const {
	if (_is_sorting_by_time()) {
		r_entries.sort_custom<Entry::NewestFirst>();
	} else {
		r_entries.sort_custom<Entry::ByName>();
	}
	if (file_sort == FileSortOption::NAME_REVERSE || file_sort == FileSortOption::MODIFIED_TIME_REVERSE) {
		r_entries.reverse();
	}
}

void FileDialog::_sort_files(LocalVector<Entry> &r_entries) const {
	switch (file_sort) {
		case FileSortOption::NAME:
		case FileSortOption::NAME_REVERSE:
			r_entries.sort_custom<Entry::ByName>();
			break;
		case FileSortOption::TYPE:
		case FileSortOption::TYPE_REVERSE:
			r_entries.sort_custom<Entry::ByType>();
			break;
		case FileSortOption::MODIFIED_TIME:
		case FileSortOption::MODIFIED_TIME_REVERSE:
			r_entries.sort_custom<Entry::NewestFirst>();
			break;
		default:
			PRINT_ERROR(vformat("Invalid FileDialog sort option: %d", int(file_sort)));
	}
	if (file_sort == FileSortOption::NAME_REVERSE || file_sort == FileSortOption::TYPE_REVERSE || file_sort == FileSortOption::MODIFIED_TIME_REVERSE) {
		r_entries.reverse();
	}
}

void FileDialog::_add_folder_rows(const LocalVector<String> &in_names, const ListingRules &in_rules) {
	LocalVector<Entry> entries;
	entries.reserve(in_names.size());
	for (const String &name : in_names) {
		Entry entry;
		entry.name = name;
		entry.bundle = dir_access->is_bundle(name);
		// A package is picked like a file, so it has to pass the file filter.
		if (entry.bundle && !in_rules.patterns.is_empty() && !find_matching_pattern(in_rules.patterns, name)) {
			continue;
		}
		if (!in_rules.allows_name(name)) {
			continue;
		}
		if (_is_sorting_by_time()) {
			entry.modified_time = FileAccess::get_modified_time(in_rules.folder.path_join(name));
		}
		entries.push_back(entry);
	}

	_sort_folders(entries);
	for (const Entry &entry : entries) {
		_add_folder_row(entry, in_rules.folder.path_join(entry.name));
	}
}

void FileDialog::_add_folder_row(const Entry &in_entry, const String &in_path) {
	if (display_mode == DISPLAY_THUMBNAILS) {
		file_list->add_item(in_entry.name, in_entry.bundle ? theme_cache.file_thumbnail : theme_cache.folder_thumbnail);
	} else {
		file_list->add_item(in_entry.name, in_entry.bundle ? theme_cache.file : theme_cache.folder);
	}
	file_list->set_item_icon_modulate(-1, _get_folder_color(in_path));
	file_list->set_item_metadata(-1, make_row_metadata(in_entry.name, !in_entry.bundle, in_entry.bundle));
}

void FileDialog::_add_file_rows(const LocalVector<String> &in_names, const ListingRules &in_rules) {
	LocalVector<Entry> entries;
	entries.reserve(in_names.size());
	for (const String &name : in_names) {
		const String *pattern = find_matching_pattern(in_rules.patterns, name);
		if ((!in_rules.patterns.is_empty() && !pattern) || !in_rules.allows_name(name)) {
			continue;
		}
		Entry entry;
		entry.name = name;
		if (pattern) {
			entry.pattern = *pattern;
		}
		// Sort keys cost time, so only the one in use is filled in.
		if (file_sort == FileSortOption::TYPE || file_sort == FileSortOption::TYPE_REVERSE) {
			entry.type_key = name.get_extension() + name.get_basename();
		} else if (_is_sorting_by_time()) {
			entry.modified_time = FileAccess::get_modified_time(in_rules.folder.path_join(name));
		}
		entries.push_back(entry);
	}

	_sort_files(entries);
	for (const Entry &entry : entries) {
		_add_file_row(entry, in_rules.folder.path_join(entry.name));
	}
}

void FileDialog::_add_file_row(const Entry &in_entry, const String &in_path) {
	file_list->add_item(in_entry.name);

	const Ref<Texture2D> icon = texture_from_callback(get_icon_callback, in_path, "icon");
	if (display_mode == DISPLAY_LIST) {
		file_list->set_item_icon(-1, icon.is_valid() ? icon : theme_cache.file);
	} else {
		const Ref<Texture2D> thumbnail = texture_from_callback(get_thumbnail_callback, in_path, "thumbnail");
		file_list->set_item_icon(-1, thumbnail.is_valid() ? thumbnail : theme_cache.file_thumbnail);
		// The icon of the file type sits in the corner of the thumbnail.
		if (icon.is_valid()) {
			file_list->set_item_tag_icon(-1, icon);
		}
	}
	file_list->set_item_icon_modulate(-1, theme_cache.file_icon_color);

	if (mode == FILE_MODE_OPEN_DIR) {
		file_list->set_item_disabled(-1, true);
	}
	file_list->set_item_metadata(-1, make_row_metadata(in_entry.name, false, false));

	if (filename_edit->get_text() == in_entry.name || in_entry.pattern == in_entry.name) {
		file_list->select(file_list->get_item_count() - 1);
	}
}

void FileDialog::update_file_list() {
	file_list->clear();
	// A new folder starts at the top.
	file_list->get_v_scroll_bar()->set_value(0);
	_apply_list_layout();

	LocalVector<String> folders;
	LocalVector<String> files;
	_read_folder(folders, files);

	ListingRules rules;
	rules.folder = dir_access->get_current_dir();
	rules.name_filter = file_name_filter.to_lower();
	rules.patterns = _get_patterns(_get_filter_range(filter->get_selected()));
	_add_folder_rows(folders, rules);
	_add_file_rows(files, rules);

	if (mode != FILE_MODE_SAVE_FILE && mode != FILE_MODE_OPEN_DIR && _get_selected_file_idx() == -1) {
		_file_list_select_first();
	}
	_mark_current_favorite(rules.folder);
}

void FileDialog::_mark_current_favorite(const String &in_folder) {
	favorite_list->deselect_all();
	favorite_button->set_pressed(false);

	for (int i = 0; i < favorite_list->get_item_count(); i++) {
		const String favorite = favorite_list->get_item_metadata(i);
		if (favorite == in_folder || favorite == in_folder + "/") {
			favorite_list->select(i);
			favorite_button->set_pressed(true);
			break;
		}
	}
	_update_fav_buttons();
}

void FileDialog::_filter_selected(int) {
	update_file_name();
	update_file_list();
}

void FileDialog::_filename_filter_changed() {
	update_filename_filter();
	update_file_list();
	member_callable(this, &FileDialog::_file_list_select_first).call_deferred();
}

void FileDialog::_file_list_select_first() {
	if (file_list->get_item_count() > 0) {
		file_list->select(0);
		_file_list_selected(0);
	}
}

void FileDialog::_delete_confirm() {
	if (OS::get_singleton()->move_to_trash(_get_item_path(_get_selected_file_idx())) == OK) {
		invalidate();
		_dir_contents_changed();
	}
}

void FileDialog::_filename_filter_selected() {
	const int row = _get_selected_file_idx();
	if (row > -1) {
		filename_edit->set_text(file_list->get_item_text(row));
		filename_edit->emit_signal(SCENE_NAME(text_submitted), filename_edit->get_text());
	}
}

// One entry that accepts what any filter accepts. Its label names the first few.
void FileDialog::_add_all_recognized_filter() {
	constexpr int SHOWN = 5;
	const int shown = MIN(SHOWN, filters.size());
	String label = join_filter_part(filters, 0, shown, ", ");
	String native_label = label;
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_MIME)) {
		if (!native_label.is_empty()) {
			native_label += ", ";
		}
		native_label += join_filter_part(filters, 2, shown, ", ");
	}
	if (SHOWN < filters.size()) {
		label += ", ...";
		native_label += ", ...";
	}

	const String name = atr(ETR("All Recognized"));
	filter->add_item(name + " (" + label + ")");
	processed_filters.push_back(join_filter_part(filters, 0, filters.size(), ",") + ";" + name + " (" + native_label + ")" + ";" + join_filter_part(filters, 2, filters.size(), ","));
}

// The native form lists the MIME types too, where the system dialog reads them.
void FileDialog::_add_single_filter(const String &in_filter) {
	const String patterns = in_filter.get_slicec(';', 0).strip_edges();
	const String description = in_filter.get_slicec(';', 1).strip_edges();
	const String mime = in_filter.get_slicec(';', 2).strip_edges();
	String native_label = patterns;
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_NATIVE_DIALOG_FILE_MIME)) {
		if (!native_label.is_empty() && !mime.is_empty()) {
			native_label += ", ";
		}
		native_label += mime;
	}

	const String prefix = description.is_empty() ? String() : atr(description) + " ";
	filter->add_item(prefix + "(" + patterns + ")");
	processed_filters.push_back(patterns + ";" + prefix + "(" + native_label + ");" + mime);
}

void FileDialog::update_filters() {
	filter->clear();
	processed_filters.clear();

	if (filters.size() > 1) {
		_add_all_recognized_filter();
	}
	for (const String &entry : filters) {
		_add_single_filter(entry);
	}
	const String all_files = atr(ETR("All Files")) + " (*.*)";
	filter->add_item(all_files);
	processed_filters.push_back("*.*;" + all_files + ";application/octet-stream");
}

void FileDialog::update_customization() {
	_update_make_dir_visible();
	show_hidden->set_visible(customization_flags[CUSTOMIZATION_HIDDEN_FILES]);
	layout_container->set_visible(customization_flags[CUSTOMIZATION_LAYOUT]);
	layout_separator->set_visible(customization_flags[CUSTOMIZATION_FILE_FILTER] || customization_flags[CUSTOMIZATION_FILE_SORT]);
	show_filename_filter_button->set_visible(customization_flags[CUSTOMIZATION_FILE_FILTER]);
	file_sort_button->set_visible(customization_flags[CUSTOMIZATION_FILE_SORT]);
	show_hidden_separator->set_visible(customization_flags[CUSTOMIZATION_HIDDEN_FILES] && (customization_flags[CUSTOMIZATION_LAYOUT] || customization_flags[CUSTOMIZATION_FILE_FILTER] || customization_flags[CUSTOMIZATION_FILE_SORT]));
	favorite_button->set_visible(customization_flags[CUSTOMIZATION_FAVORITES]);
	favorite_vbox->set_visible(customization_flags[CUSTOMIZATION_FAVORITES]);
	recent_vbox->set_visible(customization_flags[CUSTOMIZATION_RECENT]);
	dir_prev->set_visible(customization_flags[CUSTOMIZATION_NAVIGATION_BUTTONS]);
	dir_next->set_visible(customization_flags[CUSTOMIZATION_NAVIGATION_BUTTONS]);
	drives->set_visible(customization_flags[CUSTOMIZATION_DRIVE_SELECTOR]);
	filter->set_visible(customization_flags[CUSTOMIZATION_FILTERS]);
}

void FileDialog::clear_filename_filter() {
	set_filename_filter("");
	update_filename_filter_gui();
	invalidate();
}

void FileDialog::update_filename_filter_gui() {
	filename_filter_box->set_visible(show_filename_filter);
	if (!show_filename_filter) {
		file_name_filter.clear();
	}
	if (filename_filter->get_text() != file_name_filter) {
		filename_filter->set_text(file_name_filter);
	}
}

void FileDialog::update_filename_filter() {
	if (filename_filter->get_text() != file_name_filter) {
		set_filename_filter(filename_filter->get_text());
	}
}

void FileDialog::clear_filters() {
	filters.clear();
	update_filters();
	invalidate();
}

void FileDialog::add_filter(const String &in_filter, const String &in_description, const String &in_mime) {
	RETURN_IF_MSG(in_filter.begins_with("."), "Filter must be \"filename.extension\", can't start with dot.");
	String entry = in_filter;
	if (!in_description.is_empty() || !in_mime.is_empty()) {
		entry += " ; " + in_description;
	}
	if (!in_mime.is_empty()) {
		entry += " ; " + in_mime;
	}
	filters.push_back(entry);
	update_filters();
	invalidate();
}

void FileDialog::set_filters(const Vector<String> &in_filters) {
	if (filters == in_filters) {
		return;
	}
	filters = in_filters;
	update_filters();
	invalidate();
}

void FileDialog::set_filename_filter(const String &in_filename_filter) {
	if (file_name_filter == in_filename_filter) {
		return;
	}
	file_name_filter = in_filename_filter;
	update_filename_filter_gui();
	emit_signal(CACHED_NAME("filename_filter_changed"), filter);
	invalidate();
}

Vector<String> FileDialog::get_filters() const {
	return filters;
}

String FileDialog::get_filename_filter() const {
	return file_name_filter;
}

String FileDialog::get_current_dir() const {
	return full_dir;
}

String FileDialog::get_current_file() const {
	return filename_edit->get_text();
}

String FileDialog::get_current_path() const {
	return full_dir.path_join(filename_edit->get_text());
}

void FileDialog::set_current_dir(const String &in_dir_arg) {
	if (in_dir_arg.is_relative_path()) {
		dir_access->change_dir(OS::get_singleton()->get_resource_dir());
	}
	_change_dir(in_dir_arg);
	_push_history();
}

void FileDialog::set_current_file(const String &in_file) {
	if (filename_edit->get_text() == in_file) {
		return;
	}
	filename_edit->set_text(in_file);
	update_dir();
	invalidate();
	_focus_file_text();
}

void FileDialog::set_current_path(const String &in_path) {
	if (in_path.is_empty()) {
		return;
	}
	const String path = OS::get_singleton()->expand_path(in_path);
	const int slash = MAX(path.rfind_char('/'), path.rfind_char('\\'));
	if (slash != -1) {
		set_current_dir(path.substr(0, slash));
	}
	set_current_file(path.substr(slash + 1));
}

void FileDialog::set_root_subfolder(const String &in_root) {
	root_subfolder = in_root;
	RETURN_IF_MSG(!dir_access->dir_exists(in_root), "root_subfolder must be an existing sub-directory.");

	local_history.clear();
	local_history_pos = -1;

	dir_access->change_dir(root_subfolder);
	root_prefix = root_subfolder.is_empty() ? String() : dir_access->get_current_dir();
	invalidate();
	_update_drives();
	update_dir();
}

String FileDialog::get_root_subfolder() const {
	return root_subfolder;
}

void FileDialog::set_file_mode(FileMode in_mode) {
	RETURN_IF_BAD_INDEX((int)in_mode, 5);
	if (mode == in_mode) {
		return;
	}
	mode = in_mode;
	_apply_mode_ok_text();
	set_default_title(_get_mode_title());
	if (mode == FILE_MODE_OPEN_ANY) {
		make_dir_button->show();
	}
	_update_make_dir_visible();
	file_list->set_select_mode(mode == FILE_MODE_OPEN_FILES ? ItemList::SELECT_MULTI : ItemList::SELECT_SINGLE);
	get_ok_button()->set_disabled(_is_choice_blocked());
}

FileDialog::FileMode FileDialog::get_file_mode() const {
	return mode;
}

void FileDialog::set_display_mode(DisplayMode in_mode) {
	RETURN_IF_BAD_INDEX((int)in_mode, DISPLAY_MAX);
	if (display_mode == in_mode) {
		return;
	}
	display_mode = in_mode;
	thumbnail_mode_button->set_pressed(in_mode == DISPLAY_THUMBNAILS);
	list_mode_button->set_pressed(in_mode != DISPLAY_THUMBNAILS);
	invalidate();
}

FileDialog::DisplayMode FileDialog::get_display_mode() const {
	return display_mode;
}

void FileDialog::set_favorite_list(const PackedStringArray &in_favorites) {
	RETURN_IF_MSG(Thread::get_caller_id() != Thread::get_main_id(), "Setting favorite list can only be done on the main thread.");
	store_folders(global_favorites, in_favorites);
}

PackedStringArray FileDialog::get_favorite_list() {
	RETURN_VALUE_IF_MSG(Thread::get_caller_id() != Thread::get_main_id(), PackedStringArray(), "Getting favorite list can only be done on the main thread.");
	return copy_folders(global_favorites);
}

void FileDialog::set_recent_list(const PackedStringArray &in_recents) {
	RETURN_IF_MSG(Thread::get_caller_id() != Thread::get_main_id(), "Setting recent list can only be done on the main thread.");
	store_folders(global_recents, in_recents);
}

PackedStringArray FileDialog::get_recent_list() {
	RETURN_VALUE_IF_MSG(Thread::get_caller_id() != Thread::get_main_id(), PackedStringArray(), "Getting recent list can only be done on the main thread.");
	return copy_folders(global_recents);
}

void FileDialog::set_customization_flag_enabled(Customization p_flag, bool in_enabled) {
	RETURN_IF_BAD_INDEX(p_flag, CUSTOMIZATION_MAX);
	if (customization_flags[p_flag] == in_enabled) {
		return;
	}
	customization_flags[p_flag] = in_enabled;
	update_customization();
}

bool FileDialog::is_customization_flag_enabled(Customization p_flag) const {
	RETURN_VALUE_IF_BAD_INDEX(p_flag, CUSTOMIZATION_MAX, false);
	return customization_flags[p_flag];
}

void FileDialog::set_access(Access in_access) {
	RETURN_IF_BAD_INDEX(in_access, 3);
	if (access == in_access) {
		return;
	}
	access = in_access;
	root_prefix = "";
	root_subfolder = "";

	switch (in_access) {
		case ACCESS_FILESYSTEM: {
			dir_access = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
#ifdef ANDROID_ENABLED
			set_current_dir(OS::get_singleton()->get_system_dir(OS::SYSTEM_DIR_DESKTOP));
#endif
		} break;
		case ACCESS_RESOURCES: {
			dir_access = DirAccess::create(DirAccess::ACCESS_RESOURCES);
		} break;
		case ACCESS_USERDATA: {
			dir_access = DirAccess::create(DirAccess::ACCESS_USERDATA);
		} break;
	}
	_update_drives();
	invalidate();
	update_filters();
	update_dir();
	_update_favorite_list();
	_update_recent_list();
}

// Many changes in one frame lead to one refresh.
void FileDialog::invalidate() {
	if (!is_visible() || is_invalidating) {
		return;
	}

	is_invalidating = true;
	member_callable(this, &FileDialog::_invalidate).call_deferred();
}

void FileDialog::_invalidate() {
	if (!is_invalidating) {
		return;
	}

	update_file_list();
	get_ok_button()->set_disabled(_is_choice_blocked());

	if (ensure_visible_after_invalidating) {
		file_list->ensure_current_is_visible();
		ensure_visible_after_invalidating = false;
	}
	is_invalidating = false;
}

void FileDialog::_set_toolbar_icon(Button *in_button, const Ref<Texture2D> &in_icon) {
	in_button->set_button_icon(in_icon);

	in_button->begin_bulk_theme_override();
	in_button->add_theme_color_override(CACHED_NAME("icon_normal_color"), theme_cache.icon_normal_color);
	in_button->add_theme_color_override(CACHED_NAME("icon_hover_color"), theme_cache.icon_hover_color);
	in_button->add_theme_color_override(CACHED_NAME("icon_focus_color"), theme_cache.icon_focus_color);
	in_button->add_theme_color_override(CACHED_NAME("icon_pressed_color"), theme_cache.icon_pressed_color);
	in_button->end_bulk_theme_override();
}

void FileDialog::_update_make_dir_visible() {
	can_create_folders = customization_flags[CUSTOMIZATION_CREATE_FOLDER] && mode != FILE_MODE_OPEN_FILE && mode != FILE_MODE_OPEN_FILES;
	make_dir_container->set_visible(can_create_folders);
}

FileDialog::Access FileDialog::get_access() const {
	return access;
}

void FileDialog::_make_dir_confirm() {
	const String name = new_dir_name->get_text().strip_edges();
	if (dir_access->make_dir(name) == OK) {
		_dir_contents_changed();
		_change_dir(name);
		update_filters();
		_push_history();
	} else {
		mkdirerr->popup_centered(Size2(250, 50));
	}
	new_dir_name->set_text("");
}

void FileDialog::_make_dir() {
	make_dir_dialog->popup_centered(Size2(250, 80));
	new_dir_name->grab_focus();
}

void FileDialog::_select_drive(int in_idx_arg) {
	const Dictionary entry_meta = drives->get_popup()->get_item_metadata(in_idx_arg);
	drives->set_text(entry_meta["name"]);
	selected_drive = in_idx_arg;

	_change_dir(entry_meta["path"]);
	filename_edit->set_text("");
	_push_history();
}

void FileDialog::_change_dir(const String &in_new_dir) {
	if (access == ACCESS_RESOURCES && in_new_dir.begins_with("user://")) {
		RETURN_AFTER_ERROR_MSG("Can't change to userdata folder when using ACCESS_RESOURCES.");
	} else if (access == ACCESS_USERDATA && in_new_dir.begins_with("res://")) {
		RETURN_AFTER_ERROR_MSG("Can't change to resources folder when using ACCESS_USERDATA.");
	}

	const String previous = dir_access->get_current_dir();
	dir_access->change_dir(in_new_dir);
	// The root folder is as far up as the dialog goes.
	if (!root_prefix.is_empty() && !dir_access->get_current_dir().begins_with(root_prefix)) {
		dir_access->change_dir(previous);
		return;
	}

	invalidate();
	update_dir();
}

HashMap<int, String> FileDialog::_get_reachable_drives() {
	HashMap<int, String> reachable;
	const int count = dir_access->get_drive_count();
	for (int i = 0; i < count; i++) {
		const String drive = dir_access->get_drive(i);
		if (root_prefix.is_empty() || drive.begins_with(root_prefix)) {
			reachable[i] = drive;
		}
	}
	return reachable;
}

// Drives that are shortcuts sit after the path field. Real drives sit before it.
void FileDialog::_place_drive_button() {
	Entity *parent_node = drives->get_parent();
	if (parent_node) {
		parent_node->remove_child(drives);
	}
	(dir_access->drives_are_shortcuts() ? shortcuts_container : drives_container)->add_child(drives);
	drives->show();
}

void FileDialog::_add_drive_item(int in_drive, const String &in_path) {
	PopupMenu *menu = drives->get_popup();
	const String label = dir_access->get_drive_label(in_drive);
	menu->add_item(label.is_empty() ? in_path : in_path + " (" + label + ")");
	menu->set_item_tooltip(-1, in_path);
	menu->set_item_metadata(-1, make_drive_metadata(in_drive, in_path, in_path));
}

void FileDialog::_update_drives(bool in_select) {
	if (access != ACCESS_FILESYSTEM) {
		drives->hide();
		return;
	}
	const HashMap<int, String> reachable = _get_reachable_drives();
	if (reachable.is_empty()) {
		drives->hide();
		return;
	}

	const int current = dir_access->get_current_drive();
	drives->get_popup()->clear();
	_place_drive_button();
	for (const KeyValue<int, String> &drive : reachable) {
		_add_drive_item(drive.key, drive.value);
		if (in_select && drive.key == current) {
			drives->set_text(drive.value);
			selected_drive = drives->get_popup()->get_item_count() - 1;
		}
	}
}

void FileDialog::_sort_option_selected(int in_option) {
	for (int i = 0; i < int(FileSortOption::MAX); i++) {
		file_sort_button->get_popup()->set_item_checked(i, (i == in_option));
	}
	file_sort = FileSortOption(in_option);
	ensure_visible_after_invalidating = true;
	invalidate();
}

void FileDialog::_favorite_selected(int in_item) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_item, global_favorites.size());
	_change_dir(favorite_list->get_item_metadata(in_item));
	_push_history();
}

// Adds the folder on show to the favorites, or takes it out.
void FileDialog::_favorite_pressed() {
	const String folder = with_trailing_slash(get_current_dir());
	if (_path_matches_access(folder) && global_favorites.has(folder)) {
		global_favorites.erase(folder);
	} else {
		global_favorites.push_back(folder);
	}
	favorites_changed = true;
	_update_favorite_list();
}

void FileDialog::_favorite_move_up() {
	const int current = favorite_list->get_current();
	if (current > 0) {
		_swap_favorite_rows(current - 1, current);
	}
}

void FileDialog::_favorite_move_down() {
	const int current = favorite_list->get_current();
	if (current != -1 && current < favorite_list->get_item_count() - 1) {
		_swap_favorite_rows(current, current + 1);
	}
}

// The sidebar shows part of the shared list, so rows are swapped by what they hold.
void FileDialog::_swap_favorite_rows(int in_first, int in_second) {
	const int64_t first = global_favorites.find(favorite_list->get_item_metadata(in_first));
	const int64_t second = global_favorites.find(favorite_list->get_item_metadata(in_second));
	if (first == -1 || second == -1) {
		return;
	}
	SWAP(global_favorites[first], global_favorites[second]);
	favorites_changed = true;
	_update_favorite_list();
}

bool FileDialog::_is_reachable(const String &in_folder) const {
	return _path_matches_access(in_folder) && in_folder.begins_with(root_prefix);
}

// Forgets the folders this dialog can reach that no longer exist.
void FileDialog::_drop_missing_folders(LocalVector<String> &r_folders) {
	for (uint32_t i = 0; i < r_folders.size();) {
		if (_is_reachable(r_folders[i]) && !dir_access->dir_exists(r_folders[i])) {
			r_folders.remove_at(i);
		} else {
			i++;
		}
	}
}

void FileDialog::_add_folder_shortcut(ItemList *in_list, const String &in_folder) {
	in_list->add_item(get_folder_label(in_folder), theme_cache.folder);
	in_list->set_item_tooltip(-1, in_folder);
	in_list->set_item_metadata(-1, in_folder);
	in_list->set_item_icon_modulate(-1, _get_folder_color(in_folder));
}

void FileDialog::_update_favorite_list() {
	favorite_list->clear();
	favorite_button->set_pressed(false);
	_drop_missing_folders(global_favorites);

	const String current = get_current_dir();
	int current_row = -1;
	for (const String &folder : global_favorites) {
		if (!_is_reachable(folder)) {
			continue;
		}
		const int row = favorite_list->get_item_count();
		if (folder == current || (current_row == -1 && folder == current + "/")) {
			current_row = row;
		}
		_add_folder_shortcut(favorite_list, folder);
	}

	if (current_row != -1) {
		favorite_button->set_pressed(true);
		favorite_list->set_current(current_row);
		recent_list->deselect_all();
	}
	_update_fav_buttons();
}

void FileDialog::_update_fav_buttons() {
	const int current = favorite_list->get_current();
	fav_up_button->set_disabled(current < 1);
	fav_down_button->set_disabled(current == -1 || current >= favorite_list->get_item_count() - 1);
}

void FileDialog::_recent_selected(int in_item) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_item, global_recents.size());
	_change_dir(recent_list->get_item_metadata(in_item));
	_push_history();
}

// Puts the folder on show at the head of the recent ones.
void FileDialog::_save_to_recent() {
	const String folder = with_trailing_slash(get_current_dir());

	// Only the folders of this access count towards the limit.
	int kept = 0;
	for (uint32_t i = 0; i < global_recents.size();) {
		if (!_path_matches_access(global_recents[i])) {
			i++;
		} else if (global_recents[i] == folder || kept >= MAX_RECENTS - 1) {
			global_recents.remove_at(i);
		} else {
			kept++;
			i++;
		}
	}
	global_recents.insert(0, folder);
	recents_changed = true;

	_update_recent_list();
}

void FileDialog::_update_recent_list() {
	recent_list->clear();
	_drop_missing_folders(global_recents);
	for (const String &folder : global_recents) {
		if (_is_reachable(folder)) {
			_add_folder_shortcut(recent_list, folder);
		}
	}
}

bool FileDialog::_path_matches_access(const String &in_path) const {
	switch (access) {
		case ACCESS_RESOURCES:
			return in_path.begins_with("res://");
		case ACCESS_USERDATA:
			return in_path.begins_with("user://");
		case ACCESS_FILESYSTEM:
			break;
	}
	return !in_path.begins_with("res://") && !in_path.begins_with("user://");
}

TypedArray<Dictionary> FileDialog::_get_options() const {
	TypedArray<Dictionary> result;
	for (const Option &option : options) {
		Dictionary entry;
		entry["name"] = option.name;
		entry["values"] = option.values;
		entry["default"] = (int)selected_options.get(option.name, option.default_idx);
		result.push_back(entry);
	}
	return result;
}

void FileDialog::_option_changed_checkbox_toggled(bool in_pressed, const String &in_name_arg) {
	if (selected_options.has(in_name_arg)) {
		selected_options[in_name_arg] = in_pressed;
	}
}

void FileDialog::_option_changed_item_selected(int in_idx_arg, const String &in_name_arg) {
	if (selected_options.has(in_name_arg)) {
		selected_options[in_name_arg] = in_idx_arg;
	}
}

void FileDialog::_add_checkbox_option(const Option &in_option) {
	CheckBox *box = heap_new(CheckBox);
	box->set_text(in_option.name);
	box->set_accessibility_name(in_option.name);
	box->set_pressed(in_option.default_idx);
	flow_checkbox_options->add_child(box);
	box->connect(SCENE_NAME(toggled), member_callable(this, &FileDialog::_option_changed_checkbox_toggled).bind(in_option.name));
	selected_options[in_option.name] = (bool)in_option.default_idx;
}

void FileDialog::_add_choice_option(const Option &in_option) {
	add_label(grid_select_options, in_option.name);

	OptionButton *list = heap_new(OptionButton);
	for (const String &value : in_option.values) {
		list->add_item(value);
	}
	list->set_accessibility_name(in_option.name);
	list->select(in_option.default_idx);
	grid_select_options->add_child(list);
	list->connect(SCENE_NAME(item_selected), member_callable(this, &FileDialog::_option_changed_item_selected).bind(in_option.name));
	selected_options[in_option.name] = in_option.default_idx;
}

void FileDialog::_update_option_controls() {
	if (!options_dirty) {
		return;
	}
	options_dirty = false;

	discard_children(flow_checkbox_options);
	discard_children(grid_select_options);
	selected_options.clear();

	for (const Option &option : options) {
		if (option.values.is_empty()) {
			_add_checkbox_option(option);
		} else {
			_add_choice_option(option);
		}
	}
}

Dictionary FileDialog::get_selected_options() const {
	return selected_options;
}

String FileDialog::get_option_name(int in_option) const {
	RETURN_VALUE_IF_BAD_INDEX(in_option, options.size(), String());
	return options[in_option].name;
}

Vector<String> FileDialog::get_option_values(int in_option) const {
	RETURN_VALUE_IF_BAD_INDEX(in_option, options.size(), Vector<String>());
	return options[in_option].values;
}

int FileDialog::get_option_default(int in_option) const {
	RETURN_VALUE_IF_BAD_INDEX(in_option, options.size(), -1);
	return options[in_option].default_idx;
}

// A negative index counts from the end.
int FileDialog::_wrap_option_index(int in_option) const {
	return in_option < 0 ? in_option + get_option_count() : in_option;
}

// The controls of a hidden dialog are rebuilt when it is next shown.
void FileDialog::_options_changed() {
	options_dirty = true;
	if (is_visible()) {
		_update_option_controls();
	}
}

void FileDialog::set_option_name(int in_option, const String &in_name_arg) {
	in_option = _wrap_option_index(in_option);
	RETURN_IF_BAD_INDEX(in_option, options.size());
	options.write[in_option].name = in_name_arg;
	_options_changed();
}

void FileDialog::set_option_values(int in_option, const Vector<String> &in_values_arg) {
	in_option = _wrap_option_index(in_option);
	RETURN_IF_BAD_INDEX(in_option, options.size());
	Option &option = options.write[in_option];
	option.values = in_values_arg;
	option.default_idx = clamp_option_default(option.values, option.default_idx);
	_options_changed();
}

void FileDialog::set_option_default(int in_option, int in_index) {
	in_option = _wrap_option_index(in_option);
	RETURN_IF_BAD_INDEX(in_option, options.size());
	Option &option = options.write[in_option];
	option.default_idx = clamp_option_default(option.values, in_index);
	_options_changed();
}

void FileDialog::add_option(const String &in_name_arg, const Vector<String> &in_values_arg, int in_index) {
	Option option;
	option.name = in_name_arg;
	option.values = in_values_arg;
	option.default_idx = clamp_option_default(in_values_arg, in_index);
	options.push_back(option);
	_options_changed();
}

void FileDialog::set_option_count(int in_count) {
	RETURN_IF(in_count < 0);

	if (options.size() == in_count) {
		return;
	}
	options.resize(in_count);

	options_dirty = true;
	notify_property_list_changed();
	if (is_visible()) {
		_update_option_controls();
	}
}

int FileDialog::get_option_count() const {
	return options.size();
}

void FileDialog::register_members() {
	ClassRegistry::bind_method(D_METHOD("_cancel_pressed"), &FileDialog::_cancel_pressed);

	ClassRegistry::bind_method(D_METHOD("clear_filters"), &FileDialog::clear_filters);
	ClassRegistry::bind_method(D_METHOD("add_filter", "filter", "description", "mime_type"), &FileDialog::add_filter, DEFVAL(""), DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("set_filters", "filters"), &FileDialog::set_filters);
	ClassRegistry::bind_method(D_METHOD("get_filters"), &FileDialog::get_filters);
	ClassRegistry::bind_method(D_METHOD("clear_filename_filter"), &FileDialog::clear_filename_filter);
	ClassRegistry::bind_method(D_METHOD("set_filename_filter", "filter"), &FileDialog::set_filename_filter);
	ClassRegistry::bind_method(D_METHOD("get_filename_filter"), &FileDialog::get_filename_filter);
	ClassRegistry::bind_method(D_METHOD("get_option_name", "option"), &FileDialog::get_option_name);
	ClassRegistry::bind_method(D_METHOD("get_option_values", "option"), &FileDialog::get_option_values);
	ClassRegistry::bind_method(D_METHOD("get_option_default", "option"), &FileDialog::get_option_default);
	ClassRegistry::bind_method(D_METHOD("set_option_name", "option", "name"), &FileDialog::set_option_name);
	ClassRegistry::bind_method(D_METHOD("set_option_values", "option", "values"), &FileDialog::set_option_values);
	ClassRegistry::bind_method(D_METHOD("set_option_default", "option", "default_value_index"), &FileDialog::set_option_default);
	ClassRegistry::bind_method(D_METHOD("set_option_count", "count"), &FileDialog::set_option_count);
	ClassRegistry::bind_method(D_METHOD("get_option_count"), &FileDialog::get_option_count);
	ClassRegistry::bind_method(D_METHOD("add_option", "name", "values", "default_value_index"), &FileDialog::add_option);
	ClassRegistry::bind_method(D_METHOD("get_selected_options"), &FileDialog::get_selected_options);
	ClassRegistry::bind_method(D_METHOD("get_current_dir"), &FileDialog::get_current_dir);
	ClassRegistry::bind_method(D_METHOD("get_current_file"), &FileDialog::get_current_file);
	ClassRegistry::bind_method(D_METHOD("get_current_path"), &FileDialog::get_current_path);
	ClassRegistry::bind_method(D_METHOD("set_current_dir", "dir"), &FileDialog::set_current_dir);
	ClassRegistry::bind_method(D_METHOD("set_current_file", "file"), &FileDialog::set_current_file);
	ClassRegistry::bind_method(D_METHOD("set_current_path", "path"), &FileDialog::set_current_path);
	ClassRegistry::bind_method(D_METHOD("set_file_mode", "mode"), &FileDialog::set_file_mode);
	ClassRegistry::bind_method(D_METHOD("get_file_mode"), &FileDialog::get_file_mode);
	ClassRegistry::bind_method(D_METHOD("set_display_mode", "mode"), &FileDialog::set_display_mode);
	ClassRegistry::bind_method(D_METHOD("get_display_mode"), &FileDialog::get_display_mode);
	ClassRegistry::bind_method(D_METHOD("get_vbox"), &FileDialog::get_vbox);
	ClassRegistry::bind_method(D_METHOD("get_line_edit"), &FileDialog::get_line_edit);
	ClassRegistry::bind_method(D_METHOD("set_access", "access"), &FileDialog::set_access);
	ClassRegistry::bind_method(D_METHOD("get_access"), &FileDialog::get_access);
	ClassRegistry::bind_method(D_METHOD("set_root_subfolder", "dir"), &FileDialog::set_root_subfolder);
	ClassRegistry::bind_method(D_METHOD("get_root_subfolder"), &FileDialog::get_root_subfolder);
	ClassRegistry::bind_method(D_METHOD("set_show_hidden_files", "show"), &FileDialog::set_show_hidden_files);
	ClassRegistry::bind_method(D_METHOD("is_showing_hidden_files"), &FileDialog::is_showing_hidden_files);
	ClassRegistry::bind_method(D_METHOD("set_use_native_dialog", "native"), &FileDialog::set_use_native_dialog);
	ClassRegistry::bind_method(D_METHOD("get_use_native_dialog"), &FileDialog::get_use_native_dialog);
	ClassRegistry::bind_method(D_METHOD("set_customization_flag_enabled", "flag", "enabled"), &FileDialog::set_customization_flag_enabled);
	ClassRegistry::bind_method(D_METHOD("is_customization_flag_enabled", "flag"), &FileDialog::is_customization_flag_enabled);
	ClassRegistry::bind_method(D_METHOD("deselect_all"), &FileDialog::deselect_all);

	ClassRegistry::bind_static_method("FileDialog", D_METHOD("set_favorite_list", "favorites"), &FileDialog::set_favorite_list);
	ClassRegistry::bind_static_method("FileDialog", D_METHOD("get_favorite_list"), &FileDialog::get_favorite_list);
	ClassRegistry::bind_static_method("FileDialog", D_METHOD("set_recent_list", "recents"), &FileDialog::set_recent_list);
	ClassRegistry::bind_static_method("FileDialog", D_METHOD("get_recent_list"), &FileDialog::get_recent_list);
	ClassRegistry::bind_static_method("FileDialog", D_METHOD("set_get_icon_callback", "callback"), &FileDialog::set_get_icon_callback);
	ClassRegistry::bind_static_method("FileDialog", D_METHOD("set_get_thumbnail_callback", "callback"), &FileDialog::set_get_thumbnail_callback);

	ClassRegistry::bind_method(D_METHOD("popup_file_dialog"), &FileDialog::popup_file_dialog);
	ClassRegistry::bind_method(D_METHOD("invalidate"), &FileDialog::invalidate);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "file_mode", PROPERTY_HINT_ENUM, "Open File,Open Files,Open Folder,Open Any,Save"), "set_file_mode", "get_file_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "display_mode", PROPERTY_HINT_ENUM, "Thumbnails,List"), "set_display_mode", "get_display_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "access", PROPERTY_HINT_ENUM, "Resources,User Data,File System"), "set_access", "get_access");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "root_subfolder"), "set_root_subfolder", "get_root_subfolder");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "filters"), "set_filters", "get_filters");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "filename_filter"), "set_filename_filter", "get_filename_filter");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_hidden_files"), "set_show_hidden_files", "is_showing_hidden_files");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_native_dialog"), "set_use_native_dialog", "get_use_native_dialog");

	ADD_ARRAY_COUNT("Options", "option_count", "set_option_count", "get_option_count", "option_");

	ADD_GROUP("Customization", "");
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "hidden_files_toggle_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_HIDDEN_FILES);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "file_filter_toggle_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_FILE_FILTER);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "file_sort_options_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_FILE_SORT);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "folder_creation_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_CREATE_FOLDER);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "favorites_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_FAVORITES);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "recent_list_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_RECENT);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "layout_toggle_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_LAYOUT);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "overwrite_warning_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_OVERWRITE_WARNING);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "deleting_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_DELETE);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "navigation_buttons_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_NAVIGATION_BUTTONS);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "drive_selector_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_DRIVE_SELECTOR);
	ADD_PROPERTYI(PropertyInfo(Variant::BOOL, "filters_enabled"), "set_customization_flag_enabled", "is_customization_flag_enabled", CUSTOMIZATION_FILTERS);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "current_dir", PROPERTY_HINT_DIR, "", PROPERTY_USAGE_NONE), "set_current_dir", "get_current_dir");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "current_file", PROPERTY_HINT_FILE_PATH, "*", PROPERTY_USAGE_NONE), "set_current_file", "get_current_file");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "current_path", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_current_path", "get_current_path");

	ADD_SIGNAL(MethodInfo("file_selected", PropertyInfo(Variant::STRING, "path")));
	ADD_SIGNAL(MethodInfo("files_selected", PropertyInfo(Variant::PACKED_STRING_ARRAY, "paths")));
	ADD_SIGNAL(MethodInfo("dir_selected", PropertyInfo(Variant::STRING, "dir")));
	ADD_SIGNAL(MethodInfo("filename_filter_changed", PropertyInfo(Variant::STRING, "filter")));

	BIND_ENUM_VALUE(FILE_MODE_OPEN_FILE);
	BIND_ENUM_VALUE(FILE_MODE_OPEN_FILES);
	BIND_ENUM_VALUE(FILE_MODE_OPEN_DIR);
	BIND_ENUM_VALUE(FILE_MODE_OPEN_ANY);
	BIND_ENUM_VALUE(FILE_MODE_SAVE_FILE);

	BIND_ENUM_VALUE(ACCESS_RESOURCES);
	BIND_ENUM_VALUE(ACCESS_USERDATA);
	BIND_ENUM_VALUE(ACCESS_FILESYSTEM);

	BIND_ENUM_VALUE(DISPLAY_THUMBNAILS);
	BIND_ENUM_VALUE(DISPLAY_LIST);

	BIND_ENUM_VALUE(CUSTOMIZATION_HIDDEN_FILES);
	BIND_ENUM_VALUE(CUSTOMIZATION_CREATE_FOLDER);
	BIND_ENUM_VALUE(CUSTOMIZATION_FILE_FILTER);
	BIND_ENUM_VALUE(CUSTOMIZATION_FILE_SORT);
	BIND_ENUM_VALUE(CUSTOMIZATION_FAVORITES);
	BIND_ENUM_VALUE(CUSTOMIZATION_RECENT);
	BIND_ENUM_VALUE(CUSTOMIZATION_LAYOUT);
	BIND_ENUM_VALUE(CUSTOMIZATION_OVERWRITE_WARNING);
	BIND_ENUM_VALUE(CUSTOMIZATION_DELETE);
	BIND_ENUM_VALUE(CUSTOMIZATION_NAVIGATION_BUTTONS);
	BIND_ENUM_VALUE(CUSTOMIZATION_DRIVE_SELECTOR);
	BIND_ENUM_VALUE(CUSTOMIZATION_FILTERS);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, FileDialog, thumbnail_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, parent_folder);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, forward_folder);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, back_folder);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, reload);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, favorite);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, toggle_hidden);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, folder);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, toggle_filename_filter);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, file);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, create_folder);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, sort);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, favorite_up);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, favorite_down);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, thumbnail_mode);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, list_mode);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, file_thumbnail);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, folder_thumbnail);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, menu_copy_path);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, menu_delete);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, menu_refresh);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, menu_new_folder);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, menu_show_in_file_manager);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, FileDialog, menu_open_bundle);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, FileDialog, folder_icon_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, FileDialog, file_icon_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, FileDialog, file_disabled_color);

	// TODO: Define own colors?
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, FileDialog, icon_normal_color, "icon_normal_color", "Button");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, FileDialog, icon_hover_color, "icon_hover_color", "Button");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, FileDialog, icon_focus_color, "icon_focus_color", "Button");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_COLOR, FileDialog, icon_pressed_color, "icon_pressed_color", "Button");

	Option defaults;

	base_property_helper.set_prefix("option_");
	base_property_helper.set_array_length_getter(&FileDialog::get_option_count);
	base_property_helper.register_property(PropertyInfo(Variant::STRING, "name"), defaults.name, &FileDialog::set_option_name, &FileDialog::get_option_name);
	base_property_helper.register_property(PropertyInfo(Variant::PACKED_STRING_ARRAY, "values"), defaults.values, &FileDialog::set_option_values, &FileDialog::get_option_values);
	base_property_helper.register_property(PropertyInfo(Variant::INT, "default"), defaults.default_idx, &FileDialog::set_option_default, &FileDialog::get_option_default);
	PropertyListHelper::register_base_helper(get_static_class_name(), &base_property_helper);

	ADD_CLASS_DEPENDENCY("Button");
	ADD_CLASS_DEPENDENCY("ConfirmationDialog");
	ADD_CLASS_DEPENDENCY("LineEdit");
	ADD_CLASS_DEPENDENCY("OptionButton");
	ADD_CLASS_DEPENDENCY("Tree");
}

void FileDialog::set_show_hidden_files(bool in_show) {
	if (show_hidden_files == in_show) {
		return;
	}
	show_hidden->set_pressed_no_signal(in_show);
	show_hidden_files = in_show;
	invalidate();
}

void FileDialog::set_show_filename_filter(bool in_show) {
	if (in_show == show_filename_filter) {
		return;
	}
	if (in_show) {
		filename_filter->grab_focus();
	} else if (filename_filter->has_focus()) {
		member_callable((Control *)file_list, &Control::grab_focus).call_deferred(false);
	}
	show_filename_filter = in_show;
	update_filename_filter_gui();
	invalidate();
}

bool FileDialog::get_show_filename_filter() const {
	return show_filename_filter;
}

bool FileDialog::is_showing_hidden_files() const {
	return show_hidden_files;
}

void FileDialog::set_default_show_hidden_files(bool in_show) {
	default_show_hidden_files = in_show;
}

void FileDialog::set_default_display_mode(DisplayMode in_mode) {
	default_display_mode = in_mode;
}

void FileDialog::set_get_icon_callback(const Callable &in_callback) {
	get_icon_callback = in_callback;
}

void FileDialog::set_get_thumbnail_callback(const Callable &in_callback) {
	get_thumbnail_callback = in_callback;
}

void FileDialog::set_use_native_dialog(bool in_native) {
	use_native_dialog = in_native;
	_switch_to_native_popup();
}

bool FileDialog::get_use_native_dialog() const {
	return use_native_dialog;
}

void FileDialog::_bind_shortcuts() {
	const struct {
		ItemMenu action;
		const char *input;
	} bindings[] = {
		{ ITEM_MENU_DELETE, "ui_filedialog_delete" },
		{ ITEM_MENU_GO_UP, "ui_filedialog_up_one_level" },
		{ ITEM_MENU_REFRESH, "ui_filedialog_refresh" },
		{ ITEM_MENU_TOGGLE_HIDDEN, "ui_filedialog_show_hidden" },
		{ ITEM_MENU_FIND, "ui_filedialog_find" },
		{ ITEM_MENU_FOCUS_PATH, "ui_filedialog_focus_path" },
	};
	for (const auto &binding : bindings) {
		action_shortcuts[binding.action] = Shortcut::make_from_action(binding.input);
	}
}

void FileDialog::_build_navigation(HBoxContainer *in_toolbar) {
	dir_prev = add_flat_button(in_toolbar, ETR("Go to previous folder."));
	dir_prev->connect(SCENE_NAME(pressed), member_callable(this, &FileDialog::_go_back));

	dir_next = add_flat_button(in_toolbar, ETR("Go to next folder."));
	dir_next->connect(SCENE_NAME(pressed), member_callable(this, &FileDialog::_go_forward));

	dir_up = add_flat_button(in_toolbar, ETR("Go to parent folder."));
	dir_up->set_shortcut(action_shortcuts[ITEM_MENU_GO_UP]);
	dir_up->connect(SCENE_NAME(pressed), member_callable(this, &FileDialog::_go_up));

	add_label(in_toolbar, ETR("Path:"));
}

void FileDialog::_build_path_field(HBoxContainer *in_toolbar) {
	drives_container = heap_new(HBoxContainer);
	in_toolbar->add_child(drives_container);

	drives = heap_new(MenuButton);
	drives->set_flat(false);
	drives->get_popup()->connect("index_pressed", member_callable(this, &FileDialog::_select_drive));
	drives->set_accessibility_name(ETR("Drive"));
	in_toolbar->add_child(drives);

	directory_edit = add_path_field(in_toolbar, ETR("Path:"));
	directory_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &FileDialog::_dir_submitted));

	shortcuts_container = heap_new(HBoxContainer);
	in_toolbar->add_child(shortcuts_container);
}

void FileDialog::_build_folder_buttons(HBoxContainer *in_toolbar) {
	refresh_button = add_flat_button(in_toolbar, ETR("Refresh files."));
	refresh_button->set_shortcut(action_shortcuts[ITEM_MENU_REFRESH]);
	refresh_button->connect(SCENE_NAME(pressed), member_callable(this, &FileDialog::update_file_list));

	favorite_button = add_flat_button(in_toolbar, ETR("(Un)favorite current folder."));
	favorite_button->connect(SCENE_NAME(pressed), member_callable(this, &FileDialog::_favorite_pressed));

	make_dir_container = heap_new(HBoxContainer);
	in_toolbar->add_child(make_dir_container);
	make_dir_container->add_child(heap_new(VSeparator));

	make_dir_button = add_flat_button(make_dir_container, ETR("Create a new folder."));
	make_dir_button->connect(SCENE_NAME(pressed), member_callable(this, &FileDialog::_make_dir));
}

// History, the path and the actions on the folder.
void FileDialog::_build_top_toolbar() {
	HBoxContainer *toolbar = heap_new(HBoxContainer);
	main_vbox->add_child(toolbar);
	_build_navigation(toolbar);
	_build_path_field(toolbar);
	_build_folder_buttons(toolbar);
}

void FileDialog::_build_favorites(Control *in_sidebar) {
	favorite_vbox = heap_new(VBoxContainer);
	favorite_vbox->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	in_sidebar->add_child(favorite_vbox);

	HBoxContainer *header = heap_new(HBoxContainer);
	favorite_vbox->add_child(header);

	Label *heading = add_label(header, ETR("Favorites:"));
	heading->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	heading->set_theme_type_variation("HeaderSmall");

	fav_up_button = add_flat_button(header, String());
	fav_up_button->connect(SCENE_NAME(pressed), member_callable(this, &FileDialog::_favorite_move_up));

	fav_down_button = add_flat_button(header, String());
	fav_down_button->connect(SCENE_NAME(pressed), member_callable(this, &FileDialog::_favorite_move_down));

	favorite_list = add_path_list(favorite_vbox, ETR("Favorites:"));
	favorite_list->connect(SCENE_NAME(item_selected), member_callable(this, &FileDialog::_favorite_selected));
}

void FileDialog::_build_recents(Control *in_sidebar) {
	recent_vbox = heap_new(VBoxContainer);
	recent_vbox->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	in_sidebar->add_child(recent_vbox);

	add_label(recent_vbox, ETR("Recent:"))->set_theme_type_variation("HeaderSmall");

	recent_list = add_path_list(recent_vbox, ETR("Recent:"));
	recent_list->connect(SCENE_NAME(item_selected), member_callable(this, &FileDialog::_recent_selected));
}

void FileDialog::_build_sidebar(Control *in_split) {
	VSplitContainer *sidebar = heap_new(VSplitContainer);
	in_split->add_child(sidebar);
	_build_favorites(sidebar);
	_build_recents(sidebar);
}

// The thumbnail and list buttons behave as one radio pair.
Button *FileDialog::_add_layout_button(const String &in_tooltip, const Ref<ButtonGroup> &in_group, DisplayMode in_mode) {
	Button *button = add_flat_button(layout_container, in_tooltip);
	button->set_toggle_mode(true);
	button->set_button_group(in_group);
	button->connect(SCENE_NAME(pressed), member_callable(this, &FileDialog::set_display_mode).bind(in_mode));
	return button;
}

void FileDialog::_build_layout_buttons() {
	Ref<ButtonGroup> group;
	group.instantiate();

	thumbnail_mode_button = _add_layout_button(ETR("View items as a grid of thumbnails."), group, DISPLAY_THUMBNAILS);
	thumbnail_mode_button->set_pressed(true);
	list_mode_button = _add_layout_button(ETR("View items as a list."), group, DISPLAY_LIST);

	layout_separator = heap_new(VSeparator);
	layout_container->add_child(layout_separator);
}

void FileDialog::_build_sort_button(HBoxContainer *in_toolbar) {
	file_sort_button = heap_new(MenuButton);
	file_sort_button->set_flat(false);
	file_sort_button->set_theme_type_variation("FlatMenuButton");
	file_sort_button->set_tooltip_text(ETR("Sort files"));

	// In the order of FileSortOption, so that a row number is its option.
	const String labels[] = {
		ETR("Sort by Name (Ascending)"),
		ETR("Sort by Name (Descending)"),
		ETR("Sort by Type (Ascending)"),
		ETR("Sort by Type (Descending)"),
		ETR("Sort by Modified Time (Newest First)"),
		ETR("Sort by Modified Time (Oldest First)"),
	};
	PopupMenu *menu = file_sort_button->get_popup();
	for (int i = 0; i < int(FileSortOption::MAX); i++) {
		menu->add_radio_check_item(labels[i], i);
	}
	menu->set_item_checked(0, true);
	in_toolbar->add_child(file_sort_button);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &FileDialog::_sort_option_selected));
}

// Controls for how the files are listed.
void FileDialog::_build_view_toolbar(VBoxContainer *in_panel) {
	HBoxContainer *toolbar = heap_new(HBoxContainer);
	in_panel->add_child(toolbar);

	Label *heading = add_label(toolbar, ETR("Directories & Files:"));
	heading->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	heading->set_theme_type_variation("HeaderSmall");

	show_hidden = add_flat_button(toolbar, ETR("Toggle the visibility of hidden files."));
	show_hidden->set_toggle_mode(true);
	show_hidden->set_pressed(is_showing_hidden_files());
	show_hidden->set_shortcut(action_shortcuts[ITEM_MENU_TOGGLE_HIDDEN]);
	show_hidden->connect(SCENE_NAME(toggled), member_callable(this, &FileDialog::set_show_hidden_files));

	show_hidden_separator = heap_new(VSeparator);
	toolbar->add_child(show_hidden_separator);

	layout_container = heap_new(HBoxContainer);
	toolbar->add_child(layout_container);
	_build_layout_buttons();

	show_filename_filter_button = add_flat_button(toolbar, ETR("Toggle the visibility of the filter for file names."));
	show_filename_filter_button->set_toggle_mode(true);
	show_filename_filter_button->set_shortcut(action_shortcuts[ITEM_MENU_FIND]);
	show_filename_filter_button->connect(SCENE_NAME(toggled), member_callable(this, &FileDialog::set_show_filename_filter));

	_build_sort_button(toolbar);
}

void FileDialog::_build_file_list(VBoxContainer *in_panel) {
	file_list = add_path_list(in_panel, ETR("Directories & Files:"));
	file_list->set_allow_rmb_select(true);
	file_list->connect("multi_selected", member_callable(this, &FileDialog::_file_list_multi_selected));
	file_list->connect("item_selected", member_callable(this, &FileDialog::_file_list_selected));
	file_list->connect("item_activated", member_callable(this, &FileDialog::_file_list_item_activated));
	file_list->connect("item_clicked", member_callable(this, &FileDialog::_item_clicked));
	file_list->connect("empty_clicked", member_callable(this, &FileDialog::_empty_clicked));

	// Covers the list when the folder cannot be read.
	message = heap_new(Label);
	message->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	message->hide();
	message->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	message->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	message->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	file_list->add_child(message);
}

void FileDialog::_build_name_filter(VBoxContainer *in_panel) {
	filename_filter_box = heap_new(HBoxContainer);
	filename_filter_box->set_visible(false);
	in_panel->add_child(filename_filter_box);
	add_label(filename_filter_box, ETR("Filter:"));

	filename_filter = add_path_field(filename_filter_box, ETR("Filename Filter:"));
	filename_filter->set_stretch_ratio(4);
	filename_filter->set_clear_button_enabled(true);
	filename_filter->connect(SCENE_NAME(text_changed), member_callable(this, &FileDialog::_filename_filter_changed).unbind(1));
	filename_filter->connect(SCENE_NAME(text_submitted), member_callable(this, &FileDialog::_filename_filter_selected).unbind(1));
}

void FileDialog::_build_file_name_row(VBoxContainer *in_panel) {
	file_box = heap_new(HBoxContainer);
	in_panel->add_child(file_box);
	add_label(file_box, ETR("File:"));

	filename_edit = add_path_field(file_box, ETR("File:"));
	filename_edit->set_stretch_ratio(4);
	filename_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &FileDialog::_action_pressed).unbind(1));

	filter = heap_new(OptionButton);
	filter->set_stretch_ratio(3);
	filter->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	// Long lists of extensions would otherwise widen the dialog.
	filter->set_clip_text(true);
	filter->set_fit_to_longest_item(false);
	file_box->add_child(filter);
	filter->connect(SCENE_NAME(item_selected), member_callable(this, &FileDialog::_filter_selected));
}

void FileDialog::_build_file_panel(Control *in_split) {
	VBoxContainer *panel = heap_new(VBoxContainer);
	in_split->add_child(panel);
	_build_view_toolbar(panel);
	_build_file_list(panel);
	_build_name_filter(panel);
	_build_file_name_row(panel);
}

void FileDialog::_build_option_area() {
	flow_checkbox_options = heap_new(HFlowContainer);
	flow_checkbox_options->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	flow_checkbox_options->set_alignment(FlowContainer::ALIGNMENT_CENTER);
	main_vbox->add_child(flow_checkbox_options);

	grid_select_options = heap_new(GridContainer);
	grid_select_options->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
	grid_select_options->set_columns(2);
	main_vbox->add_child(grid_select_options);
}

AcceptDialog *FileDialog::_add_alert(const String &in_text) {
	AcceptDialog *alert = heap_new(AcceptDialog);
	alert->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	alert->set_text(in_text);
	add_child(alert, false, INTERNAL_MODE_FRONT);
	return alert;
}

void FileDialog::_build_popups() {
	confirm_save = heap_new(ConfirmationDialog);
	add_child(confirm_save, false, INTERNAL_MODE_FRONT);
	confirm_save->connect(SCENE_NAME(confirmed), member_callable(this, &FileDialog::_save_confirm_pressed));

	delete_dialog = heap_new(ConfirmationDialog);
	delete_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	delete_dialog->set_text(ETR("Delete the selected file?\nDepending on your filesystem configuration, the files will either be moved to the system trash or deleted permanently."));
	add_child(delete_dialog, false, INTERNAL_MODE_FRONT);
	delete_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &FileDialog::_delete_confirm));

	make_dir_dialog = heap_new(ConfirmationDialog);
	make_dir_dialog->set_title(ETR("Create Folder"));
	add_child(make_dir_dialog, false, INTERNAL_MODE_FRONT);
	make_dir_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &FileDialog::_make_dir_confirm));

	VBoxContainer *make_dir_rows = heap_new(VBoxContainer);
	make_dir_dialog->add_child(make_dir_rows);
	new_dir_name = heap_new(LineEdit);
	new_dir_name->set_structured_text_bidi_override(TextSystem::STRUCTURED_TEXT_FILE);
	make_dir_rows->add_margin_child(ETR("Name:"), new_dir_name);
	make_dir_dialog->register_text_enter(new_dir_name);

	mkdirerr = _add_alert(ETR("Could not create folder."));
	exterr = _add_alert(ETR("Invalid extension, or empty filename."));

	item_menu = heap_new(PopupMenu);
	item_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &FileDialog::_item_menu_id_pressed));
	add_child(item_menu, false, INTERNAL_MODE_FRONT);
}

FileDialog::FileDialog() {
	set_default_title(ETR("Save a File"));
	set_hide_on_ok(false);
	set_size(Size2(640, 360));
	set_default_ok_text(ETR("Save"));
	set_shortcut_input_enabled(true);

	for (bool &flag : customization_flags) {
		flag = true;
	}
	_bind_shortcuts();
	show_hidden_files = default_show_hidden_files;
	display_mode = default_display_mode;
	dir_access = DirAccess::create(DirAccess::ACCESS_RESOURCES);

	main_vbox = heap_new(VBoxContainer);
	add_child(main_vbox, false, INTERNAL_MODE_FRONT);
	_build_top_toolbar();

	HSplitContainer *main_split = heap_new(HSplitContainer);
	main_split->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	main_vbox->add_child(main_split);
	_build_sidebar(main_split);
	_build_file_panel(main_split);

	_build_option_area();
	_build_popups();
	connect(SCENE_NAME(confirmed), member_callable(this, &FileDialog::_action_pressed));

	_update_drives();
	update_filters();
	update_filename_filter_gui();
	update_dir();

	if (register_func) {
		register_func(this);
	}

	property_helper.setup_for_instance(base_property_helper, this);
}

FileDialog::~FileDialog() {
	if (unregister_func) {
		unregister_func(this);
	}
}
