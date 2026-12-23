/**************************************************************************/
/*  editor_spin_slider.h                                                  */

#pragma once

#include "scene/ui/line_edit.h"
#include "scene/ui/range.h"
#include "scene/ui/texture_rect.h"

// A number with a label. Dragging it changes the value, clicking it types a new
// one, and hovering it shows a slider or a pair of arrows.
class EditorSpinSlider : public Range {
	ORBLIT_CLASS(EditorSpinSlider, Range);

public:
	enum ControlState {
		CONTROL_STATE_DEFAULT,
		CONTROL_STATE_PREFER_SLIDER,
		CONTROL_STATE_HIDE,
	};

private:
	// Measurements shared by the parts drawn in one pass.
	struct DrawLayout {
		Ref<StyleBox> box;
		Size2 size;
		bool rtl = false;
		int label_width = 0;
		float number_left = 0;
		int number_width = 0;
		int baseline = 0;
		Color text_color;
	};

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

	String label;
	bool label_chip = false;
	String suffix;
	ControlState control_state = CONTROL_STATE_DEFAULT;
	bool flat = false;
	bool read_only = false;
	bool editing_integer = false;
	bool deferred_drag_mode = false;

	bool hovered = false;
	// Where the arrows start, or -1 while they are not drawn.
	int updown_offset = -1;
	bool updown_hovered = false;

	// A press on the number arms a drag, which starts once the pointer travels.
	bool drag_armed = false;
	bool dragging = false;
	float drag_distance = 0.0f;
	float drag_speed = 0.0f;
	Vector2 drag_return_point;
	double value_before_grab = 0.0;

	TextureRect *grabber = nullptr;
	int grabber_range = 1;
	bool grabber_hovered = false;
	bool grabber_held = false;
	bool grabber_wheeled = false;
	int grab_x = 0;
	float grab_ratio = 0.0f;

	LineEdit *value_input = nullptr;
	uint64_t value_input_closed_frame = 0;
	bool value_input_stale = false;
	bool value_input_focus_visible = false;
	bool value_input_canceled = false;

	bool _is_over_updown(const Point2 &in_position) const;
	void _mouse_button_input(const Ref<InputEventMouseButton> &in_event);
	void _mouse_motion_input(const Ref<InputEventMouseMotion> &in_event);
	void _key_input(const Ref<InputEventKey> &in_event);
	void _press_left(const Point2 &in_position);
	void _release_left();

	void _grab_start();
	void _grab_end();
	void _cancel_grab();
	void _drag_value(const Ref<InputEventMouseMotion> &in_event);
	void _set_dragged_value(bool in_round);
	void _drop_drag();
	void _drop_input();
	void _release_pointer();
	void _read_drag_speed();

	void _grabber_gui_input(const Ref<InputEvent> &in_event);
	void _grabber_button_input(const Ref<InputEventMouseButton> &in_event);
	void _hold_grabber(const Point2 &in_position);
	void _drag_grabber(const Ref<InputEventMouseMotion> &in_event);
	void _release_grabber();
	void _grabber_mouse_entered();
	void _grabber_mouse_exited();

	void _ensure_value_input();
	int _get_label_width() const;
	void _focus_entered(bool in_hide_focus = false);
	void _open_on_focus_step();
	void _update_value_input_stylebox();
	void _refresh_value_input();
	void _value_input_gui_input(const Ref<InputEvent> &in_event);
	double _arrow_step(const Ref<InputEventKey> &in_event) const;
	void _nudge_value(double in_delta);
	void _close_value_input();
	void _value_input_submitted(const String &);
	void _value_input_hidden();
	void _value_focus_exited();
	void _apply_input_text();
	void _evaluate_input_text();

	DrawLayout _draw_layout() const;
	void _draw_spin_slider();
	void _draw_background(const DrawLayout &in_layout);
	void _draw_label(const DrawLayout &in_layout);
	void _draw_number(const DrawLayout &in_layout);
	void _draw_glyph(const Glyph &in_glyph, const Vector2 &in_pen, const Color &in_color);
	void _draw_updown(const DrawLayout &in_layout);
	void _draw_slider(const DrawLayout &in_layout);
	void _update_grabber(const Rect2 &in_handle, int in_range);

protected:
	void _notification(int in_what);
	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	static void register_members();

public:
	String get_tooltip(const Point2 &in_position) const override;

	virtual Size2 get_minimum_size() const override;

	String get_text_value() const;
	void set_label(const String &in_label);
	String get_label() const;

	// Draws the label as a capital on a disc of its own colour.
	void set_label_chip(bool in_label_chip);
	bool has_label_chip() const;

	void set_suffix(const String &in_suffix);
	String get_suffix() const;

	void set_control_state(ControlState in_state);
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
