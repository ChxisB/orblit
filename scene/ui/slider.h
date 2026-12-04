/**************************************************************************/
/*  slider.h                                                              */

#pragma once

#include "scene/ui/range.h"

class SliderLayout;

// A slider sets a value by moving a grabber along a track. The track fills
// up to the grabber, and optional tick marks split the track into equal
// steps. The value changes by dragging, by the mouse wheel, by arrow keys,
// Home and End, and by gamepad directions held down.
class Slider : public Range {
	ORBLIT_CLASS(Slider, Range);

public:
	enum TickPosition {
		TICK_POSITION_BOTTOM_RIGHT,
		TICK_POSITION_TOP_LEFT,
		TICK_POSITION_BOTH,
		TICK_POSITION_CENTER,
	};

private:
	// Gamepad directions repeat after a pause, then at a steady rate. Both
	// values are in seconds.
	static constexpr float PAD_REPEAT_DELAY = 0.5;
	static constexpr float PAD_REPEAT_INTERVAL = 1.0 / 20;

	// A drag starts on a left press and ends on the release.
	struct Drag {
		bool active = false;
		// Press position along the main axis, in whole pixels.
		int press_offset = 0;
		// The ratio right after the press jumped the grabber to the pointer.
		double press_ratio = 0.0;
		// The ratio before the press, to tell whether the drag changed anything.
		double ratio_before = 0.0;
	} drag;

	Orientation orientation;
	int ticks = 0;
	TickPosition ticks_position = TICK_POSITION_BOTTOM_RIGHT;
	double custom_step = -1.0;
	bool mouse_inside = false;
	bool editable = true;
	bool scrollable = true;
	float pad_repeat_countdown = PAD_REPEAT_DELAY;

	struct ThemeCache {
		Ref<StyleBox> slider_style;
		Ref<StyleBox> grabber_area_style;
		Ref<StyleBox> grabber_area_hl_style;

		Ref<Texture2D> grabber_icon;
		Ref<Texture2D> grabber_hl_icon;
		Ref<Texture2D> grabber_disabled_icon;
		Ref<Texture2D> tick_icon;

		bool center_grabber = false;
		int grabber_offset = 0;
		int grabber_max_size = 0;
		int tick_offset = 0;
		int tick_max_size = 0;

		// Bound so themes can set it. The slider never plays it.
		Ref<AudioStream> focus_sound;
		Ref<AudioStream> drag_started_sound;
		Ref<AudioStream> drag_ended_sound;
		Ref<AudioStream> value_changed_sound;
		Ref<AudioStream> value_change_rejected_sound;
	} theme_cache;

	bool is_highlighted() const;
	const Ref<Texture2D> &get_grabber_icon() const;
	double get_grabber_extent(const Ref<Texture2D> &in_icon) const;
	bool is_ratio_inverted() const;
	double get_arrow_step() const;

	void play_value_sound(bool in_rejected);
	void nudge_value(double in_delta, double in_limit);
	void jump_to_limit(double in_limit);

	void handle_mouse_button(const Ref<InputEventMouseButton> &in_button);
	void begin_drag(const Vector2 &in_position);
	void end_drag();
	void drag_to(const Vector2 &in_position);
	void scroll_by_wheel(bool in_towards_max);
	void apply_key_action(const Ref<InputEvent> &in_event);
	void repeat_held_directions();

	void draw_slider();
	void draw_ticks(const RID &in_canvas_item, const SliderLayout &in_layout);

	virtual void gui_input(const Ref<InputEvent> &in_event) override;

protected:
	bool ticks_on_borders = false;

	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

public:
	virtual Size2 get_minimum_size() const override;

	// A step for the arrow keys and held gamepad directions. A negative value
	// means the range's own step.
	void set_custom_step(double in_custom_step) { custom_step = in_custom_step; }
	double get_custom_step() const { return custom_step; }

	void set_ticks(int in_count);
	int get_ticks() const { return ticks; }

	void set_ticks_on_borders(bool in_on_borders);
	bool get_ticks_on_borders() const { return ticks_on_borders; }

	void set_ticks_position(TickPosition in_ticks_position);
	TickPosition get_ticks_position() const { return ticks_position; }

	void set_editable(bool in_editable);
	bool is_editable() const { return editable; }

	void set_scrollable(bool in_scrollable) { scrollable = in_scrollable; }
	bool is_scrollable() const { return scrollable; }

	Slider(Orientation in_orientation = VERTICAL);
};

DECLARE_VARIANT_ENUM(Slider::TickPosition);

class HSlider : public Slider {
	ORBLIT_CLASS(HSlider, Slider);

public:
	HSlider() :
			Slider(HORIZONTAL) { set_v_size_flags(SIZE_SHRINK_BEGIN); }
};

class VSlider : public Slider {
	ORBLIT_CLASS(VSlider, Slider);

public:
	VSlider() :
			Slider(VERTICAL) { set_h_size_flags(SIZE_SHRINK_BEGIN); }
};
