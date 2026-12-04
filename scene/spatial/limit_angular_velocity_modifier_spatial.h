/**************************************************************************/
/*  limit_angular_velocity_modifier_spatial.h                                  */

#pragma once

#include "scene/spatial/skeleton_modifier_spatial.h"

class LimitAngularVelocityModifier3D : public SkeletonModifier3D {
	ORBLIT_CLASS(LimitAngularVelocityModifier3D, SkeletonModifier3D);

public:
	struct BoneJoint {
		StringName name;
		int bone = -1;
	};

	struct Chain {
		BoneJoint root_bone;
		BoneJoint end_bone;
	};

	typedef Pair<int, Quaternion> BoneRot;

private:
	bool exclude = false;
	double max_angular_velocity = Math::TAU;

	LocalVector<Chain> chains;
	LocalVector<BoneJoint> joints;
	LocalVector<BoneRot> bones;

	bool joints_dirty = false;
	bool init_needed = true;

protected:
	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_property(PropertyInfo &in_property) const;

	static void register_members();

	void _notification(int in_what);

	virtual void _set_active(bool in_active) override;
	virtual void _skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new) override;

	virtual void _validate_bone_names() override;

	void _make_joints_dirty();
	void _update_joints();
	bool _is_joint_contained(int in_bone);

	// For editor.
	int _get_joint_count() const;

	virtual void _process_modification(double in_delta_arg) override;

public:
	void set_root_bone_name(int in_index, const String &in_bone_name);
	String get_root_bone_name(int in_index) const;
	void set_root_bone(int in_index, int in_bone);
	int get_root_bone(int in_index) const;

	void set_end_bone_name(int in_index, const String &in_bone_name);
	String get_end_bone_name(int in_index) const;
	void set_end_bone(int in_index, int in_bone);
	int get_end_bone(int in_index) const;

	String get_joint_bone_name(int in_index) const;
	int get_joint_bone(int in_index) const;

	void set_chain_count(int in_count);
	int get_chain_count() const;
	void clear_chains();

	void set_max_angular_velocity(double in_angular_velocity);
	double get_max_angular_velocity() const;

	void set_exclude(bool in_exclude);
	bool is_exclude() const;

	void reset();

	~LimitAngularVelocityModifier3D();
};
