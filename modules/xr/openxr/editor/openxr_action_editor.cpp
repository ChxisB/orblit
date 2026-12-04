/**************************************************************************/
/*  openxr_action_editor.cpp                                              */

#include "openxr_action_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"

void OpenXRActionEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_do_set_name", "name"), &OpenXRActionEditor::_do_set_name);
	ClassRegistry::bind_method(D_METHOD("_do_set_localized_name", "name"), &OpenXRActionEditor::_do_set_localized_name);
	ClassRegistry::bind_method(D_METHOD("_do_set_action_type", "type"), &OpenXRActionEditor::_do_set_action_type);

	ADD_SIGNAL(MethodInfo("remove", PropertyInfo(Variant::OBJECT, "action_editor")));
	ADD_SIGNAL(MethodInfo("action_renamed", PropertyInfo(Variant::OBJECT, "action_editor")));
}

void OpenXRActionEditor::_theme_changed() {
	rem_action->set_button_icon(get_theme_icon(CACHED_NAME("Remove"), EditorStringName(EditorIcons)));
}

void OpenXRActionEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_theme_changed();
		} break;
	}
}

void OpenXRActionEditor::_on_action_name_changed(const String &in_new_text) {
	if (action->get_name() != in_new_text) {
		undo_redo->create_action(TTR("Rename Action"));
		undo_redo->add_do_method(this, "_do_set_name", in_new_text);
		undo_redo->add_undo_method(this, "_do_set_name", action->get_name());
		undo_redo->commit_action(false);

		// If our localized name matches our action name, set this too
		if (action->get_name() == action->get_localized_name()) {
			undo_redo->create_action(TTR("Rename Actions Localized name"));
			undo_redo->add_do_method(this, "_do_set_localized_name", in_new_text);
			undo_redo->add_undo_method(this, "_do_set_localized_name", action->get_localized_name());
			undo_redo->commit_action(false);

			action->set_localized_name(in_new_text);
			action_localized_name->set_text(in_new_text);
		}

		action->set_name(in_new_text);
		action->set_edited(true);
		action_name_dirty = true;
	}
}

void OpenXRActionEditor::_do_set_name(const String &in_new_text) {
	action->set_name(in_new_text);
	action->set_edited(true);
	action_name->set_text(in_new_text);
}

void OpenXRActionEditor::_on_action_localized_name_changed(const String &in_new_text) {
	if (action->get_localized_name() != in_new_text) {
		undo_redo->create_action(TTR("Rename Actions Localized name"));
		undo_redo->add_do_method(this, "_do_set_localized_name", in_new_text);
		undo_redo->add_undo_method(this, "_do_set_localized_name", action->get_localized_name());
		undo_redo->commit_action(false);

		action->set_localized_name(in_new_text);
		action->set_edited(true);
	}
}

void OpenXRActionEditor::_do_set_localized_name(const String &in_new_text) {
	action->set_localized_name(in_new_text);
	action->set_edited(true);
	action_localized_name->set_text(in_new_text);
}

void OpenXRActionEditor::_on_item_selected(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, OpenXRAction::OPENXR_ACTION_MAX);

	OpenXRAction::ActionType action_type = OpenXRAction::ActionType(in_idx_arg);

	if (action->get_action_type() != action_type) {
		undo_redo->create_action(TTR("Change Action Type"));
		undo_redo->add_do_method(this, "_do_set_action_type", action_type);
		undo_redo->add_undo_method(this, "_do_set_action_type", action->get_action_type());
		undo_redo->commit_action(false);

		action->set_action_type(action_type);
		action->set_edited(true);
	}
}

void OpenXRActionEditor::_do_set_action_type(OpenXRAction::ActionType in_action_type) {
	action->set_action_type(in_action_type);
	action->set_edited(true);
	action_type_button->select(int(action->get_action_type()));
}

void OpenXRActionEditor::_on_remove_action() {
	emit_signal("remove", this);
}

void OpenXRActionEditor::_on_focus_exit() {
	if (action_name_dirty) {
		emit_signal("action_renamed", this);
		action_name_dirty = false;
	}
}

OpenXRActionEditor::OpenXRActionEditor(const Ref<OpenXRAction> &in_action_arg) {
	undo_redo = EditorUndoRedoManager::get_singleton();
	action = in_action_arg;

	set_h_size_flags(Control::SIZE_EXPAND_FILL);

	action_name = heap_new(LineEdit);
	action_name->set_text(action->get_name());
	action_name->set_tooltip_text(TTR("Internal name of the action. Some XR runtimes don't allow spaces or special characters."));
	action_name->set_custom_minimum_size(Size2(150.0 * EDSCALE, 0.0));
	action_name->connect(SCENE_NAME(text_changed), member_callable(this, &OpenXRActionEditor::_on_action_name_changed));
	action_name->connect(SCENE_NAME(focus_exited), member_callable(this, &OpenXRActionEditor::_on_focus_exit));
	action_name->set_accessibility_name(TTRC("Action Name"));
	add_child(action_name);

	action_localized_name = heap_new(LineEdit);
	action_localized_name->set_text(action->get_localized_name());
	action_localized_name->set_tooltip_text(TTR("Human-readable name of the action. This can be displayed to end users."));
	action_localized_name->set_custom_minimum_size(Size2(150.0 * EDSCALE, 0.0));
	action_localized_name->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	action_localized_name->connect(SCENE_NAME(text_changed), member_callable(this, &OpenXRActionEditor::_on_action_localized_name_changed));
	action_localized_name->set_accessibility_name(TTRC("Action Localized Name"));
	add_child(action_localized_name);

	action_type_button = heap_new(OptionButton);
	action_type_button->set_tooltip_text(TTR("Type of the action"));
	action_type_button->add_item("Bool", OpenXRAction::OPENXR_ACTION_BOOL);
	action_type_button->add_item("Float", OpenXRAction::OPENXR_ACTION_FLOAT);
	action_type_button->add_item("Vector2", OpenXRAction::OPENXR_ACTION_VECTOR2);
	action_type_button->add_item("Pose", OpenXRAction::OPENXR_ACTION_POSE);
	action_type_button->add_item("Haptic", OpenXRAction::OPENXR_ACTION_HAPTIC);
	action_type_button->set_accessibility_name(TTRC("Action Type"));
	action_type_button->select(int(action->get_action_type()));
	action_type_button->set_custom_minimum_size(Size2(100.0 * EDSCALE, 0.0));
	action_type_button->connect(SCENE_NAME(item_selected), member_callable(this, &OpenXRActionEditor::_on_item_selected));
	add_child(action_type_button);

	// maybe add dropdown to edit our toplevel paths, or do we deduce them from our suggested bindings?

	rem_action = heap_new(Button);
	rem_action->set_tooltip_text(TTR("Remove action"));
	rem_action->connect(SCENE_NAME(pressed), member_callable(this, &OpenXRActionEditor::_on_remove_action));
	rem_action->set_flat(true);
	add_child(rem_action);
}
