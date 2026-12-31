/**************************************************************************/
/*  world_clouds.h                                                        */
/**************************************************************************/

#pragma once

#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/object/object_id.h"
#include "core/string/string_name.h"

// Where the clouds are seen from, how far the wind has carried them and how
// finely they are sampled. A SkyCycle writes the first two each frame and a
// QualityProfile writes the last. They are global values, because a global value
// changes without the sky drawing its reflection map again.
namespace WorldClouds {

// What a game with no quality profile gets, which is the medium tier.
constexpr int DEFAULT_SAMPLE_LEVEL = 2;
constexpr int MAX_SAMPLE_LEVEL = 4;

// Declarations the cloud code reads.
constexpr const char *SHADER_VALUES = R"(
global uniform vec3 orblit_cloud_camera;
global uniform vec2 orblit_cloud_drift;
global uniform int orblit_cloud_level;
)";

// Adds the global values to the renderer. Called once, as the scene types are
// registered.
void register_shader_values();

// One sky writes the camera and the drift at a time, so two never fight over
// them. The first to claim them keeps them until it releases them.
void claim(ObjectID in_sky);
[[nodiscard]] bool is_writer(ObjectID in_sky);
// Puts the camera and the drift back to zero if this sky was writing them.
void release(ObjectID in_sky);

// Whether a global shader value is the engine's own, which the editor leaves out
// of its lists.
[[nodiscard]] bool is_engine_value(const StringName &in_name);

void set_camera(const Vector3 &in_position);
// How far the clouds have drifted, in noise tiles from 0 to 1.
void set_drift(const Vector2 &in_tiles);
// From 0, the fewest samples, to MAX_SAMPLE_LEVEL.
void set_sample_level(int in_level);

// What the shaders read.
[[nodiscard]] Vector3 get_camera();
[[nodiscard]] Vector2 get_drift();
[[nodiscard]] int get_sample_level();

} // namespace WorldClouds
