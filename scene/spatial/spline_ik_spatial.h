/**************************************************************************/
/*  spline_ik_spatial.h                                                        */

#pragma once

#include "scene/spatial/chain_ik_spatial.h"

class Curve3D;

class SplineIK3D : public ChainIK3D {
	ORBLIT_CLASS(SplineIK3D, ChainIK3D);

public:
	struct SplineIK3DSetting : public ChainIK3DSetting {
		EntityPath path_3d;
		bool tilt_enabled = true;
		int tilt_fade_in = 1;
		int tilt_fade_out = 1;

		LocalVector<double> chain_length_accum;
		LocalVector<double> twists;

		// Find the nearest point.
		int32_t find_nearest_point(const Vector3 &in_origin, double in_length_sq, const PackedVector3Array &in_points_arg, bool in_is_path_closed, uint32_t in_first, double *out_ret) {
			RETURN_VALUE_IF(in_first >= in_points_arg.size(), in_points_arg.size() - 1);
			uint32_t i = in_first;
			if (in_is_path_closed) {
				while (true) {
					if (in_origin.distance_squared_to(in_points_arg[i]) >= in_length_sq) {
						break;
					}
					i++;
					i = Math::posmod(i, in_points_arg.size());
					if (i == in_first) {
						i = in_points_arg.size();
						break; // Can't found, use last.
					}
				}
			} else {
				while (i < in_points_arg.size()) {
					if (in_origin.distance_squared_to(in_points_arg[i]) >= in_length_sq) {
						break;
					}
					i++;
				}
			}
			if (i == 0) {
				*out_ret = 0.0;
				return in_first;
			} else if (i >= in_points_arg.size()) {
				*out_ret = 1.0;
				return i;
			}
			*out_ret = Math::inverse_lerp((double)in_origin.distance_squared_to(in_points_arg[i - 1]), (double)in_origin.distance_squared_to(in_points_arg[i]), in_length_sq);
			return i - 1;
		}

		// Make rotation as bone pose from chain coordinates.
		void cache_current_joint_rotations(Skeleton3D *in_skeleton, bool in_use_tilt = false) {
			Transform3D parent_gpose_tr;
			int parent = in_skeleton->get_bone_parent(root_bone.bone);
			if (parent >= 0) {
				parent_gpose_tr = in_skeleton->get_bone_global_pose(parent);
			}
			Quaternion parent_gpose = parent_gpose_tr.basis.get_rotation_quaternion();

			if (in_use_tilt) {
				double parent_twist = 0.0;
				for (uint32_t i = 0; i < joints.size(); i++) {
					int HEAD = i;
					IKModifier3DSolverInfo *solver_info = solver_info_list[HEAD];
					if (!solver_info) {
						continue;
					}
					solver_info->current_lrest = in_skeleton->get_bone_pose(joints[HEAD].bone).basis.get_rotation_quaternion();
					solver_info->current_grest = parent_gpose * solver_info->current_lrest;
					solver_info->current_grest.normalize();
					Vector3 from = solver_info->forward_vector;
					Vector3 to = solver_info->current_grest.xform_inv(solver_info->current_vector).normalized();

					Basis b = get_swing(Quaternion(from, to), from);
					b.rotate_local(from, twists[HEAD] - parent_twist);
					parent_twist = twists[HEAD];
					solver_info->current_lpose = solver_info->current_lrest * b.get_rotation_quaternion();

					solver_info->current_gpose = parent_gpose * solver_info->current_lpose;
					solver_info->current_gpose.normalize();
					parent_gpose = solver_info->current_gpose;
				}
			} else {
				for (uint32_t i = 0; i < joints.size(); i++) {
					int HEAD = i;
					IKModifier3DSolverInfo *solver_info = solver_info_list[HEAD];
					if (!solver_info) {
						continue;
					}
					solver_info->current_lrest = in_skeleton->get_bone_pose(joints[HEAD].bone).basis.get_rotation_quaternion();
					solver_info->current_grest = parent_gpose * solver_info->current_lrest;
					solver_info->current_grest.normalize();
					Vector3 from = solver_info->forward_vector;
					Vector3 to = solver_info->current_grest.xform_inv(solver_info->current_vector).normalized();

					solver_info->current_lpose = solver_info->current_lrest * get_swing(Quaternion(from, to), from);

					solver_info->current_gpose = parent_gpose * solver_info->current_lpose;
					solver_info->current_gpose.normalize();
					parent_gpose = solver_info->current_gpose;
				}
			}

			// To update positions in preprocess of _process_joints().
			cache_current_vectors(in_skeleton);
		}
	};

protected:
	LocalVector<SplineIK3DSetting *> sp_settings; // For caching.

	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_dynamic_prop(PropertyInfo &in_property) const;

	static void register_members();

	virtual void _init_joints(Skeleton3D *in_skeleton, int in_index) override;
	virtual void _make_simulation_dirty(int in_index) override;
	virtual void _update_bone_axis(Skeleton3D *in_skeleton, int in_index) override;

	virtual void _process_ik(Skeleton3D *in_skeleton, double in_delta_arg) override;
	void _process_joints(double in_delta_arg, Skeleton3D *in_skeleton, SplineIK3DSetting *in_setting, Ref<Curve3D> in_curve, const Transform3D &in_curve_space);

	virtual void _set_joint_count(int in_index, int in_count) override;

public:
	virtual PackedStringArray get_configuration_warnings() const override;
	virtual void set_setting_count(int in_count) override {
		_set_setting_count<SplineIK3DSetting>(in_count);
		sp_settings = _cast_settings<SplineIK3DSetting>();
		chain_settings = _cast_settings<ChainIK3DSetting>(); // Don't forget to sync super class settings.
	}
	virtual void clear_settings() override {
		_set_setting_count<SplineIK3DSetting>(0);
		sp_settings.clear();
		chain_settings.clear(); // Don't forget to sync super class settings.
	}

	// Setting.
	void set_path_3d(int in_index, const EntityPath &in_path_3d);
	EntityPath get_path_3d(int in_index) const;
	void set_tilt_enabled(int in_index, bool in_enabled);
	bool is_tilt_enabled(int in_index) const;
	void set_tilt_fade_in(int in_index, int in_size_arg);
	int get_tilt_fade_in(int in_index) const;
	void set_tilt_fade_out(int in_index, int in_size_arg);
	int get_tilt_fade_out(int in_index) const;

	// Helper.
	double get_bezier_arc_length();

#ifdef TOOLS_ENABLED
	virtual Vector3 get_bone_vector(int in_index, int in_joint) const override;
#endif // TOOLS_ENABLED

	~SplineIK3D();
};
