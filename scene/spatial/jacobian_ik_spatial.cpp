/**************************************************************************/
/*  jacobian_ik_spatial.cpp                                                    */

#include "jacobian_ik_spatial.h"

void JacobianIK3D::_solve_iteration(double in_delta_arg, Skeleton3D *in_skeleton, IterateIK3DSetting *in_setting, const Vector3 &in_destination) {
	int joint_size = (int)in_setting->joints.size();
	int chain_size = (int)in_setting->chain.size();

	// Forwards.
	for (int i = 0; i < joint_size; i++) {
		IKModifier3DSolverInfo *solver_info = in_setting->solver_info_list[i];
		if (!solver_info || Math::is_zero_approx(solver_info->length)) {
			continue;
		}

		int HEAD = i;
		int TAIL = i + 1;

		Vector3 current_head = in_setting->chain[HEAD];
		Vector3 current_effector = in_setting->chain[chain_size - 1];
		Vector3 head_to_effector = current_effector - current_head;
		Vector3 effector_to_destination = in_destination - current_effector;
		Vector3 axis = head_to_effector.cross(effector_to_destination);

		if (Math::is_zero_approx(axis.length_squared())) {
			continue;
		}

		Quaternion to_rot = Quaternion(axis.normalized(), MIN(axis.length() / MAX(CMP_EPSILON, head_to_effector.length_squared()), angular_delta_limit)); // Clip by angular_delta_limit for stability.

		for (int j = TAIL; j < chain_size; j++) {
			Vector3 to_tail = in_setting->chain[j] - current_head;
			in_setting->update_chain_coordinate_fw(in_skeleton, j, current_head + to_rot.xform(to_tail));

			int k = j - 1;
			IKModifier3DSolverInfo *limited_joint_solver_info = in_setting->solver_info_list[k];
			if (!limited_joint_solver_info) {
				continue;
			}
			if (in_setting->joint_settings[k]->rotation_axis != ROTATION_AXIS_ALL) {
				in_setting->update_chain_coordinate_fw(in_skeleton, j, in_setting->chain[k] + in_setting->joint_settings[k]->get_projected_rotation(limited_joint_solver_info->current_grest, in_setting->chain[j] - in_setting->chain[k]));
			}
			if (in_setting->joint_settings[k]->limitation.is_valid()) {
				in_setting->update_chain_coordinate_fw(in_skeleton, j, in_setting->chain[k] + in_setting->joint_settings[k]->get_limited_rotation(limited_joint_solver_info->current_grest, in_setting->chain[j] - in_setting->chain[k], limited_joint_solver_info->forward_vector));
			}
		}
	}
}
