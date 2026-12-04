/**************************************************************************/
/*  xr_body_modifier_spatial.h                                                 */

#pragma once

#include "scene/spatial/skeleton_modifier_spatial.h"
#include "systems/xr/xr_body_tracker.h"

class Skeleton3D;

/**
	The XRBodyModifier3D node drives a body skeleton using body tracking
	data from an XRBodyTracker instance.
 */

class XRBodyModifier3D : public SkeletonModifier3D {
	ORBLIT_CLASS(XRBodyModifier3D, SkeletonModifier3D);

public:
	enum BodyUpdate {
		BODY_UPDATE_UPPER_BODY = 1,
		BODY_UPDATE_LOWER_BODY = 2,
		BODY_UPDATE_HANDS = 4,
	};

	enum BoneUpdate {
		BONE_UPDATE_FULL,
		BONE_UPDATE_ROTATION_ONLY,
		BONE_UPDATE_MAX
	};

	void set_body_tracker(const StringName &in_tracker_name);
	StringName get_body_tracker() const;

	void set_body_update(BitField<BodyUpdate> in_body_update);
	BitField<BodyUpdate> get_body_update() const;

	void set_bone_update(BoneUpdate in_bone_update);
	BoneUpdate get_bone_update() const;

	void _notification(int in_what);

protected:
	static void register_members();

	virtual void _skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new) override;
	virtual void _process_modification(double in_delta_arg) override;

private:
	struct JointData {
		int bone = -1;
		int parent_joint = -1;
	};

	StringName tracker_name = "/user/body_tracker";
	BitField<BodyUpdate> body_update = BODY_UPDATE_UPPER_BODY | BODY_UPDATE_LOWER_BODY | BODY_UPDATE_HANDS;
	BoneUpdate bone_update = BONE_UPDATE_FULL;
	JointData joints[XRBodyTracker::JOINT_MAX];

	void _get_joint_data();
	void _tracker_changed(const StringName &in_tracker_name, XRSystem::TrackerType in_tracker_type);
};

DECLARE_VARIANT_BITFIELD(XRBodyModifier3D::BodyUpdate)
DECLARE_VARIANT_ENUM(XRBodyModifier3D::BoneUpdate)
