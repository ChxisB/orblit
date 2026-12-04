/**************************************************************************/
/*  view_panner.h                                                         */

#pragma once

#include "core/object/ref_counted.h"

class InputEvent;
class Entity;
class Shortcut;

class ViewPanner : public RefCounted {
	ORBLIT_CLASS(ViewPanner, RefCounted);

public:
	enum ControlScheme {
		SCROLL_ZOOMS,
		SCROLL_PANS,
	};

	enum PanAxis {
		PAN_AXIS_BOTH,
		PAN_AXIS_HORIZONTAL,
		PAN_AXIS_VERTICAL,
	};

	enum DragType {
		DRAG_TYPE_NONE,
		DRAG_TYPE_PAN,
		DRAG_TYPE_ZOOM,
	};

	enum ZoomStyle {
		ZOOM_VERTICAL,
		ZOOM_HORIZONTAL,
	};

private:
	int scroll_speed = 32;
	float scroll_zoom_factor = 1.1;
	PanAxis pan_axis = PAN_AXIS_BOTH;

	bool pan_key_pressed = false;
	bool force_drag = false;

	DragType drag_type = DragType::DRAG_TYPE_NONE;

	ZoomStyle zoom_style = ZoomStyle::ZOOM_VERTICAL;

	Vector2 drag_zoom_position;
	float drag_zoom_sensitivity_factor = -0.01f;

	bool enable_rmb = false;
	bool simple_panning_enabled = false;

	Ref<Shortcut> pan_view_shortcut;

	Callable pan_callback;
	Callable zoom_callback;

	ControlScheme control_scheme = SCROLL_ZOOMS;
	Entity *warped_panning_owner = nullptr;

public:
	void set_callbacks(Callable in_pan_callback, Callable in_zoom_callback);
	void set_control_scheme(ControlScheme in_scheme);
	void set_enable_rmb(bool in_enable);
	void set_pan_shortcut(Ref<Shortcut> in_shortcut);
	void set_simple_panning_enabled(bool in_enabled);
	void set_scroll_speed(int in_scroll_speed);
	void set_scroll_zoom_factor(float in_scroll_zoom_factor);
	void set_pan_axis(PanAxis in_pan_axis);
	void set_zoom_style(ZoomStyle in_zoom_style);

	void setup(ControlScheme in_scheme, Ref<Shortcut> in_shortcut, bool in_simple_panning);
	void setup_warped_panning(Entity *in_owner, bool in_allowed);

	bool is_panning() const;
	void set_force_drag(bool in_force);

	bool gui_input(const Ref<InputEvent> &in_ev, Rect2 in_canvas_rect = Rect2());
	void release_pan_key();

	ViewPanner();
};
