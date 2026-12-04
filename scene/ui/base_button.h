/**************************************************************************/
/*  base_button.h                                                         */

#pragma once

#include "core/input/shortcut.h"
#include "scene/ui/control.h"

class ButtonGroup;
class Timer;

class BaseButton : public Control {
	ORBLIT_CLASS(BaseButton, Control);

public:
	enum ActionMode {
		ACTION_MODE_BUTTON_PRESS,
		ACTION_MODE_BUTTON_RELEASE,
	};

private:
	struct ThemeCache {
		int click_margin = 0;

		Ref<AudioStream> focus_sound;
		Ref<AudioStream> hover_sound;
		Ref<AudioStream> pressed_sound;
		Ref<AudioStream> pressed_disabled_sound;
	} theme_cache;

	BitField<MouseButtonMask> button_mask = MouseButtonMask::LEFT;
	bool toggle_mode = false;
	bool shortcut_in_tooltip = true;
	bool was_mouse_pressed = false;
	bool keep_pressed_outside = false;
	bool shortcut_feedback = true;
	Ref<Shortcut> shortcut;
	ObjectID shortcut_context;

	ActionMode action_mode = ACTION_MODE_BUTTON_RELEASE;
	struct Status {
		bool pressed = false;
		bool hovering = false;
		bool press_attempt = false;
		bool pressing_inside = false;
		bool pressed_down_with_focus = false;
		bool disabled = false;
		int touch_index = -1;
	} status;

	Ref<ButtonGroup> button_group;

	void _unpress_group();
	void _pressed();
	void _toggled(bool in_pressed);

	void on_action_event(Ref<InputEvent> in_event);

	Timer *shortcut_feedback_timer = nullptr;
	bool in_shortcut_feedback = false;
	void _shortcut_feedback_timeout();
	bool _is_touch_inside(const Point2 &in_local_position) const;

protected:
	virtual void pressed();
	virtual void toggled(bool in_pressed);
	static void register_members();
	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	void _notification(int in_what);

	bool _was_pressed_by_mouse() const;
	void _accessibility_action_click(const Variant &in_data_arg);

	ORBLIT_VIRTUAL0(_pressed)
	ORBLIT_VIRTUAL1(_toggled, bool)

public:
	enum DrawMode {
		DRAW_NORMAL,
		DRAW_PRESSED,
		DRAW_HOVER,
		DRAW_DISABLED,
		DRAW_HOVER_PRESSED,
	};

	DrawMode get_draw_mode() const;

	virtual bool has_point(const Point2 &in_point) const override;

	bool is_pressed() const; ///< return whether button is pressed (toggled in)
	bool is_pressing() const; ///< return whether button is pressed (toggled in)
	bool is_hovered() const;

	void press();
	void set_pressed(bool in_pressed); // Only works in toggle mode.
	void set_pressed_no_signal(bool in_pressed);

	void set_toggle_mode(bool in_on);
	bool is_toggle_mode() const;

	void set_shortcut_in_tooltip(bool in_on);
	bool is_shortcut_in_tooltip_enabled() const;

	void set_disabled(bool in_disabled);
	bool is_disabled() const;

	void set_action_mode(ActionMode in_mode);
	ActionMode get_action_mode() const;

	void set_keep_pressed_outside(bool in_on);
	bool is_keep_pressed_outside() const;

	void set_shortcut_feedback(bool in_enable);
	bool is_shortcut_feedback() const;

	void set_button_mask(BitField<MouseButtonMask> in_mask_arg);
	BitField<MouseButtonMask> get_button_mask() const;

	void set_shortcut(const Ref<Shortcut> &in_shortcut);
	Ref<Shortcut> get_shortcut() const;

	virtual Control *make_custom_tooltip(const String &in_text) const override;

	void set_button_group(const Ref<ButtonGroup> &in_group_arg);
	Ref<ButtonGroup> get_button_group() const;

	PackedStringArray get_configuration_warnings() const override;

	BaseButton();
	~BaseButton();
};

DECLARE_VARIANT_ENUM(BaseButton::DrawMode)
DECLARE_VARIANT_ENUM(BaseButton::ActionMode)

class ButtonGroup : public Resource {
	ORBLIT_CLASS(ButtonGroup, Resource);
	friend class BaseButton;
	HashSet<BaseButton *> buttons;
	bool allow_unpress = false;

protected:
	static void register_members();

public:
	BaseButton *get_pressed_button();
	void get_buttons(List<BaseButton *> *out_buttons);
	TypedArray<BaseButton> _get_buttons();
	void set_allow_unpress(bool in_enabled);
	bool is_allow_unpress();
	ButtonGroup();
};
