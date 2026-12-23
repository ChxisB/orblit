/**************************************************************************/
/*  editor_settings_dialog_bindings.cpp                                   */

// Changing what a row of the Shortcuts tab is bound to.

#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "core/input/shortcut.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog.h"
#include "editor/settings/input_event_configuration_dialog.h"
#include "scene/debugger/view_spatial_controller.h"
#include "scene/ui/label.h"
#include "scene/ui/tree.h"

Array EditorSettingsDialog::_get_key_events(const List<Ref<InputEvent>> &in_events) {
	// The editor only binds keys.
	Array keys;
	for (const Ref<InputEvent> &event : in_events) {
		if (Ref<InputEventKey>(event).is_valid()) {
			keys.push_back(event);
		}
	}
	return keys;
}

Array EditorSettingsDialog::_get_default_action_events(const String &in_action) {
	return _get_key_events(InputMap::get_singleton()->get_builtins_with_feature_overrides_applied()[in_action]);
}

void EditorSettingsDialog::_select_edited_binding(TreeItem *in_item) {
	const bool is_event = String(in_item->get_meta("type")) == "event";
	// An event row edits one binding of the shortcut that it sits under.
	TreeItem *row = is_event ? in_item->get_parent() : in_item;
	is_editing_action = in_item->get_meta("is_action");
	current_edited_identifier = row->get_meta("shortcut_identifier");
	current_events = row->get_meta("events");
	current_event_index = is_event ? int(in_item->get_meta("event_index")) : -1;
}

void EditorSettingsDialog::_shortcut_button_pressed(Object *in_item, int in_column, int in_idx_arg, MouseButton in_button) {
	if (in_button != MouseButton::LEFT) {
		return;
	}
	TreeItem *ti = Object::cast_to<TreeItem>(in_item);
	RETURN_IF_NULL_MSG(ti, "Object passed is not a TreeItem.");

	_select_edited_binding(ti);
	switch (ShortcutButton(in_idx_arg)) {
		case SHORTCUT_ADD: {
			shortcut_editor->popup_and_configure();
		} break;
		case SHORTCUT_EDIT: {
			shortcut_editor->popup_and_configure(current_events[current_event_index]);
		} break;
		case SHORTCUT_ERASE: {
			_erase_binding(ti->get_meta("type"));
		} break;
		case SHORTCUT_REVERT: {
			_revert_binding();
		} break;
	}
}

// Erasing on a shortcut row clears all of it. On an event row it clears one.
void EditorSettingsDialog::_erase_binding(const String &in_row_type) {
	if (in_row_type == "shortcut") {
		_store_events(current_edited_identifier, Array(), is_editing_action);
	} else if (in_row_type == "event") {
		current_events.remove_at(current_event_index);
		_store_events(current_edited_identifier, current_events, is_editing_action);
	}
}

void EditorSettingsDialog::_revert_binding() {
	if (is_editing_action) {
		_update_builtin_action(current_edited_identifier, _get_default_action_events(current_edited_identifier));
		return;
	}
	const Ref<Shortcut> shortcut = EditorSettings::get_singleton()->get_shortcut(current_edited_identifier);
	_update_shortcut_events(current_edited_identifier, shortcut->get_meta("original"));
}

void EditorSettingsDialog::_shortcut_cell_double_clicked() {
	TreeItem *item = shortcuts->get_selected();
	if (!item) {
		return;
	}
	const String type = item->get_meta("type");
	const int column = shortcuts->get_selected_column();
	// The name of a shortcut folds it.
	if (type == "shortcut" && column == 0) {
		if (item->get_first_child()) {
			item->set_collapsed(!item->is_collapsed());
		}
		return;
	}
	if (column != 1) {
		return;
	}

	// The binding edits an event. A shortcut row stands for its first one.
	TreeItem *target = nullptr;
	if (type == "shortcut") {
		target = item->get_first_child();
	} else if (type == "event") {
		target = item;
	}
	if (!target || target->get_button_by_id(1, SHORTCUT_EDIT) == -1) {
		return;
	}
	if (type == "shortcut") {
		item->set_collapsed(false);
		// With several events the user has to pick one.
		if (item->get_child_count() != 1) {
			return;
		}
	}
	_shortcut_button_pressed(target, 1, SHORTCUT_EDIT);
}

void EditorSettingsDialog::_event_config_confirmed() {
	const Ref<InputEventKey> event = shortcut_editor->get_event();
	if (event.is_null()) {
		return;
	}

	if (current_event_index == -1) {
		current_events.push_back(event);
	} else {
		current_events[current_event_index] = event;
	}
	_store_events(current_edited_identifier, current_events, is_editing_action);
}

void EditorSettingsDialog::_store_events(const String &in_identifier, const Array &in_events, bool in_is_action) {
	if (in_is_action) {
		_update_builtin_action(in_identifier, in_events);
	} else {
		_update_shortcut_events(in_identifier, in_events);
	}
}

void EditorSettingsDialog::_commit_with_refresh(EditorUndoRedoManager *in_undo_redo) {
	for (const char *method : { "_update_shortcuts", "_settings_changed" }) {
		in_undo_redo->add_do_method(this, method);
		in_undo_redo->add_undo_method(this, method);
	}
	in_undo_redo->commit_action();
}

void EditorSettingsDialog::_update_builtin_action(const String &in_name_arg, const Array &in_events) {
	EditorSettings *settings = EditorSettings::get_singleton();
	// The Project Manager has no undo history.
	if (_is_in_project_manager()) {
		settings->mark_setting_changed("builtin_action_overrides");
		settings->set_builtin_action_override(in_name_arg, in_events);
		_update_shortcuts();
		_settings_changed();
		return;
	}

	Array previous = settings->get_builtin_action_overrides(in_name_arg);
	if (previous.is_empty()) {
		previous = _get_default_action_events(in_name_arg);
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Edit Built-in Action: %s"), in_name_arg));
	undo_redo->add_do_method(settings, "mark_setting_changed", "builtin_action_overrides");
	undo_redo->add_undo_method(settings, "mark_setting_changed", "builtin_action_overrides");
	undo_redo->add_do_method(settings, "set_builtin_action_override", in_name_arg, in_events);
	undo_redo->add_undo_method(settings, "set_builtin_action_override", in_name_arg, previous);
	_commit_with_refresh(undo_redo);
}

void EditorSettingsDialog::_update_shortcut_events(const String &in_path, const Array &in_events) {
	EditorSettings *settings = EditorSettings::get_singleton();
	const Ref<Shortcut> shortcut = settings->get_shortcut(in_path);

	// The Project Manager has no undo history.
	if (_is_in_project_manager()) {
		shortcut->set_events(in_events);
		settings->mark_setting_changed("shortcuts");
		_update_shortcuts();
		_settings_changed();
	} else {
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		// The history is fixed to that of the settings. The shortcut is a resource,
		// which would file the action under the scene instead.
		undo_redo->create_action(vformat(TTR("Edit Shortcut: %s"), in_path), UndoRedo::MERGE_DISABLE, settings);
		undo_redo->force_fixed_history();
		undo_redo->add_do_method(shortcut.ptr(), "set_events", in_events);
		undo_redo->add_undo_method(shortcut.ptr(), "set_events", shortcut->get_events());
		undo_redo->add_do_method(settings, "mark_setting_changed", "shortcuts");
		undo_redo->add_undo_method(settings, "mark_setting_changed", "shortcuts");
		_commit_with_refresh(undo_redo);
	}

	if (_is_navigation_modifier(in_path)) {
		settings->set_manually("editors/spatial/navigation/navigation_scheme", (int)View3DController::NAV_SCHEME_CUSTOM);
	}
}

TreeItem *EditorSettingsDialog::_get_drop_target(const Point2 &in_point) const {
	// A drop from the keyboard has no position and lands on the selected row.
	if (in_point == Vector2(Math::INF, Math::INF)) {
		return shortcuts->get_selected();
	}
	return shortcuts->get_item_at_position(in_point);
}

// Only events can be dragged, to change which one comes first.
Variant EditorSettingsDialog::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	TreeItem *dragged = shortcuts->get_selected();
	if (!dragged || String(dragged->get_meta("type", "")) != "event") {
		return Variant();
	}

	shortcuts->set_drag_preview(heap_new(Label(vformat(TTR("Event %d"), dragged->get_meta("event_index")))));
	shortcuts->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN);
	// The selection says what is being dragged, but a drag still needs a value.
	return Dictionary();
}

bool EditorSettingsDialog::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	TreeItem *dragged = shortcuts->get_selected();
	TreeItem *target = _get_drop_target(in_point);
	if (!dragged || !target || target == dragged || String(target->get_meta("type", "")) != "event") {
		return false;
	}
	// An event cannot move to another shortcut.
	return dragged->get_parent()->get_meta("shortcut_identifier") == target->get_parent()->get_meta("shortcut_identifier");
}

void EditorSettingsDialog::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (!can_drop_data_fw(in_point, in_data_arg, in_from)) {
		return;
	}
	TreeItem *dragged = shortcuts->get_selected();
	TreeItem *target = _get_drop_target(in_point);
	if (!target) {
		return;
	}

	Array events = dragged->get_parent()->get_meta("events");
	const int from = dragged->get_meta("event_index");
	const Variant moved = events[from];
	events.remove_at(from);
	events.insert(int(target->get_meta("event_index")), moved);
	_store_events(dragged->get_parent()->get_meta("shortcut_identifier"), events, dragged->get_meta("is_action"));
}
