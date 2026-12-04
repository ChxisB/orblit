/**************************************************************************/
/*  camera_planar.h                                                           */

#pragma once

#include "scene/planar/entity_planar.h"

class Camera2D : public Entity2D {
	ORBLIT_CLASS(Camera2D, Entity2D);

public:
	enum AnchorMode {
		ANCHOR_MODE_FIXED_TOP_LEFT,
		ANCHOR_MODE_DRAG_CENTER
	};

	enum Camera2DProcessCallback {
		CAMERA2D_PROCESS_PHYSICS,
		CAMERA2D_PROCESS_IDLE
	};

private:
	struct InterpolationData {
		Transform2D xform_curr;
		Transform2D xform_prev;
		uint32_t last_update_physics_tick = UINT32_MAX; // Ensure tick 0 is detected as a change.
		// Resets measure the viewport, so they wait until there is one.
		bool accepting_resets = false;
	} _interpolation_data;

	Point2 camera_pos; // Where the camera is heading.
	Point2 smoothed_camera_pos; // Where it shows while smoothing catches up.
	Point2 camera_screen_center;
	real_t camera_angle = 0.0; // Stays zero while rotation is ignored.
	bool first = true; // The next update jumps straight to the target.
	bool just_exited_tree = false;

	ObjectID custom_viewport_id;
	Viewport *viewport = nullptr;
	StringName group_name;
	StringName canvas_group_name;
	RID canvas;

	Vector2 offset;
	Vector2 zoom = Vector2(1, 1);
	Vector2 zoom_scale = Vector2(1, 1);
	AnchorMode anchor_mode = ANCHOR_MODE_DRAG_CENTER;
	Camera2DProcessCallback process_callback = CAMERA2D_PROCESS_IDLE;
	bool ignore_rotation = true;
	bool enabled = true;

	bool position_smoothing_enabled = false;
	real_t position_smoothing_speed = 5.0;
	bool rotation_smoothing_enabled = false;
	real_t rotation_smoothing_speed = 5.0;

	bool limit_enabled = true;
	bool limit_smoothing_enabled = false;
	int limit[4] = { -10000000, -10000000, 10000000, 10000000 }; // Left, top, right, bottom.

	bool drag_horizontal_enabled = false;
	bool drag_vertical_enabled = false;
	bool drag_horizontal_offset_changed = false;
	bool drag_vertical_offset_changed = false;
	real_t drag_horizontal_offset = 0.0;
	real_t drag_vertical_offset = 0.0;
	real_t drag_margin[4] = { 0.2, 0.2, 0.2, 0.2 };

	bool screen_drawing_enabled = true;
	bool limit_drawing_enabled = false;
	bool margin_drawing_enabled = false;

	bool _is_custom_viewport_freed() const;
	Viewport *_find_custom_viewport() const;
	Viewport *_get_target_viewport() const;
	Size2 _get_camera_screen_size() const;
	real_t _get_smoothing_weight(real_t in_speed) const;
	Vector2 _get_drag_displacement(const Size2 &in_view_size) const;
	Transform2D _get_view_transform(const Point2 &in_position, const Size2 &in_view_size) const;
	Vector2 _get_limit_shift(const Transform2D &in_view, const Size2 &in_view_size) const;

	void _follow_target(const Point2 &in_target, const Size2 &in_view_size);
	void _update_position(const Size2 &in_view_size);
	void _update_rotation(bool in_snaps);
	Transform2D get_camera_transform();

	void _update_scroll();
	void _rescroll();
	void _update_process_callback();
	void _ensure_update_interpolation_data();
	void _join_viewport();
	void _leave_viewport();
	void _enter_stage();
	void _exit_stage();
	void _follow_transform_change();
	void _make_current(Object *in_which);
	void _reset_just_exited() { just_exited_tree = false; }

#ifdef TOOLS_ENABLED
	void _project_settings_changed();
	void _draw_screen_outline(const Rect2 &in_area, const Color &in_color, real_t in_width);
	void _draw_editor_guides();
#endif

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_limit_rect(const Rect2i &in_limit_rect);
	Rect2i get_limit_rect() const;

	void set_offset(const Vector2 &in_offset_arg);
	Vector2 get_offset() const;

	void set_anchor_mode(AnchorMode in_anchor_mode);
	AnchorMode get_anchor_mode() const;

	void set_ignore_rotation(bool in_ignore);
	bool is_ignoring_rotation() const;

	void set_limit_enabled(bool in_limit_enabled);
	bool is_limit_enabled() const;

	void set_limit(Side in_side, int in_limit);
	int get_limit(Side in_side) const;

	void set_limit_smoothing_enabled(bool in_enabled);
	bool is_limit_smoothing_enabled() const;

	void set_drag_horizontal_enabled(bool in_enabled);
	bool is_drag_horizontal_enabled() const;

	void set_drag_vertical_enabled(bool in_enabled);
	bool is_drag_vertical_enabled() const;

	void set_drag_margin(Side in_side, real_t in_drag_margin);
	real_t get_drag_margin(Side in_side) const;

	void set_drag_horizontal_offset(real_t in_offset_arg);
	real_t get_drag_horizontal_offset() const;

	void set_drag_vertical_offset(real_t in_offset_arg);
	real_t get_drag_vertical_offset() const;

	void set_position_smoothing_enabled(bool in_enabled);
	bool is_position_smoothing_enabled() const;

	void set_position_smoothing_speed(real_t in_speed);
	real_t get_position_smoothing_speed() const;

	void set_rotation_smoothing_speed(real_t in_speed);
	real_t get_rotation_smoothing_speed() const;

	void set_rotation_smoothing_enabled(bool in_enabled);
	bool is_rotation_smoothing_enabled() const;

	void set_process_callback(Camera2DProcessCallback in_mode);
	Camera2DProcessCallback get_process_callback() const;

	void set_enabled(bool in_enabled);
	bool is_enabled() const;

	void make_current();
	void clear_current();
	bool is_current() const;

	void set_zoom(const Vector2 &in_zoom);
	Vector2 get_zoom() const;

	Point2 get_camera_screen_center() const;
	real_t get_screen_rotation() const;

	void set_custom_viewport(Entity *in_viewport);
	Entity *get_custom_viewport() const;

	Vector2 get_camera_position() const;
	void force_update_scroll();
	void reset_smoothing();
	void align();

	void set_screen_drawing_enabled(bool in_enabled);
	bool is_screen_drawing_enabled() const;

	void set_limit_drawing_enabled(bool in_enabled);
	bool is_limit_drawing_enabled() const;

	void set_margin_drawing_enabled(bool in_enabled);
	bool is_margin_drawing_enabled() const;

	Camera2D();
};

DECLARE_VARIANT_ENUM(Camera2D::AnchorMode);
DECLARE_VARIANT_ENUM(Camera2D::Camera2DProcessCallback);
