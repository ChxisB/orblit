/**************************************************************************/
/*  xr_hand_tracker.cpp                                                   */

#include "xr_hand_tracker.h"

#include "core/object/class_registry.h"

void XRHandTracker::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_has_tracking_data", "has_data"), &XRHandTracker::set_has_tracking_data);
	ClassRegistry::bind_method(D_METHOD("get_has_tracking_data"), &XRHandTracker::get_has_tracking_data);

	ClassRegistry::bind_method(D_METHOD("set_hand_tracking_source", "source"), &XRHandTracker::set_hand_tracking_source);
	ClassRegistry::bind_method(D_METHOD("get_hand_tracking_source"), &XRHandTracker::get_hand_tracking_source);

	ClassRegistry::bind_method(D_METHOD("set_hand_joint_flags", "joint", "flags"), &XRHandTracker::set_hand_joint_flags);
	ClassRegistry::bind_method(D_METHOD("get_hand_joint_flags", "joint"), &XRHandTracker::get_hand_joint_flags);

	ClassRegistry::bind_method(D_METHOD("set_hand_joint_transform", "joint", "transform"), &XRHandTracker::set_hand_joint_transform);
	ClassRegistry::bind_method(D_METHOD("get_hand_joint_transform", "joint"), &XRHandTracker::get_hand_joint_transform);

	ClassRegistry::bind_method(D_METHOD("set_hand_joint_radius", "joint", "radius"), &XRHandTracker::set_hand_joint_radius);
	ClassRegistry::bind_method(D_METHOD("get_hand_joint_radius", "joint"), &XRHandTracker::get_hand_joint_radius);

	ClassRegistry::bind_method(D_METHOD("set_hand_joint_linear_velocity", "joint", "linear_velocity"), &XRHandTracker::set_hand_joint_linear_velocity);
	ClassRegistry::bind_method(D_METHOD("get_hand_joint_linear_velocity", "joint"), &XRHandTracker::get_hand_joint_linear_velocity);

	ClassRegistry::bind_method(D_METHOD("set_hand_joint_angular_velocity", "joint", "angular_velocity"), &XRHandTracker::set_hand_joint_angular_velocity);
	ClassRegistry::bind_method(D_METHOD("get_hand_joint_angular_velocity", "joint"), &XRHandTracker::get_hand_joint_angular_velocity);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "has_tracking_data", PROPERTY_HINT_NONE), "set_has_tracking_data", "get_has_tracking_data");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "hand_tracking_source", PROPERTY_HINT_ENUM, "Unknown,Unobstructed,Controller"), "set_hand_tracking_source", "get_hand_tracking_source");

	BIND_ENUM_VALUE(HAND_TRACKING_SOURCE_UNKNOWN);
	BIND_ENUM_VALUE(HAND_TRACKING_SOURCE_UNOBSTRUCTED);
	BIND_ENUM_VALUE(HAND_TRACKING_SOURCE_CONTROLLER);
	BIND_ENUM_VALUE(HAND_TRACKING_SOURCE_NOT_TRACKED);
	BIND_ENUM_VALUE(HAND_TRACKING_SOURCE_MAX);

	BIND_ENUM_VALUE(HAND_JOINT_PALM);
	BIND_ENUM_VALUE(HAND_JOINT_WRIST);
	BIND_ENUM_VALUE(HAND_JOINT_THUMB_METACARPAL);
	BIND_ENUM_VALUE(HAND_JOINT_THUMB_PHALANX_PROXIMAL);
	BIND_ENUM_VALUE(HAND_JOINT_THUMB_PHALANX_DISTAL);
	BIND_ENUM_VALUE(HAND_JOINT_THUMB_TIP);
	BIND_ENUM_VALUE(HAND_JOINT_INDEX_FINGER_METACARPAL);
	BIND_ENUM_VALUE(HAND_JOINT_INDEX_FINGER_PHALANX_PROXIMAL);
	BIND_ENUM_VALUE(HAND_JOINT_INDEX_FINGER_PHALANX_INTERMEDIATE);
	BIND_ENUM_VALUE(HAND_JOINT_INDEX_FINGER_PHALANX_DISTAL);
	BIND_ENUM_VALUE(HAND_JOINT_INDEX_FINGER_TIP);
	BIND_ENUM_VALUE(HAND_JOINT_MIDDLE_FINGER_METACARPAL);
	BIND_ENUM_VALUE(HAND_JOINT_MIDDLE_FINGER_PHALANX_PROXIMAL);
	BIND_ENUM_VALUE(HAND_JOINT_MIDDLE_FINGER_PHALANX_INTERMEDIATE);
	BIND_ENUM_VALUE(HAND_JOINT_MIDDLE_FINGER_PHALANX_DISTAL);
	BIND_ENUM_VALUE(HAND_JOINT_MIDDLE_FINGER_TIP);
	BIND_ENUM_VALUE(HAND_JOINT_RING_FINGER_METACARPAL);
	BIND_ENUM_VALUE(HAND_JOINT_RING_FINGER_PHALANX_PROXIMAL);
	BIND_ENUM_VALUE(HAND_JOINT_RING_FINGER_PHALANX_INTERMEDIATE);
	BIND_ENUM_VALUE(HAND_JOINT_RING_FINGER_PHALANX_DISTAL);
	BIND_ENUM_VALUE(HAND_JOINT_RING_FINGER_TIP);
	BIND_ENUM_VALUE(HAND_JOINT_PINKY_FINGER_METACARPAL);
	BIND_ENUM_VALUE(HAND_JOINT_PINKY_FINGER_PHALANX_PROXIMAL);
	BIND_ENUM_VALUE(HAND_JOINT_PINKY_FINGER_PHALANX_INTERMEDIATE);
	BIND_ENUM_VALUE(HAND_JOINT_PINKY_FINGER_PHALANX_DISTAL);
	BIND_ENUM_VALUE(HAND_JOINT_PINKY_FINGER_TIP);
	BIND_ENUM_VALUE(HAND_JOINT_MAX);

	BIND_FLAG_VALUE(HAND_JOINT_FLAG_ORIENTATION_VALID);
	BIND_FLAG_VALUE(HAND_JOINT_FLAG_ORIENTATION_TRACKED);
	BIND_FLAG_VALUE(HAND_JOINT_FLAG_POSITION_VALID);
	BIND_FLAG_VALUE(HAND_JOINT_FLAG_POSITION_TRACKED);
	BIND_FLAG_VALUE(HAND_JOINT_FLAG_LINEAR_VELOCITY_VALID);
	BIND_FLAG_VALUE(HAND_JOINT_FLAG_ANGULAR_VELOCITY_VALID);
}

void XRHandTracker::set_tracker_type(XRSystem::TrackerType in_type_arg) {
	RETURN_IF_MSG(in_type_arg != XRSystem::TRACKER_HAND, "XRHandTracker must be of type TRACKER_HAND.");
}

void XRHandTracker::set_tracker_hand(const XRPositionalTracker::TrackerHand in_hand) {
	RETURN_IF_MSG(in_hand != TRACKER_HAND_LEFT && in_hand != TRACKER_HAND_RIGHT, "XRHandTracker must specify hand.");
	tracker_hand = in_hand;
}

void XRHandTracker::set_has_tracking_data(bool in_has_tracking_data) {
	has_tracking_data = in_has_tracking_data;
}

bool XRHandTracker::get_has_tracking_data() const {
	return has_tracking_data;
}

void XRHandTracker::set_hand_tracking_source(XRHandTracker::HandTrackingSource in_source) {
	hand_tracking_source = in_source;
}

XRHandTracker::HandTrackingSource XRHandTracker::get_hand_tracking_source() const {
	return hand_tracking_source;
}

void XRHandTracker::set_hand_joint_flags(XRHandTracker::HandJoint in_joint, BitField<XRHandTracker::HandJointFlags> in_flags_arg) {
	RETURN_IF_BAD_INDEX(in_joint, HAND_JOINT_MAX);
	hand_joint_flags[in_joint] = in_flags_arg;
}

BitField<XRHandTracker::HandJointFlags> XRHandTracker::get_hand_joint_flags(XRHandTracker::HandJoint in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_joint, HAND_JOINT_MAX, BitField<HandJointFlags>());
	return hand_joint_flags[in_joint];
}

void XRHandTracker::set_hand_joint_transform(XRHandTracker::HandJoint in_joint, const Transform3D &in_transform) {
	RETURN_IF_BAD_INDEX(in_joint, HAND_JOINT_MAX);
	hand_joint_transforms[in_joint] = in_transform;
}

Transform3D XRHandTracker::get_hand_joint_transform(XRHandTracker::HandJoint in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_joint, HAND_JOINT_MAX, Transform3D());
	return hand_joint_transforms[in_joint];
}

void XRHandTracker::set_hand_joint_radius(XRHandTracker::HandJoint in_joint, float in_radius) {
	RETURN_IF_BAD_INDEX(in_joint, HAND_JOINT_MAX);
	hand_joint_radii[in_joint] = in_radius;
}

float XRHandTracker::get_hand_joint_radius(XRHandTracker::HandJoint in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_joint, HAND_JOINT_MAX, 0.0);
	return hand_joint_radii[in_joint];
}

void XRHandTracker::set_hand_joint_linear_velocity(XRHandTracker::HandJoint in_joint, const Vector3 &in_velocity) {
	RETURN_IF_BAD_INDEX(in_joint, HAND_JOINT_MAX);
	hand_joint_linear_velocities[in_joint] = in_velocity;
}

Vector3 XRHandTracker::get_hand_joint_linear_velocity(XRHandTracker::HandJoint in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_joint, HAND_JOINT_MAX, Vector3());
	return hand_joint_linear_velocities[in_joint];
}

void XRHandTracker::set_hand_joint_angular_velocity(XRHandTracker::HandJoint in_joint, const Vector3 &in_velocity) {
	RETURN_IF_BAD_INDEX(in_joint, HAND_JOINT_MAX);
	hand_joint_angular_velocities[in_joint] = in_velocity;
}

Vector3 XRHandTracker::get_hand_joint_angular_velocity(XRHandTracker::HandJoint in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_joint, HAND_JOINT_MAX, Vector3());
	return hand_joint_angular_velocities[in_joint];
}

XRHandTracker::XRHandTracker() {
	type = XRSystem::TRACKER_HAND;
	tracker_hand = TRACKER_HAND_LEFT;
}
