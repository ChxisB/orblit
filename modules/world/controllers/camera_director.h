/**************************************************************************/
/*  camera_director.h                                                     */

#pragma once

#include "entity_ref.h"
#include "shot_math.h"
#include "virtual_camera.h"

#include "scene/spatial/camera_spatial.h"

// The one real camera. It shows whichever shot wins and blends when the winner changes.
class CameraDirector3D final : public Camera3D {
	ORBLIT_CLASS(CameraDirector3D, Camera3D);

	EntityRef<VirtualCamera3D> winner;
	// The pose on screen now, and the pose it was in when the winner changed.
	ShotPose shown;
	ShotPose blend_from;
	float elapsed = 0.0f;
	bool has_shown = false;
	// False for the first shot, which has nothing to blend from, and once a blend has run its time.
	bool blending = false;

	void _show(const ShotPose &in_pose);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	CameraDirector3D();

	// Picks the shot that wins now. Shots call it when their rank changes, so no frame scans for it.
	void reselect();
	// Moves the blend on and shows the result. The frame calls it, and a test can call it with any delta.
	void step(float in_delta_arg);

	VirtualCamera3D *get_active_shot() const { return winner.get(); }
	bool is_blending() const { return blending; }
};
