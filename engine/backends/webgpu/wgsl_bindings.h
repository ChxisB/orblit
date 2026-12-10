/**************************************************************************/
/*  wgsl_bindings.h                                                       */
/**************************************************************************/

#pragma once

#include "engine/backends/webgpu/webgpu_binding.h"

#include <string>
#include <string_view>
#include <vector>

namespace WebGPU {

// An element of an array of images takes the WGSL binding ARRAY_BINDING_BASE + binding * ARRAY_BINDING_STRIDE + element.
// These must match the binding map in spirv_to_wgsl.h. The translator only exists in the editor, so the values sit here too.
constexpr uint32_t ARRAY_BINDING_BASE = 100;
constexpr uint32_t ARRAY_BINDING_STRIDE = 16;

// One resource a WGSL module declares. The module is the only place that knows the type exactly. A depth
// texture, a comparison sampler and the access of a storage texture are lost in SPIR-V reflection.
struct WgslBinding {
	enum class Kind : uint8_t {
		UNIFORM_BUFFER,
		STORAGE_BUFFER,
		READ_ONLY_STORAGE_BUFFER,
		SAMPLER,
		COMPARISON_SAMPLER,
		FLOAT_TEXTURE,
		SINT_TEXTURE,
		UINT_TEXTURE,
		DEPTH_TEXTURE,
		STORAGE_TEXTURE,
	};

	// The order matches storage_access in library_webgpu.js.
	enum class Access : uint8_t {
		WRITE,
		READ,
		READ_WRITE,
	};

	uint32_t group = 0;
	// The WGSL binding number, not the SPIR-V one. See the binding map in spirv_to_wgsl.h.
	uint32_t slot = 0;
	Kind kind = Kind::UNIFORM_BUFFER;
	ViewDimension dimension = ViewDimension::D2;
	bool multisampled = false;
	Access access = Access::WRITE;
	Format storage_format = Format::RGBA8_UNORM;
};

// Reads the declarations the translator writes, one to a line: @group(g) @binding(b) var<space> name: type;
// Returns false and names the line for a resource it does not know.
[[nodiscard]] bool wgsl_parse_bindings(std::string_view p_wgsl, std::vector<WgslBinding> &r_bindings, std::string &r_error);

// A resource and the stages that declare it.
struct StageBinding {
	WgslBinding binding;
	uint32_t stages = 0;
};

// Adds the bindings of one stage to r_merged. The same group and slot in two stages is one entry seen by both,
// and fails when the stages disagree about its type.
[[nodiscard]] bool wgsl_merge_bindings(const std::vector<WgslBinding> &p_stage_bindings, uint32_t p_stage, std::vector<StageBinding> &r_merged, std::string &r_error);

// The ids of the override constants a module declares, one to a line: @id(n) override name: type = value;
// A pipeline may only set a constant its module declares, so each stage gets the ones its own module has.
[[nodiscard]] std::vector<uint32_t> wgsl_parse_override_ids(std::string_view p_wgsl);

// The layout entry for a binding. p_filtering is true when the shader samples with a filtering sampler, which
// needs a float texture the sampler can filter. p_dynamic only applies to a buffer.
[[nodiscard]] BindGroupLayoutEntry wgsl_layout_entry(const WgslBinding &p_binding, uint32_t p_stages, bool p_dynamic, bool p_filtering);

} //namespace WebGPU
