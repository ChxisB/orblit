/**************************************************************************/
/*  rts_camera_3d.h                                                       */

#pragma once

#include "rts_camera_math.h"

#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/entity_spatial.h"

// A top-down strategy camera. The rig keeps a focus on the ground, a yaw and a zoom, and puts itself above and behind
// the focus. A Camera3D child at the identity transform rides along. Input code calls pan, zoom_by and rotate_view.
// shortcut: the ground is the flat plane at the focus height, sample the terrain under the focus when a game needs hills.
class RtsCamera3D final : public Entity3D {
	ORBLIT_CLASS(RtsCamera3D, Entity3D);

	RtsCameraSettings settings;
	// The pose the input asks for. The shown pose eases toward it.
	RtsCameraPose goal;
	RtsCameraPose shown;
	// The first update lands on the goal, so the view does not slide in from the origin.
	bool has_placed = false;

	Camera3D *_get_camera() const;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	// Moves the focus over the ground. The intent runs from minus one to one on each axis, x right and y forward.
	void pan(const Vector2 &in_intent, float in_delta_arg);
	// A positive step zooms in. The step count is wheel notches.
	void zoom_by(float in_steps);
	void rotate_view(float in_radians);
	void focus_on(const Vector3 &in_point);
	// Eases the shown pose toward the goal and moves the rig. The frame notification calls it.
	void update_view(float in_delta_arg);

	// The ground point under a screen position, on the plane at the focus height. The focus when no camera child is there
	// or the ray misses the ground.
	[[nodiscard]] Vector3 get_ground_point(const Vector2 &in_screen) const;
	// Where a world point lands on the screen. False when there is no camera child or the point is behind the camera.
	[[nodiscard]] bool get_screen_point(const Vector3 &in_world, Vector2 &out_screen) const;
	// The pan intent that the mouse spot asks for, from the edge margin of this camera.
	[[nodiscard]] Vector2 get_edge_intent(const Vector2 &in_mouse, const Size2 &in_viewport_size) const;

	Vector3 get_focus() const { return goal.focus; }
	void set_focus(const Vector3 &in_focus);
	float get_yaw() const { return goal.yaw; }
	void set_yaw(float in_yaw);
	float get_zoom() const { return goal.zoom; }
	void set_zoom(float in_zoom);

	void set_edge_margin(float in_margin) { settings.edge_margin = CLAMP(in_margin, 0.0f, 0.5f); }
	float get_edge_margin() const { return settings.edge_margin; }
	void set_pan_rate(float in_rate) { settings.pan_rate = MAX(in_rate, 0.0f); }
	float get_pan_rate() const { return settings.pan_rate; }
	void set_min_height(float in_height_arg);
	float get_min_height() const { return settings.min_height; }
	void set_max_height(float in_height_arg);
	float get_max_height() const { return settings.max_height; }
	void set_near_pitch(float in_pitch) { settings.near_pitch = CLAMP(in_pitch, RtsCameraMath::MIN_PITCH, RtsCameraMath::MAX_PITCH); }
	float get_near_pitch() const { return settings.near_pitch; }
	void set_far_pitch(float in_pitch) { settings.far_pitch = CLAMP(in_pitch, RtsCameraMath::MIN_PITCH, RtsCameraMath::MAX_PITCH); }
	float get_far_pitch() const { return settings.far_pitch; }
	void set_zoom_step(float in_step_arg) { settings.zoom_step = MAX(in_step_arg, 0.0f); }
	float get_zoom_step() const { return settings.zoom_step; }
	void set_smooth_speed(float in_speed) { settings.smooth_speed = MAX(in_speed, 0.0f); }
	float get_smooth_speed() const { return settings.smooth_speed; }
	void set_bounds(const Rect2 &in_bounds_arg);
	Rect2 get_bounds() const { return settings.bounds; }
};
