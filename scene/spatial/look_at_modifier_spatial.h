/**************************************************************************/
/*  look_at_modifier_spatial.h                                                 */

#pragma once

#include "scene/animation/tween.h"
#include "scene/spatial/skeleton_modifier_spatial.h"

class LookAtModifier3D : public SkeletonModifier3D {
	ORBLIT_CLASS(LookAtModifier3D, SkeletonModifier3D);

public:
	enum OriginFrom {
		ORIGIN_FROM_SELF,
		ORIGIN_FROM_SPECIFIC_BONE,
		ORIGIN_FROM_EXTERNAL_NODE,
	};

private:
	String bone_name;
	int bone = -1;

	Vector3 forward_vector;
	Vector3 forward_vector_nrm;
	BoneAxis forward_axis = BONE_AXIS_PLUS_Z;
	Vector3::Axis primary_rotation_axis = Vector3::AXIS_Y;
	Vector3::Axis secondary_rotation_axis = Vector3::AXIS_X;
	bool use_secondary_rotation = true;
	bool relative = false;

	OriginFrom origin_from = ORIGIN_FROM_SELF;
	String origin_bone_name;
	int origin_bone = -1;
	EntityPath origin_external_node;

	Vector3 origin_offset;
	float origin_safe_margin = 0.1;

	EntityPath target_node;

	float duration = 0;
	Tween::TransitionType transition_type = Tween::TRANS_LINEAR;
	Tween::EaseType ease_type = Tween::EASE_IN;

	bool use_angle_limitation = false;
	bool symmetry_limitation = true;
	bool use_rest_for_limitation = false;

	float primary_limit_angle = Math::TAU;
	float primary_damp_threshold = 1.0f;
	float primary_positive_limit_angle = Math::PI;
	float primary_positive_damp_threshold = 1.0f;
	float primary_negative_limit_angle = Math::PI;
	float primary_negative_damp_threshold = 1.0f;

	float secondary_limit_angle = Math::TAU;
	float secondary_damp_threshold = 1.0f;
	float secondary_positive_limit_angle = Math::PI;
	float secondary_positive_damp_threshold = 1.0f;
	float secondary_negative_limit_angle = Math::PI;
	float secondary_negative_damp_threshold = 1.0f;

	bool is_within_limitations = false;

	// For time-based interpolation.
	Quaternion from_q;
	Quaternion prev_q;
	Quaternion from_twist;
	Quaternion prev_twist;

	float remaining = 0;
	float time_step = 1.0;

	float remap_damped(float in_from, float in_to, float in_damp_threshold, float in_value) const;
	double get_bspline_y(const Vector2 &in_from, const Vector2 &in_control, const Vector2 &in_to, double in_x_arg) const;
	bool is_intersecting_axis(const Vector3 &in_prev, const Vector3 &in_current, Vector3::Axis in_flipping_axis, Vector3::Axis in_check_axis, bool in_check_plane = false) const;

	Transform3D look_at_with_axes(const Transform3D &in_rest);
	void init_transition();

protected:
	virtual PackedStringArray get_configuration_warnings() const override;
	void _validate_property(PropertyInfo &in_property) const;

	virtual void _validate_bone_names() override;

	static void register_members();

	virtual void _process_modification(double in_delta_arg) override;

public:
	void set_bone_name(const String &in_bone_name);
	String get_bone_name() const;
	void set_bone(int in_bone);
	int get_bone() const;

	void set_forward_axis(BoneAxis in_axis);
	BoneAxis get_forward_axis() const;
	void set_primary_rotation_axis(Vector3::Axis in_axis);
	Vector3::Axis get_primary_rotation_axis() const;
	void set_use_secondary_rotation(bool in_enabled);
	bool is_using_secondary_rotation() const;
	void set_relative(bool in_enabled);
	bool is_relative() const;

	void set_origin_from(OriginFrom in_origin_from);
	OriginFrom get_origin_from() const;
	void set_origin_bone_name(const String &in_bone_name);
	String get_origin_bone_name() const;
	void set_origin_bone(int in_bone);
	int get_origin_bone() const;
	void set_origin_external_node(const EntityPath &in_external_node);
	EntityPath get_origin_external_node() const;

	void set_origin_offset(const Vector3 &in_offset_arg);
	Vector3 get_origin_offset() const;
	void set_origin_safe_margin(float in_margin);
	float get_origin_safe_margin() const;

	void set_target_node(const EntityPath &in_target_node);
	EntityPath get_target_node() const;

	void set_duration(float in_duration);
	float get_duration() const;
	void set_transition_type(Tween::TransitionType in_transition_type);
	Tween::TransitionType get_transition_type() const;
	void set_ease_type(Tween::EaseType in_ease_type);
	Tween::EaseType get_ease_type() const;

	void set_use_angle_limitation(bool in_enabled);
	bool is_using_angle_limitation() const;
	void set_symmetry_limitation(bool in_enabled);
	bool is_limitation_symmetry() const;
	void set_use_rest_for_limitation(bool in_enabled);
	bool is_using_rest_for_limitation() const;

	void set_primary_limit_angle(float in_angle);
	float get_primary_limit_angle() const;
	void set_primary_damp_threshold(float in_power);
	float get_primary_damp_threshold() const;

	void set_primary_positive_limit_angle(float in_angle);
	float get_primary_positive_limit_angle() const;
	void set_primary_positive_damp_threshold(float in_power);
	float get_primary_positive_damp_threshold() const;
	void set_primary_negative_limit_angle(float in_angle);
	float get_primary_negative_limit_angle() const;
	void set_primary_negative_damp_threshold(float in_power);
	float get_primary_negative_damp_threshold() const;

	void set_secondary_limit_angle(float in_angle);
	float get_secondary_limit_angle() const;
	void set_secondary_damp_threshold(float in_power);
	float get_secondary_damp_threshold() const;

	void set_secondary_positive_limit_angle(float in_angle);
	float get_secondary_positive_limit_angle() const;
	void set_secondary_positive_damp_threshold(float in_power);
	float get_secondary_positive_damp_threshold() const;
	void set_secondary_negative_limit_angle(float in_angle);
	float get_secondary_negative_limit_angle() const;
	void set_secondary_negative_damp_threshold(float in_power);
	float get_secondary_negative_damp_threshold() const;

	float get_interpolation_remaining() const;
	bool is_interpolating() const;
	bool is_target_within_limitation() const;

	static Vector3::Axis get_secondary_rotation_axis(BoneAxis in_forward_axis, Vector3::Axis in_primary_rotation_axis);
	static Vector3 get_basis_vector_from_bone_axis(const Basis &in_basis, BoneAxis in_axis);
	static Vector2 get_projection_vector(const Vector3 &in_vector, Vector3::Axis in_axis);
};

DECLARE_VARIANT_ENUM(LookAtModifier3D::OriginFrom);
