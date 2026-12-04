/**************************************************************************/
/*  camera_groups.h                                                       */

#pragma once

#include "core/string/string_name.h"

// Shots join one group and directors join the other. A shot tells the directors when its rank changes, and a director
// reads the shots when that happens, so nothing scans a tree each frame.
namespace CameraGroups {
inline StringName shots() {
	return CACHED_NAME("orblit_camera_shots");
}
inline StringName directors() {
	return CACHED_NAME("orblit_camera_directors");
}
} // namespace CameraGroups
