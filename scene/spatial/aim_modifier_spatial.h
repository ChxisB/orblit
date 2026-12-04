/**************************************************************************/
/*  aim_modifier_spatial.h                                                     */

#pragma once

#include "scene/spatial/bone_constraint_spatial.h"

class AimModifier3D : public BoneConstraint3D {
	ORBLIT_CLASS(AimModifier3D, BoneConstraint3D);

public:
	struct AimModifier3DSetting : public BoneConstraint3DSetting {
		BoneAxis forward_axis = BONE_AXIS_PLUS_Y;
		bool use_euler = false;
		Vector3::Axis primary_rotation_axis = Vector3::AXIS_X;
		bool use_secondary_rotation = true;
		bool relative = true;
	};

protected:
	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	virtual PackedStringArray get_configuration_warnings() const override;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	static void register_members();

	virtual void _process_constraint_by_bone(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, int in_reference_bone, float in_amount) override;
	virtual void _process_constraint_by_node(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, const EntityPath &in_reference_node, float in_amount) override;
	virtual void _process_aim(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, Vector3 in_target, float in_amount);
	virtual void _validate_setting(int in_index) override;

public:
	void set_forward_axis(int in_index, BoneAxis in_axis);
	BoneAxis get_forward_axis(int in_index) const;
	void set_use_euler(int in_index, bool in_enabled);
	bool is_using_euler(int in_index) const;
	void set_primary_rotation_axis(int in_index, Vector3::Axis in_axis);
	Vector3::Axis get_primary_rotation_axis(int in_index) const;
	void set_use_secondary_rotation(int in_index, bool in_enabled);
	bool is_using_secondary_rotation(int in_index) const;
	void set_relative(int in_index, bool in_enabled);
	bool is_relative(int in_index) const;

	~AimModifier3D();
};
