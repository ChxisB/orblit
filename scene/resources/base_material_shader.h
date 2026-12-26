/**************************************************************************/
/*  base_material_shader.h                                                */

#pragma once

#include "scene/resources/material.h"

// Writes the GPU program of one standard or ORM material. The text depends on
// which features and flags are on. Slider values are uniforms.
class BaseMaterialShaderWriter {
	const BaseMaterial3D &material;
	const bool orm;
	const bool uv1_triplanar;
	const bool uv2_triplanar;
	String code;

	[[nodiscard]] bool _has_flag(BaseMaterial3D::Flags in_flag) const;
	[[nodiscard]] bool _has_feature(BaseMaterial3D::Feature in_feature) const;
	[[nodiscard]] bool _is_cut_out() const;
	[[nodiscard]] String _texture_hint(bool in_for_heightmap) const;
	void _add_read(const char *in_before, const char *in_sampler, const char *in_after, bool in_uv2 = false);
	void _add_if(bool in_wanted, const char *in_text);
	void _warn_ignored_on_triplanar(const String &in_message) const;

	// Declarations, in the order they appear in the shader.
	void _write_render_mode();
	void _write_stencil_mode();
	void _write_surface_uniforms();
	void _write_alpha_uniforms();
	void _write_roughness_uniforms();
	void _write_feature_uniforms();
	void _write_uv_uniforms();

	// The vertex() function, step by step.
	void _write_vertex();
	void _write_billboard();
	void _write_wind();
	void _write_triplanar_basis();
	void _write_triplanar_positions();
	void _write_helper_functions();

	// The fragment() function, step by step.
	void _write_fragment();
	void _write_base_uvs();
	void _write_height_mapping();
	void _write_deep_parallax();
	void _write_albedo();
	void _write_msdf();
	void _write_roughness();
	void _write_normals();
	void _write_emission();
	void _write_transparency();
	void _write_refraction();
	void _write_proximity_fade();
	void _write_distance_fade();
	void _write_ambient_occlusion();
	void _write_detail();
	void _write_streaming_feedback();

public:
	BaseMaterialShaderWriter(const BaseMaterial3D &in_material, bool in_orm);

	[[nodiscard]] String write();
};
