/**************************************************************************/
/*  split_container.h                                                     */

#pragma once

#include "scene/ui/container.h"

class TextureRect;
class SplitContainer;

// One pointer drag on a divider. Both offsets are measured along the split axis.
struct DragSession {
	bool active = false;
	int pointer_origin = 0;
	int offset_origin = 0;
};

// A handle that lets one divider of a nested container be dragged from inside its parent's divider.
class SplitContainerMultiDragger : public Control {
	ORBLIT_CLASS(SplitContainerMultiDragger, Control);

private:
	DragSession session;

	SplitContainer *outer_container() const;
	void on_button(const Ref<InputEventMouseButton> &in_button);
	void on_motion(const Ref<InputEventMouseMotion> &in_motion);

protected:
	void _notification(int in_what);
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

public:
	int dragger_index = -1;
	SplitContainer *split_container = nullptr;

	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2i()) const override;

	void update_position();
	void stop_dragging();

	SplitContainerMultiDragger();
};

// The draggable bar between two panes of a SplitContainer.
class SplitContainerDragger : public Control {
	ORBLIT_CLASS(SplitContainerDragger, Control);
	friend class SplitContainer;

private:
	DragSession session;
	bool mouse_inside = false;

	// Where the bar is drawn, in this control's own space. The control itself can be larger to ease grabbing.
	Rect2 bar_rect;
	TextureRect *touch_dragger = nullptr;

	SplitContainer *container() const;
	SplitContainer *movable_container() const;
	int key_nudge_direction(const Ref<InputEvent> &in_event, bool in_vertical) const;
	void handle_button(SplitContainer &io_owner, const Ref<InputEventMouseButton> &in_button);
	void handle_motion(SplitContainer &io_owner, const Ref<InputEventMouseMotion> &in_motion);

	void create_touch_dragger();
	void remove_touch_dragger();
	void on_touch_exited();
	void on_touch_input(const Ref<InputEvent> &in_event);

	void publish_accessibility();
	void set_hovered(bool in_inside);

	bool grabber_visible(const SplitContainer &in_owner) const;
	void paint_divider();
	void paint_grabber(const SplitContainer &in_owner);
	void paint_drag_area_highlight(const SplitContainer &in_owner);

protected:
	void _notification(int in_what);
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	virtual String _get_accessibility_name() const override;

public:
	int dragger_index = -1;

	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2i()) const override;

	void set_touch_dragger_enabled(bool in_enabled);
	void update_touch_dragger();
	void stop_dragging();

	// Actions of an assistive technology. Increment moves the bar toward the start, decrement toward the end.
	void on_accessibility_increment(const Variant &);
	void on_accessibility_decrement(const Variant &);
	void on_accessibility_set_value(const Variant &in_value);

	SplitContainerDragger();
};

// Lays out its children in a row or a column with a draggable divider between each pair.
//
// Terms used in the implementation:
// - pane: a visible child that takes part in the layout.
// - divider: the bar between two panes. There is always at least one, even with fewer than two panes.
// - base position: where a divider sits when its split offset is zero, from the panes' stretch settings alone.
// - split offset: how far the user moved a divider away from its base position.
class SplitContainer : public Container {
	ORBLIT_CLASS(SplitContainer, Container);
	friend class SplitContainerDragger;
	friend class SplitContainerMultiDragger;

public:
	enum DraggerVisibility {
		DRAGGER_VISIBLE,
		DRAGGER_HIDDEN,
		DRAGGER_HIDDEN_COLLAPSED
	};

private:
	bool highlight_drag_area = false;
	int drag_area_margin_begin = 0;
	int drag_area_margin_end = 0;
	int drag_area_offset = 0;

	PackedInt32Array split_offsets;
	LocalVector<int> base_positions;
	LocalVector<int> divider_positions;
	LocalVector<Control *> panes;
	LocalVector<SplitContainerDragger *> dividers;

	bool vertical = false;
	bool collapsed = false;
	DraggerVisibility dragger_visibility = DRAGGER_VISIBLE;
	bool dragging_enabled = true;

	// Set when assigned offsets do not match the pane count yet, for example while a scene is still adding children. Pane changes then leave the offsets alone.
	bool offsets_pending = false;
	bool track_desired_sizes = false;
	bool ready_for_layout = false;

	bool touch_dragger_enabled = false;
	bool drag_nested_intersections = false;

	// The divider whose grabber icon is shown for a hover preview, or -1.
	int grabber_shown_for = -1;

	struct ThemeCache {
		Color touch_dragger_color;
		Color touch_dragger_pressed_color;
		Color touch_dragger_hover_color;
		int separation = 0;
		int minimum_grab_thickness = 0;
		bool autohide = false;
		Ref<Texture2D> touch_dragger_icon;
		Ref<Texture2D> touch_dragger_icon_h;
		Ref<Texture2D> touch_dragger_icon_v;
		Ref<Texture2D> grabber_icon;
		Ref<Texture2D> grabber_icon_h;
		Ref<Texture2D> grabber_icon_v;
		float base_scale = 1.0;
		Ref<StyleBox> split_bar_background;
	} theme_cache;

	int split_axis() const;
	int cross_axis() const;
	bool can_move_dividers() const;
	Ref<Texture2D> grabber_icon_for_axis() const;
	Ref<Texture2D> touch_icon_for_axis() const;
	int divider_thickness() const;
	Point2i allowed_range(int in_divider) const;

	PackedInt32Array pane_sizes() const;
	void apply_pane_sizes(const PackedInt32Array &in_sizes, int in_priority_pane = -1);
	PackedInt32Array snapshot_sizes(unsigned in_min_panes) const;
	int tracked_before(const Control *in_pane) const;

	void update_base_positions();
	void update_divider_positions(int in_clamp_index = -1);
	void push_dividers_apart();
	void constrain_around(int in_pinned_divider);

	void layout_children();
	void place_panes();
	void place_dividers();
	void sync_dividers();
	void add_divider();
	void remove_last_divider();

	void on_child_visibility_changed(Control *in_pane);
	void track_pane(Control *in_pane);
	void untrack_pane(Control *in_pane);

	void nudge_divider(int in_divider, int in_direction);
	void begin_divider_drag(DragSession &io_session, int in_divider, const Vector2 &in_pointer);
	void drag_divider(const DragSession &in_session, int in_divider, const Vector2 &in_pointer, bool in_mirrored);

	void release_nested(SplitContainer *in_nested);
	bool can_cross_inside(const SplitContainer &in_outer) const;
	void bind_nested(SplitContainer *in_nested, Control *in_direct_child);
	LocalVector<SplitContainerDragger *> dividers_touching(const SplitContainer &in_nested, const Control &in_direct_child, int in_child_index) const;
	void attach_handles(SplitContainer &io_nested, const LocalVector<SplitContainerDragger *> &in_touching);
	void update_in_ancestors();
	void remove_from_ancestors();
	void update_all_nested_descendents(Control *in_control, Control *in_first_child = nullptr);

	Size2 minimum_size_for(bool in_use_desired_sizes) const;

protected:
	bool is_fixed = false;

	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;

	virtual void add_child_notify(Entity *in_child) override;
	virtual void remove_child_notify(Entity *in_child) override;
	virtual void move_child_notify(Entity *in_child) override;
	static void register_members();

public:
	void set_split_offset(int in_offset_arg, int in_index = 0);
	int get_split_offset(int in_index = 0) const;

	void set_split_offsets(const PackedInt32Array &in_offsets);
	PackedInt32Array get_split_offsets() const;

	void clamp_split_offset(int in_priority_index = 0);

	void set_collapsed(bool in_collapsed);
	bool is_collapsed() const;

	void set_dragger_visibility(DraggerVisibility in_visibility);
	DraggerVisibility get_dragger_visibility() const;

	void set_vertical(bool in_vertical);
	bool is_vertical() const;

	void set_dragging_enabled(bool in_enabled);
	bool is_dragging_enabled() const;

	virtual Size2 get_minimum_size() const override;
	virtual Size2 get_desired_size() const override;

	virtual Vector<int> get_allowed_size_flags_horizontal() const override;
	virtual Vector<int> get_allowed_size_flags_vertical() const override;

	void set_drag_area_margin_begin(int in_margin);
	int get_drag_area_margin_begin() const;

	void set_drag_area_margin_end(int in_margin);
	int get_drag_area_margin_end() const;

	void set_drag_area_offset(int in_offset_arg);
	int get_drag_area_offset() const;

	void set_show_drag_area_enabled(bool in_enabled);
	bool is_show_drag_area_enabled() const;

	TypedArray<Control> get_drag_area_controls();

	void set_touch_dragger_enabled(bool in_enabled);
	bool is_touch_dragger_enabled() const;

	void show_grabber_icon(int in_index);

	void set_drag_nested_intersections(bool in_enabled);
	bool is_dragging_nested_intersections() const;

	SplitContainer(bool in_vertical = false);
};

DECLARE_VARIANT_ENUM(SplitContainer::DraggerVisibility);

class HSplitContainer : public SplitContainer {
	ORBLIT_CLASS(HSplitContainer, SplitContainer);

public:
	HSplitContainer() :
			SplitContainer(false) { is_fixed = true; }
};

class VSplitContainer : public SplitContainer {
	ORBLIT_CLASS(VSplitContainer, SplitContainer);

public:
	VSplitContainer() :
			SplitContainer(true) { is_fixed = true; }
};
