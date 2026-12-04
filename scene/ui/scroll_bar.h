/**************************************************************************/
/*  scroll_bar.h                                                          */

#pragma once

#include "scene/ui/range.h"

// A scroll bar has an arrow at each end, a track between them and a grabber
// on the track. The grabber length shows how much of the range one page
// covers. Everything is laid out along one axis, chosen by the orientation.
class ScrollBar : public Range {
	ORBLIT_CLASS(ScrollBar, Range);

	enum HoverPart {
		NO_HOVER,
		HOVER_DECREMENT,
		HOVER_TRACK,
		HOVER_INCREMENT,
	};

	struct CrossPadding {
		int before = 0;
		int after = 0;
	};

	// The grabber is being dragged. The start values are floats on purpose:
	// the drag arithmetic rounds at float precision.
	struct GrabberDrag {
		bool active = false;
		float start_offset = 0.0;
		float start_ratio = 0.0;
	};

	// Finger scrolling driven by another control's touch events. The speed
	// is sampled while the finger is down and decays while the bar coasts.
	struct TouchScroll {
		bool touching = false;
		bool coasting = false;
		Vector2 speed;
		Vector2 accumulated;
		Vector2 sampled;
		Vector2 origin;
		float since_motion = 0.0;
	};

	// Animated paging: the value moves towards `target` on every frame.
	struct SmoothScroll {
		bool active = false;
		double target = 0.0;
	};

	Orientation orientation;
	float custom_step = -1.0;

	HoverPart hover = NO_HOVER;
	bool increment_held = false;
	bool decrement_held = false;
	GrabberDrag grabber_drag;

	Entity *touch_source = nullptr;
	EntityPath touch_source_path;
	bool touch_source_enabled = true;
	TouchScroll touch_scroll;

	SmoothScroll smooth;
	bool smooth_scroll_enabled = false;

	double get_grabber_size() const;
	double get_grabber_min_size() const;
	double get_area_size() const;
	double get_grabber_offset() const;
	Rect2 get_grabber_rect(const Size2 &in_decrement_size) const;

	Orientation get_cross_axis() const;
	Side get_leading_side() const;
	CrossPadding get_cross_padding() const;
	Vector2 axis_vector(double in_value) const;
	Size2 fitted_icon_size(const Ref<Texture2D> &in_icon) const;
	double get_decrement_length() const;
	double get_increment_length() const;
	HoverPart get_part_at(double in_offset) const;
	double get_click_step() const;
	double get_track_offset(double in_bar_offset) const;

	const Ref<Texture2D> &get_decrement_icon() const;
	const Ref<Texture2D> &get_increment_icon() const;
	const Ref<StyleBox> &get_grabber_style() const;
	void draw_bar();

	void play_value_sound(bool in_accepted);
	void emit_scrolling_if_moved(double in_previous_value);

	void handle_mouse_button(const Ref<InputEventMouseButton> &in_button);
	void scroll_by_pan(const Vector2 &in_delta);
	void scroll_by_wheel(const Ref<InputEventMouseButton> &in_button, int in_direction);
	void press_arrow(int in_direction);
	void press_track(double in_offset);
	void begin_grabber_drag(double in_grab_point);
	void page_towards(int in_direction);
	void release_buttons();
	void drag_grabber_to(double in_offset);
	void update_hover(double in_offset);
	void apply_key_action(const Ref<InputEvent> &in_event);

	void attach_touch_source();
	void detach_touch_source();
	void on_touch_source_exit();
	void on_touch_source_input(const Ref<InputEvent> &in_event);
	void begin_touch();
	void end_touch();

	void process_frame();
	void advance_smooth_scroll();
	void stop_smooth_scroll();
	void coast_touch();
	void sample_touch_speed();

	virtual void gui_input(const Ref<InputEvent> &in_event) override;

protected:
	struct ThemeCache {
		Ref<StyleBox> scroll_style;
		Ref<StyleBox> scroll_focus_style;
		Ref<StyleBox> grabber_style;
		Ref<StyleBox> grabber_hl_style;
		Ref<StyleBox> grabber_pressed_style;

		Ref<Texture2D> increment_icon;
		Ref<Texture2D> increment_hl_icon;
		Ref<Texture2D> increment_pressed_icon;
		Ref<Texture2D> decrement_icon;
		Ref<Texture2D> decrement_hl_icon;
		Ref<Texture2D> decrement_pressed_icon;

		int padding_left = 0;
		int padding_top = 0;
		int padding_right = 0;
		int padding_bottom = 0;

		int icon_max_size = 0;

		Ref<AudioStream> drag_started_sound;
		Ref<AudioStream> drag_ended_sound;
		Ref<AudioStream> value_changed_sound;
		Ref<AudioStream> value_change_rejected_sound;
	} theme_cache;

	void _notification(int in_what);
	static void register_members();

public:
	static inline const int PAGE_DIVISOR = 8;

	void scroll(double in_amount);
	void scroll_to(double in_position);

	void set_custom_step(float in_custom_step);
	float get_custom_step() const;

	void set_drag_node(const EntityPath &in_path);
	EntityPath get_drag_node() const;
	void set_drag_node_enabled(bool in_enable);

	void set_smooth_scroll_enabled(bool in_enable);
	bool is_smooth_scroll_enabled() const;

	virtual Size2 get_minimum_size() const override;
	ScrollBar(Orientation in_orientation = VERTICAL);
};

class HScrollBar : public ScrollBar {
	ORBLIT_CLASS(HScrollBar, ScrollBar);

protected:
	static void register_members();

public:
	HScrollBar() :
			ScrollBar(HORIZONTAL) { set_v_size_flags(SIZE_SHRINK_BEGIN); }
};

class VScrollBar : public ScrollBar {
	ORBLIT_CLASS(VScrollBar, ScrollBar);

protected:
	static void register_members();

public:
	VScrollBar() :
			ScrollBar(VERTICAL) { set_h_size_flags(SIZE_SHRINK_BEGIN); }
};
