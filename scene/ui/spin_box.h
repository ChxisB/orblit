/**************************************************************************/
/*  spin_box.h                                                            */

#pragma once

#include "scene/stage/timer.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/range.h"

// The text field inside a SpinBox. It reports the SpinBox's value and
// range to assistive technology and lets screen readers step the value.
class SpinBoxLineEdit : public LineEdit {
	ORBLIT_CLASS(SpinBoxLineEdit, LineEdit);

	void _nudge_owner_value(double in_direction);

protected:
	void _notification(int in_what);

	void _accessibility_action_inc(const Variant &in_data_arg);
	void _accessibility_action_dec(const Variant &in_data_arg);

	virtual String _get_accessibility_name() const override;
};

// A number field with a pair of arrow buttons. The text is edited like a
// LineEdit, the arrows step the value, and a vertical drag over the
// field scrubs it.
//
// The work is split over four files:
//   spin_box.cpp       construction, accessors, notifications, registration
//   spin_box_text.cpp  turning the value into text and entered text into a value
//   spin_box_input.cpp arrow clicks, key repeat, wheel and drag
//   spin_box_draw.cpp  arrow button layout and painting
class SpinBox : public Range {
	ORBLIT_CLASS(SpinBox, Range);

	enum ArrowHit {
		NO_ARROW,
		UP_ARROW,
		DOWN_ARROW,
	};

	enum Appearance {
		LOOK_IDLE,
		LOOK_HOVERED,
		LOOK_PRESSED,
		LOOK_DISABLED,
	};

	struct ButtonState {
		bool hovered = false;
		bool pressed = false;
		bool disabled = false;
	};

	struct ButtonLook {
		Ref<StyleBox> box;
		Ref<Texture2D> icon;
	};

	// Pixel geometry of the arrow block, in the SpinBox's own coordinates.
	// _update_layout() fills it from the node size and the theme.
	struct ButtonLayout {
		int block_width = 0;
		int button_width = 0;
		int gap_height = 0;
		int left = 0;
		int up_height = 0;
		int down_height = 0;
		int down_top = 0;
		int field_gap_left = 0;

		Rect2 up_rect() const { return Rect2(left, 0, button_width, up_height); }
		Rect2 down_rect() const { return Rect2(left, down_top, button_width, down_height); }
		ArrowHit arrow_at(const Point2 &in_point) const;
	};

	// State of a vertical drag that scrubs the value.
	struct Drag {
		double base_value = 0.0;
		bool allowed = false;
		bool active = false;
		Vector2 anchor;
		double travel_y = 0.0;
	};

	struct ThemeCache {
		Ref<Texture2D> up_icon;
		Ref<Texture2D> up_hover_icon;
		Ref<Texture2D> up_pressed_icon;
		Ref<Texture2D> up_disabled_icon;
		Ref<Texture2D> down_icon;
		Ref<Texture2D> down_hover_icon;
		Ref<Texture2D> down_pressed_icon;
		Ref<Texture2D> down_disabled_icon;

		Ref<StyleBox> up_base_stylebox;
		Ref<StyleBox> up_hover_stylebox;
		Ref<StyleBox> up_pressed_stylebox;
		Ref<StyleBox> up_disabled_stylebox;
		Ref<StyleBox> down_base_stylebox;
		Ref<StyleBox> down_hover_stylebox;
		Ref<StyleBox> down_pressed_stylebox;
		Ref<StyleBox> down_disabled_stylebox;

		// Bound as theme items, but the buttons are drawn without them.
		Color up_icon_modulate;
		Color up_hover_icon_modulate;
		Color up_pressed_icon_modulate;
		Color up_disabled_icon_modulate;
		Color down_icon_modulate;
		Color down_hover_icon_modulate;
		Color down_pressed_icon_modulate;
		Color down_disabled_icon_modulate;

		Ref<StyleBox> field_and_buttons_separator;
		Ref<StyleBox> up_down_buttons_separator;

		int buttons_vertical_separation = 0;
		int field_and_buttons_separation = 0;
		int buttons_width = 0;
		int icon_max_width = 0;

		Ref<AudioStream> focus_sound;
		Ref<AudioStream> pressed_sound;
		Ref<AudioStream> pressed_disabled_sound;
		Ref<AudioStream> drag_started_sound;
		Ref<AudioStream> drag_ended_sound;
	};

	SpinBoxLineEdit *line_edit = nullptr;
	Timer *repeat_timer = nullptr;

	bool update_on_text_changed = false;
	// False while live-updating text that the user has not confirmed yet.
	bool text_confirmed = true;

	String format;
	String plural_format;
	AutoTranslateMode format_auto_translate_mode = AUTO_TRANSLATE_MODE_DISABLED;
	// True when the format contains "%s" and so takes the number as text.
	bool format_uses_string = false;
	String last_number_text;

	double custom_arrow_step = 0.0;
	bool custom_arrow_round = false;

	ButtonLayout arrow_layout;
	ButtonState up_state;
	ButtonState down_state;
	Drag drag;
	ThemeCache theme_cache;

	[[nodiscard]] bool _is_plural_format_mismatched() const;
	[[nodiscard]] bool _translates_format() const;
	[[nodiscard]] String _active_format() const;
	[[nodiscard]] bool _try_format(const Variant &in_value, String &out_text) const;
	[[nodiscard]] bool _is_text_fixed_by_format() const;
	[[nodiscard]] String _fixed_text() const;
	[[nodiscard]] String _number_text() const;
	[[nodiscard]] bool _edit_text_has_separator() const;
	[[nodiscard]] Variant _evaluate_entry(const String &in_text, const String &in_raw_text) const;
	void _show_number(const String &in_number);
	void _refresh_text();
	void _refresh_text_if_number_changed();
	void _text_submitted(const String &in_text);
	void _text_changed(const String &in_text);
	void _line_edit_editing_toggled(bool in_editing);
	void _editing_started();
	void _editing_finished();

	[[nodiscard]] Size2 _icon_extent(const Ref<Texture2D> &in_icon) const;
	[[nodiscard]] int _widest_icon_width() const;
	[[nodiscard]] Appearance _appearance_of(const ButtonState &in_state) const;
	[[nodiscard]] ButtonLook _up_look(Appearance in_appearance) const;
	[[nodiscard]] ButtonLook _down_look(Appearance in_appearance) const;
	[[nodiscard]] ButtonLook _look_of(ArrowHit in_arrow) const;
	void _update_layout();
	void _draw_icon(const ButtonLook &in_look, const Rect2 &in_button);
	void _draw_buttons();

	void _play_press_sound(const ButtonState &in_state);
	void _arrow_clicked(ArrowHit in_arrow);
	void _repeat_arrow();
	void _press_left(ArrowHit in_arrow, const Point2 &in_point);
	void _press_right(ArrowHit in_arrow);
	void _scroll_value(const ButtonState &in_state, double in_change);
	void _handle_button(const Ref<InputEventMouseButton> &in_button);
	void _release_left();
	void _handle_motion(const Ref<InputEventMouseMotion> &in_motion);
	void _set_hover(ArrowHit in_arrow);
	void _drag_motion(const Ref<InputEventMouseMotion> &in_motion);
	void _begin_drag();
	void _end_drag();
	void _line_edit_gui_input(const Ref<InputEvent> &in_event);

	void _update_button_limits();

protected:
	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	void _value_changed(double in_value) override;
	virtual PackedStringArray get_configuration_warnings() const override;

	void _validate_property(PropertyInfo &in_property) const;
	void _notification(int in_what);
	static void register_members();

public:
	LineEdit *get_line_edit() { return line_edit; }

	virtual Size2 get_minimum_size() const override;

	void set_horizontal_alignment(HorizontalAlignment in_alignment);
	HorizontalAlignment get_horizontal_alignment() const;

	void set_editable(bool in_enabled);
	bool is_editable() const;

	void set_format(const String &in_format_arg);
	String get_format() const { return format; }

	void set_plural_format(const String &in_format_arg);
	String get_plural_format() const { return plural_format; }

	void set_format_with_plural(const String &in_format_arg, const String &in_plural);

	void set_format_auto_translate_mode(AutoTranslateMode in_mode);
	AutoTranslateMode get_format_auto_translate_mode() const { return format_auto_translate_mode; }

	void set_update_on_text_changed(bool in_enabled);
	bool get_update_on_text_changed() const { return update_on_text_changed; }

	void set_select_all_on_focus(bool in_enabled);
	bool is_select_all_on_focus() const;

	void apply();

	void set_custom_arrow_step(double in_custom_arrow_step) { custom_arrow_step = in_custom_arrow_step; }
	double get_custom_arrow_step() const { return custom_arrow_step; }

	void set_custom_arrow_round(bool in_round) { custom_arrow_round = in_round; }
	bool is_custom_arrow_rounding() const { return custom_arrow_round; }

	SpinBox();
};
