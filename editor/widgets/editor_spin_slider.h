/**************************************************************************/
/*  editor_spin_slider.h                                                  */

#pragma once

#include "scene/ui/line_edit.h"
#include "scene/ui/range.h"
#include "scene/ui/texture_rect.h"

class EditorSpinSlider : public Range {
	ORBLIT_CLASS(EditorSpinSlider, Range);

	String label;
	bool label_chip = false;
	String suffix;
	int updown_offset = -1;
	bool hover_updown = false;

	TextureRect *grabber = nullptr;
	int grabber_range = 1;

	bool mouse_over_spin = false;
	bool mouse_over_grabber = false;
	bool mousewheel_over_grabber = false;

	bool grabbing_grabber = false;
	int grabbing_from = 0;
	float grabbing_ratio = 0.0f;

	bool grabbing_spinner_attempt = false;
	bool grabbing_spinner = false;

	bool read_only = false;
	float grabbing_spinner_dist_cache = 0.0f;
	float grabbing_spinner_speed = 0.0f;
	Vector2 grabbing_spinner_mouse_pos;
	double pre_grab_value = 0.0;

	LineEdit *value_input = nullptr;
	uint64_t value_input_closed_frame = 0;
	bool value_input_dirty = false;
	bool value_input_focus_visible = false;
	bool deferred_drag_mode = false;

public:
	enum ControlState {
		CONTROL_STATE_DEFAULT,
		CONTROL_STATE_PREFER_SLIDER,
		CONTROL_STATE_HIDE,
	};

private:
	ControlState control_state = CONTROL_STATE_DEFAULT;
	bool flat = false;
	bool editing_integer = false;

	void _grab_start();
	void _grab_end();

	void _grabber_gui_input(const Ref<InputEvent> &in_event);
	void _value_input_hidden();
	void _value_input_submitted(const String &);
	void _value_focus_exited();
	void _value_input_gui_input(const Ref<InputEvent> &in_event);

	void _evaluate_input_text();

	void _update_value_input_stylebox();
	void _ensure_value_input();
	int _get_label_width() const;
	void _draw_label(real_t in_from, int in_width, int in_baseline, const Color &in_color);
	void _draw_spin_slider();

	struct ThemeCache {
		int inspector_property_height = 0;
		int line_edit_margin = 0;
		int line_edit_margin_empty = 0;

		Color font_color;
		Color font_uneditable_color;
		Color label_color;
		Color read_only_label_color;

		Ref<Font> font;
		int font_size = 0;

		Ref<StyleBox> normal;
		Ref<StyleBox> read_only;
		Ref<StyleBox> focus;
		Ref<StyleBox> label_bg;
		Ref<StyleBox> flat_bg;

		Ref<Texture2D> updown_icon;
		Ref<Texture2D> updown_disabled_icon;
		Ref<Texture2D> grabber_highlight;
		Ref<Texture2D> grabber;
	} theme_cache;

protected:
	void _notification(int in_what);
	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	static void register_members();
	void _grabber_mouse_entered();
	void _grabber_mouse_exited();
	void _focus_entered(bool in_hide_focus = false);

public:
	String get_tooltip(const Point2 &in_pos_arg) const override;

	virtual Size2 get_minimum_size() const override;

	String get_text_value() const;
	void set_label(const String &in_label);
	String get_label() const;

	// Draws the label as a capital on a disc of its own colour.
	void set_label_chip(bool in_label_chip);
	bool has_label_chip() const;

	void set_suffix(const String &in_suffix);
	String get_suffix() const;

	void set_control_state(ControlState in_type_arg);
	ControlState get_control_state() const;

	void set_editing_integer(bool in_editing_integer);
	bool is_editing_integer() const;

	void set_read_only(bool in_enable);
	bool is_read_only() const;

	void set_flat(bool in_enable);
	bool is_flat() const;

	bool is_grabbing() const;
	void set_deferred_drag_mode_enabled(bool in_enabled = true);
	bool is_deferred_drag_mode_enabled() const;

	void setup_and_show() { _focus_entered(); }
	LineEdit *get_line_edit();

	EditorSpinSlider();
};

DECLARE_VARIANT_ENUM(EditorSpinSlider::ControlState)
