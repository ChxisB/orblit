/**************************************************************************/
/*  scroll_container.h                                                    */

#pragma once

#include "scene/ui/container.h"
#include "scene/ui/scroll_bar.h"

class InputEventMouseButton;
class InputEventPanGesture;
class InputEventScreenDrag;
class InputEventScreenTouch;
class PanelContainer;
class TextureRect;

// Shows a window onto an oversized child and lets the user pan across it.
// The child is laid out at its combined minimum size, shifted by the two
// scroll bars. The container clips whatever falls outside the window.
//
// The implementation is split by concern.
//   scroll_container.cpp         sizes, layout, scroll bars and registration.
//   scroll_container_input.cpp   wheel, touch, pan, drag hover and assistive
//                                scrolling.
//   scroll_container_hints.cpp   the edge hints that show more content exists.
//   scroll_container_reveal.cpp  scrolling a descendant into view.
//
// Axis numbers follow Vector2: 0 is x and 1 is y. The horizontal bar scrolls
// along x, so it sits at index 0 of every per-axis pair below.
class ScrollContainer : public Container {
	ORBLIT_CLASS(ScrollContainer, Container);

public:
	enum ScrollMode {
		SCROLL_MODE_DISABLED = 0,
		SCROLL_MODE_AUTO,
		SCROLL_MODE_SHOW_ALWAYS,
		SCROLL_MODE_SHOW_NEVER,
		SCROLL_MODE_RESERVE,
		SCROLL_MODE_MAXIMIZE_FIRST,
	};

	enum ScrollHintMode {
		SCROLL_HINT_MODE_DISABLED,
		SCROLL_HINT_MODE_ALL,
		SCROLL_HINT_MODE_TOP_AND_LEFT,
		SCROLL_HINT_MODE_BOTTOM_AND_RIGHT,
		SCROLL_HINT_MODE_TOP_AND_BOTTOM,
		SCROLL_HINT_MODE_LEFT_AND_RIGHT,
		SCROLL_HINT_MODE_TOP,
		SCROLL_HINT_MODE_BOTTOM,
		SCROLL_HINT_MODE_LEFT,
		SCROLL_HINT_MODE_RIGHT,
	};

private:
	static constexpr int AXIS_X = Vector2::AXIS_X;
	static constexpr int AXIS_Y = Vector2::AXIS_Y;

	// Where an edge hint sits and which way its arrow faces.
	enum class HintPlacement : uint8_t {
		VERTICAL_START,
		VERTICAL_END,
		HORIZONTAL_START,
		HORIZONTAL_END,
	};

	struct RevealTarget;

	// One edge of a control, as an anchor and an offset from it.
	struct EdgePin {
		Anchor anchor;
		real_t offset;

		EdgePin(Anchor in_anchor, real_t in_offset) :
				anchor(in_anchor), offset(in_offset) {}
	};

	struct EdgePins {
		EdgePin left;
		EdgePin right;
		EdgePin top;
		EdgePin bottom;
	};

	// Room between the container edge and the content window, per side. It
	// covers the panel style and, when drawn, the focus border.
	struct FrameMargins {
		real_t left = 0;
		real_t top = 0;
		real_t right = 0;
		real_t bottom = 0;

		Size2 leading() const { return Size2(left, top); }
		Size2 trailing() const { return Size2(right, bottom); }
	};

	// Both bar values, kept to tell whether an input event moved the content.
	struct BarValues {
		double h = 0;
		double v = 0;
	};

	// One finger drag. It runs from touch down until the content stops
	// moving, including the coasting that follows a release.
	struct TouchDrag {
		Vector2 speed;
		Vector2 travelled;
		Vector2 sampled_travel;
		Vector2 start_scroll;
		float idle_time = 0.0f;
		bool active = false;
		bool coasting = false;
		bool past_deadzone = false;

		void begin(const Vector2 &in_start_scroll) {
			*this = TouchDrag();
			start_scroll = in_start_scroll;
			active = true;
		}
	};

	struct ThemeCache {
		Ref<StyleBox> panel_style;
		Ref<StyleBox> focus_style;

		Ref<Texture2D> scroll_hint_vertical;
		Ref<Texture2D> scroll_hint_horizontal;

		Color scroll_hint_vertical_color;
		Color scroll_hint_horizontal_color;

		int scrollbar_margin_left = -1;
		int scrollbar_margin_top = -1;
		int scrollbar_margin_right = -1;
		int scrollbar_margin_bottom = -1;
		int scrollbar_h_separation = 0;
		int scrollbar_v_separation = 0;
	} theme_cache;

	HScrollBar *h_bar = nullptr;
	VScrollBar *v_bar = nullptr;
	PanelContainer *focus_frame = nullptr;
	TextureRect *start_hint = nullptr;
	TextureRect *end_hint = nullptr;

	ScrollMode axis_modes[2] = { SCROLL_MODE_AUTO, SCROLL_MODE_AUTO };
	ScrollHintMode scroll_hint_mode = SCROLL_HINT_MODE_DISABLED;
	bool tile_scroll_hint = false;

	// The largest extent among the children, as found by the last size query.
	// The bars scroll across it and the hints measure against it.
	mutable Size2 scroll_extent;

	TouchDrag touch_drag;
	int drag_deadzone = 0;
	bool scroll_horizontal_by_default = false;

	bool edge_scroll_enabled = false;
	int edge_scroll_border = 20;
	int edge_scroll_speed = 12;

	bool follow_focus = false;
	bool revealing_for_focus = false;
	Vector2 reveal_shift;

	bool focus_border_enabled = false;
	bool focus_border_shown = false;

	bool bar_placement_pending = false;

	// Layout and sizes.
	static void pin_edges(Control &in_control, const EdgePins &in_pins);
	Size2 measure(Size2 (Control::*in_measure_child)() const) const;
	Size2 find_largest_child(Size2 (Control::*in_measure_child)() const) const;
	LocalVector<Control *> get_content_children(SortableVisibilityMode in_mode) const;
	bool is_built_in_part(const Control *in_child) const;
	FrameMargins get_frame_margins() const;
	Rect2 get_local_visible_rect() const;
	Rect2 get_child_rect(Control &in_child, const Size2 &in_room, const Point2 &in_origin) const;
	void lay_out_content();

	// Scroll bars.
	ScrollBar *get_bar(int in_axis) const;
	bool is_axis_enabled(int in_axis) const;
	bool owns_bar(int in_axis) const;
	bool is_bar_in_use(int in_axis) const;
	real_t get_bar_thickness(int in_axis) const;
	int get_bar_room(int in_axis, const FrameMargins &in_frame) const;
	void adopt_bar(ScrollBar *in_bar, const char *in_name);
	void set_scroll_mode(int in_axis, ScrollMode in_mode);
	void move_bar_to(int in_axis, int in_value);
	void refresh_scroll_bars();
	void place_scroll_bars();
	void queue_bar_placement();
	void on_scroll_value_changed(float);

	// Focus.
	bool is_focus_inside() const;
	void on_gui_focus_changed(Control *in_control);

	// Input.
	BarValues read_bar_values() const;
	void accept_if_moved(const BarValues &in_before);
	void scroll_with_wheel(const Ref<InputEventMouseButton> &in_event);
	void handle_touch(const Ref<InputEventScreenTouch> &in_event, const BarValues &in_before);
	void follow_finger(const Ref<InputEventScreenDrag> &in_event);
	void pan_with_gesture(const Ref<InputEventPanGesture> &in_event);
	bool has_left_deadzone() const;
	void cancel_touch_drag();
	void on_drag_started();
	void scroll_near_edge();
	void advance_touch_drag();
	void coast();
	void sample_finger_speed();

	// Assistive technology.
	void publish_accessibility();
	void scroll_for_accessibility(int in_axis, double in_direction, const Variant &in_unit);
	void on_accessibility_scroll_up(const Variant &in_unit);
	void on_accessibility_scroll_down(const Variant &in_unit);
	void on_accessibility_scroll_left(const Variant &in_unit);
	void on_accessibility_scroll_right(const Variant &in_unit);
	void on_accessibility_set_offset(const Variant &in_offset);

	// Edge hints.
	void refresh_scroll_hints();
	static EdgePins get_hint_pins(HintPlacement in_placement, const Size2 &in_size, real_t in_extent, bool in_rtl);
	bool place_hint(TextureRect *in_hint, HintPlacement in_placement, const Size2 &in_size, bool in_rtl);

	// Revealing a descendant.
	RevealTarget locate_in_view(Control *in_control) const;
	Vector2 compute_reveal_shift(const RevealTarget &in_target) const;

protected:
	Size2 get_minimum_size() const override;
	Size2 get_desired_size() const override;
	Size2 get_inner_combined_maximum_size() const override;

	void _notification(int in_what);
	static void register_members();

public:
	virtual void gui_input(const Ref<InputEvent> &in_gui_input) override;

	void set_h_scroll(int in_pos_arg);
	int get_h_scroll() const;

	void set_v_scroll(int in_pos_arg);
	int get_v_scroll() const;

	void set_horizontal_custom_step(float in_custom_step);
	float get_horizontal_custom_step() const;

	void set_vertical_custom_step(float in_custom_step);
	float get_vertical_custom_step() const;

	void set_horizontal_scroll_mode(ScrollMode in_mode);
	ScrollMode get_horizontal_scroll_mode() const;

	void set_vertical_scroll_mode(ScrollMode in_mode);
	ScrollMode get_vertical_scroll_mode() const;

	void set_scroll_horizontal_by_default(bool in_enable);
	bool is_scroll_horizontal_by_default() const;

	void set_deadzone(int in_deadzone);
	int get_deadzone() const;

	void set_scroll_hint_mode(ScrollHintMode in_mode);
	ScrollHintMode get_scroll_hint_mode() const;

	void set_tile_scroll_hint(bool in_enable);
	bool is_scroll_hint_tiled();

	bool is_following_focus() const;
	void set_follow_focus(bool in_follow);

	void set_scroll_on_drag_hover(bool in_scroll);

	HScrollBar *get_h_scroll_bar();
	VScrollBar *get_v_scroll_bar();
	void ensure_control_visible(Control *in_control);

	PackedStringArray get_configuration_warnings() const override;

	void set_draw_focus_border(bool in_draw);
	bool get_draw_focus_border();

	ScrollContainer();
};

DECLARE_VARIANT_ENUM(ScrollContainer::ScrollMode);
DECLARE_VARIANT_ENUM(ScrollContainer::ScrollHintMode);
