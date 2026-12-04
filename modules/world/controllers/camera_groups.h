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

// The director reads poses that other entities set this frame, so it runs after all of them. Shots run just before it,
// after the targets they follow, so a shot never reads a target one frame late.
namespace CameraOrder {
constexpr int DIRECTOR = 1000;
constexpr int SHOT = DIRECTOR - 1;
} // namespace CameraOrder
