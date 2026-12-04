/**************************************************************************/
/*  camera_director.cpp                                                   */

#pragma once

#include "camera_director.h"

#include "camera_groups.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/stage/stage.h"

namespace {
ShotPose pose_of(const VirtualCamera3D &in_shot) {
	return { Transform3D(in_shot.get_global_basis().orthonormalized(), in_shot.get_global_position()), in_shot.get_fov() };
}

float blend_weight(const VirtualCamera3D &in_shot, float in_elapsed) {
	const float progress = blend_progress(in_elapsed, in_shot.get_blend_time());
	return Tween::run_equation(in_shot.get_blend_transition(), in_shot.get_blend_ease(), progress, 0.0f, 1.0f, 1.0f);
}
} // namespace

CameraDirector3D::CameraDirector3D() {
	add_to_group(CameraGroups::directors());
	set_run_priority(CameraOrder::DIRECTOR);
}

void CameraDirector3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_frame_enabled(true);
			}
			reselect();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			set_frame_enabled(false);
			// Coming back picks a winner again and blends from the last pose shown, instead of resuming a stale blend.
			winner.set(nullptr);
			blending = false;
		} break;

		case NOTIFICATION_FRAME: {
			step(float(get_frame_delta()));
		} break;
	}
}

void CameraDirector3D::reselect() {
	if (!is_inside_stage()) {
		return;
	}
	const VirtualCamera3D *best = nullptr;
	for (Entity *member : get_stage()->get_entities_in_group(CameraGroups::shots())) {
		const VirtualCamera3D *shot = Object::cast_to<VirtualCamera3D>(member);
		if (shot != nullptr && shot->is_contending() && (best == nullptr || outranks(shot->get_rank(), best->get_rank()))) {
			best = shot;
		}
	}
	if (best == winner.get()) {
		return;
	}
	// The blend leaves from what the camera shows now, so a cut in the middle of a blend does not jump.
	blend_from = shown;
	elapsed = 0.0f;
	// With no shot left the camera holds its last pose, and the first shot is shown at once.
	blending = has_shown && best != nullptr;
	winner.set(best);
}

void CameraDirector3D::step(float in_delta_arg) {
	const VirtualCamera3D *shot = winner.get();
	if (shot == nullptr) {
		return;
	}
	const ShotPose goal = pose_of(*shot);
	if (blending) {
		elapsed += in_delta_arg;
		blending = elapsed < shot->get_blend_time();
	}
	_show(blending ? blend_pose(blend_from, goal, blend_weight(*shot, elapsed)) : goal);
}

void CameraDirector3D::_show(const ShotPose &in_pose) {
	shown = in_pose;
	has_shown = true;
	set_global_transform(in_pose.transform);
	if (!Math::is_equal_approx(float(get_fov()), in_pose.fov)) {
		set_fov(in_pose.fov);
	}
}

void CameraDirector3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("reselect"), &CameraDirector3D::reselect);
	ClassRegistry::bind_method(D_METHOD("step", "delta"), &CameraDirector3D::step);
	ClassRegistry::bind_method(D_METHOD("get_active_shot"), &CameraDirector3D::get_active_shot);
	ClassRegistry::bind_method(D_METHOD("is_blending"), &CameraDirector3D::is_blending);
}
