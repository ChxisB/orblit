/**************************************************************************/
/*  filesystem_dock_build.cpp                                             */

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/docks/filesystem_breadcrumbs.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/filesystem_foot.h"
#include "editor/editor_node.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/inspector/editor_resource_tooltip_plugins.h"
#include "editor/scene/scene_create_dialog.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_create_dialog.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/create_dialog.h"
#include "editor/widgets/directory_create_dialog.h"
#include "editor/widgets/editor_dir_dialog.h"
#include "editor/widgets/ui_build_helpers.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/progress_bar.h"
#include "scene/ui/slider.h"

namespace {

struct ShortcutRow {
	const char *id;
	const char *name;
	Key key;
};

// The order is the order of the shortcuts in the editor settings.
void register_shortcuts() {
	const ShortcutRow rows[] = {
		// `KeyModifierMask::CMD_OR_CTRL | Key::C` conflicts with other editor shortcuts.
		{ "filesystem_dock/copy_path", TTRC("Copy Path"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::C },
		{ "filesystem_dock/copy_absolute_path", TTRC("Copy Absolute Path"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::ALT | Key::C },
		{ "filesystem_dock/copy_uid", TTRC("Copy UID"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::ALT | KeyModifierMask::SHIFT | Key::C },
		{ "filesystem_dock/duplicate", TTRC("Duplicate..."), KeyModifierMask::CMD_OR_CTRL | Key::D },
		{ "filesystem_dock/delete", TTRC("Delete"), Key::KEY_DELETE },
		{ "filesystem_dock/new_folder", TTRC("New Folder..."), Key::NONE },
		{ "filesystem_dock/new_scene", TTRC("New Scene..."), Key::NONE },
		{ "filesystem_dock/new_script", TTRC("New Script..."), Key::NONE },
		{ "filesystem_dock/new_resource", TTRC("New Resource..."), Key::NONE },
		{ "filesystem_dock/new_textfile", TTRC("New TextFile..."), Key::NONE },
		{ "filesystem_dock/rename", TTRC("Rename..."), Key::F2 },
#if !defined(ANDROID_ENABLED) && !defined(WEB_ENABLED)
		// The Android and web editors cannot open the system file manager or an external program.
		{ "filesystem_dock/show_in_explorer", TTRC("Open in File Manager"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::ALT | Key::R },
		{ "filesystem_dock/open_in_external_program", TTRC("Open in External Program"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::ALT | Key::E },
		{ "filesystem_dock/open_in_terminal", TTRC("Open in Terminal"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::ALT | Key::T },
#endif
#ifdef WEB_ENABLED
		{ "filesystem_dock/download_source", TTRC("Download File(s)"), Key::NONE },
#endif
		{ "filesystem_dock/focus_path", TTRC("Focus Path"), KeyModifierMask::CMD_OR_CTRL | Key::L },
	};
	for (const ShortcutRow &row : rows) {
		ED_SHORTCUT(row.id, row.name, row.key);
	}

	ED_SHORTCUT_OVERRIDE("filesystem_dock/rename", "macos", Key::ENTER);
	// Both Cmd + L and Cmd + Shift + G work, as they do in Safari and Finder.
	ED_SHORTCUT_OVERRIDE_ARRAY("filesystem_dock/focus_path", "macos",
			{ int32_t(KeyModifierMask::META | Key::L), int32_t(KeyModifierMask::META | KeyModifierMask::SHIFT | Key::G) });
}

// A flat history button that starts disabled, because there is nowhere to go yet.
Button *make_history_button(const char *in_tooltip) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_disabled(true);
	button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	button->set_tooltip_text(in_tooltip);
	return button;
}

} // namespace

void FileSystemDock::_configure_dock() {
	singleton = this;
	set_name(TTRC("FileSystem"));
	set_icon_name("Folder");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("docks/open_filesystem", TTRC("Open FileSystem Dock"), KeyModifierMask::ALT | Key::F));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(DOCK_LAYOUT_ALL);

	ProjectSettings::get_singleton()->add_hidden_prefix("file_customization/");
	register_shortcuts();
}

void FileSystemDock::_load_folder_colors() {
	// The names cannot be translated through a map, so the extractor finds them in the comments.
	struct NamedColor {
		const char *name;
		Color color;
	};
	const NamedColor palette[] = {
		{ "red", Color(1.0, 0.271, 0.271) }, // TTR("Red")
		{ "orange", Color(1.0, 0.561, 0.271) }, // TTR("Orange")
		{ "yellow", Color(1.0, 0.890, 0.271) }, // TTR("Yellow")
		{ "green", Color(0.502, 1.0, 0.271) }, // TTR("Green")
		{ "teal", Color(0.271, 1.0, 0.635) }, // TTR("Teal")
		{ "blue", Color(0.271, 0.843, 1.0) }, // TTR("Blue")
		{ "purple", Color(0.502, 0.271, 1.0) }, // TTR("Purple")
		{ "pink", Color(1.0, 0.271, 0.588) }, // TTR("Pink")
		{ "gray", Color(0.616, 0.616, 0.616) }, // TTR("Gray")
	};
	for (const NamedColor &entry : palette) {
		folder_colors[entry.name] = entry.color;
	}

	assigned_folder_colors = ProjectSettings::get_singleton()->get_setting("file_customization/folder_colors");
	editor_is_dark_icon_and_font = EditorThemeManager::is_dark_icon_and_font();
}

LineEdit *FileSystemDock::_create_search_box() {
	LineEdit *search_box = heap_new(LineEdit);
	search_box->set_h_size_flags(SIZE_EXPAND_FILL);
	search_box->set_placeholder(TTRC("Filter Files"));
	search_box->set_clear_button_enabled(true);
	connect_signal_links(search_box, { { SCENE_NAME(text_changed), member_callable(this, &FileSystemDock::_search_changed).bind(search_box) } });
	return search_box;
}

void FileSystemDock::_build_toolbars(VBoxContainer *in_parent) {
	VBoxContainer *top_box = add_new_child<VBoxContainer>(in_parent);

	toolbar_hbc = add_new_child<HBoxContainer>(top_box);
	button_new = add_new_child<Button>(toolbar_hbc);
	button_new->set_text(TTRC("New"));
	button_new->set_theme_type_variation("FilesNewButton");
	button_new->set_focus_mode(FOCUS_ACCESSIBILITY);
	button_new->set_tooltip_text(TTRC("Make a folder, scene, script or resource here."));
	connect_signal_links(button_new, { { SCENE_NAME(pressed), member_callable(this, &FileSystemDock::_open_new_menu) } });
	HBoxContainer *history_box = add_new_child<HBoxContainer>(toolbar_hbc);
	history_box->add_theme_constant_override("separation", 0);
	button_hist_prev = make_history_button(TTRC("Go to previous selected folder/file."));
	history_box->add_child(button_hist_prev);
	button_hist_next = make_history_button(TTRC("Go to next selected folder/file."));
	history_box->add_child(button_hist_next);

	// The dock starts tall, so the path has a row of its own until a layout says otherwise.
	breadcrumbs = add_new_child<FileSystemBreadcrumbs>(top_box);
	breadcrumbs->set_h_size_flags(SIZE_EXPAND_FILL);

	button_toggle_display_mode = add_new_child<Button>(toolbar_hbc);
	button_toggle_display_mode->set_focus_mode(FOCUS_ACCESSIBILITY);
	button_toggle_display_mode->set_tooltip_text(TTRC("Change Split Mode"));
	button_toggle_display_mode->set_theme_type_variation("FlatMenuButton");
	button_toggle_display_mode->set_h_size_flags(SIZE_EXPAND | SIZE_SHRINK_END);
	connect_signal_links(button_toggle_display_mode, { { SCENE_NAME(pressed), member_callable(this, &FileSystemDock::_change_split_mode) } });

	toolbar2_hbc = add_new_child<HBoxContainer>(top_box);
	tree_search_box = _create_search_box();
	toolbar2_hbc->add_child(tree_search_box);
	tree_button_sort = _create_file_menu_button();
	toolbar2_hbc->add_child(tree_button_sort);

	file_list_popup = add_new_child<PopupMenu>(this);
	tree_popup = add_new_child<PopupMenu>(this);
}

void FileSystemDock::_build_tree_panel() {
	tree_mc = add_new_child<MarginContainer>(split_box);
	tree_mc->set_theme_type_variation("NoBorderHorizontalBottom");
	tree_mc->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	tree = add_new_child<FileSystemTree>(tree_mc);
	tree->set_accessibility_name(TTRC("Directories"));
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_hide_root(true);
	tree->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_TOP);
	SET_DRAG_FORWARDING_GCD(tree, FileSystemDock);
	tree->set_allow_reselect(true);
	tree->set_allow_rmb_select(true);
	tree->set_select_mode(Tree::SELECT_MULTI);
	tree->set_custom_minimum_size(Size2(40 * EDSCALE, 15 * EDSCALE));
	tree->set_column_clip_content(0, true);

	connect_signal_links(tree, {
									   { "item_activated", member_callable(this, &FileSystemDock::_tree_activate_file) },
									   { "multi_selected", member_callable(this, &FileSystemDock::_tree_multi_selected) },
									   { "item_mouse_selected", member_callable(this, &FileSystemDock::_tree_rmb_select) },
									   { "empty_clicked", member_callable(this, &FileSystemDock::_tree_empty_click) },
									   { "nothing_selected", member_callable(this, &FileSystemDock::_tree_empty_selected) },
									   { SCENE_NAME(gui_input), member_callable(this, &FileSystemDock::_tree_gui_input) },
									   { SCENE_NAME(mouse_exited), member_callable(this, &FileSystemDock::_tree_mouse_exited) },
									   { "item_edited", member_callable(this, &FileSystemDock::_rename_operation_confirm).bind(true) },
							   });
}

void FileSystemDock::_build_file_list_panel() {
	file_list_vb = add_new_child<VBoxContainer>(split_box);
	file_list_vb->set_v_size_flags(SIZE_EXPAND_FILL);

	path_hb = add_new_child<HBoxContainer>(file_list_vb);
	path_hb->set_h_size_flags(SIZE_EXPAND_FILL);
	file_list_search_box = _create_search_box();
	file_list_search_box->set_accessibility_name(TTRC("Filter Files"));
	path_hb->add_child(file_list_search_box);
	file_list_button_sort = _create_file_menu_button();
	path_hb->add_child(file_list_button_sort);

	files = add_new_child<FileSystemList>(file_list_vb);
	files->set_accessibility_name(TTRC("Files"));
	files->set_select_mode(ItemList::SELECT_MULTI);
	files->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_TOP);
	files->set_allow_rmb_select(true);
	files->set_custom_minimum_size(Size2(0, 15 * EDSCALE));
	files->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	SET_DRAG_FORWARDING_GCD(files, FileSystemDock);
	connect_signal_links(files, {
										{ "item_clicked", member_callable(this, &FileSystemDock::_file_list_item_clicked) },
										{ SCENE_NAME(gui_input), member_callable(this, &FileSystemDock::_file_list_gui_input) },
										{ "multi_selected", member_callable(this, &FileSystemDock::_file_multi_selected) },
										{ "empty_clicked", member_callable(this, &FileSystemDock::_file_list_empty_clicked) },
										{ "item_edited", member_callable(this, &FileSystemDock::_rename_operation_confirm).bind(false) },
								});

	thumbnail_size_slider = add_new_child<HSlider>(path_hb);
	thumbnail_size_slider->set_value(GET_EDITOR_SETTING("docks/filesystem/thumbnail_size"));
	thumbnail_size_slider->set_min(32);
	thumbnail_size_slider->set_max(224);
	thumbnail_size_slider->set_step(16);
	thumbnail_size_slider->set_custom_minimum_size(Size2(64 * EDSCALE, 0));
	thumbnail_size_slider->set_v_size_flags(SIZE_SHRINK_CENTER);
	thumbnail_size_slider->set_accessibility_name(TTRC("Thumbnail Size"));
	connect_signal_links(thumbnail_size_slider, { { SCENE_NAME(value_changed), member_callable(this, &FileSystemDock::_thumbnail_size_changed) } });

	button_file_list_display_mode = add_new_child<Button>(path_hb);
	button_file_list_display_mode->set_accessibility_name(TTRC("Display Mode"));
	button_file_list_display_mode->set_theme_type_variation("FlatMenuButton");

	// Thumbnails are redrawn once the slider has rested for a moment.
	thumbnail_debounce_timer = add_new_child<Timer>(this);
	thumbnail_debounce_timer->set_one_shot(true);
	thumbnail_debounce_timer->set_wait_time(1.5);
	connect_signal_links(thumbnail_debounce_timer, { { "timeout", member_callable(this, &FileSystemDock::_thumbnail_size_timeout) } });
}

void FileSystemDock::_build_scan_overlay(VBoxContainer *in_parent) {
	scanning_vb = add_new_child<VBoxContainer>(in_parent);
	scanning_vb->hide();

	Label *scan_label = add_new_child<Label>(scanning_vb);
	scan_label->set_text(TTRC("Scanning Files,\nPlease Wait..."));
	scan_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);

	scanning_progress = add_new_child<ProgressBar>(scanning_vb);
	scanning_progress->set_accessibility_name(TTRC("Filesystem Scan"));
}

void FileSystemDock::_build_file_dialogs() {
	deps_editor = add_new_child<DependencyEditor>(this);
	owners_editor = heap_new(DependencyEditorOwners());
	add_child(owners_editor);

	remove_dialog = add_new_child<DependencyRemoveDialog>(this);
	connect_signal_links(remove_dialog, {
												{ "resource_removed", member_callable(this, &FileSystemDock::_resource_removed) },
												{ "file_removed", member_callable(this, &FileSystemDock::_file_removed) },
												{ "folder_removed", member_callable(this, &FileSystemDock::_folder_removed) },
										});

	move_dialog = add_new_child<EditorDirDialog>(this);
	connect_signal_links(move_dialog, {
											  { "move_pressed", member_callable(this, &FileSystemDock::_move_operation_confirm).bind(false, OVERWRITE_UNDECIDED) },
											  { "copy_pressed", member_callable(this, &FileSystemDock::_move_operation_confirm).bind(true, OVERWRITE_UNDECIDED) },
									  });
}

void FileSystemDock::_build_creation_dialogs() {
	make_dir_dialog = add_new_child<DirectoryCreateDialog>(this);
	make_scene_dialog = add_new_child<SceneCreateDialog>(this);
	connect_signal_links(make_scene_dialog, { { SCENE_NAME(confirmed), member_callable(this, &FileSystemDock::_make_scene_confirm) } });

	make_script_dialog = heap_new(ScriptCreateDialog);
	make_script_dialog->set_title(TTRC("Create Script"));
	add_child(make_script_dialog);
	connect_signal_links(make_script_dialog, { { "script_created", member_callable(this, &FileSystemDock::_script_or_shader_created) } });

	make_shader_dialog = add_new_child<ShaderCreateDialog>(this);
	connect_signal_links(make_shader_dialog, {
													 { "shader_created", member_callable(this, &FileSystemDock::_script_or_shader_created) },
													 { "shader_include_created", member_callable(this, &FileSystemDock::_script_or_shader_created) },
											 });

	new_resource_dialog = add_new_child<CreateDialog>(this);
	new_resource_dialog->set_base_type("Resource");
	connect_signal_links(new_resource_dialog, { { "create", member_callable(this, &FileSystemDock::_resource_created) } });
}

void FileSystemDock::_build_overwrite_dialog() {
	overwrite_dialog = add_new_child<ConfirmationDialog>(this);
	overwrite_dialog->set_ok_button_text(TTRC("Overwrite"));
	connect_signal_links(overwrite_dialog->add_button(TTRC("Keep Both"), true), { { SCENE_NAME(pressed), member_callable(this, &FileSystemDock::_overwrite_dialog_action).bind(false) } });
	connect_signal_links(overwrite_dialog, { { SCENE_NAME(confirmed), member_callable(this, &FileSystemDock::_overwrite_dialog_action).bind(true) } });

	VBoxContainer *content = add_new_child<VBoxContainer>(overwrite_dialog);
	overwrite_dialog_header = add_new_child<Label>(content);
	overwrite_dialog_scroll = add_new_child<ScrollContainer>(content);
	overwrite_dialog_scroll->set_custom_minimum_size(Vector2(50, 50) * EDSCALE);
	overwrite_dialog_scroll->set_v_size_flags(SIZE_EXPAND_FILL);
	overwrite_dialog_file_list = add_new_child<Label>(overwrite_dialog_scroll);
	overwrite_dialog_footer = add_new_child<Label>(content);
}

void FileSystemDock::_build_confirm_dialogs() {
	conversion_dialog = heap_new(ConfirmationDialog);
	conversion_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(conversion_dialog);
	conversion_dialog->set_ok_button_text(TTRC("Convert"));
	connect_signal_links(conversion_dialog, { { SCENE_NAME(confirmed), member_callable(this, &FileSystemDock::_convert_dialog_action) } });

	move_confirm_dialog = add_new_child<ConfirmationDialog>(this);
	connect_signal_links(move_confirm_dialog, { { SCENE_NAME(confirmed), member_callable(this, &FileSystemDock::_move_confirm) } });
	VBoxContainer *content = add_new_child<VBoxContainer>(move_confirm_dialog);
	move_confirm_dialog_label = add_new_child<Label>(content);
	move_confirm_dialog_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	confirm_before_move_checkbox = heap_new(CheckBox(TTRC("Don't Ask Again")));
	confirm_before_move_checkbox->set_tooltip_text(TTRC("This dialog can be skipped by holding shift or enabled/disabled in the Editor Settings: Docks > FileSystem > Ask Before Moving Files."));
	content->add_child(confirm_before_move_checkbox);

	unrecognized_ext_dialog = heap_new(AcceptDialog);
	unrecognized_ext_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(unrecognized_ext_dialog);
	unrecognized_ext_dialog->set_text(TTRC("This file extension is not recognized by the editor.\nIf you want to rename it anyway, use your operating system's file manager.\nAfter renaming to an unknown extension, the file won't be shown in the editor anymore.\nTo make the editor recognize this file extension, add it to one of the lists of extensions in Editor Settings > Docks > FileSystem."));
	Button *settings_button = unrecognized_ext_dialog->add_button(TTRC("Open Editor Settings"), false, "open_editor_settings_docks_filesystem");
	connect_signal_links(settings_button, { { "pressed", member_callable(this, &FileSystemDock::_on_open_editor_settings_file_exts) } });
}

void FileSystemDock::_find_path_project_settings() {
	List<PropertyInfo> property_list;
	ProjectSettings::get_singleton()->get_property_list(&property_list);
	for (const PropertyInfo &property : property_list) {
		if (property.type == Variant::STRING && property.hint == PROPERTY_HINT_FILE) {
			path_project_settings.push_back(property.name);
		}
	}
}

FileSystemDock::FileSystemDock() {
	_configure_dock();
	_load_folder_colors();

	VBoxContainer *main_box = add_new_child<VBoxContainer>(this);
	_build_toolbars(main_box);

	split_box = add_new_child<SplitContainer>(main_box);
	split_box->set_v_size_flags(SIZE_EXPAND_FILL);
	connect_signal_links(split_box, { { "dragged", member_callable(this, &FileSystemDock::_split_dragged) } });
	split_box_offset_h = 240 * EDSCALE;
	_build_tree_panel();
	_build_file_list_panel();
	foot = add_new_child<FileSystemFoot>(main_box);
	_build_scan_overlay(main_box);

	_build_file_dialogs();
	_build_overwrite_dialog();
	_build_creation_dialogs();
	_build_confirm_dialogs();

	uncollapsed_paths_before_search = Vector<String>();
	tree_update_id = 0;
	history_pos = 0;
	history_max_size = 20;
	history.push_back("res://");
	display_mode = DISPLAY_MODE_TREE_ONLY;
	old_display_mode = DISPLAY_MODE_TREE_ONLY;
	// A tall dock shows this. A wide one asks for thumbnails when it is laid out.
	file_list_display_mode = FILE_LIST_DISPLAY_LIST;
	_find_path_project_settings();

	connect_signal_links(ProjectSettings::get_singleton(), { { "settings_changed", member_callable(this, &FileSystemDock::_project_settings_changed) } });
	connect_signal_links(EditorSettings::get_singleton(), { { "_favorites_changed", member_callable(this, &FileSystemDock::update_all) } });
	main_scene_path = ResourceUID::ensure_path(GET_PROJECT_SETTING("application/run/main_scene"));

	add_resource_tooltip_plugin(heap_new(EditorTextureTooltipPlugin));
	add_resource_tooltip_plugin(heap_new(EditorAudioStreamTooltipPlugin));
}

FileSystemDock::~FileSystemDock() {
	singleton = nullptr;
}
