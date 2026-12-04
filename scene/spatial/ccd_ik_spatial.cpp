/**************************************************************************/
/*  ccd_ik_spatial.cpp                                                         */

#include "ccd_ik_spatial.h"

void CCDIK3D::_solve_iteration(double in_delta_arg, Skeleton3D *in_skeleton, IterateIK3DSetting *in_setting, const Vector3 &in_destination) {
	int joint_size = (int)in_setting->joints.size();
	int chain_size = (int)in_setting->chain.size();

	// Backwards.
	for (int ancestor = joint_size - 1; ancestor >= 0; ancestor--) {
		// Forwards.
		for (int i = ancestor; i < joint_size; i++) {
			IKModifier3DSolverInfo *solver_info = in_setting->solver_info_list[i];
			if (!solver_info || Math::is_zero_approx(solver_info->length)) {
				continue;
			}

			int HEAD = i;
			int TAIL = i + 1;

			Vector3 current_head = in_setting->chain[HEAD];
			Vector3 current_effector = in_setting->chain[chain_size - 1];
			Vector3 head_to_effector = current_effector - current_head;
			Vector3 head_to_destination = in_destination - current_head;

			if (Math::is_zero_approx(head_to_destination.length_squared() * head_to_effector.length_squared())) {
				continue;
			}

			Quaternion to_rot = Quaternion(head_to_effector.normalized(), head_to_destination.normalized());
			Vector3 to_tail = in_setting->chain[TAIL] - current_head;

			in_setting->update_chain_coordinate_fw(in_skeleton, TAIL, current_head + to_rot.xform(to_tail));

			if (in_setting->joint_settings[HEAD]->rotation_axis != ROTATION_AXIS_ALL) {
				in_setting->update_chain_coordinate_fw(in_skeleton, TAIL, in_setting->chain[HEAD] + in_setting->joint_settings[HEAD]->get_projected_rotation(solver_info->current_grest, in_setting->chain[TAIL] - in_setting->chain[HEAD]));
			}
			if (in_setting->joint_settings[HEAD]->limitation.is_valid()) {
				in_setting->update_chain_coordinate_fw(in_skeleton, TAIL, in_setting->chain[HEAD] + in_setting->joint_settings[HEAD]->get_limited_rotation(solver_info->current_grest, in_setting->chain[TAIL] - in_setting->chain[HEAD], solver_info->forward_vector));
			}
		}
	}
}
