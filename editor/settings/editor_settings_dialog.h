/**************************************************************************/
/*  editor_settings_dialog.h                                              */

#pragma once

#include "editor/inspector/editor_inspector.h"
#include "scene/ui/dialogs.h"

class CheckButton;
class EditorEventSearchBar;
class EventListenerLineEdit;
class InputEventConfigurationDialog;
class PanelContainer;
class SectionedInspector;
class TabContainer;
class TextureRect;
class Tree;
class TreeItem;

class EditorSettingsDialog : public AcceptDialog {
	ORBLIT_CLASS(EditorSettingsDialog, AcceptDialog);

	static inline EditorSettingsDialog *singleton = nullptr;

	TabContainer *tabs = nullptr;
	Control *tab_general = nullptr;
	Control *tab_shortcuts = nullptr;

	LineEdit *search_box = nullptr;
	CheckButton *advanced_switch = nullptr;
	SectionedInspector *inspector = nullptr;
	EditorEventSearchBar *shortcut_search_bar = nullptr;

	// Shortcuts
	enum ShortcutButton {
		SHORTCUT_ADD,
		SHORTCUT_EDIT,
		SHORTCUT_ERASE,
		SHORTCUT_REVERT
	};

	Tree *shortcuts = nullptr;

	InputEventConfigurationDialog *shortcut_editor = nullptr;

	bool is_editing_action = false;
	String current_edited_identifier;
	Array current_events;
	int current_event_index = -1;

	Timer *timer = nullptr;

	virtual void cancel_pressed() override;
	virtual void ok_pressed() override;

	void _settings_changed();
	void _settings_property_edited();
	void _settings_save();

	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	void _notification(int in_what);
	void _update_icons();

	void _event_config_confirmed();
	bool _is_in_project_manager() const;

	TreeItem *_create_shortcut_treeitem(TreeItem *in_parent, const String &in_shortcut_identifier, const String &in_display, Array &in_events, bool in_allow_revert, bool in_is_common, bool in_is_collapsed);
	Array _event_list_to_array_helper(const List<Ref<InputEvent>> &in_events);
	void _update_builtin_action(const String &in_name_arg, const Array &in_events);
	void _update_shortcut_events(const String &in_path, const Array &in_events);

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	void _tabs_tab_changed(int in_tab);
	void _focus_current_search_box();

	void _advanced_toggled(bool in_button_pressed);

	void _update_dynamic_property_hints();
	PropertyInfo _create_mouse_shortcut_property_info(const String &in_property_name, const String &in_shortcut_1_name, const String &in_shortcut_2_name);
	String _get_shortcut_button_string(const String &in_shortcut_name);

	bool _should_display_shortcut(const String &in_path, const Array &in_events, const String &in_name_arg = String()) const;

	void _update_shortcuts();
	void _shortcut_button_pressed(Object *in_item, int in_column, int in_idx_arg, MouseButton in_button = MouseButton::LEFT);
	void _shortcut_cell_double_clicked();
	static void _set_shortcut_input(const String &in_name_arg, Ref<InputEventKey> &in_event);

	static void _undo_redo_callback(void *in_self, const String &in_name_arg);

	void _create_setting_override(const String &in_setting, const Variant in_value);
	void _remove_setting_override(const String &in_setting);

	Label *restart_label = nullptr;
	TextureRect *restart_icon = nullptr;
	PanelContainer *restart_container = nullptr;
	Button *restart_close_button = nullptr;

	void _editor_restart_request();
	void _editor_restart();
	void _editor_restart_close();

protected:
	static void register_members();

public:
	void popup_edit_settings();
	static void update_3d_navigation_preset();
	void set_current_section(const String &in_section);
	void set_advanced_mode_enabled(bool in_enabled);
	static EditorSettingsDialog *get_singleton() { return singleton; }

	EditorSettingsDialog();
	~EditorSettingsDialog();
};

class EditorSettingsPropertyWrapper : public EditorProperty {
	ORBLIT_CLASS(EditorSettingsPropertyWrapper, EditorProperty);

	String property;
	PropertyHint hint;
	String hint_text;
	uint32_t usage;

	EditorProperty *editor_property = nullptr;

	HBoxContainer *override_container = nullptr;
	TextureRect *override_icon = nullptr;
	EditorProperty *override_editor_property = nullptr;
	Button *goto_button = nullptr;
	Button *remove_button = nullptr;

	void _setup_override_info();
	void _update_override();
	void _create_override();
	void _remove_override();

protected:
	void _notification(int in_what);

public:
	virtual void update_property() override;
	void setup(const String &in_property, EditorProperty *in_editor_property, PropertyHint in_hint, const String &in_hint_text, uint32_t in_usage);
};

class EditorSettingsInspectorPlugin : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorSettingsInspectorPlugin, EditorInspectorPlugin);

	Object *current_object = nullptr;

public:
	SectionedInspector *inspector = nullptr;

	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};
