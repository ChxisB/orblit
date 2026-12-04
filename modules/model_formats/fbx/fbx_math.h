/**************************************************************************/
/*  fbx_math.h                                                            */

#pragma once

#include "core/containers/vector.h"
#include "core/io/image.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"

// Arithmetic behind the importer that needs neither a parsed file nor a scene.
namespace FBXMath {

// A surface with blend shapes carries each vertex index as its position, so
// reindexing cannot merge two file vertices that share a location.
[[nodiscard]] Vector3 pack_vertex_index(uint32_t in_index);
[[nodiscard]] uint32_t unpack_vertex_index(const Vector3 &in_position);

// Texture space in the file grows upwards.
void flip_uvs(Vector<Vector2> &r_uvs);

// One custom vertex channel holds two UV sets. It has two floats per vertex for
// a lone first set and four otherwise. A missing set reads as zero.
[[nodiscard]] Vector<float> pack_uv_pair(const Vector<Vector2> &in_first, const Vector<Vector2> &in_second, int in_vertex_count);

// Scales the first in_used of in_slots weights to sum to one and clears the
// remaining slots.
void normalize_weights(float *r_weights, int32_t *r_bones, int32_t in_used, int32_t in_slots);

// Multiplies the image's alpha by the red channel of in_opacity. The image
// becomes RGBA8 at in_size with fresh mipmaps, and in_opacity is resized to it.
void multiply_alpha(const Ref<Image> &in_image, const Ref<Image> &in_opacity, const Size2i &in_size);

// The sign a tangent stores so a shader rebuilds the authored bitangent.
[[nodiscard]] float bitangent_sign(const Vector3 &in_normal, const Vector3 &in_tangent, const Vector3 &in_bitangent);

// How far apart two bind poses of one bone are, relative to their size.
[[nodiscard]] real_t rest_pose_difference(const Transform3D &in_first, const Transform3D &in_other);

// The falloff that looks closest to a spot light's soft inner cone.
[[nodiscard]] float spot_attenuation(float in_inner_angle, float in_outer_angle);

} // namespace FBXMath
