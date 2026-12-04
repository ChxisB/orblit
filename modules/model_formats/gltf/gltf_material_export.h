/**************************************************************************/
/*  gltf_material_export.h                                                */

#pragma once

#include "gltf_document.h"

// Writes every material on the state into the file's "materials" list.
class GLTFMaterialExport final {
public:
	GLTFMaterialExport(GLTFDocument &in_document, const Ref<GLTFState> &in_state) :
			_document(in_document), _state(in_state) {}

	[[nodiscard]] Error run();

private:
	// One material being written.
	struct Build {
		Ref<BaseMaterial3D> material;
		String name;
		Dictionary json;
		Dictionary metal_rough;
	};

	// The textures that go into one packed occlusion, roughness and metalness image.
	struct OrmSources {
		bool occlusion = false;
		bool roughness = false;
		bool metallic = false;
	};

	void _export_material(const Ref<Material> &in_material, Dictionary &io_json);
	GLTFTextureIndex _add_texture(const Build &in_build, const Ref<Texture2D> &in_texture, const String &in_path, const char *in_suffix);

	void _write_base_color(Build &io_build);
	void _write_orm(Build &io_build);
	static OrmSources _find_orm_sources(const Ref<BaseMaterial3D> &in_material);
	GLTFTextureIndex _pack_orm_texture(const Build &in_build, const OrmSources &in_sources);
	void _write_orm_references(Build &io_build, const OrmSources &in_sources, GLTFTextureIndex in_texture);
	void _write_normal_map(Build &io_build);
	void _write_emission(Build &io_build);
	void _write_surface_options(Build &io_build);
	void _write_extensions(Build &io_build);

	GLTFDocument &_document;
	Ref<GLTFState> _state;
};
