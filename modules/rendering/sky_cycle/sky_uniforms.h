/**************************************************************************/
/*  sky_uniforms.h                                                        */

#pragma once

#include "core/containers/hash_map.h"
#include "core/variant/variant.h"
#include "scene/resources/material.h"

// Writes shader parameters, and only the ones that changed. A write to a sky
// material makes the sky render its radiance map again, so a value that has
// not moved must never reach it. The count of writes shows what the material
// was asked to do.
class SkyUniforms {
	Ref<ShaderMaterial> material;
	// A second material that reads the same values. It draws no radiance map.
	Ref<ShaderMaterial> follower;
	HashMap<StringName, Variant> last;
	uint32_t write_count = 0;

public:
	SkyUniforms() = default;
	explicit SkyUniforms(const Ref<ShaderMaterial> &in_material);

	void set(const StringName &in_name_arg, const Variant &in_value);
	// Gives `in_material` every value written so far, and each one that moves from now on.
	void follow(const Ref<ShaderMaterial> &in_material);
	[[nodiscard]] uint32_t get_write_count() const { return write_count; }
};
