/**************************************************************************/
/*  openxr_select_action_dialog.cpp                                       */

#include "openxr_select_action_dialog.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/scroll_container.h"

void OpenXRSelectActionDialog::register_members() {
	ADD_SIGNAL(MethodInfo("action_selected", PropertyInfo(Variant::STRING, "action")));
}

void OpenXRSelectActionDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			scroll->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree")));
		} break;
	}
}

void OpenXRSelectActionDialog::_on_select_action(const String &in_action_arg) {
	if (selected_action != "") {
		EntityPath button_path = action_buttons[selected_action];
		Button *button = Object::cast_to<Button>(get_entity(button_path));
		if (button != nullptr) {
			button->set_flat(true);
		}
	}

	selected_action = in_action_arg;

	if (selected_action != "") {
		EntityPath button_path = action_buttons[selected_action];
		Button *button = Object::cast_to<Button>(get_entity(button_path));
		if (button != nullptr) {
			button->set_flat(false);
		}
	}
}

void OpenXRSelectActionDialog::open() {
	RETURN_IF(action_map.is_null());

	// Out with the old.
	while (main_vb->get_child_count() > 0) {
		heap_delete(main_vb->get_child(0));
	}

	selected_action = "";
	action_buttons.clear();

	// In with the new.
	Array action_sets = action_map->get_action_sets();
	for (int i = 0; i < action_sets.size(); i++) {
		Ref<OpenXRActionSet> action_set = action_sets[i];

		Label *action_set_label = heap_new(Label);
		action_set_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
		action_set_label->set_text(action_set->get_localized_name());
		main_vb->add_child(action_set_label);

		Array actions = action_set->get_actions();
		for (int j = 0; j < actions.size(); j++) {
			Ref<OpenXRAction> action = actions[j];

			HBoxContainer *action_hb = heap_new(HBoxContainer);
			main_vb->add_child(action_hb);

			Control *indent_node = heap_new(Control);
			indent_node->set_custom_minimum_size(Size2(10.0, 0.0));
			action_hb->add_child(indent_node);

			Button *action_button = heap_new(Button);
			String action_name = action->get_name_with_set();
			action_button->set_flat(true);
			action_button->set_text(action->get_name() + ": " + action->get_localized_name());
			action_button->connect(SCENE_NAME(pressed), member_callable(this, &OpenXRSelectActionDialog::_on_select_action).bind(action_name));
			action_hb->add_child(action_button);

			action_buttons[action_name] = action_button->get_path();
		}
	}

	popup_centered();
}

void OpenXRSelectActionDialog::ok_pressed() {
	if (selected_action == "") {
		return;
	}

	emit_signal("action_selected", selected_action);

	hide();
}

OpenXRSelectActionDialog::OpenXRSelectActionDialog(const Ref<OpenXRActionMap> &in_action_map) {
	action_map = in_action_map;

	set_title(TTR("Select an action"));

	scroll = heap_new(ScrollContainer);
	scroll->set_custom_minimum_size(Size2(600.0 * EDSCALE, 400.0 * EDSCALE));
	add_child(scroll);

	main_vb = heap_new(VBoxContainer);
	main_vb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	scroll->add_child(main_vb);
}
