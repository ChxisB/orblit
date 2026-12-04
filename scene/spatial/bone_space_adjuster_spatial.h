/**************************************************************************/
/*  bone_space_adjuster_spatial.h                                              */

#pragma once

#include "scene/spatial/skeleton_modifier_spatial.h"

class BoneSpaceAdjuster3D : public SkeletonModifier3D {
	ORBLIT_CLASS(BoneSpaceAdjuster3D, SkeletonModifier3D);

	const Vector3 INITIAL_SCALE = Vector3(1, 1, 1);
	bool use_bone_skin_scale_for_all_bones = true;

public:
	struct BoneSpaceAdjuster3DSetting {
		StringName bone_name;
		int bone = -1;
		bool use_bone_skin_scale = true;
		Vector3 scale = Vector3(1, 1, 1);
	};

protected:
	LocalVector<BoneSpaceAdjuster3DSetting> settings;

	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_property(PropertyInfo &in_property) const;
	void _validate_dynamic_prop(PropertyInfo &in_property) const;

	static void register_members();

	virtual void _process_modification(double in_delta_arg) override;

public:
	int get_setting_size();
	void set_setting_size(int in_size_arg);
	void clear_settings();

	void set_bone_name(int in_index, const StringName &in_bone_name);
	StringName get_bone_name(int in_index) const;
	void set_bone(int in_index, int in_bone);
	int get_bone(int in_index) const;
	void set_use_bone_skin_scale(int in_index, bool in_enabled);
	bool is_using_bone_skin_scale(int in_index) const;
	void set_bone_scale(int in_index, const Vector3 &in_scale);
	Vector3 get_bone_scale(int in_index) const;

	void set_use_bone_skin_scale_for_all_bones(bool in_enabled);
	bool are_all_bones_using_bone_skin_scale() const;
};
