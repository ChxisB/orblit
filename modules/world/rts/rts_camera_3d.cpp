/**************************************************************************/
/*  rts_camera_3d.cpp                                                     */

#include "rts_camera_3d.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

void RtsCamera3D::_notification(int p_what) {
	switch (p_what) {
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

void RtsCamera3D::pan(const Vector2 &p_intent, float p_delta) {
	if (!p_intent.is_finite() || !(p_delta > 0.0f)) {
		return;
	}
	goal.focus = RtsCameraMath::clamp_focus(settings.bounds, goal.focus + RtsCameraMath::get_pan_motion(settings, goal, p_intent, p_delta));
}

void RtsCamera3D::zoom_by(float p_steps) {
	if (Math::is_finite(p_steps)) {
		goal.zoom = RtsCameraMath::get_zoom_after(settings, goal.zoom, p_steps);
	}
}

void RtsCamera3D::rotate_view(float p_radians) {
	if (Math::is_finite(p_radians)) {
		goal.yaw += p_radians;
	}
}

void RtsCamera3D::focus_on(const Vector3 &p_point) {
	if (p_point.is_finite()) {
		goal.focus = RtsCameraMath::clamp_focus(settings.bounds, p_point);
	}
}

void RtsCamera3D::update_view(float p_delta) {
	shown = has_placed ? RtsCameraMath::get_smoothed(shown, goal, settings.smooth_speed, p_delta) : goal;
	has_placed = true;
	if (is_inside_stage()) {
		set_global_transform(RtsCameraMath::get_transform(settings, shown));
	}
}

Vector3 RtsCamera3D::get_ground_point(const Vector2 &p_screen) const {
	const Camera3D *camera = _get_camera();
	Vector3 point;
	if (camera == nullptr || !camera->is_inside_stage() ||
			!RtsCameraMath::get_ground_hit(camera->project_ray_origin(p_screen), camera->project_ray_normal(p_screen), goal.focus.y, point)) {
		return goal.focus;
	}
	return point;
}

bool RtsCamera3D::get_screen_point(const Vector3 &p_world, Vector2 &r_screen) const {
	const Camera3D *camera = _get_camera();
	if (camera == nullptr || !camera->is_inside_stage() || camera->is_position_behind(p_world)) {
		return false;
	}
	r_screen = camera->unproject_position(p_world);
	return true;
}

Vector2 RtsCamera3D::get_edge_intent(const Vector2 &p_mouse, const Size2 &p_viewport_size) const {
	if (p_viewport_size.x <= 0.0f || p_viewport_size.y <= 0.0f) {
		return Vector2();
	}
	return RtsCameraMath::get_edge_scroll(p_mouse / p_viewport_size, settings.edge_margin);
}

void RtsCamera3D::set_focus(const Vector3 &p_focus) {
	focus_on(p_focus);
}

void RtsCamera3D::set_yaw(float p_yaw) {
	if (Math::is_finite(p_yaw)) {
		goal.yaw = p_yaw;
	}
}

void RtsCamera3D::set_zoom(float p_zoom) {
	if (Math::is_finite(p_zoom)) {
		goal.zoom = CLAMP(p_zoom, 0.0f, 1.0f);
	}
}

// Both heights stay above zero, because a camera on the ground looks along it and sees no ground point.
void RtsCamera3D::set_min_height(float p_height) {
	settings.min_height = MAX(p_height, 0.5f);
	settings.max_height = MAX(settings.max_height, settings.min_height);
}

void RtsCamera3D::set_max_height(float p_height) {
	settings.max_height = MAX(p_height, settings.min_height);
}

void RtsCamera3D::set_bounds(const Rect2 &p_bounds) {
	settings.bounds = p_bounds;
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
