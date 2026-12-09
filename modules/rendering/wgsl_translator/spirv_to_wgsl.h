/**************************************************************************/
/*  spirv_to_wgsl.h                                                       */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

struct WgslOptions {
	// WebGPU has no push constants. The block becomes a read only storage buffer at this place. It keeps the std430 layout that the shader was written for, which a uniform buffer cannot hold for arrays of scalars.
	uint32_t push_constant_group = 0;
	uint32_t push_constant_binding = 999;
	// Vulkan clip space has Y down and WebGPU has it up.
	bool flip_vertex_y = true;
};

struct WgslResult {
	String code;
	// Empty when the translation worked. Otherwise it names the instruction or feature and what it was in.
	String error;

	[[nodiscard]] bool ok() const { return error.is_empty(); }
};

// Translates the subset of SPIR-V the engine's shaders use. A feature outside it is an error, never a skip.
// A resource at SPIR-V (set, binding) gets WGSL group `set` and binding `binding * 2`. The sampler half of
// a combined image sampler gets `binding * 2 + 1`.
[[nodiscard]] WgslResult spirv_to_wgsl(const Vector<uint8_t> &in_spirv, const WgslOptions &in_options);
