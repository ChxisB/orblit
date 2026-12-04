/**************************************************************************/
/*  fabr_ik_spatial.cpp                                                        */

#include "fabr_ik_spatial.h"

void FABRIK3D::_solve_iteration(double in_delta_arg, Skeleton3D *in_skeleton, IterateIK3DSetting *in_setting, const Vector3 &in_destination) {
	int joint_size = (int)in_setting->joints.size();

	// Backwards.
	bool first = true;
	for (int i = joint_size - 1; i >= 0; i--) {
		IKModifier3DSolverInfo *solver_info = in_setting->solver_info_list[i];
		if (!solver_info || Math::is_zero_approx(solver_info->length)) {
			continue;
		}

		int HEAD = i;
		int TAIL = i + 1;

		if (first) {
			in_setting->update_chain_coordinate_bw(in_skeleton, TAIL, in_destination);
			first = false;
		}

		in_setting->update_chain_coordinate_bw(in_skeleton, HEAD, limit_length(in_setting->chain[TAIL], in_setting->chain[HEAD], solver_info->length));

		if (in_setting->joint_settings[HEAD]->rotation_axis != ROTATION_AXIS_ALL) {
			in_setting->update_chain_coordinate_bw(in_skeleton, HEAD, in_setting->chain[TAIL] + in_setting->joint_settings[HEAD]->get_projected_rotation(solver_info->current_grest, in_setting->chain[HEAD] - in_setting->chain[TAIL]));
		}
		if (in_setting->joint_settings[HEAD]->limitation.is_valid()) {
			in_setting->update_chain_coordinate_bw(in_skeleton, HEAD, in_setting->chain[TAIL] + in_setting->joint_settings[HEAD]->get_limited_rotation(solver_info->current_grest, in_setting->chain[HEAD] - in_setting->chain[TAIL], solver_info->forward_vector));
		}
	}

	// Forwards.
	first = true;
	for (int i = 0; i < joint_size; i++) {
		IKModifier3DSolverInfo *solver_info = in_setting->solver_info_list[i];
		if (!solver_info || Math::is_zero_approx(solver_info->length)) {
			continue;
		}

		int HEAD = i;
		int TAIL = i + 1;

		if (first) {
			in_setting->update_chain_coordinate_fw(in_skeleton, HEAD, in_skeleton->get_bone_global_pose(in_setting->joints[HEAD].bone).origin);
			first = false;
		}

		in_setting->update_chain_coordinate_fw(in_skeleton, TAIL, limit_length(in_setting->chain[HEAD], in_setting->chain[TAIL], solver_info->length));

		if (in_setting->joint_settings[HEAD]->rotation_axis != ROTATION_AXIS_ALL) {
			in_setting->update_chain_coordinate_fw(in_skeleton, TAIL, in_setting->chain[HEAD] + in_setting->joint_settings[HEAD]->get_projected_rotation(solver_info->current_grest, in_setting->chain[TAIL] - in_setting->chain[HEAD]));
		}
		if (in_setting->joint_settings[HEAD]->limitation.is_valid()) {
			in_setting->update_chain_coordinate_fw(in_skeleton, TAIL, in_setting->chain[HEAD] + in_setting->joint_settings[HEAD]->get_limited_rotation(solver_info->current_grest, in_setting->chain[TAIL] - in_setting->chain[HEAD], solver_info->forward_vector));
		}
	}
}
