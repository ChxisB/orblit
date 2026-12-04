/**************************************************************************/
/*  openxr_hand_tracking_extension.h                                      */

#pragma once

#include "../util.h"
#include "openxr_extension_wrapper.h"

#include "core/math/quaternion.h"
#include "systems/xr/xr_hand_tracker.h"

class OpenXRHandTrackingExtension : public OpenXRExtensionWrapper {
	ORBLIT_CLASS(OpenXRHandTrackingExtension, OpenXRExtensionWrapper);

protected:
	static void register_members() {}

public:
	enum HandTrackedHands {
		OPENXR_TRACKED_LEFT_HAND,
		OPENXR_TRACKED_RIGHT_HAND,
		OPENXR_MAX_TRACKED_HANDS
	};

	enum HandTrackedSource {
		OPENXR_SOURCE_UNKNOWN,
		OPENXR_SOURCE_UNOBSTRUCTED,
		OPENXR_SOURCE_CONTROLLER,
		OPENXR_SOURCE_NOT_TRACKED,
		OPENXR_SOURCE_MAX
	};

	struct HandTracker {
		bool is_initialized = false;
		Ref<XRHandTracker> orblit_tracker;
		XrHandJointsMotionRangeEXT motion_range = XR_HAND_JOINTS_MOTION_RANGE_UNOBSTRUCTED_EXT;
		HandTrackedSource source = OPENXR_SOURCE_UNKNOWN;

		XrHandTrackerEXT hand_tracker = XR_NULL_HANDLE;
		XrHandJointLocationEXT joint_locations[XR_HAND_JOINT_COUNT_EXT];
		XrHandJointVelocityEXT joint_velocities[XR_HAND_JOINT_COUNT_EXT];

		XrHandJointVelocitiesEXT velocities;
		XrHandJointLocationsEXT locations;
		XrHandTrackingDataSourceStateEXT data_source;
	};

	static OpenXRHandTrackingExtension *get_singleton();

	OpenXRHandTrackingExtension();
	virtual ~OpenXRHandTrackingExtension() override;

	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;

	virtual void on_instance_created(const XrInstance in_instance) override;
	virtual void on_instance_destroyed() override;
	virtual void on_session_destroyed() override;

	virtual void *set_system_properties_and_get_next_pointer(void *in_next_pointer) override;
	virtual void on_state_ready() override;
	virtual void on_process() override;
	virtual void on_state_stopping() override;

	bool get_active();
	const HandTracker *get_hand_tracker(HandTrackedHands in_hand) const;

	XrHandJointsMotionRangeEXT get_motion_range(HandTrackedHands in_hand) const;
	void set_motion_range(HandTrackedHands in_hand, XrHandJointsMotionRangeEXT in_motion_range);

	HandTrackedSource get_hand_tracking_source(HandTrackedHands in_hand) const;

	XrSpaceLocationFlags get_hand_joint_location_flags(HandTrackedHands in_hand, XrHandJointEXT in_joint) const;
	Quaternion get_hand_joint_rotation(HandTrackedHands in_hand, XrHandJointEXT in_joint) const;
	Vector3 get_hand_joint_position(HandTrackedHands in_hand, XrHandJointEXT in_joint) const;
	float get_hand_joint_radius(HandTrackedHands in_hand, XrHandJointEXT in_joint) const;

	XrSpaceVelocityFlags get_hand_joint_velocity_flags(HandTrackedHands in_hand, XrHandJointEXT in_joint) const;
	Vector3 get_hand_joint_linear_velocity(HandTrackedHands in_hand, XrHandJointEXT in_joint) const;
	Vector3 get_hand_joint_angular_velocity(HandTrackedHands in_hand, XrHandJointEXT in_joint) const;

private:
	static OpenXRHandTrackingExtension *singleton;

	// state
	XrSystemHandTrackingPropertiesEXT handTrackingSystemProperties;
	HandTracker hand_trackers[OPENXR_MAX_TRACKED_HANDS]; // Fixed for left and right hand

	// related extensions
	bool hand_tracking_ext = false;
	bool hand_motion_range_ext = false;
	bool hand_tracking_source_ext = false;
	bool unobstructed_data_source = false;
	bool controller_data_source = false;

	// functions
	void cleanup_hand_tracking();

	// OpenXR API call wrappers
	EXT_PROTO_XRRESULT_FUNC3(xrCreateHandTrackerEXT, (XrSession), in_session_arg, (const XrHandTrackerCreateInfoEXT *), in_createInfo, (XrHandTrackerEXT *), in_handTracker)
	EXT_PROTO_XRRESULT_FUNC1(xrDestroyHandTrackerEXT, (XrHandTrackerEXT), in_handTracker)
	EXT_PROTO_XRRESULT_FUNC3(xrLocateHandJointsEXT, (XrHandTrackerEXT), in_handTracker, (const XrHandJointsLocateInfoEXT *), in_locateInfo, (XrHandJointLocationsEXT *), in_locations)
};
