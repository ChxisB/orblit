/**************************************************************************/
/*  xr_nodes.cpp                                                          */

#include "xr_nodes.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"
#include "systems/rendering/rendering_system.h"
#include "systems/xr/xr_interface.h"

////////////////////////////////////////////////////////////////////////////////////////////////////

void XRCamera3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_tracker", "tracker_name"), &XRCamera3D::set_tracker);
	ClassRegistry::bind_method(D_METHOD("get_tracker"), &XRCamera3D::get_tracker);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "tracker", PROPERTY_HINT_ENUM_SUGGESTION), "set_tracker", "get_tracker");
}

void XRCamera3D::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// Hide properties that are managed by XRInterface or otherwise not applicable for XRCamera3D.
	if (in_property.name == "fov" || in_property.name == "projection" || in_property.name == "size" || in_property.name == "frustum_offset" || in_property.name == "keep_aspect") {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	} else if (in_property.name == "tracker") {
		// Set to our default head tracker.
		String hint_string = "head";
		in_property.hint_string = hint_string;
	}
}

void XRCamera3D::set_tracker(const StringName &in_tracker_name) {
	if (tracker.is_valid() && tracker->get_tracker_name() == in_tracker_name) {
		// didn't change
		return;
	}

	// just in case
	_unbind_tracker();

	// copy the name
	tracker_name = in_tracker_name;
	pose_name = SCENE_NAME(default_);

	// see if it's already available
	_bind_tracker();

	update_configuration_warnings();
	notify_property_list_changed();
}

StringName XRCamera3D::get_tracker() const {
	return tracker_name;
}

void XRCamera3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_INTERNAL_FRAME: {
			if (is_current()) {
				_update_projections();
			}
		} break;
	}
}

void XRCamera3D::_update_camera_mode() {
	// Ignore this here, we are setting our projection matrices later.
}

void XRCamera3D::fti_update_systems_property() {
	// Skip the logic in Camera3D.
	Entity3D::fti_update_systems_property();
}

void XRCamera3D::_update_projections() {
	if (tracker.is_null()) {
		return;
	}

	RenderingSystem *rendering_system = RenderingSystem::get_singleton();
	RETURN_IF_NULL(rendering_system);
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);
	Viewport *vp = get_viewport();
	RETURN_IF_NULL(vp);

	if (xr_system->is_camera_locked_to_origin() && is_current()) {
		set_transform(Transform3D());
	}

	Size2 viewport_size = vp->get_visible_rect().size;

	rendering_system->camera_set_xr_projections(
			get_camera(),
			xr_system->get_camera_projections(tracker_name, viewport_size.aspect(), get_near(), get_far()),
			xr_system->get_camera_offsets(tracker_name));

	return;
}

void XRCamera3D::_bind_tracker() {
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);

	Ref<XRTracker> new_tracker = xr_system->get_tracker(tracker_name);
	if (new_tracker.is_null()) {
		// Fail silently, tracker does not yet exist.
		return;
	} else if (tracker == new_tracker) {
		// Already bound?
		return;
	}

	// Assign our new tracker
	tracker = new_tracker;
	tracker->connect("pose_changed", member_callable(this, &XRCamera3D::_pose_changed));

	// Update our initial pose
	Ref<XRPose> pose = tracker->get_pose(pose_name);
	if (pose.is_valid()) {
		set_transform(pose->get_adjusted_transform());
	}
}

void XRCamera3D::_unbind_tracker() {
	if (tracker.is_valid()) {
		tracker->disconnect("pose_changed", member_callable(this, &XRCamera3D::_pose_changed));
	}
	tracker.unref();
}

void XRCamera3D::_changed_tracker(const StringName &in_tracker_name, int in_tracker_type) {
	if (in_tracker_name == tracker_name) {
		// Rebind it.
		_unbind_tracker();
		_bind_tracker();
	}
}

void XRCamera3D::_removed_tracker(const StringName &in_tracker_name, int in_tracker_type) {
	if (in_tracker_name == tracker_name) {
		_unbind_tracker();
	}
}

void XRCamera3D::_pose_changed(const Ref<XRPose> &in_pose) {
	XRSystem *xr_system = XRSystem::get_singleton();
	if (unlikely(xr_system && xr_system->is_camera_locked_to_origin() && is_current())) {
		return;
	}

	if (in_pose->get_name() == pose_name) {
		set_transform(in_pose->get_adjusted_transform());
	}
}

void XRCamera3D::_physics_interpolated_changed() {
	Camera3D::_physics_interpolated_changed();
	update_configuration_warnings();
}

PackedStringArray XRCamera3D::get_configuration_warnings() const {
	PackedStringArray warnings = Camera3D::get_configuration_warnings();

	if (is_visible() && is_inside_stage()) {
		// Warn if the node has a parent which isn't an XROrigin3D!
		Entity *parent = get_parent();
		XROrigin3D *origin = Object::cast_to<XROrigin3D>(parent);
		if (parent && origin == nullptr) {
			warnings.push_back(RTR("XRCamera3D may not function as expected without an XROrigin3D node as its parent."));
		};

		// Warn if process mode is not set to always
		if (get_run_mode() != RUN_MODE_ALWAYS) {
			warnings.push_back(RTR("XRCamera3Ds process mode must be set to always to ensure camera tracking is active even when your game is paused."));
		}
	}

	if (Stage::is_fti_enabled_in_project() && is_physics_interpolated()) {
		warnings.push_back(RTR("XRCamera3D should have physics_interpolation_mode set to OFF in order to avoid jitter."));
	}

	return warnings;
}

Vector3 XRCamera3D::project_local_ray_normal(const Point2 &in_pos_arg) const {
	// get our XRSystem
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, Vector3());

	Ref<XRInterface> xr_interface = xr_system->get_primary_interface();
	if (xr_interface.is_null()) {
		// we might be in the editor or have VR turned off, just call superclass
		return Camera3D::project_local_ray_normal(in_pos_arg);
	}

	RETURN_VALUE_IF_MSG(!is_inside_stage(), Vector3(), "Camera is not inside scene.");

	Size2 viewport_size = get_viewport()->get_camera_rect_size();
	Vector2 cpos = get_viewport()->get_camera_coords(in_pos_arg);
	Vector3 ray;

	// Just use the first view, if multiple views are supported this function has no good result
	TypedArray<Projection> cms = xr_interface->get_camera_projections(XR_TRACKER_HEAD, viewport_size.aspect(), get_near(), get_far());
	RETURN_VALUE_IF(cms.is_empty(), Vector3());
	Projection cm = cms.front();
	Vector2 screen_he = cm.get_viewport_half_extents();
	ray = Vector3(((cpos.x / viewport_size.width) * 2.0 - 1.0) * screen_he.x, ((1.0 - (cpos.y / viewport_size.height)) * 2.0 - 1.0) * screen_he.y, -get_near()).normalized();

	return ray;
}

Point2 XRCamera3D::unproject_position(const Vector3 &in_pos_arg) const {
	// get our XRSystem
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, Vector2());

	Ref<XRInterface> xr_interface = xr_system->get_primary_interface();
	if (xr_interface.is_null()) {
		// we might be in the editor or have VR turned off, just call superclass
		return Camera3D::unproject_position(in_pos_arg);
	}

	RETURN_VALUE_IF_MSG(!is_inside_stage(), Vector2(), "Camera is not inside scene.");

	Size2 viewport_size = get_viewport()->get_visible_rect().size;

	// Just use the first view, if multiple views are supported this function has no good result
	TypedArray<Projection> cms = xr_interface->get_camera_projections(XR_TRACKER_HEAD, viewport_size.aspect(), get_near(), get_far());
	RETURN_VALUE_IF(cms.is_empty(), Point2());
	Projection cm = cms.front();

	Plane p(get_camera_transform().xform_inv(in_pos_arg), 1.0);

	p = cm.xform4(p);
	p.normal /= p.d;

	Point2 res;
	res.x = (p.normal.x * 0.5 + 0.5) * viewport_size.x;
	res.y = (-p.normal.y * 0.5 + 0.5) * viewport_size.y;

	return res;
}

Vector3 XRCamera3D::project_position(const Point2 &in_point, real_t in_z_depth) const {
	// get our XRSystem
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, Vector3());

	Ref<XRInterface> xr_interface = xr_system->get_primary_interface();
	if (xr_interface.is_null()) {
		// we might be in the editor or have VR turned off, just call superclass
		return Camera3D::project_position(in_point, in_z_depth);
	}

	RETURN_VALUE_IF_MSG(!is_inside_stage(), Vector3(), "Camera is not inside scene.");

	Size2 viewport_size = get_viewport()->get_visible_rect().size;

	// Just use the first view, if multiple views are supported this function has no good result
	TypedArray<Projection> cms = xr_interface->get_camera_projections(XR_TRACKER_HEAD, viewport_size.aspect(), get_near(), get_far());
	RETURN_VALUE_IF(cms.is_empty(), Vector3());
	Projection cm = cms.front();

	Vector2 vp_he = cm.get_viewport_half_extents();

	Vector2 point;
	point.x = (in_point.x / viewport_size.x) * 2.0 - 1.0;
	point.y = (1.0 - (in_point.y / viewport_size.y)) * 2.0 - 1.0;
	point *= vp_he;

	Vector3 p(point.x, point.y, -in_z_depth);

	return get_camera_transform().xform(p);
}

Vector<Plane> XRCamera3D::get_frustum() const {
	// get our XRSystem
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, Vector<Plane>());

	Ref<XRInterface> xr_interface = xr_system->get_primary_interface();
	if (xr_interface.is_null()) {
		// we might be in the editor or have VR turned off, just call superclass
		return Camera3D::get_frustum();
	}

	RETURN_VALUE_IF(!is_inside_world(), Vector<Plane>());

	Size2 viewport_size = get_viewport()->get_visible_rect().size;
	// TODO Just use the first view for now, this is mostly for debugging so we may look into using our combined projection here.
	TypedArray<Projection> cms = xr_interface->get_camera_projections(XR_TRACKER_HEAD, viewport_size.aspect(), get_near(), get_far());
	RETURN_VALUE_IF(cms.is_empty(), Vector<Plane>());
	Projection cm = cms.front();
	return cm.get_projection_planes(get_camera_transform());
}

XRCamera3D::XRCamera3D() {
	// XRCamera3D gets its transform updated every render frame and shouldn't be interpolated.
	set_physics_interpolation_mode(Entity::PHYSICS_INTERPOLATION_MODE_OFF);

	// Run internal process at runtime.
	set_desired_process_modes(!Engine::get_singleton()->is_editor_hint(), false);

	// Even when paused, we must run our internal process.
	set_run_mode(RUN_MODE_ALWAYS);

	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);

	xr_system->connect("tracker_added", member_callable(this, &XRCamera3D::_changed_tracker));
	xr_system->connect("tracker_updated", member_callable(this, &XRCamera3D::_changed_tracker));
	xr_system->connect("tracker_removed", member_callable(this, &XRCamera3D::_removed_tracker));

	// check if our tracker already exists and if so, bind it...
	_bind_tracker();
}

XRCamera3D::~XRCamera3D() {
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);

	xr_system->disconnect("tracker_added", member_callable(this, &XRCamera3D::_changed_tracker));
	xr_system->disconnect("tracker_updated", member_callable(this, &XRCamera3D::_changed_tracker));
	xr_system->disconnect("tracker_removed", member_callable(this, &XRCamera3D::_removed_tracker));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
// XREntity3D is a node that has it's transform updated by an XRPositionalTracker.
// Note that trackers are only available in runtime and only after an XRInterface registers one.
// So we bind by name and as long as a tracker isn't available, our node remains inactive.

void XREntity3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_tracker", "tracker_name"), &XREntity3D::set_tracker);
	ClassRegistry::bind_method(D_METHOD("get_tracker"), &XREntity3D::get_tracker);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "tracker", PROPERTY_HINT_ENUM_SUGGESTION), "set_tracker", "get_tracker");

	ClassRegistry::bind_method(D_METHOD("set_pose_name", "pose"), &XREntity3D::set_pose_name);
	ClassRegistry::bind_method(D_METHOD("get_pose_name"), &XREntity3D::get_pose_name);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "pose", PROPERTY_HINT_ENUM_SUGGESTION), "set_pose_name", "get_pose_name");

	ClassRegistry::bind_method(D_METHOD("set_show_when_tracked", "show"), &XREntity3D::set_show_when_tracked);
	ClassRegistry::bind_method(D_METHOD("get_show_when_tracked"), &XREntity3D::get_show_when_tracked);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_when_tracked"), "set_show_when_tracked", "get_show_when_tracked");

	ClassRegistry::bind_method(D_METHOD("get_is_active"), &XREntity3D::get_is_active);
	ClassRegistry::bind_method(D_METHOD("get_has_tracking_data"), &XREntity3D::get_has_tracking_data);
	ClassRegistry::bind_method(D_METHOD("get_pose"), &XREntity3D::get_pose);
	ClassRegistry::bind_method(D_METHOD("trigger_haptic_pulse", "action_name", "frequency", "amplitude", "duration_sec", "delay_sec"), &XREntity3D::trigger_haptic_pulse);

	ADD_SIGNAL(MethodInfo("tracking_changed", PropertyInfo(Variant::BOOL, "tracking")));
}

void XREntity3D::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);

	if (in_property.name == "tracker") {
		PackedStringArray names = xr_system->get_suggested_tracker_names();
		String hint_string;
		for (const String &name : names) {
			hint_string += name + ",";
		}
		in_property.hint_string = hint_string;
	} else if (in_property.name == "pose") {
		PackedStringArray names = xr_system->get_suggested_pose_names(tracker_name);
		String hint_string;
		for (const String &name : names) {
			hint_string += name + ",";
		}
		in_property.hint_string = hint_string;
	}
}

void XREntity3D::set_tracker(const StringName &in_tracker_name) {
	if (tracker.is_valid() && tracker->get_tracker_name() == in_tracker_name) {
		// didn't change
		return;
	}

	// just in case
	_unbind_tracker();

	// copy the name
	tracker_name = in_tracker_name;
	pose_name = SCENE_NAME(default_);

	// see if it's already available
	_bind_tracker();

	update_configuration_warnings();
	notify_property_list_changed();
}

StringName XREntity3D::get_tracker() const {
	return tracker_name;
}

void XREntity3D::set_pose_name(const StringName &in_pose_name) {
	pose_name = in_pose_name;

	// Update pose if we are bound to a tracker with a valid pose
	Ref<XRPose> pose = get_pose();
	if (pose.is_valid()) {
		set_transform(pose->get_adjusted_transform());
	}
}

StringName XREntity3D::get_pose_name() const {
	return pose_name;
}

void XREntity3D::set_show_when_tracked(bool in_show) {
	show_when_tracked = in_show;

	_update_visibility();
}

bool XREntity3D::get_show_when_tracked() const {
	return show_when_tracked;
}

bool XREntity3D::get_is_active() const {
	if (tracker.is_null()) {
		return false;
	} else if (!tracker->has_pose(pose_name)) {
		return false;
	} else {
		return true;
	}
}

bool XREntity3D::get_has_tracking_data() const {
	return has_tracking_data;
}

void XREntity3D::trigger_haptic_pulse(const String &in_action_name, double in_frequency, double in_amplitude, double in_duration_sec, double in_delay_sec) {
	// TODO need to link trackers to the interface that registered them so we can call this on the correct interface.
	// For now this works fine as in 99% of the cases we only have our primary interface active
	XRSystem *xr_system = XRSystem::get_singleton();
	if (xr_system != nullptr) {
		Ref<XRInterface> xr_interface = xr_system->get_primary_interface();
		if (xr_interface.is_valid()) {
			xr_interface->trigger_haptic_pulse(in_action_name, tracker_name, in_frequency, in_amplitude, in_duration_sec, in_delay_sec);
		}
	}
}

Ref<XRPose> XREntity3D::get_pose() {
	if (tracker.is_valid()) {
		return tracker->get_pose(pose_name);
	} else {
		return Ref<XRPose>();
	}
}

void XREntity3D::_bind_tracker() {
	RETURN_IF_MSG(tracker.is_valid(), "Unbind the current tracker first");

	XRSystem *xr_system = XRSystem::get_singleton();
	if (xr_system != nullptr) {
		tracker = xr_system->get_tracker(tracker_name);
		if (tracker.is_null()) {
			// It is possible and valid if the tracker isn't available (yet), in this case we just exit
			return;
		}

		tracker->connect("pose_changed", member_callable(this, &XREntity3D::_pose_changed));
		tracker->connect("pose_lost_tracking", member_callable(this, &XREntity3D::_pose_lost_tracking));

		Ref<XRPose> pose = get_pose();
		if (pose.is_valid()) {
			set_transform(pose->get_adjusted_transform());
			_set_has_tracking_data(pose->get_has_tracking_data());
		} else {
			// Pose has been invalidated or was never set.
			_set_has_tracking_data(false);
		}
	}
}

void XREntity3D::_unbind_tracker() {
	if (tracker.is_valid()) {
		tracker->disconnect("pose_changed", member_callable(this, &XREntity3D::_pose_changed));
		tracker->disconnect("pose_lost_tracking", member_callable(this, &XREntity3D::_pose_lost_tracking));

		tracker.unref();

		_set_has_tracking_data(false);
	}
}

void XREntity3D::_changed_tracker(const StringName &in_tracker_name, int in_tracker_type) {
	if (tracker_name == in_tracker_name) {
		// just in case unref our current tracker
		_unbind_tracker();

		// get our new tracker
		_bind_tracker();
	}
}

void XREntity3D::_removed_tracker(const StringName &in_tracker_name, int in_tracker_type) {
	if (tracker_name == in_tracker_name) {
		// unref our tracker, it's no longer available
		_unbind_tracker();
	}
}

void XREntity3D::_pose_changed(const Ref<XRPose> &in_pose) {
	if (in_pose.is_valid() && in_pose->get_name() == pose_name) {
		set_transform(in_pose->get_adjusted_transform());
		_set_has_tracking_data(in_pose->get_has_tracking_data());
	}
}

void XREntity3D::_pose_lost_tracking(const Ref<XRPose> &in_pose) {
	if (in_pose.is_valid() && in_pose->get_name() == pose_name) {
		_set_has_tracking_data(false);
	}
}

void XREntity3D::_set_has_tracking_data(bool in_has_tracking_data) {
	// Always update our visibility, we may have set our tracking data
	// when conditions weren't right.
	_update_visibility();

	// Ignore if the has_tracking_data state isn't changing.
	if (in_has_tracking_data == has_tracking_data) {
		return;
	}

	// Handle change of has_tracking_data.
	has_tracking_data = in_has_tracking_data;
	emit_signal(CACHED_NAME("tracking_changed"), has_tracking_data);
}

void XREntity3D::_update_visibility() {
	// If configured, show or hide the node based on tracking data.
	if (show_when_tracked) {
		// Only react to this if we have a primary interface.
		XRSystem *xr_system = XRSystem::get_singleton();
		if (xr_system != nullptr) {
			Ref<XRInterface> xr_interface = xr_system->get_primary_interface();
			if (xr_interface.is_valid()) {
				set_visible(has_tracking_data);
			}
		}
	}
}

void XREntity3D::_physics_interpolated_changed() {
	update_configuration_warnings();
}

XREntity3D::XREntity3D() {
	// XREntity3D gets its transform updated every render frame and shouldn't be interpolated.
	set_physics_interpolation_mode(Entity::PHYSICS_INTERPOLATION_MODE_OFF);

	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);

	xr_system->connect("tracker_added", member_callable(this, &XREntity3D::_changed_tracker));
	xr_system->connect("tracker_updated", member_callable(this, &XREntity3D::_changed_tracker));
	xr_system->connect("tracker_removed", member_callable(this, &XREntity3D::_removed_tracker));
}

XREntity3D::~XREntity3D() {
	_unbind_tracker();

	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);

	xr_system->disconnect("tracker_added", member_callable(this, &XREntity3D::_changed_tracker));
	xr_system->disconnect("tracker_updated", member_callable(this, &XREntity3D::_changed_tracker));
	xr_system->disconnect("tracker_removed", member_callable(this, &XREntity3D::_removed_tracker));
}

PackedStringArray XREntity3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();

	if (is_visible() && is_inside_stage()) {
		// Warn if the node has a parent which isn't an XROrigin3D!
		Entity *parent = get_parent();
		XROrigin3D *origin = Object::cast_to<XROrigin3D>(parent);
		if (parent && origin == nullptr) {
			warnings.push_back(RTR("XRNode3D may not function as expected without an XROrigin3D node as its parent."));
		};

		if (tracker_name == "") {
			warnings.push_back(RTR("No tracker name is set."));
		}

		if (pose_name == "") {
			warnings.push_back(RTR("No pose is set."));
		}
	}

	if (Stage::is_fti_enabled_in_project() && is_physics_interpolated()) {
		warnings.push_back(RTR("XRNode3D should have physics_interpolation_mode set to OFF in order to avoid jitter."));
	}

	return warnings;
}

////////////////////////////////////////////////////////////////////////////////////////////////////

void XRController3D::register_members() {
	// passthroughs to information about our related joystick
	ClassRegistry::bind_method(D_METHOD("is_button_pressed", "name"), &XRController3D::is_button_pressed);
	ClassRegistry::bind_method(D_METHOD("get_input", "name"), &XRController3D::get_input);
	ClassRegistry::bind_method(D_METHOD("get_float", "name"), &XRController3D::get_float);
	ClassRegistry::bind_method(D_METHOD("get_vector2", "name"), &XRController3D::get_vector2);

	ClassRegistry::bind_method(D_METHOD("get_tracker_hand"), &XRController3D::get_tracker_hand);

	ADD_SIGNAL(MethodInfo("button_pressed", PropertyInfo(Variant::STRING, "action_name")));
	ADD_SIGNAL(MethodInfo("button_released", PropertyInfo(Variant::STRING, "action_name")));
	ADD_SIGNAL(MethodInfo("input_float_changed", PropertyInfo(Variant::STRING, "action_name"), PropertyInfo(Variant::FLOAT, "value")));
	ADD_SIGNAL(MethodInfo("input_vector2_changed", PropertyInfo(Variant::STRING, "action_name"), PropertyInfo(Variant::VECTOR2, "value")));
	ADD_SIGNAL(MethodInfo("profile_changed", PropertyInfo(Variant::STRING, "role")));
}

void XRController3D::_bind_tracker() {
	XREntity3D::_bind_tracker();
	if (tracker.is_valid()) {
		// bind to input signals
		tracker->connect("button_pressed", member_callable(this, &XRController3D::_button_pressed));
		tracker->connect("button_released", member_callable(this, &XRController3D::_button_released));
		tracker->connect("input_float_changed", member_callable(this, &XRController3D::_input_float_changed));
		tracker->connect("input_vector2_changed", member_callable(this, &XRController3D::_input_vector2_changed));
		tracker->connect("profile_changed", member_callable(this, &XRController3D::_profile_changed));
	}
}

void XRController3D::_unbind_tracker() {
	if (tracker.is_valid()) {
		// unbind input signals
		tracker->disconnect("button_pressed", member_callable(this, &XRController3D::_button_pressed));
		tracker->disconnect("button_released", member_callable(this, &XRController3D::_button_released));
		tracker->disconnect("input_float_changed", member_callable(this, &XRController3D::_input_float_changed));
		tracker->disconnect("input_vector2_changed", member_callable(this, &XRController3D::_input_vector2_changed));
		tracker->disconnect("profile_changed", member_callable(this, &XRController3D::_profile_changed));
	}

	XREntity3D::_unbind_tracker();
}

void XRController3D::_button_pressed(const String &in_name_arg) {
	emit_signal(CACHED_NAME("button_pressed"), in_name_arg);
}

void XRController3D::_button_released(const String &in_name_arg) {
	emit_signal(CACHED_NAME("button_released"), in_name_arg);
}

void XRController3D::_input_float_changed(const String &in_name_arg, float in_value) {
	emit_signal(CACHED_NAME("input_float_changed"), in_name_arg, in_value);
}

void XRController3D::_input_vector2_changed(const String &in_name_arg, Vector2 in_value) {
	emit_signal(CACHED_NAME("input_vector2_changed"), in_name_arg, in_value);
}

void XRController3D::_profile_changed(const String &in_role) {
	emit_signal(CACHED_NAME("profile_changed"), in_role);
}

bool XRController3D::is_button_pressed(const StringName &in_name_arg) const {
	if (tracker.is_valid()) {
		// Inputs should already be of the correct type, our XR runtime handles conversions between raw input and the desired type
		bool pressed = tracker->get_input(in_name_arg);
		return pressed;
	} else {
		return false;
	}
}

Variant XRController3D::get_input(const StringName &in_name_arg) const {
	if (tracker.is_valid()) {
		return tracker->get_input(in_name_arg);
	} else {
		return Variant();
	}
}

float XRController3D::get_float(const StringName &in_name_arg) const {
	if (tracker.is_valid()) {
		// Inputs should already be of the correct type, our XR runtime handles conversions between raw input and the desired type, but just in case we convert
		Variant input = tracker->get_input(in_name_arg);
		switch (input.get_type()) {
			case Variant::BOOL: {
				bool value = input;
				return value ? 1.0 : 0.0;
			} break;
			case Variant::FLOAT: {
				float value = input;
				return value;
			} break;
			default:
				return 0.0;
		};
	} else {
		return 0.0;
	}
}

Vector2 XRController3D::get_vector2(const StringName &in_name_arg) const {
	if (tracker.is_valid()) {
		// Inputs should already be of the correct type, our XR runtime handles conversions between raw input and the desired type, but just in case we convert
		Variant input = tracker->get_input(in_name_arg);
		switch (input.get_type()) {
			case Variant::BOOL: {
				bool value = input;
				return Vector2(value ? 1.0 : 0.0, 0.0);
			} break;
			case Variant::FLOAT: {
				float value = input;
				return Vector2(value, 0.0);
			} break;
			case Variant::VECTOR2: {
				Vector2 axis = input;
				return axis;
			}
			default:
				return Vector2();
		}
	} else {
		return Vector2();
	}
}

XRPositionalTracker::TrackerHand XRController3D::get_tracker_hand() const {
	// get our XRSystem
	if (tracker.is_null()) {
		return XRPositionalTracker::TRACKER_HAND_UNKNOWN;
	}

	return tracker->get_tracker_hand();
}

////////////////////////////////////////////////////////////////////////////////////////////////////

void XRAnchor3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_size"), &XRAnchor3D::get_size);
	ClassRegistry::bind_method(D_METHOD("get_plane"), &XRAnchor3D::get_plane);
}

Vector3 XRAnchor3D::get_size() const {
	return size;
}

Plane XRAnchor3D::get_plane() const {
	Vector3 location = get_position();
	Basis orientation = get_transform().basis;

	Plane plane(orientation.get_column(1).normalized(), location);

	return plane;
}

////////////////////////////////////////////////////////////////////////////////////////////////////

Vector<XROrigin3D *> XROrigin3D::origin_nodes;

PackedStringArray XROrigin3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();

	if (is_visible() && is_inside_stage()) {
		bool has_camera = false;
		for (int i = 0; !has_camera && i < get_child_count(); i++) {
			XRCamera3D *camera = Object::cast_to<XRCamera3D>(get_child(i));
			if (camera) {
				// found it!
				has_camera = true;
			}
		}
		if (!has_camera) {
			warnings.push_back(RTR("XROrigin3D requires an XRCamera3D child node."));
		}

		if (!get_scale().is_equal_approx(Vector3(1, 1, 1))) {
			warnings.push_back(RTR("Changing the scale on the XROrigin3D node is not supported. Change the World Scale instead."));
		}
	}

	bool xr_enabled = GET_PROJECT_SETTING("xr/shaders/enabled");
	if (!xr_enabled) {
		warnings.push_back(RTR("XR shaders are not enabled in project settings. Stereoscopic output is not supported unless they are enabled. Please enable `xr/shaders/enabled` to use stereoscopic output."));
	}

	return warnings;
}

void XROrigin3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_world_scale", "world_scale"), &XROrigin3D::set_world_scale);
	ClassRegistry::bind_method(D_METHOD("get_world_scale"), &XROrigin3D::get_world_scale);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "world_scale"), "set_world_scale", "get_world_scale");

	ClassRegistry::bind_method(D_METHOD("set_current", "enabled"), &XROrigin3D::set_current);
	ClassRegistry::bind_method(D_METHOD("is_current"), &XROrigin3D::is_current);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "current"), "set_current", "is_current");
}

real_t XROrigin3D::get_world_scale() const {
	// get our XRSystem
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, 1.0);

	return xr_system->get_world_scale();
}

void XROrigin3D::set_world_scale(real_t in_world_scale) {
	// get our XRSystem
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);

	xr_system->set_world_scale(in_world_scale);
}

void XROrigin3D::_set_current(bool in_enabled, bool in_update_others) {
	// We run this logic even if current already equals in_enabled as we may have set this previously before we entered our tree.
	// This is then called a second time on NOTIFICATION_ENTER_STAGE where we actually process activating this origin node.
	current = in_enabled;

	if (!is_inside_stage() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	// Notify us of any transform changes
	set_notify_local_transform(current);
	set_notify_transform(current);

	// update XRSystem with our current position
	if (current) {
		XRSystem *xr_system = XRSystem::get_singleton();
		RETURN_IF_NULL(xr_system);

		xr_system->set_world_origin(get_global_transform());

		if (is_physics_interpolated()) {
			set_internal_frame_enabled(true);
		}
	} else if (is_physics_interpolated()) {
		set_internal_frame_enabled(false);
	}

	// Check if we need to update our other origin nodes accordingly
	if (in_update_others) {
		if (current) {
			for (int i = 0; i < origin_nodes.size(); i++) {
				if (origin_nodes[i] != this && origin_nodes[i]->current) {
					origin_nodes[i]->_set_current(false, false);
				}
			}
		} else {
			// We no longer have a current origin so find the first one we can make current
			for (int i = 0; i < origin_nodes.size(); i++) {
				if (origin_nodes[i] != this) {
					origin_nodes[i]->_set_current(true, false);
					return; // we are done.
				}
			}
		}
	}
}

void XROrigin3D::set_current(bool in_enabled) {
	_set_current(in_enabled, true);
}

bool XROrigin3D::is_current() const {
	if (Engine::get_singleton()->is_editor_hint()) {
		// return as is
		return current;
	} else {
		return current && is_inside_stage();
	}
}

void XROrigin3D::_notification(int in_what) {
	// get our XRSystem
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);

	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				if (origin_nodes.is_empty()) {
					// first entry always becomes current
					current = true;
				}

				origin_nodes.push_back(this);

				if (current) {
					// set this again so we do whatever setup is needed.
					set_current(true);
				}
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				origin_nodes.erase(this);

				if (current) {
					// We are no longer current
					set_current(false);
				}
			}
		} break;

		case NOTIFICATION_LOCAL_TRANSFORM_CHANGED:
		case NOTIFICATION_TRANSFORM_CHANGED: {
			if (current && !Engine::get_singleton()->is_editor_hint() && !is_physics_interpolated_and_enabled()) {
				xr_system->set_world_origin(get_global_transform());
			}
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			if (current && !Engine::get_singleton()->is_editor_hint() && is_physics_interpolated_and_enabled()) {
				xr_system->set_world_origin(get_global_transform_interpolated());
			}
		} break;
	}

	if (current) {
		// send our notification to all active XE interfaces, they may need to react to it also
		for (int i = 0; i < xr_system->get_interface_count(); i++) {
			Ref<XRInterface> interface = xr_system->get_interface(i);
			if (interface.is_valid() && interface->is_initialized()) {
				interface->notification(in_what);
			}
		}
	}
}

void XROrigin3D::_physics_interpolated_changed() {
	if (current && !Engine::get_singleton()->is_editor_hint()) {
		set_internal_frame_enabled(is_physics_interpolated());
	}
}
