/**************************************************************************/
/*  xr_positional_tracker.cpp                                             */

#include "xr_positional_tracker.h"

#include "core/object/class_registry.h"

void XRPositionalTracker::register_members() {
	BIND_ENUM_VALUE(TRACKER_HAND_UNKNOWN);
	BIND_ENUM_VALUE(TRACKER_HAND_LEFT);
	BIND_ENUM_VALUE(TRACKER_HAND_RIGHT);
	BIND_ENUM_VALUE(TRACKER_HAND_MAX);

	ClassRegistry::bind_method(D_METHOD("get_tracker_profile"), &XRPositionalTracker::get_tracker_profile);
	ClassRegistry::bind_method(D_METHOD("set_tracker_profile", "profile"), &XRPositionalTracker::set_tracker_profile);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "profile"), "set_tracker_profile", "get_tracker_profile");

	ClassRegistry::bind_method(D_METHOD("get_tracker_hand"), &XRPositionalTracker::get_tracker_hand);
	ClassRegistry::bind_method(D_METHOD("set_tracker_hand", "hand"), &XRPositionalTracker::set_tracker_hand);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "hand", PROPERTY_HINT_ENUM, "Unknown,Left,Right"), "set_tracker_hand", "get_tracker_hand");

	ClassRegistry::bind_method(D_METHOD("has_pose", "name"), &XRPositionalTracker::has_pose);
	ClassRegistry::bind_method(D_METHOD("get_pose", "name"), &XRPositionalTracker::get_pose);
	ClassRegistry::bind_method(D_METHOD("invalidate_pose", "name"), &XRPositionalTracker::invalidate_pose);
	ClassRegistry::bind_method(D_METHOD("set_pose", "name", "transform", "linear_velocity", "angular_velocity", "tracking_confidence"), &XRPositionalTracker::set_pose);
	ADD_SIGNAL(MethodInfo("pose_changed", PropertyInfo(Variant::OBJECT, "pose", PROPERTY_HINT_RESOURCE_TYPE, XRPose::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("pose_lost_tracking", PropertyInfo(Variant::OBJECT, "pose", PROPERTY_HINT_RESOURCE_TYPE, XRPose::get_static_class_name())));

	ClassRegistry::bind_method(D_METHOD("get_input", "name"), &XRPositionalTracker::get_input);
	ClassRegistry::bind_method(D_METHOD("set_input", "name", "value"), &XRPositionalTracker::set_input);
	ADD_SIGNAL(MethodInfo("button_pressed", PropertyInfo(Variant::STRING, "action_name")));
	ADD_SIGNAL(MethodInfo("button_released", PropertyInfo(Variant::STRING, "action_name")));
	ADD_SIGNAL(MethodInfo("input_float_changed", PropertyInfo(Variant::STRING, "action_name"), PropertyInfo(Variant::FLOAT, "value")));
	ADD_SIGNAL(MethodInfo("input_vector2_changed", PropertyInfo(Variant::STRING, "action_name"), PropertyInfo(Variant::VECTOR2, "vector")));
	ADD_SIGNAL(MethodInfo("profile_changed", PropertyInfo(Variant::STRING, "role")));
}

void XRPositionalTracker::set_tracker_profile(const String &in_profile) {
	if (profile != in_profile) {
		profile = in_profile;

		emit_signal("profile_changed", profile);
	}
}

String XRPositionalTracker::get_tracker_profile() const {
	return profile;
}

XRPositionalTracker::TrackerHand XRPositionalTracker::get_tracker_hand() const {
	return tracker_hand;
}

void XRPositionalTracker::set_tracker_hand(const XRPositionalTracker::TrackerHand in_hand) {
	RETURN_IF_BAD_INDEX(in_hand, TRACKER_HAND_MAX);
	tracker_hand = in_hand;
}

bool XRPositionalTracker::has_pose(const StringName &in_action_name) const {
	return poses.has(in_action_name);
}

Ref<XRPose> XRPositionalTracker::get_pose(const StringName &in_action_name) const {
	Ref<XRPose> pose;

	if (poses.has(in_action_name)) {
		pose = poses[in_action_name];
	}

	return pose;
}

void XRPositionalTracker::invalidate_pose(const StringName &in_action_name) {
	// only update this if we were tracking this pose
	if (poses.has(in_action_name)) {
		// We just set tracking data as invalid, we leave our current transform and velocity data as is so controllers don't suddenly jump to origin.
		Ref<XRPose> pose = poses[in_action_name];
		pose->set_has_tracking_data(false);

		emit_signal(CACHED_NAME("pose_lost_tracking"), pose);
	}
}

void XRPositionalTracker::set_pose(const StringName &in_action_name, const Transform3D &in_transform, const Vector3 &in_linear_velocity, const Vector3 &in_angular_velocity, const XRPose::TrackingConfidence in_tracking_confidence) {
	Ref<XRPose> new_pose;

	if (poses.has(in_action_name)) {
		new_pose = poses[in_action_name];
	} else {
		new_pose.instantiate();
		new_pose->set_name(in_action_name);
		poses[in_action_name] = new_pose;
	}

	new_pose->set_has_tracking_data(true);
	new_pose->set_transform(in_transform);
	new_pose->set_linear_velocity(in_linear_velocity);
	new_pose->set_angular_velocity(in_angular_velocity);
	new_pose->set_tracking_confidence(in_tracking_confidence);

	emit_signal(CACHED_NAME("pose_changed"), new_pose);

	// TODO discuss whether we also want to create and emit an InputEventXRPose event
}

Variant XRPositionalTracker::get_input(const StringName &in_action_name) const {
	if (inputs.has(in_action_name)) {
		return inputs[in_action_name];
	} else {
		return Variant();
	}
}

void XRPositionalTracker::set_input(const StringName &in_action_name, const Variant &in_value) {
	// XR inputs
	bool changed;
	if (inputs.has(in_action_name)) {
		changed = inputs[in_action_name] != in_value;
	} else {
		changed = true;
	}

	if (changed) {
		// store the new value
		inputs[in_action_name] = in_value;

		// emit signals to let the rest of the world know
		switch (in_value.get_type()) {
			case Variant::BOOL: {
				bool pressed = in_value;
				if (pressed) {
					emit_signal(CACHED_NAME("button_pressed"), in_action_name);
				} else {
					emit_signal(CACHED_NAME("button_released"), in_action_name);
				}

				// TODO discuss whether we also want to create and emit an InputEventXRButton event
			} break;
			case Variant::FLOAT: {
				emit_signal(CACHED_NAME("input_float_changed"), in_action_name, in_value);

				// TODO discuss whether we also want to create and emit an InputEventXRValue event
			} break;
			case Variant::VECTOR2: {
				emit_signal(CACHED_NAME("input_vector2_changed"), in_action_name, in_value);

				// TODO discuss whether we also want to create and emit an InputEventXRAxis event
			} break;
			default: {
				// ???
			} break;
		}
	}
}
