/**************************************************************************/
/*  eye_view.h                                                            */

#pragma once

#include "virtual_camera.h"

#include "scene/spatial/camera_spatial.h"

// What a controller can use as its eye: a camera, or a shot that a director shows.
[[nodiscard]] inline bool is_eye(const Entity *in_entity) {
	return Object::cast_to<Camera3D>(in_entity) != nullptr || Object::cast_to<VirtualCamera3D>(in_entity) != nullptr;
}

// Hands the view to an eye. A camera becomes current. A shot is enabled, which takes a tie, so a director shows it.
inline void make_eye_current(Entity *in_eye) {
	if (Camera3D *camera = Object::cast_to<Camera3D>(in_eye)) {
		camera->make_current();
	} else if (VirtualCamera3D *shot = Object::cast_to<VirtualCamera3D>(in_eye)) {
		shot->set_enabled(true);
	}
}
