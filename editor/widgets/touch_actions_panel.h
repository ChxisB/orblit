/**************************************************************************/
/*  touch_actions_panel.h                                                 */

#pragma once

#include "scene/ui/panel_container.h"

class BoxContainer;
class Button;
class ColorRect;
class TextureRect;

class TouchActionsPanel : public PanelContainer {
	ORBLIT_CLASS(TouchActionsPanel, PanelContainer);

private:
	BoxContainer *box = nullptr;
	Button *save_button = nullptr;
	Button *delete_button = nullptr;
	Button *undo_button = nullptr;
	Button *redo_button = nullptr;
	Button *cut_button = nullptr;
	Button *copy_button = nullptr;
	Button *paste_button = nullptr;
	Button *tab_button = nullptr;

	TextureRect *drag_handle = nullptr;
	Button *layout_toggle_button = nullptr;
	Button *lock_panel_button = nullptr;
	Button *panel_pos_button = nullptr;
	ColorRect *separator = nullptr;

	bool locked_panel = false;
	bool dragging = false;
	Vector2 drag_offset;

	enum Modifier {
		MODIFIER_CTRL,
		MODIFIER_SHIFT,
		MODIFIER_ALT
	};

	bool ctrl_btn_pressed = false;
	bool shift_btn_pressed = false;
	bool alt_btn_pressed = false;

	bool is_floating = false; // Embedded panel mode is default.
	int embedded_panel_index = 0;
	bool portrait_mode = false;

	void _notification(int in_what);
	virtual void input(const Ref<InputEvent> &event) override;

	void _simulate_editor_shortcut(const String &in_shortcut_name);
	void _simulate_key_press(Key in_keycode);
	void _on_drag_handle_gui_input(const Ref<InputEvent> &in_event);
	void _switch_layout();
	void _lock_panel_toggled(bool in_pressed);
	void _switch_embedded_panel_side();

	Button *_add_new_action_button(const String &in_shortcut, const String &in_name_arg, Key in_keycode = Key::NONE);
	void _add_new_modifier_button(Modifier in_modifier);
	void _on_modifier_button_toggled(bool in_pressed, int in_modifier);

	void _hardware_keyboard_connected(bool in_connected);
	void _screen_orientation_changed(int in_new_orientation);

public:
	TouchActionsPanel(bool in_floating);
};
