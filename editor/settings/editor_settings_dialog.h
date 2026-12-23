/**************************************************************************/
/*  editor_settings_dialog.h                                              */

#pragma once

#include "core/containers/hash_map.h"
#include "scene/ui/dialogs.h"

class CheckButton;
class EditorEventSearchBar;
class EditorUndoRedoManager;
class InputEventConfigurationDialog;
class PanelContainer;
class SectionedInspector;
class TabContainer;
class TextureRect;
class Timer;
class Tree;
class TreeItem;

class EditorSettingsDialog : public AcceptDialog {
	ORBLIT_CLASS(EditorSettingsDialog, AcceptDialog);

	// Ids of the buttons on a row of the shortcut list.
	enum ShortcutButton {
		SHORTCUT_ADD,
		SHORTCUT_EDIT,
		SHORTCUT_ERASE,
		SHORTCUT_REVERT
	};

	// What the list shows for one built-in action or editor shortcut.
	struct ShortcutRow {
		String identifier;
		String title;
		Array events;
		bool revertible = false;
		bool is_action = false;
		bool folded = true;
	};

	// What the shortcut list looked like before a rebuild.
	struct ListState {
		HashMap<String, bool> folds;
		String selected;
	};

	static inline EditorSettingsDialog *singleton = nullptr;

	TabContainer *tabs = nullptr;
	Timer *timer = nullptr; // Holds back saving while values are still changing.

	Control *tab_general = nullptr;
	LineEdit *search_box = nullptr;
	CheckButton *advanced_switch = nullptr;
	SectionedInspector *inspector = nullptr;
	PanelContainer *restart_container = nullptr;
	TextureRect *restart_icon = nullptr;
	Label *restart_label = nullptr;
	Button *restart_close_button = nullptr;

	Control *tab_shortcuts = nullptr;
	EditorEventSearchBar *shortcut_search_bar = nullptr;
	Tree *shortcuts = nullptr;
	InputEventConfigurationDialog *shortcut_editor = nullptr;

	// The binding that the event dialog is editing.
	String current_edited_identifier;
	Array current_events;
	int current_event_index = -1; // -1 adds a new event.
	bool is_editing_action = false;

	virtual void cancel_pressed() override;
	virtual void ok_pressed() override;
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	void _notification(int in_what);

	void _build_general_tab();
	void _build_restart_bar();
	void _build_shortcuts_tab();
	void _build_save_behavior();
	void _popup_at_remembered_size();
	bool _is_in_project_manager() const;

	void _settings_changed();
	void _settings_property_edited();
	void _settings_save();
	void _apply_changed_settings();
	void _connect_history_log();
	void _create_setting_override(const String &in_setting, const Variant in_value);
	void _remove_setting_override(const String &in_setting);
	void _refresh_after_override_change(const String &in_setting);

	void _update_icons();
	void _tabs_tab_changed(int in_tab);
	void _focus_current_search_box();
	void _advanced_toggled(bool in_button_pressed);
	void _editor_restart_request();
	void _editor_restart();
	void _editor_restart_close();

	void _update_dynamic_property_hints();
	static bool _is_navigation_modifier(const String &in_path);
	static void _undo_redo_callback(void *in_self, const String &in_name_arg);

	void _update_shortcuts();
	TreeItem *_create_section_row(const String &in_title, const ListState &in_state);
	TreeItem *_create_shortcut_row(TreeItem *in_parent, const ShortcutRow &in_row);
	void _create_event_row(TreeItem *in_parent, const ShortcutRow &in_row, int in_index);
	void _add_action_rows(TreeItem *in_section, const ListState &in_state);
	void _add_editor_sections(const List<String> &in_paths, HashMap<String, TreeItem *> &r_sections, const ListState &in_state);
	void _add_editor_rows(const List<String> &in_paths, const HashMap<String, TreeItem *> &in_sections, const ListState &in_state);
	bool _should_display_shortcut(const String &in_path, const Array &in_events, const String &in_name_arg = String()) const;

	void _shortcut_button_pressed(Object *in_item, int in_column, int in_idx_arg, MouseButton in_button = MouseButton::LEFT);
	void _shortcut_cell_double_clicked();
	void _select_edited_binding(TreeItem *in_item);
	void _erase_binding(const String &in_row_type);
	void _revert_binding();
	void _event_config_confirmed();
	void _store_events(const String &in_identifier, const Array &in_events, bool in_is_action);
	void _update_builtin_action(const String &in_name_arg, const Array &in_events);
	void _update_shortcut_events(const String &in_path, const Array &in_events);
	void _commit_with_refresh(EditorUndoRedoManager *in_undo_redo);
	static Array _get_key_events(const List<Ref<InputEvent>> &in_events);
	static Array _get_default_action_events(const String &in_action);

	TreeItem *_get_drop_target(const Point2 &in_point) const;
	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

protected:
	static void register_members();

public:
	static EditorSettingsDialog *get_singleton() { return singleton; }
	static void update_3d_navigation_preset();

	void popup_edit_settings();
	void set_current_section(const String &in_section);
	void set_advanced_mode_enabled(bool in_enabled);

	EditorSettingsDialog();
	~EditorSettingsDialog();
};
