/**************************************************************************/
/*  editor_settings_dialog.cpp                                            */

#include "editor_settings_dialog.h"

#include "core/config/project_settings.h"
#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/editor_log.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_sectioned_inspector.h"
#include "editor/settings/editor_event_search_bar.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog_overrides.h"
#include "editor/settings/event_listener_line_edit.h"
#include "editor/settings/input_event_configuration_dialog.h"
#include "editor/settings/project_settings_editor.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/debugger/view_spatial_controller.h"
#include "scene/stage/timer.h"
#include "scene/ui/check_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/tree.h"

// The values that a theme preset writes.
static const char *const THEME_COLOR_SETTINGS[] = {
	"interface/theme/accent_color",
	"interface/theme/base_color",
	"interface/theme/contrast",
	"interface/theme/draw_extra_borders",
	"interface/theme/icon_saturation",
	"interface/theme/draw_relationship_lines",
	"interface/theme/corner_radius",
};

// The values that a spacing preset writes.
static const char *const THEME_SPACING_SETTINGS[] = {
	"interface/theme/base_spacing",
	"interface/theme/additional_spacing",
};

// The values that a 3D navigation scheme writes.
static const char *const NAVIGATION_SCHEME_SETTINGS[] = {
	"editors/spatial/navigation/orbit_mouse_button",
	"editors/spatial/navigation/pan_mouse_button",
	"editors/spatial/navigation/zoom_mouse_button",
	"editors/spatial/navigation/emulate_3_button_mouse",
};

template <size_t N>
static bool _editor_settings_is_listed(const String &in_name, const char *const (&in_list)[N]) {
	for (const char *listed : in_list) {
		if (in_name == listed) {
			return true;
		}
	}
	return false;
}

// A preset no longer describes the settings once one of its values is edited by
// hand, so it has to read as custom.
static void _editor_settings_leave_preset(const String &in_edited) {
	EditorSettings *settings = EditorSettings::get_singleton();
	if (_editor_settings_is_listed(in_edited, THEME_COLOR_SETTINGS)) {
		settings->set_manually("interface/theme/color_preset", "Custom");
	} else if (_editor_settings_is_listed(in_edited, THEME_SPACING_SETTINGS)) {
		settings->set_manually("interface/theme/spacing_preset", "Custom");
	} else if (in_edited.begins_with("text_editor/theme/highlighting")) {
		settings->set_manually("text_editor/theme/color_theme", "Custom");
	} else if (in_edited.begins_with("editors/visual_editors/connection_colors") || in_edited.begins_with("editors/visual_editors/category_colors")) {
		settings->set_manually("editors/visual_editors/color_theme", "Custom");
	} else if (_editor_settings_is_listed(in_edited, NAVIGATION_SCHEME_SETTINGS)) {
		settings->set_manually("editors/spatial/navigation/navigation_scheme", (int)View3DController::NAV_SCHEME_CUSTOM);
	} else if (in_edited == "interface/editor/appearance/custom_display_scale") {
		// "Custom" is entry 7 of the enum hint of the display scale.
		settings->set_manually("interface/editor/appearance/display_scale", 7);
	}
}

void EditorSettingsDialog::_settings_property_edited() {
	const Vector<String> changed = EditorSettings::get_singleton()->get_changed_settings();
	if (changed.is_empty()) {
		return;
	}

	const String &edited = changed[changed.size() - 1];
	if (edited == "editors/spatial/navigation/navigation_scheme") {
		update_3d_navigation_preset();
		_update_shortcuts();
		return;
	}
	_editor_settings_leave_preset(edited);
}

void EditorSettingsDialog::_settings_changed() {
	timer->start();
}

void EditorSettingsDialog::_settings_save() {
	timer->stop();
	EditorSettings::get_singleton()->notify_changes();
	EditorSettings::get_singleton()->save();
}

void EditorSettingsDialog::ok_pressed() {
	if (EditorSettings::get_singleton()) {
		_settings_save();
	}
}

void EditorSettingsDialog::cancel_pressed() {
	if (EditorSettings::get_singleton()) {
		EditorSettings::get_singleton()->notify_changes();
	}
}

void EditorSettingsDialog::popup_edit_settings() {
	EditorSettings *settings = EditorSettings::get_singleton();
	if (!settings) {
		return;
	}

	// Theme files may have been added since the dialog was last open.
	settings->update_text_editor_themes_list();
	_update_dynamic_property_hints();
	inspector->edit(settings);
	inspector->get_inspector()->update_tree();
	_update_shortcuts();
	set_shortcut_input_enabled(true);

	_popup_at_remembered_size();
	_focus_current_search_box();
}

void EditorSettingsDialog::_popup_at_remembered_size() {
#ifdef ANDROID_ENABLED
	// Rotating the device changes the shape of the screen, so a remembered size
	// may no longer fit. Always cover most of the area instead.
	popup_centered_clamped(Size2(900, 700) * EDSCALE, 0.8);
#else
	const bool in_project_manager = _is_in_project_manager();
	Rect2 remembered;
	if (!in_project_manager) {
		remembered = EditorSettings::get_singleton()->get_project_metadata("dialog_bounds", "editor_settings", Rect2());
	}
	if (remembered != Rect2()) {
		popup(remembered);
		return;
	}
	// The Project Manager window is small, so the dialog starts smaller there.
	const Size2 dialog_size = in_project_manager ? Size2(800, 600) : Size2(900, 700);
	popup_centered_clamped(dialog_size * EDSCALE, 0.8);
#endif
}

void EditorSettingsDialog::set_advanced_mode_enabled(bool in_enabled) {
	advanced_switch->set_pressed(in_enabled);
}

void EditorSettingsDialog::set_current_section(const String &in_section) {
	inspector->set_current_section(in_section);
}

void EditorSettingsDialog::_undo_redo_callback(void *in_self, const String &in_name_arg) {
	EditorNode::get_log()->add_message(in_name_arg, EditorLog::MSG_TYPE_EDITOR);
}

void EditorSettingsDialog::_create_setting_override(const String &in_setting, const Variant in_value) {
	ProjectSettings::get_singleton()->set_editor_setting_override(in_setting, in_value);
	ProjectSettings::get_singleton()->save();
	_refresh_after_override_change(in_setting);
}

void EditorSettingsDialog::_remove_setting_override(const String &in_setting) {
	ProjectSettings::get_singleton()->set_editor_setting_override(in_setting, Variant());
	ProjectSettings::get_singleton()->save();
	EditorSettings::get_singleton()->mark_setting_changed(in_setting);
	EditorNode::get_singleton()->notify_settings_overrides_changed();
	_refresh_after_override_change(in_setting);
}

void EditorSettingsDialog::_refresh_after_override_change(const String &in_setting) {
	if (is_visible() && in_setting.begins_with(inspector->get_current_section())) {
		inspector->get_inspector()->update_tree();
	}
	if (ProjectSettingsEditor::get_singleton()->is_visible()) {
		ProjectSettingsEditor::get_singleton()->get_inspector()->update_category_list();
	}
}

void EditorSettingsDialog::_connect_history_log() {
	UndoRedo *history = EditorUndoRedoManager::get_singleton()->get_or_create_history(EditorUndoRedoManager::GLOBAL_HISTORY).undo_redo;
	history->set_method_notify_callback(EditorDebuggerNode::_methods_changed, nullptr);
	history->set_property_notify_callback(EditorDebuggerNode::_properties_changed, nullptr);
	history->set_commit_notify_callback(_undo_redo_callback, this);
}

void EditorSettingsDialog::_apply_changed_settings() {
	if (EditorThemeManager::is_generated_theme_outdated()) {
		_update_icons();
	}

	const EditorSettings *settings = EditorSettings::get_singleton();
	if (settings->check_changed_settings_in_group("shortcuts") || settings->check_changed_settings_in_group("builtin_action_overrides")) {
		_update_shortcuts();
	}
	// The mouse button hints name the modifier shortcuts, which may have moved.
	if (settings->check_changed_settings_in_group("editors/spatial/navigation")) {
		_update_dynamic_property_hints();
		inspector->get_inspector()->update_tree();
	}
	if (settings->check_changed_settings_in_group("interface/editor/localization/localize_settings")) {
		inspector->update_category_list();
	}
	if (settings->check_changed_settings_in_group("interface/touchscreen")) {
		inspector->set_touch_dragger_enabled(GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations"));
	}
}

void EditorSettingsDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			if (!_is_in_project_manager()) {
				_connect_history_log();
			}
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			// Remember where the dialog was for the next time it opens.
			if (!is_visible() && !_is_in_project_manager()) {
				EditorSettings::get_singleton()->set_project_metadata("dialog_bounds", "editor_settings", Rect2(get_position(), get_size()));
				set_shortcut_input_enabled(false);
			}
		} break;
		case NOTIFICATION_ENTER_STAGE: {
			_update_icons();
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			_update_shortcuts();
		} break;
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			_apply_changed_settings();
		} break;
	}
}

void EditorSettingsDialog::shortcut_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed()) {
		return;
	}

	// The dialog is exclusive, so the editor never sees its own undo and redo.
	EditorNode *editor = EditorNode::get_singleton();
	const bool undo = editor && ED_IS_SHORTCUT("ui_undo", in_event);
	const bool redo = editor && ED_IS_SHORTCUT("ui_redo", in_event);
	const bool search = ED_IS_SHORTCUT("editor/open_search", in_event);
	if (undo) {
		editor->undo();
	}
	if (redo) {
		editor->redo();
	}
	if (search) {
		_focus_current_search_box();
	}
	if (undo || redo || search) {
		set_input_as_handled();
	}
}

void EditorSettingsDialog::_update_icons() {
	search_box->set_clear_button_enabled(true);
	search_box->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));
	restart_icon->set_texture(get_editor_theme_icon(CACHED_NAME("StatusWarning")));
	restart_close_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Close")));
	restart_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
	restart_container->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree")));
}

bool EditorSettingsDialog::_is_in_project_manager() const {
	return !ProjectSettings::get_singleton()->is_project_loaded();
}

void EditorSettingsDialog::_tabs_tab_changed(int in_tab) {
	_focus_current_search_box();

	// The other tab can rebind the keys that the mouse button hints name.
	_update_dynamic_property_hints();
	inspector->get_inspector()->update_tree();
}

void EditorSettingsDialog::_focus_current_search_box() {
	const Control *shown = tabs->get_current_tab_control();
	LineEdit *box = nullptr;
	if (shown == tab_general) {
		box = search_box;
	} else if (shown == tab_shortcuts) {
		box = shortcut_search_bar->get_name_search_box();
	}
	if (box) {
		box->grab_focus();
		box->select_all();
	}
}

void EditorSettingsDialog::_advanced_toggled(bool in_button_pressed) {
	EditorSettings::get_singleton()->set("_editor_settings_advanced_mode", in_button_pressed);
}

void EditorSettingsDialog::_editor_restart_request() {
	restart_container->show();
}

void EditorSettingsDialog::_editor_restart() {
	emit_signal("restart_requested");
}

void EditorSettingsDialog::_editor_restart_close() {
	restart_container->hide();
}

void EditorSettingsDialog::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_shortcuts"), &EditorSettingsDialog::_update_shortcuts);
	ClassRegistry::bind_method(D_METHOD("_settings_changed"), &EditorSettingsDialog::_settings_changed);
	ClassRegistry::bind_method(D_METHOD("_create_setting_override"), &EditorSettingsDialog::_create_setting_override);
	ClassRegistry::bind_method(D_METHOD("_remove_setting_override"), &EditorSettingsDialog::_remove_setting_override);

	ADD_SIGNAL(MethodInfo("restart_requested"));
}

void EditorSettingsDialog::_build_general_tab() {
	tab_general = heap_new(VBoxContainer);
	tabs->add_child(tab_general);
	tab_general->set_name(TTRC("General"));

	HBoxContainer *filter_row = heap_new(HBoxContainer);
	filter_row->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	tab_general->add_child(filter_row);

	search_box = heap_new(LineEdit);
	search_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	search_box->set_placeholder(TTRC("Filter Settings"));
	search_box->set_accessibility_name(TTRC("Filter Settings"));
	search_box->set_virtual_keyboard_show_on_focus(false);
	filter_row->add_child(search_box);

	advanced_switch = heap_new(CheckButton(TTRC("Advanced Settings")));
	filter_row->add_child(advanced_switch);
	const bool advanced = DEFINE_EDITOR_SETTING("_editor_settings_advanced_mode", false);
	advanced_switch->set_pressed(advanced);
	advanced_switch->connect(SCENE_NAME(toggled), member_callable(this, &EditorSettingsDialog::_advanced_toggled));

	inspector = heap_new(SectionedInspector);
	inspector->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	inspector->get_inspector()->set_use_filter(true);
	inspector->get_inspector()->set_mark_unsaved(false);
	inspector->register_search_box(search_box);
	inspector->register_advanced_toggle(advanced_switch);
	tab_general->add_child(inspector);
	inspector->get_inspector()->connect("restart_requested", member_callable(this, &EditorSettingsDialog::_editor_restart_request));
	if (GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations")) {
		inspector->set_touch_dragger_enabled(true);
	}

	_build_restart_bar();
}

void EditorSettingsDialog::_build_restart_bar() {
	restart_container = heap_new(PanelContainer);
	restart_container->hide();
	tab_general->add_child(restart_container);
	HBoxContainer *bar = heap_new(HBoxContainer);
	restart_container->add_child(bar);

	restart_icon = heap_new(TextureRect);
	restart_icon->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	bar->add_child(restart_icon);

	restart_label = heap_new(Label);
	restart_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	if (_is_in_project_manager()) {
		restart_label->set_text(TTRC("The Project Manager must be restarted for changes to take effect."));
	} else {
		restart_label->set_text(TTRC("The editor must be restarted for changes to take effect."));
	}
	bar->add_child(restart_label);
	bar->add_spacer();

	Button *restart = heap_new(Button);
	restart->set_text(TTRC("Save & Restart"));
	restart->connect(SCENE_NAME(pressed), member_callable(this, &EditorSettingsDialog::_editor_restart));
	bar->add_child(restart);

	restart_close_button = heap_new(Button);
	restart_close_button->set_flat(true);
	restart_close_button->set_accessibility_name(TTRC("Close"));
	restart_close_button->connect(SCENE_NAME(pressed), member_callable(this, &EditorSettingsDialog::_editor_restart_close));
	bar->add_child(restart_close_button);
}

void EditorSettingsDialog::_build_shortcuts_tab() {
	tab_shortcuts = heap_new(VBoxContainer);
	tabs->add_child(tab_shortcuts);
	tab_shortcuts->set_name(TTRC("Shortcuts"));

	shortcut_search_bar = heap_new(EditorEventSearchBar);
	shortcut_search_bar->connect(SCENE_NAME(value_changed), member_callable(this, &EditorSettingsDialog::_update_shortcuts));
	tab_shortcuts->add_child(shortcut_search_bar);

	MarginContainer *frame = heap_new(MarginContainer);
	frame->set_theme_type_variation("NoBorderBottomPanel");
	frame->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tab_shortcuts->add_child(frame);

	shortcuts = heap_new(Tree);
	shortcuts->set_theme_type_variation("TreeTable");
	shortcuts->set_accessibility_name(TTRC("Shortcuts"));
	shortcuts->set_hide_root(true);
	shortcuts->set_columns(2);
	shortcuts->set_column_titles_visible(true);
	shortcuts->set_column_title(0, TTRC("Name"));
	shortcuts->set_column_title(1, TTRC("Binding"));
	shortcuts->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_TOP);
	shortcuts->connect("button_clicked", member_callable(this, &EditorSettingsDialog::_shortcut_button_pressed));
	shortcuts->connect("item_activated", member_callable(this, &EditorSettingsDialog::_shortcut_cell_double_clicked));
	SET_DRAG_FORWARDING_GCD(shortcuts, EditorSettingsDialog);
	frame->add_child(shortcuts);

	shortcut_editor = heap_new(InputEventConfigurationDialog);
	shortcut_editor->set_allowed_input_types(INPUT_KEY);
	shortcut_editor->connect(SCENE_NAME(confirmed), member_callable(this, &EditorSettingsDialog::_event_config_confirmed));
	add_child(shortcut_editor);
}

void EditorSettingsDialog::_build_save_behavior() {
	set_hide_on_ok(true);
	set_ok_button_text(TTRC("Close"));
	get_ok_button()->set_theme_type_variation("DialogCloseButton");

	timer = heap_new(Timer);
	timer->set_one_shot(true);
	timer->set_wait_time(1.5);
	timer->connect("timeout", member_callable(this, &EditorSettingsDialog::_settings_save));
	add_child(timer);
	EditorSettings::get_singleton()->connect("settings_changed", member_callable(this, &EditorSettingsDialog::_settings_changed));
}

EditorSettingsDialog::EditorSettingsDialog() {
	singleton = this;

	set_title(TTRC("Editor Settings"));
	set_flag(FLAG_MAXIMIZE_DISABLED, false);
	set_clamp_to_embedder(true);

	tabs = heap_new(TabContainer);
	tabs->set_theme_type_variation("TabContainerOdd");
	tabs->connect("tab_changed", member_callable(this, &EditorSettingsDialog::_tabs_tab_changed));
	add_child(tabs);

	_build_general_tab();
	// A notification would arrive too late, so the signal is used. It has to be
	// connected before the one that starts the save timer.
	EditorSettings::get_singleton()->connect("settings_changed", member_callable(this, &EditorSettingsDialog::_settings_property_edited));
	_build_shortcuts_tab();
	_build_save_behavior();

	Ref<EditorSettingsInspectorPlugin> plugin;
	plugin.instantiate();
	plugin->inspector = inspector;
	EditorInspector::add_inspector_plugin(plugin);
}

EditorSettingsDialog::~EditorSettingsDialog() {
	singleton = nullptr;
}
