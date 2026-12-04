/**************************************************************************/
/*  gltf_material_import.h                                                */

#pragma once

#include "gltf_document.h"

// Turns every entry of the file's "materials" list into a StandardMaterial3D.
class GLTFMaterialImport final {
public:
	GLTFMaterialImport(GLTFDocument &in_document, const Ref<GLTFState> &in_state) :
			_document(in_document), _state(in_state) {}

	[[nodiscard]] Error run();

private:
	// One material being built.
	struct Build {
		Dictionary json;
		Ref<StandardMaterial3D> material;
		// Orblit has two UV channels. These are the glTF sets they read, -1 if unused.
		int primary_uv = -1;
		int secondary_uv = -1;
	};

	Error _import_material(int in_index);
	void _read_extension_flags(Build &io_build, const Dictionary &in_extensions);

	Error _read_spec_gloss(Build &io_build, const Dictionary &in_json);
	void _read_diffuse_texture(Build &io_build, const Ref<GLTFSpecGloss> &io_spec_gloss, const Dictionary &in_json);
	Error _read_spec_gloss_factors(Build &io_build, const Ref<GLTFSpecGloss> &io_spec_gloss, const Dictionary &in_json);
	void _read_spec_gloss_texture(Build &io_build, const Ref<GLTFSpecGloss> &io_spec_gloss, const Dictionary &in_json);

	Error _read_metal_rough(Build &io_build, const Dictionary &in_json);
	void _read_base_color_texture(Build &io_build, const Dictionary &in_json);
	void _read_metal_rough_texture(Build &io_build, const Dictionary &in_json);

	void _read_normal_texture(Build &io_build);
	void _read_occlusion_texture(Build &io_build);
	Error _read_emissive_factor(Build &io_build);
	void _read_emissive_texture(Build &io_build);

	void _apply_sampler(const Build &in_build, GLTFTextureIndex in_texture);
	static void _claim_primary_uv(Build &io_build, const Dictionary &in_texture_json, const char *in_warning);
	static void _claim_secondary_emission(Build &io_build, int in_set);

	GLTFDocument &_document;
	Ref<GLTFState> _state;
};
