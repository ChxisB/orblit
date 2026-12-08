/**************************************************************************/
/*  rts_camera_3d.cpp                                                     */

#include "rts_camera_3d.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

void RtsCamera3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			has_placed = false;
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_frame_enabled(true);
			}
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			set_frame_enabled(false);
		} break;
		case NOTIFICATION_FRAME: {
			update_view(float(get_frame_delta()));
		} break;
	}
}

Camera3D *RtsCamera3D::_get_camera() const {
	for (int i = 0; i < get_child_count(); i++) {
		if (Camera3D *camera = Object::cast_to<Camera3D>(get_child(i))) {
			return camera;
		}
	}
	return nullptr;
}

void RtsCamera3D::pan(const Vector2 &in_intent, float in_delta_arg) {
	if (!in_intent.is_finite() || !(in_delta_arg > 0.0f)) {
		return;
	}
	goal.focus = RtsCameraMath::clamp_focus(settings.bounds, goal.focus + RtsCameraMath::get_pan_motion(settings, goal, in_intent, in_delta_arg));
}

void RtsCamera3D::zoom_by(float in_steps) {
	if (Math::is_finite(in_steps)) {
		goal.zoom = RtsCameraMath::get_zoom_after(settings, goal.zoom, in_steps);
	}
}

void RtsCamera3D::rotate_view(float in_radians) {
	if (Math::is_finite(in_radians)) {
		goal.yaw += in_radians;
	}
}

void RtsCamera3D::focus_on(const Vector3 &in_point) {
	if (in_point.is_finite()) {
		goal.focus = RtsCameraMath::clamp_focus(settings.bounds, in_point);
	}
}

void RtsCamera3D::update_view(float in_delta_arg) {
	shown = has_placed ? RtsCameraMath::get_smoothed(shown, goal, settings.smooth_speed, in_delta_arg) : goal;
	has_placed = true;
	if (is_inside_stage()) {
		set_global_transform(RtsCameraMath::get_transform(settings, shown));
	}
}

Vector3 RtsCamera3D::get_ground_point(const Vector2 &in_screen) const {
	const Camera3D *camera = _get_camera();
	Vector3 point;
	if (camera == nullptr || !camera->is_inside_stage() ||
			!RtsCameraMath::get_ground_hit(camera->project_ray_origin(in_screen), camera->project_ray_normal(in_screen), goal.focus.y, point)) {
		return goal.focus;
	}
	return point;
}

bool RtsCamera3D::get_screen_point(const Vector3 &in_world, Vector2 &out_screen) const {
	const Camera3D *camera = _get_camera();
	if (camera == nullptr || !camera->is_inside_stage() || camera->is_position_behind(in_world)) {
		return false;
	}
	out_screen = camera->unproject_position(in_world);
	return true;
}

Vector2 RtsCamera3D::get_edge_intent(const Vector2 &in_mouse, const Size2 &in_viewport_size) const {
	if (in_viewport_size.x <= 0.0f || in_viewport_size.y <= 0.0f) {
		return Vector2();
	}
	return RtsCameraMath::get_edge_scroll(in_mouse / in_viewport_size, settings.edge_margin);
}

void RtsCamera3D::set_focus(const Vector3 &in_focus) {
	focus_on(in_focus);
}

void RtsCamera3D::set_yaw(float in_yaw) {
	if (Math::is_finite(in_yaw)) {
		goal.yaw = in_yaw;
	}
}

void RtsCamera3D::set_zoom(float in_zoom) {
	if (Math::is_finite(in_zoom)) {
		goal.zoom = CLAMP(in_zoom, 0.0f, 1.0f);
	}
}

// Both heights stay above zero, because a camera on the ground looks along it and sees no ground point.
void RtsCamera3D::set_min_height(float in_height_arg) {
	settings.min_height = MAX(in_height_arg, 0.5f);
	settings.max_height = MAX(settings.max_height, settings.min_height);
}

void RtsCamera3D::set_max_height(float in_height_arg) {
	settings.max_height = MAX(in_height_arg, settings.min_height);
}

void RtsCamera3D::set_bounds(const Rect2 &in_bounds_arg) {
	settings.bounds = in_bounds_arg;
	goal.focus = RtsCameraMath::clamp_focus(settings.bounds, goal.focus);
}

void RtsCamera3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("pan", "intent", "delta"), &RtsCamera3D::pan);
	ClassRegistry::bind_method(D_METHOD("zoom_by", "steps"), &RtsCamera3D::zoom_by);
	ClassRegistry::bind_method(D_METHOD("rotate_view", "radians"), &RtsCamera3D::rotate_view);
	ClassRegistry::bind_method(D_METHOD("focus_on", "point"), &RtsCamera3D::focus_on);
	ClassRegistry::bind_method(D_METHOD("update_view", "delta"), &RtsCamera3D::update_view);
	ClassRegistry::bind_method(D_METHOD("get_ground_point", "screen_point"), &RtsCamera3D::get_ground_point);
	ClassRegistry::bind_method(D_METHOD("get_edge_intent", "mouse", "viewport_size"), &RtsCamera3D::get_edge_intent);

	ClassRegistry::bind_method(D_METHOD("set_focus", "focus"), &RtsCamera3D::set_focus);
	ClassRegistry::bind_method(D_METHOD("get_focus"), &RtsCamera3D::get_focus);
	ClassRegistry::bind_method(D_METHOD("set_yaw", "yaw"), &RtsCamera3D::set_yaw);
	ClassRegistry::bind_method(D_METHOD("get_yaw"), &RtsCamera3D::get_yaw);
	ClassRegistry::bind_method(D_METHOD("set_zoom", "zoom"), &RtsCamera3D::set_zoom);
	ClassRegistry::bind_method(D_METHOD("get_zoom"), &RtsCamera3D::get_zoom);
	ClassRegistry::bind_method(D_METHOD("set_edge_margin", "margin"), &RtsCamera3D::set_edge_margin);
	ClassRegistry::bind_method(D_METHOD("get_edge_margin"), &RtsCamera3D::get_edge_margin);
	ClassRegistry::bind_method(D_METHOD("set_pan_rate", "rate"), &RtsCamera3D::set_pan_rate);
	ClassRegistry::bind_method(D_METHOD("get_pan_rate"), &RtsCamera3D::get_pan_rate);
	ClassRegistry::bind_method(D_METHOD("set_min_height", "height"), &RtsCamera3D::set_min_height);
	ClassRegistry::bind_method(D_METHOD("get_min_height"), &RtsCamera3D::get_min_height);
	ClassRegistry::bind_method(D_METHOD("set_max_height", "height"), &RtsCamera3D::set_max_height);
	ClassRegistry::bind_method(D_METHOD("get_max_height"), &RtsCamera3D::get_max_height);
	ClassRegistry::bind_method(D_METHOD("set_near_pitch", "pitch"), &RtsCamera3D::set_near_pitch);
	ClassRegistry::bind_method(D_METHOD("get_near_pitch"), &RtsCamera3D::get_near_pitch);
	ClassRegistry::bind_method(D_METHOD("set_far_pitch", "pitch"), &RtsCamera3D::set_far_pitch);
	ClassRegistry::bind_method(D_METHOD("get_far_pitch"), &RtsCamera3D::get_far_pitch);
	ClassRegistry::bind_method(D_METHOD("set_zoom_step", "step"), &RtsCamera3D::set_zoom_step);
	ClassRegistry::bind_method(D_METHOD("get_zoom_step"), &RtsCamera3D::get_zoom_step);
	ClassRegistry::bind_method(D_METHOD("set_smooth_speed", "speed"), &RtsCamera3D::set_smooth_speed);
	ClassRegistry::bind_method(D_METHOD("get_smooth_speed"), &RtsCamera3D::get_smooth_speed);
	ClassRegistry::bind_method(D_METHOD("set_bounds", "bounds"), &RtsCamera3D::set_bounds);
	ClassRegistry::bind_method(D_METHOD("get_bounds"), &RtsCamera3D::get_bounds);

	ADD_GROUP("View", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "focus", PROPERTY_HINT_NONE, "suffix:m"), "set_focus", "get_focus");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "yaw", PROPERTY_HINT_RANGE, "-360,360,0.1,or_less,or_greater,radians_as_degrees"), "set_yaw", "get_yaw");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "zoom", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_zoom", "get_zoom");
	ADD_PROPERTY(PropertyInfo(Variant::RECT2, "bounds", PROPERTY_HINT_NONE, "suffix:m"), "set_bounds", "get_bounds");
	ADD_GROUP("Zoom", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_height", PROPERTY_HINT_RANGE, "0.5,100,0.5,or_greater,suffix:m"), "set_min_height", "get_min_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_height", PROPERTY_HINT_RANGE, "0.5,200,0.5,or_greater,suffix:m"), "set_max_height", "get_max_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "near_pitch", PROPERTY_HINT_RANGE, "0.1,1.5,0.01,radians_as_degrees"), "set_near_pitch", "get_near_pitch");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "far_pitch", PROPERTY_HINT_RANGE, "0.1,1.5,0.01,radians_as_degrees"), "set_far_pitch", "get_far_pitch");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "zoom_step", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_zoom_step", "get_zoom_step");
	ADD_GROUP("Motion", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pan_rate", PROPERTY_HINT_RANGE, "0,5,0.05,or_greater"), "set_pan_rate", "get_pan_rate");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "edge_margin", PROPERTY_HINT_RANGE, "0,0.5,0.01"), "set_edge_margin", "get_edge_margin");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "smooth_speed", PROPERTY_HINT_RANGE, "0,30,0.1,or_greater"), "set_smooth_speed", "get_smooth_speed");
}
