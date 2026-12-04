/**************************************************************************/
/*  touch_actions_panel.cpp                                               */

#include "touch_actions_panel.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/style_box_flat.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/color_rect.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/display_system.h"

void TouchActionsPanel::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			DisplaySystem::get_singleton()->set_hardware_keyboard_connection_change_callback(member_callable(this, &TouchActionsPanel::_hardware_keyboard_connected));
			_hardware_keyboard_connected(DisplaySystem::get_singleton()->has_hardware_keyboard());
			DisplaySystem::get_singleton()->connect("orientation_changed", member_callable(this, &TouchActionsPanel::_screen_orientation_changed));
			if (!is_floating && !portrait_mode) {
				get_parent()->move_child(this, embedded_panel_index);
			}
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			set_input_enabled(is_visible_in_stage());
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			if (is_floating) {
				drag_handle->set_texture(get_editor_theme_icon(CACHED_NAME("DragHandle")));
				layout_toggle_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Orientation")));
				lock_panel_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Lock")));
			} else {
				if (embedded_panel_index == 1) {
					panel_pos_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ControlAlignLeftWide")));
				} else {
					panel_pos_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ControlAlignRightWide")));
				}
			}
			save_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Save")));
			delete_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Remove")));
			undo_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("UndoRedo")));
			redo_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Redo")));
			cut_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ActionCut")));
			copy_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ActionCopy")));
			paste_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ActionPaste")));
			tab_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("KeyboardTab")));
		} break;
	}
}

void TouchActionsPanel::input(const Ref<InputEvent> &event) {
	if (ctrl_btn_pressed) {
		event->call(CACHED_NAME("set_ctrl_pressed"), true);
	}

	if (shift_btn_pressed) {
		event->call(CACHED_NAME("set_shift_pressed"), true);
	}

	if (alt_btn_pressed) {
		event->call(CACHED_NAME("set_alt_pressed"), true);
	}
}

void TouchActionsPanel::_hardware_keyboard_connected(bool in_connected) {
	set_visible(!in_connected);
}

void TouchActionsPanel::_screen_orientation_changed(int in_new_orientation) {
	portrait_mode = in_new_orientation == DisplaySystemEnums::SENSOR_ORIENTATION_PORTRAIT;

	if (is_floating) {
		set_position(DEFINE_EDITOR_SETTING(portrait_mode ? "_touch_actions_panel_portrait_pos" : "_touch_actions_panel_position", Point2(100, 480)));
		return;
	}

	box->set_vertical(!portrait_mode);
	box->set_alignment(portrait_mode ? BoxContainer::ALIGNMENT_CENTER : BoxContainer::ALIGNMENT_BEGIN);
	panel_pos_button->set_visible(!portrait_mode);
	separator->set_color(portrait_mode ? Color(0, 0, 0, 0) : Color(0.5, 0.5, 0.5));
	get_parent()->move_child(this, portrait_mode ? 1 : embedded_panel_index);
	get_parent()->call("set_vertical", portrait_mode);
}

void TouchActionsPanel::_simulate_editor_shortcut(const String &in_shortcut_name) {
	Ref<Shortcut> shortcut = ED_GET_SHORTCUT(in_shortcut_name);

	if (shortcut.is_valid() && !shortcut->get_events().is_empty()) {
		Ref<InputEventKey> event = shortcut->get_events()[0];
		if (event.is_valid()) {
			event->set_pressed(true);
			Input::get_singleton()->parse_input_event(event);
		}
	}
}

void TouchActionsPanel::_simulate_key_press(Key in_keycode) {
	Ref<InputEventKey> event;
	event.instantiate();
	event->set_keycode(in_keycode);
	event->set_pressed(true);
	Input::get_singleton()->parse_input_event(event);
}

void TouchActionsPanel::_on_modifier_button_toggled(bool in_pressed, int in_modifier) {
	switch ((Modifier)in_modifier) {
		case MODIFIER_CTRL:
			ctrl_btn_pressed = in_pressed;
			break;
		case MODIFIER_SHIFT:
			shift_btn_pressed = in_pressed;
			break;
		case MODIFIER_ALT:
			alt_btn_pressed = in_pressed;
			break;
	}
}

Button *TouchActionsPanel::_add_new_action_button(const String &in_shortcut, const String &in_name_arg, Key in_keycode) {
	Button *action_button = heap_new(Button);
	action_button->set_theme_type_variation("TouchActionsPanelButton");
	action_button->set_accessibility_name(in_name_arg);
	action_button->set_focus_mode(FOCUS_ACCESSIBILITY);
	action_button->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	if (in_keycode == Key::NONE) {
		action_button->connect(SCENE_NAME(pressed), member_callable(this, &TouchActionsPanel::_simulate_editor_shortcut).bind(in_shortcut));
	} else {
		action_button->connect(SCENE_NAME(pressed), member_callable(this, &TouchActionsPanel::_simulate_key_press).bind(in_keycode));
	}
	box->add_child(action_button);
	return action_button;
}

void TouchActionsPanel::_add_new_modifier_button(Modifier in_modifier) {
	String text;
	switch (in_modifier) {
		case MODIFIER_CTRL:
			text = "Ctrl";
			break;
		case MODIFIER_SHIFT:
			text = "Shift";
			break;
		case MODIFIER_ALT:
			text = "Alt";
			break;
	}
	Button *toggle_button = heap_new(Button);
	toggle_button->set_text(text);
	toggle_button->set_toggle_mode(true);
	toggle_button->set_theme_type_variation("TouchActionsPanelButton");
	toggle_button->set_accessibility_name(text);
	toggle_button->set_focus_mode(FOCUS_ACCESSIBILITY);
	toggle_button->connect(SCENE_NAME(toggled), member_callable(this, &TouchActionsPanel::_on_modifier_button_toggled).bind((int)in_modifier));
	box->add_child(toggle_button);
}

void TouchActionsPanel::_on_drag_handle_gui_input(const Ref<InputEvent> &in_event) {
	if (locked_panel) {
		return;
	}
	Ref<InputEventMouseButton> mouse_button_event = in_event;
	if (mouse_button_event.is_valid() && mouse_button_event->get_button_index() == MouseButton::LEFT) {
		if (mouse_button_event->is_pressed()) {
			dragging = true;
			drag_offset = mouse_button_event->get_position();
		} else {
			if (dragging) {
				dragging = false;
				EditorSettings::get_singleton()->set(portrait_mode ? "_touch_actions_panel_portrait_pos" : "_touch_actions_panel_position", get_position());
				EditorSettings::get_singleton()->save();
			}
		}
	}

	Ref<InputEventMouseMotion> mouse_motion_event = in_event;
	if (dragging && mouse_motion_event.is_valid()) {
		Vector2 new_position = get_position() + mouse_motion_event->get_relative();
		const float margin = 15.0;
		Vector2 parent_size = get_parent_area_size();
		Vector2 panel_size = get_size();
		new_position = new_position.clamp(Vector2(margin, margin), parent_size - panel_size - Vector2(margin, margin));
		set_position(new_position);
	}
}

void TouchActionsPanel::_switch_layout() {
	box->set_vertical(!box->is_vertical());
	reset_size();
	queue_redraw();
	EditorSettings::get_singleton()->set("_touch_actions_panel_vertical_layout", box->is_vertical());
	EditorSettings::get_singleton()->save();
}

void TouchActionsPanel::_lock_panel_toggled(bool in_pressed) {
	locked_panel = in_pressed;
	layout_toggle_button->set_visible(!in_pressed);
	drag_handle->set_visible(!in_pressed);
	reset_size();
	queue_redraw();
}

void TouchActionsPanel::_switch_embedded_panel_side() {
	if (embedded_panel_index == 0) {
		embedded_panel_index = 1;
		panel_pos_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ControlAlignLeftWide")));
	} else {
		embedded_panel_index = 0;
		panel_pos_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ControlAlignRightWide")));
	}
	get_parent()->move_child(this, embedded_panel_index); // Parent is a hbox with only two children -- TouchActionsPanel and main Editor UI.
	EditorSettings::get_singleton()->set("_touch_actions_panel_embed_index", embedded_panel_index);
	EditorSettings::get_singleton()->save();
}

TouchActionsPanel::TouchActionsPanel(bool in_floating) {
	is_floating = in_floating;

	Vector2 parent_area = get_parent_area_size();
	portrait_mode = parent_area.height > parent_area.width;

	if (is_floating) {
		Ref<StyleBoxFlat> panel_style;
		panel_style.instantiate();
		panel_style->set_bg_color(Color(0.1, 0.1, 0.1, 1));
		panel_style->set_border_color(Color(0.3, 0.3, 0.3, 1));
		panel_style->set_border_width_all(3);
		panel_style->set_corner_radius_all(10);
		panel_style->set_content_margin_all(12);
		add_theme_style_override(SCENE_NAME(panel), panel_style);

		set_position(DEFINE_EDITOR_SETTING(portrait_mode ? "_touch_actions_panel_portrait_pos" : "_touch_actions_panel_position", Point2(100, 480)));
	}

	box = heap_new(BoxContainer);
	box->set_alignment(portrait_mode ? BoxContainer::ALIGNMENT_CENTER : BoxContainer::ALIGNMENT_BEGIN);
	box->add_theme_constant_override("separation", 20);
	if (is_floating) {
		box->set_vertical(DEFINE_EDITOR_SETTING("_touch_actions_panel_vertical_layout", false));
	} else {
		box->set_vertical(true);
	}
	add_child(box);

	if (is_floating) {
		drag_handle = heap_new(TextureRect);
		drag_handle->set_custom_minimum_size(Size2(40, 40));
		drag_handle->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
		drag_handle->connect(SCENE_NAME(gui_input), member_callable(this, &TouchActionsPanel::_on_drag_handle_gui_input));
		box->add_child(drag_handle);

		layout_toggle_button = heap_new(Button);
		layout_toggle_button->set_theme_type_variation("TouchActionsPanelButton");
		layout_toggle_button->set_accessibility_name(TTRC("Switch Layout"));
		layout_toggle_button->set_focus_mode(FOCUS_ACCESSIBILITY);
		layout_toggle_button->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
		layout_toggle_button->connect(SCENE_NAME(pressed), member_callable(this, &TouchActionsPanel::_switch_layout));
		box->add_child(layout_toggle_button);

		lock_panel_button = heap_new(Button);
		lock_panel_button->set_toggle_mode(true);
		lock_panel_button->set_theme_type_variation("TouchActionsPanelButton");
		lock_panel_button->set_accessibility_name(TTRC("Lock Panel"));
		lock_panel_button->set_focus_mode(FOCUS_ACCESSIBILITY);
		lock_panel_button->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
		lock_panel_button->connect(SCENE_NAME(toggled), member_callable(this, &TouchActionsPanel::_lock_panel_toggled));
		box->add_child(lock_panel_button);
	} else {
		panel_pos_button = heap_new(Button);
		panel_pos_button->set_theme_type_variation("TouchActionsPanelButton");
		panel_pos_button->set_accessibility_name(TTRC("Switch Embedded Panel Position"));
		panel_pos_button->set_focus_mode(FOCUS_ACCESSIBILITY);
		panel_pos_button->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
		panel_pos_button->set_visible(!portrait_mode);
		panel_pos_button->connect(SCENE_NAME(pressed), member_callable(this, &TouchActionsPanel::_switch_embedded_panel_side));
		box->add_child(panel_pos_button);

		embedded_panel_index = DEFINE_EDITOR_SETTING("_touch_actions_panel_embed_index", 0);
	}

	separator = heap_new(ColorRect);
	if (is_floating || !portrait_mode) {
		separator->set_color(Color(0.5, 0.5, 0.5));
	} else {
		// Using it as a margin for corner radius.
		separator->set_color(Color(0, 0, 0, 0));
	}
	separator->set_custom_minimum_size(Size2(2, 2));
	box->add_child(separator);

	// Add action buttons.
	save_button = _add_new_action_button("editor/save_scene", TTRC("Save"));
	delete_button = _add_new_action_button("", TTRC("Delete"), Key::KEY_DELETE);
	undo_button = _add_new_action_button("ui_undo", TTRC("Undo"));
	redo_button = _add_new_action_button("ui_redo", TTRC("Redo"));
	cut_button = _add_new_action_button("ui_cut", TTRC("Cut"));
	copy_button = _add_new_action_button("ui_copy", TTRC("Copy"));
	paste_button = _add_new_action_button("ui_paste", TTRC("Paste"));
	tab_button = _add_new_action_button("", TTRC("Tab"), Key::TAB);

	_add_new_modifier_button(MODIFIER_CTRL);
	_add_new_modifier_button(MODIFIER_SHIFT);
	_add_new_modifier_button(MODIFIER_ALT);
}
