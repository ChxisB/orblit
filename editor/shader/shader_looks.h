/**************************************************************************/
/*  shader_looks.h                                                        */
/**************************************************************************/

#pragma once

#include "core/string/ustring.h"

// A shader to start from. Its uniforms are all sliders and colors.
struct ShaderLook {
	const char *id;
	const char *title;
	const char *code;
};

namespace ShaderLooks {

inline constexpr int COUNT = 6;

[[nodiscard]] const ShaderLook &get(int in_index);

// The first file under res://shaders that is not taken.
[[nodiscard]] String free_path(const ShaderLook &in_look, bool (*in_taken)(const String &in_path));

} // namespace ShaderLooks
