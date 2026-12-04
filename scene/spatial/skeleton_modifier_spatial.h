/**************************************************************************/
/*  skeleton_modifier_spatial.h                                                */

#pragma once

#include "scene/spatial/entity_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

class SkeletonModifier3D : public Entity3D {
	ORBLIT_CLASS(SkeletonModifier3D, Entity3D);

	void rebind();

public:
	// For the case to indicate bone axis on basis without custom vector.
	enum BoneAxis {
		BONE_AXIS_PLUS_X,
		BONE_AXIS_MINUS_X,
		BONE_AXIS_PLUS_Y,
		BONE_AXIS_MINUS_Y,
		BONE_AXIS_PLUS_Z,
		BONE_AXIS_MINUS_Z,
	};
	static String get_hint_bone_axis() { return "+X,-X,+Y,-Y,+Z,-Z"; }

	// For the case to indicate Head-Tail of the bone.
	enum BoneDirection {
		BONE_DIRECTION_PLUS_X,
		BONE_DIRECTION_MINUS_X,
		BONE_DIRECTION_PLUS_Y,
		BONE_DIRECTION_MINUS_Y,
		BONE_DIRECTION_PLUS_Z,
		BONE_DIRECTION_MINUS_Z,
		BONE_DIRECTION_FROM_PARENT,
	};
	static String get_hint_bone_direction() { return "+X,-X,+Y,-Y,+Z,-Z,FromParent"; }

	// For the case to define secondary axis of the bone local space.
	enum SecondaryDirection {
		SECONDARY_DIRECTION_NONE,
		SECONDARY_DIRECTION_PLUS_X,
		SECONDARY_DIRECTION_MINUS_X,
		SECONDARY_DIRECTION_PLUS_Y,
		SECONDARY_DIRECTION_MINUS_Y,
		SECONDARY_DIRECTION_PLUS_Z,
		SECONDARY_DIRECTION_MINUS_Z,
		SECONDARY_DIRECTION_CUSTOM,
	};
	static String get_hint_secondary_direction() { return "None,+X,-X,+Y,-Y,+Z,-Z,Custom"; }

	// For the case to define rotation direction without identification plus/minus.
	enum RotationAxis {
		ROTATION_AXIS_X,
		ROTATION_AXIS_Y,
		ROTATION_AXIS_Z,
		ROTATION_AXIS_ALL,
		ROTATION_AXIS_CUSTOM,
	};
	static String get_hint_rotation_axis() { return "X,Y,Z,All,Custom"; }

protected:
	bool active = true;
	real_t influence = 1.0;

	// Cache them for the performance reason since finding node with EntityPath is slow.
	ObjectID skeleton_id;

	void _update_skeleton();
	void _update_skeleton_path();
	void _force_update_skeleton_skin();

	virtual void _skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new);
	virtual void _validate_bone_names();
	ORBLIT_VIRTUAL2(_skeleton_changed, Skeleton3D *, Skeleton3D *);
	ORBLIT_VIRTUAL0(_validate_bone_names);

	void _notification(int in_what);
	static void register_members();

	virtual void _set_active(bool in_active);

	virtual void _process_modification(double in_delta_arg);
	// TODO: In Orblit 5, should obsolete old ORBLIT_VIRTUAL0(_process_modification); and replace it with _process_modification_with_delta as ORBLIT_VIRTUAL1(_process_modification, double).
	ORBLIT_VIRTUAL1(_process_modification_with_delta, double);

	bool should_check_node_path();

public:
	virtual PackedStringArray get_configuration_warnings() const override;
	virtual bool has_process() const { return false; } // Return true if modifier needs to modify bone pose without external animation such as physics, jiggle and etc.

	void set_active(bool in_active);
	bool is_active() const;

	void set_influence(real_t in_influence);
	real_t get_influence() const;

	Skeleton3D *get_skeleton() const;

	void process_modification(double in_delta_arg);

	// Utility APIs.
	static Vector3 get_vector_from_bone_axis(BoneAxis in_axis);
	static Vector3 get_vector_from_axis(Vector3::Axis in_axis);
	static Vector3::Axis get_axis_from_bone_axis(BoneAxis in_axis);

	// 3D math.
	static Vector3 limit_length(const Vector3 &in_origin, const Vector3 &in_destination, float in_length_arg);
	static Quaternion get_local_pose_rotation(Skeleton3D *in_skeleton, int in_bone, const Quaternion &in_global_pose_rotation);
	static Quaternion get_from_to_rotation(const Vector3 &in_from, const Vector3 &in_to, const Quaternion &in_prev_rot);
	static Quaternion get_from_to_rotation_by_axis(const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_axis);
	static Quaternion get_swing(const Quaternion &in_rotation, const Vector3 &in_axis);
	static Vector3 snap_vector_to_plane(const Vector3 &in_plane_normal, const Vector3 &in_vector);
	static double symmetrize_angle(double in_angle);
	static double get_roll_angle(const Quaternion &in_rotation, const Vector3 &in_roll_axis);
	static Vector3 get_projected_normal(const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_point);

#ifdef TOOLS_ENABLED
	virtual bool is_processed_on_saving() const { return false; }
#endif

	SkeletonModifier3D();
};

DECLARE_VARIANT_ENUM(SkeletonModifier3D::BoneAxis);
DECLARE_VARIANT_ENUM(SkeletonModifier3D::BoneDirection);
DECLARE_VARIANT_ENUM(SkeletonModifier3D::SecondaryDirection);
DECLARE_VARIANT_ENUM(SkeletonModifier3D::RotationAxis);
