/**************************************************************************/
/*  bone_twist_disperser_spatial.h                                             */

#pragma once

#include "scene/resources/curve.h"
#include "scene/spatial/skeleton_modifier_spatial.h"

class BoneTwistDisperser3D : public SkeletonModifier3D {
	ORBLIT_CLASS(BoneTwistDisperser3D, SkeletonModifier3D);

	bool mutable_bone_axes = true;

public:
	enum DisperseMode {
		DISPERSE_MODE_EVEN,
		DISPERSE_MODE_WEIGHTED,
		DISPERSE_MODE_CUSTOM,
	};

	struct BoneJoint {
		StringName name;
		int bone = -1;
	};

	struct DisperseJointSetting {
		BoneJoint joint;
		double custom_amount = 1.0;
		// For processing.
		double amount = 1.0;
		Vector3 axis;
	};

	struct BoneTwistDisperser3DSetting {
		bool joints_dirty = false;

		DisperseMode disperse_mode = DISPERSE_MODE_EVEN;
		bool twist_from_rest = true;
		Quaternion twist_from;

		BoneJoint root_bone;
		BoneJoint end_bone;
		LocalVector<DisperseJointSetting> joints;

		bool extend_end_bone = false;
		BoneDirection end_bone_direction = BONE_DIRECTION_FROM_PARENT;

		float weight_position = 0.5;
		Ref<Curve> damping_curve;

		BoneJoint reference_bone; // To cache.

		~BoneTwistDisperser3DSetting() {
			joints.clear();
			damping_curve.unref();
		}
	};

protected:
	LocalVector<BoneTwistDisperser3DSetting *> settings;

	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_dynamic_prop(PropertyInfo &in_property) const;

	void _notification(int in_what);
	static void register_members();

	virtual void _set_active(bool in_active) override;
	virtual void _skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new) override;
	virtual void _validate_bone_names() override;

	void _make_all_joints_dirty();

	void _make_joints_dirty(int in_index);
	void _update_joints(int in_index);
	void _set_joint_bone(int in_index, int in_joint, int in_bone);

	void _update_reference_bone(int in_index);
	void _update_curve(int in_index);

	virtual void _process_modification(double in_delta_arg) override;

public:
	void set_mutable_bone_axes(bool in_enabled);
	bool are_bone_axes_mutable() const;

	int get_setting_count() const;
	void set_setting_count(int in_count);
	void clear_settings();

	// Setting.
	void set_root_bone_name(int in_index, const String &in_bone_name);
	String get_root_bone_name(int in_index) const;
	void set_root_bone(int in_index, int in_bone);
	int get_root_bone(int in_index) const;

	void set_end_bone_name(int in_index, const String &in_bone_name);
	String get_end_bone_name(int in_index) const;
	void set_end_bone(int in_index, int in_bone);
	int get_end_bone(int in_index) const;

	void set_extend_end_bone(int in_index, bool in_enabled);
	bool is_end_bone_extended(int in_index) const;
	void set_end_bone_direction(int in_index, BoneDirection in_bone_direction);
	BoneDirection get_end_bone_direction(int in_index) const;

	void set_twist_from_rest(int in_index, bool in_enabled);
	bool is_twist_from_rest(int in_index) const;
	void set_twist_from(int in_index, const Quaternion &in_from);
	Quaternion get_twist_from(int in_index) const;

	String get_reference_bone_name(int in_index) const;
	int get_reference_bone(int in_index) const;

	void set_disperse_mode(int in_index, DisperseMode in_disperse_mode);
	DisperseMode get_disperse_mode(int in_index) const;
	void set_weight_position(int in_index, float in_position);
	float get_weight_position(int in_index) const;
	void set_damping_curve(int in_index, const Ref<Curve> &in_damping_curve);
	Ref<Curve> get_damping_curve(int in_index) const;

	// Individual joints.
	String get_joint_bone_name(int in_index, int in_joint) const;
	int get_joint_bone(int in_index, int in_joint) const;

	void set_joint_twist_amount(int in_index, int in_joint, float in_amount);
	float get_joint_twist_amount(int in_index, int in_joint) const;

	void set_joint_count(int in_index, int in_count);
	int get_joint_count(int in_index) const;

	~BoneTwistDisperser3D();
};

DECLARE_VARIANT_ENUM(BoneTwistDisperser3D::DisperseMode);
