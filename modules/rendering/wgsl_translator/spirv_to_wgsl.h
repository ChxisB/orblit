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

// An array of images has no single WGSL binding, so element i of the array at SPIR-V binding b takes the
// binding WGSL_ARRAY_BINDING_BASE + b * WGSL_ARRAY_BINDING_STRIDE + i. The elements share one sampler at
// binding b * 2 + 1. A WebGPU device allows bindings below 1000, so b stays below 56.
constexpr uint32_t WGSL_ARRAY_BINDING_BASE = 100;
constexpr uint32_t WGSL_ARRAY_BINDING_STRIDE = 16;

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
