/**************************************************************************/
/*  bone_constraint_spatial.h                                                  */

#pragma once

#include "scene/spatial/skeleton_modifier_spatial.h"

class BoneConstraint3D : public SkeletonModifier3D {
	ORBLIT_CLASS(BoneConstraint3D, SkeletonModifier3D);

public:
	enum ReferenceType {
		REFERENCE_TYPE_BONE,
		REFERENCE_TYPE_NODE,
	};

	struct BoneConstraint3DSetting {
		float amount = 1.0;

		String apply_bone_name;
		int apply_bone = -1;

		ReferenceType reference_type = REFERENCE_TYPE_BONE;

		String reference_bone_name;
		int reference_bone = -1;

		EntityPath reference_node;
	};

protected:
	LocalVector<BoneConstraint3DSetting *> settings;

	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);

	// Define get_property_list() instead of _get_property_list()
	// to merge child class properties into parent class array inspector.
	void get_property_list(List<PropertyInfo> *in_list_arg) const; // Will be called by child classes.
	void _validate_dynamic_prop(PropertyInfo &in_property) const;

	virtual void _validate_bone_names() override;
	static void register_members();

	virtual void _process_modification(double in_delta_arg) override;

	virtual void _process_constraint_by_bone(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, int in_reference_bone, float in_amount);
	virtual void _process_constraint_by_node(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, const EntityPath &in_reference_node, float in_amount);
	virtual void _validate_setting(int in_index);

public:
	void set_amount(int in_index, float in_amount);
	float get_amount(int in_index) const;

	void set_apply_bone_name(int in_index, const String &in_bone_name);
	String get_apply_bone_name(int in_index) const;
	void set_apply_bone(int in_index, int in_bone);
	int get_apply_bone(int in_index) const;

	void set_reference_type(int in_index, ReferenceType in_type_arg);
	ReferenceType get_reference_type(int in_index) const;

	void set_reference_bone_name(int in_index, const String &in_bone_name);
	String get_reference_bone_name(int in_index) const;
	void set_reference_bone(int in_index, int in_bone);
	int get_reference_bone(int in_index) const;

	void set_reference_node(int in_index, const EntityPath &in_node_arg);
	EntityPath get_reference_node(int in_index) const;

	void set_setting_count(int in_count);
	int get_setting_count() const;

	void clear_settings();

	~BoneConstraint3D();
};

DECLARE_VARIANT_ENUM(BoneConstraint3D::ReferenceType);
