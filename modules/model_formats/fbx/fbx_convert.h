/**************************************************************************/
/*  fbx_convert.h                                                         */

#pragma once

#include "core/math/color.h"
#include "core/math/quaternion.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/string/ustring.h"

#include <ufbx.h>

// Parser value types as engine value types.
namespace FBXConvert {

[[nodiscard]] String to_string(const ufbx_string &in_string);
[[nodiscard]] Vector2 to_vector2(const ufbx_vec2 &in_vector);
[[nodiscard]] Vector3 to_vector3(const ufbx_vec3 &in_vector);
[[nodiscard]] Color to_color(const ufbx_vec4 &in_vector);
[[nodiscard]] Quaternion to_quaternion(const ufbx_quat &in_quaternion);
[[nodiscard]] Transform3D to_transform(const ufbx_transform &in_transform);
[[nodiscard]] Transform3D to_transform(const ufbx_matrix &in_matrix);

} // namespace FBXConvert
