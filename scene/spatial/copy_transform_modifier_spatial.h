/**************************************************************************/
/*  copy_transform_modifier_spatial.h                                          */

#pragma once

#include "scene/spatial/bone_constraint_spatial.h"

class CopyTransformModifier3D : public BoneConstraint3D {
	ORBLIT_CLASS(CopyTransformModifier3D, BoneConstraint3D);

public:
	enum TransformFlag {
		TRANSFORM_FLAG_POSITION = 1,
		TRANSFORM_FLAG_ROTATION = 2,
		TRANSFORM_FLAG_SCALE = 4,
		TRANSFORM_FLAG_ALL = TRANSFORM_FLAG_POSITION | TRANSFORM_FLAG_ROTATION | TRANSFORM_FLAG_SCALE,
	};

	enum AxisFlag {
		AXIS_FLAG_X = 1,
		AXIS_FLAG_Y = 2,
		AXIS_FLAG_Z = 4,
		AXIS_FLAG_ALL = AXIS_FLAG_X | AXIS_FLAG_Y | AXIS_FLAG_Z,
	};

	struct CopyTransform3DSetting : public BoneConstraint3DSetting {
		BitField<TransformFlag> copy_flags = TRANSFORM_FLAG_ALL;
		BitField<AxisFlag> axis_flags = AXIS_FLAG_ALL;
		BitField<AxisFlag> invert_flags = 0;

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
	virtual void _process_copy(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, const Transform3D &in_destination, float in_amount);
	virtual void _validate_setting(int in_index) override;

public:
	void set_copy_flags(int in_index, BitField<TransformFlag> in_copy_flags);
	BitField<TransformFlag> get_copy_flags(int in_index) const;

	void set_copy_position(int in_index, bool in_enabled);
	bool is_position_copying(int in_index) const;
	void set_copy_rotation(int in_index, bool in_enabled);
	bool is_rotation_copying(int in_index) const;
	void set_copy_scale(int in_index, bool in_enabled);
	bool is_scale_copying(int in_index) const;

	void set_axis_flags(int in_index, BitField<AxisFlag> in_axis_flags);
	BitField<AxisFlag> get_axis_flags(int in_index) const;

	void set_axis_x_enabled(int in_index, bool in_enabled);
	bool is_axis_x_enabled(int in_index) const;
	void set_axis_y_enabled(int in_index, bool in_enabled);
	bool is_axis_y_enabled(int in_index) const;
	void set_axis_z_enabled(int in_index, bool in_enabled);
	bool is_axis_z_enabled(int in_index) const;

	void set_invert_flags(int in_index, BitField<AxisFlag> in_axis_flags);
	BitField<AxisFlag> get_invert_flags(int in_index) const;

	void set_axis_x_inverted(int in_index, bool in_enabled);
	bool is_axis_x_inverted(int in_index) const;
	void set_axis_y_inverted(int in_index, bool in_enabled);
	bool is_axis_y_inverted(int in_index) const;
	void set_axis_z_inverted(int in_index, bool in_enabled);
	bool is_axis_z_inverted(int in_index) const;

	void set_global(int in_index, bool in_enabled);
	bool is_global(int in_index) const;

	void set_relative(int in_index, bool in_enabled);
	bool is_relative(int in_index) const;

	void set_additive(int in_index, bool in_enabled);
	bool is_additive(int in_index) const;

	~CopyTransformModifier3D();
};

DECLARE_VARIANT_BITFIELD(CopyTransformModifier3D::TransformFlag);
DECLARE_VARIANT_BITFIELD(CopyTransformModifier3D::AxisFlag);
