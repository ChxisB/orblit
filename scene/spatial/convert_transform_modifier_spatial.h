/**************************************************************************/
/*  convert_transform_modifier_spatial.h                                       */

#pragma once

#include "scene/spatial/bone_constraint_spatial.h"

class ConvertTransformModifier3D : public BoneConstraint3D {
	ORBLIT_CLASS(ConvertTransformModifier3D, BoneConstraint3D);

public:
	enum TransformMode {
		TRANSFORM_MODE_POSITION,
		TRANSFORM_MODE_ROTATION,
		TRANSFORM_MODE_SCALE,
	};

	struct ConvertTransform3DSetting : public BoneConstraint3DSetting {
		TransformMode apply_transform_mode = TRANSFORM_MODE_POSITION;
		Vector3::Axis apply_axis = Vector3::AXIS_X;
		float apply_range_min = 0.0;
		float apply_range_max = 0.0;

		TransformMode reference_transform_mode = TRANSFORM_MODE_POSITION;
		Vector3::Axis reference_axis = Vector3::AXIS_X;
		float reference_range_min = 0.0;
		float reference_range_max = 0.0;

		bool global = false;
		bool relative = true;
		bool additive = false;

		bool is_global() {
			if (reference_type == REFERENCE_TYPE_NODE) {
				return false;
			}
			return global;
		}

		bool is_relative() {
			if (reference_type == REFERENCE_TYPE_NODE) {
				return false;
			}
			return relative;
		}
	};

protected:
	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_dynamic_prop(PropertyInfo &in_property) const;

	static void register_members();

	virtual void _process_constraint_by_bone(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, int in_reference_bone, float in_amount) override;
	virtual void _process_constraint_by_node(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, const EntityPath &in_reference_node, float in_amount) override;
	virtual void _process_convert(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, const Transform3D &in_destination, float in_amount);
	virtual void _validate_setting(int in_index) override;

public:
	void set_apply_transform_mode(int in_index, TransformMode in_transform_mode);
	TransformMode get_apply_transform_mode(int in_index) const;
	void set_apply_axis(int in_index, Vector3::Axis in_axis);
	Vector3::Axis get_apply_axis(int in_index) const;
	void set_apply_range_min(int in_index, float in_range_min);
	float get_apply_range_min(int in_index) const;
	void set_apply_range_max(int in_index, float in_range_max);
	float get_apply_range_max(int in_index) const;

	void set_reference_transform_mode(int in_index, TransformMode in_transform_mode);
	TransformMode get_reference_transform_mode(int in_index) const;
	void set_reference_axis(int in_index, Vector3::Axis in_axis);
	Vector3::Axis get_reference_axis(int in_index) const;
	void set_reference_range_min(int in_index, float in_range_min);
	float get_reference_range_min(int in_index) const;
	void set_reference_range_max(int in_index, float in_range_max);
	float get_reference_range_max(int in_index) const;

	void set_global(int in_index, bool in_enabled);
	bool is_global(int in_index) const;

	void set_relative(int in_index, bool in_enabled);
	bool is_relative(int in_index) const;

	void set_additive(int in_index, bool in_enabled);
	bool is_additive(int in_index) const;

	~ConvertTransformModifier3D();
};

DECLARE_VARIANT_ENUM(ConvertTransformModifier3D::TransformMode);
