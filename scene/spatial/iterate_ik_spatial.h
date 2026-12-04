/**************************************************************************/
/*  iterate_ik_spatial.h                                                       */

#pragma once

#include "scene/resources/spatial/joint_limitation_spatial.h"
#include "scene/spatial/chain_ik_spatial.h"

class IterateIK3D : public ChainIK3D {
	ORBLIT_CLASS(IterateIK3D, ChainIK3D);

public:
	struct IterateIK3DJointSetting {
		// To limit rotation.
		RotationAxis rotation_axis = ROTATION_AXIS_ALL;
		Vector3 rotation_axis_vector = Vector3(1, 0, 0);
		Ref<JointLimitation3D> limitation;
		SecondaryDirection limitation_right_axis = SECONDARY_DIRECTION_NONE;
		Vector3 limitation_right_axis_vector = Vector3(1, 0, 0);
		Quaternion limitation_rotation_offset;
		Quaternion limitation_offset_delta;
		bool use_rest_for_limitation = false;

		// Rotation axis.
		Vector3 get_rotation_axis_vector() const {
			Vector3 ret;
			switch (rotation_axis) {
				case ROTATION_AXIS_X:
					ret = Vector3(1, 0, 0);
					break;
				case ROTATION_AXIS_Y:
					ret = Vector3(0, 1, 0);
					break;
				case ROTATION_AXIS_Z:
					ret = Vector3(0, 0, 1);
					break;
				case ROTATION_AXIS_ALL:
					ret = Vector3(0, 0, 0);
					break;
				case ROTATION_AXIS_CUSTOM:
					ret = rotation_axis_vector;
					break;
			}
			return ret;
		}

		Vector3 get_limitation_right_axis_vector() const {
			Vector3 ret;
			switch (limitation_right_axis) {
				case SECONDARY_DIRECTION_NONE:
					ret = Vector3(0, 0, 0);
					break;
				case SECONDARY_DIRECTION_PLUS_X:
					ret = Vector3(1, 0, 0);
					break;
				case SECONDARY_DIRECTION_MINUS_X:
					ret = Vector3(-1, 0, 0);
					break;
				case SECONDARY_DIRECTION_PLUS_Y:
					ret = Vector3(0, 1, 0);
					break;
				case SECONDARY_DIRECTION_MINUS_Y:
					ret = Vector3(0, -1, 0);
					break;
				case SECONDARY_DIRECTION_PLUS_Z:
					ret = Vector3(0, 0, 1);
					break;
				case SECONDARY_DIRECTION_MINUS_Z:
					ret = Vector3(0, 0, -1);
					break;
				case SECONDARY_DIRECTION_CUSTOM:
					ret = limitation_right_axis_vector;
					break;
			}
			return ret;
		}

#ifdef TOOLS_ENABLED
		Quaternion limitation_gizmo_offset;
		Quaternion get_limitation_space(const Vector3 &in_local_forward) const {
			if (limitation.is_null()) {
				return Quaternion();
			}
			return limitation_gizmo_offset * limitation->make_space(in_local_forward, get_limitation_right_axis_vector(), limitation_rotation_offset);
		}
#endif // TOOLS_ENABLED

		// Get rotation around normal vector (normal vector is rotation axis).
		Vector3 get_projected_rotation(const Quaternion &in_offset_arg, const Vector3 &in_vector) const {
			RETURN_VALUE_IF(rotation_axis == ROTATION_AXIS_ALL, in_vector);
			const double ALMOST_ONE = 1.0 - CMP_EPSILON;
			Vector3 axis = get_rotation_axis_vector().normalized();
			// If use_rest_for_limitation is enabled, reference pose is bone_rest instead of the bone_pose immediately before processing IK.
			Quaternion offset = in_offset_arg * limitation_offset_delta;
			Vector3 local_vector = offset.xform_inv(in_vector);
			double length = local_vector.length();
			Vector3 projected = snap_vector_to_plane(axis, local_vector.normalized());
			if (!Math::is_zero_approx(length)) {
				projected = projected.normalized() * length;
			}
			if (Math::abs(local_vector.normalized().dot(axis)) > ALMOST_ONE) {
				return in_vector;
			}
			return offset.xform(projected);
		}

		// Get limited rotation from forward axis in local rest space.
		Vector3 get_limited_rotation(const Quaternion &in_offset_arg, const Vector3 &in_vector, const Vector3 &in_forward) const {
			RETURN_VALUE_IF(limitation.is_null(), in_vector);
			Quaternion offset = in_offset_arg * limitation_offset_delta;
			Vector3 local_vector = offset.xform_inv(in_vector);
			float length = local_vector.length();
			if (Math::is_zero_approx(length)) {
				return in_vector;
			}
			Vector3 limited = limitation->solve(in_forward, get_limitation_right_axis_vector(), limitation_rotation_offset, local_vector.normalized()) * length;
			return offset.xform(limited);
		}

		~IterateIK3DJointSetting() {
			limitation.unref();
		}
	};

	struct IterateIK3DSetting : public ChainIK3DSetting {
		EntityPath target_node;

		LocalVector<IterateIK3DJointSetting *> joint_settings;

		bool simulated = false;

		// Make rotation as bone pose from chain coordinates.
		// in_extra is delta angle limitation.
		void cache_current_joint_rotations(Skeleton3D *in_skeleton, double in_angular_delta_limit = Math::PI) {
			Transform3D parent_gpose_tr;
			int parent = in_skeleton->get_bone_parent(root_bone.bone);
			if (parent >= 0) {
				parent_gpose_tr = in_skeleton->get_bone_global_pose(parent);
			}
			Quaternion parent_gpose = parent_gpose_tr.basis.get_rotation_quaternion();

			for (uint32_t i = 0; i < joints.size(); i++) {
				int HEAD = i;
				IKModifier3DSolverInfo *solver_info = solver_info_list[HEAD];
				if (!solver_info) {
					continue;
				}
				solver_info->current_lrest = in_skeleton->get_bone_pose(joints[HEAD].bone).basis.get_rotation_quaternion();
				solver_info->current_grest = parent_gpose * solver_info->current_lrest;
				solver_info->current_grest.normalize();
				// If the joint's use_rest_for_limitation is true, cancel relative bone_pose from the bone_rest.
				if (joint_settings[HEAD]->use_rest_for_limitation) {
					joint_settings[HEAD]->limitation_offset_delta = (solver_info->current_lrest.inverse() * in_skeleton->get_bone_rest(joints[HEAD].bone).basis.get_rotation_quaternion()).normalized();
				} else {
					joint_settings[HEAD]->limitation_offset_delta = Quaternion();
				}
				Vector3 from = solver_info->forward_vector;
				Vector3 to = solver_info->current_grest.xform_inv(solver_info->current_vector).normalized();
				Quaternion prev = solver_info->current_lpose;
				if (joint_settings[HEAD]->rotation_axis == ROTATION_AXIS_ALL) {
					solver_info->current_lpose = solver_info->current_lrest * get_swing(Quaternion(from, to), from);
				} else if (joint_settings[HEAD]->use_rest_for_limitation) {
					Quaternion pose_from_rest = joint_settings[HEAD]->limitation_offset_delta.inverse();
					Vector3 axis = joint_settings[HEAD]->get_rotation_axis_vector().normalized();
					Vector3 to_rest = snap_vector_to_plane(axis, pose_from_rest.xform(to));
					if (to_rest.is_zero_approx()) {
						to_rest = from;
					} else {
						to_rest.normalize();
					}
					Quaternion twist;
					if (!from.is_zero_approx()) {
						Vector3 forward_nrm = from.normalized();
						twist = Quaternion(forward_nrm, get_roll_angle(pose_from_rest, forward_nrm));
					}
					solver_info->current_lpose = solver_info->current_lrest * joint_settings[HEAD]->limitation_offset_delta * get_from_to_rotation_by_axis(from, to_rest, axis) * twist;
				} else {
					// To stabilize rotation path especially nearely 180deg.
					solver_info->current_lpose = solver_info->current_lrest * get_from_to_rotation_by_axis(from, to, joint_settings[HEAD]->get_rotation_axis_vector().normalized());
				}
				double diff = prev.angle_to(solver_info->current_lpose);
				if (!Math::is_zero_approx(diff)) {
					solver_info->current_lpose = prev.slerp(solver_info->current_lpose, MIN(1.0, in_angular_delta_limit / diff));
				}
				solver_info->current_gpose = parent_gpose * solver_info->current_lpose;
				solver_info->current_gpose.normalize();
				parent_gpose = solver_info->current_gpose;
			}

			// Apply back angular_delta_limit to chain coordinates.
			if (chain.is_empty()) {
				return;
			}
			chain[0] = in_skeleton->get_bone_global_pose(root_bone.bone).origin;
			for (uint32_t i = 0; i < solver_info_list.size(); i++) {
				int HEAD = i;
				int TAIL = i + 1;
				IKModifier3DSolverInfo *solver_info = solver_info_list[HEAD];
				if (!solver_info) {
					continue;
				}
				chain[TAIL] = chain[HEAD] + solver_info->current_gpose.xform(solver_info->forward_vector) * solver_info->length;
			}
			cache_current_vectors(in_skeleton);
		}

		void init_joints(Skeleton3D *in_skeleton, bool in_mutable_bone_axes) {
			chain.clear();
			bool extends_end = extend_end_bone && end_bone_length > 0;
			for (uint32_t i = 0; i < joints.size(); i++) {
				chain.push_back(in_skeleton->get_bone_global_pose(joints[i].bone).origin);
				bool last = i == joints.size() - 1;
				if (last && extends_end) {
					Vector3 axis = IKModifier3D::get_bone_axis(in_skeleton, end_bone.bone, end_bone_direction, in_mutable_bone_axes);
					if (axis.is_zero_approx()) {
						continue;
					}
					if (!solver_info_list[i]) {
						solver_info_list[i] = heap_new(IKModifier3DSolverInfo);
					}
					solver_info_list[i]->forward_vector = snap_vector_to_plane(joint_settings[i]->get_rotation_axis_vector(), axis.normalized());
					solver_info_list[i]->length = end_bone_length;
					chain.push_back(in_skeleton->get_bone_global_pose(joints[i].bone).xform(axis * end_bone_length));
				} else if (!last) {
					Vector3 axis = in_skeleton->get_bone_rest(joints[i + 1].bone).origin;
					if (axis.is_zero_approx()) {
						continue;
					}
					if (!solver_info_list[i]) {
						solver_info_list[i] = heap_new(IKModifier3DSolverInfo);
					}
					solver_info_list[i]->forward_vector = snap_vector_to_plane(joint_settings[i]->get_rotation_axis_vector(), axis.normalized());
					solver_info_list[i]->length = axis.length();
				}
			}
			init_current_joint_rotations(in_skeleton);
		}

		~IterateIK3DSetting() {
			for (uint32_t i = 0; i < joint_settings.size(); i++) {
				if (joint_settings[i]) {
					heap_delete(joint_settings[i]);
					joint_settings[i] = nullptr;
				}
			}
			joint_settings.clear();
		}
	};

protected:
	LocalVector<IterateIK3DSetting *> iterate_settings; // For caching.

	int max_iterations = 4;
	double min_distance = 0.001; // If distance between end joint and target is less than min_distance, finish iteration.
	double min_distance_squared = min_distance * min_distance; // For cache.
	double angular_delta_limit = Math::deg_to_rad(2.0); // If the delta is too large, the results before and after iterating can change significantly, and divergence of calculations can easily occur.

	bool deterministic = false;

	bool _get(const StringName &in_path, Variant &out_ret) const;
	bool _set(const StringName &in_path, const Variant &in_value);
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	void _validate_dynamic_prop(PropertyInfo &in_property) const;

	static void register_members();

	virtual void _validate_axis(Skeleton3D *in_skeleton, int in_index, int in_joint) const override;
	virtual void _init_joints(Skeleton3D *in_skeleton, int in_index) override;
	void _clear_joints(int in_index); // Connect signal with the IterateIK3D node so it shouldn't be included by struct IterateIK3DSetting.

	virtual void _make_simulation_dirty(int in_index) override;
	virtual void _update_bone_axis(Skeleton3D *in_skeleton, int in_index) override;
#ifdef TOOLS_ENABLED
	void _update_limitation_gizmo(Skeleton3D *in_skeleton, int in_index);
#endif // TOOLS_ENABLED

	virtual void _process_ik(Skeleton3D *in_skeleton, double in_delta_arg) override;
	void _process_joints(double in_delta_arg, Skeleton3D *in_skeleton, IterateIK3DSetting *in_setting, const Vector3 &in_target_destination);
	virtual void _solve_iteration(double in_delta_arg, Skeleton3D *in_skeleton, IterateIK3DSetting *in_setting, const Vector3 &in_destination);

	virtual void _set_joint_count(int in_index, int in_count) override;

	void _update_joint_limitation(int in_index, int in_joint);
	void _bind_joint_limitation(int in_index, int in_joint);
	void _unbind_joint_limitation(int in_index, int in_joint);
	void _bind_joint_limitations(int in_index);
	void _unbind_joint_limitations(int in_index);

public:
	virtual PackedStringArray get_configuration_warnings() const override;
	virtual void set_setting_count(int in_count) override {
		_set_setting_count<IterateIK3DSetting>(in_count);
		iterate_settings = _cast_settings<IterateIK3DSetting>();
		chain_settings = _cast_settings<ChainIK3DSetting>(); // Don't forget to sync super class settings.
	}
	virtual void clear_settings() override {
		_set_setting_count<IterateIK3DSetting>(0);
		iterate_settings.clear();
		chain_settings.clear(); // Don't forget to sync super class settings.
	}

	void set_max_iterations(int in_max_iterations);
	int get_max_iterations() const;
	void set_min_distance(double in_min_distance);
	double get_min_distance() const;
	void set_angular_delta_limit(double in_angular_delta_limit);
	double get_angular_delta_limit() const;

	void set_deterministic(bool in_deterministic);
	bool is_deterministic() const;

	// Setting.
	void set_target_node(int in_index, const EntityPath &in_target_node);
	EntityPath get_target_node(int in_index) const;

	// Individual joints.
	void set_joint_rotation_axis(int in_index, int in_joint, RotationAxis in_axis);
	RotationAxis get_joint_rotation_axis(int in_index, int in_joint) const;
	void set_joint_rotation_axis_vector(int in_index, int in_joint, const Vector3 &in_vector);
	Vector3 get_joint_rotation_axis_vector(int in_index, int in_joint) const;
	void set_joint_limitation(int in_index, int in_joint, const Ref<JointLimitation3D> &in_limitation);
	Ref<JointLimitation3D> get_joint_limitation(int in_index, int in_joint) const;
	void set_joint_limitation_right_axis(int in_index, int in_joint, SecondaryDirection in_direction);
	SecondaryDirection get_joint_limitation_right_axis(int in_index, int in_joint) const;
	void set_joint_limitation_right_axis_vector(int in_index, int in_joint, const Vector3 &in_vector);
	Vector3 get_joint_limitation_right_axis_vector(int in_index, int in_joint) const;
	void set_joint_limitation_rotation_offset(int in_index, int in_joint, const Quaternion &in_offset_arg);
	Quaternion get_joint_limitation_rotation_offset(int in_index, int in_joint) const;
	void set_joint_use_rest_for_limitation(int in_index, int in_joint, bool in_enabled);
	bool is_joint_using_rest_for_limitation(int in_index, int in_joint) const;

	// Helper.
#ifdef TOOLS_ENABLED
	Quaternion get_joint_limitation_space(int in_index, int in_joint, const Vector3 &in_forward) const;
	virtual Vector3 get_bone_vector(int in_index, int in_joint) const override;
#endif // TOOLS_ENABLED

	~IterateIK3D();
};
