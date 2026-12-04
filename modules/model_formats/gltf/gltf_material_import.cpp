/**************************************************************************/
/*  gltf_material_import.cpp                                              */

#include "gltf_material_import.h"

#include "gltf_extras.h"
#include "gltf_spec_gloss_convert.h"

namespace gltf_material_import {

// KHR_texture_transform moves and scales the UVs of the whole material.
static void apply_texture_transform(const Dictionary &in_texture_json, const Ref<BaseMaterial3D> &in_material) {
	if (!in_texture_json.has("extensions")) {
		return;
	}
	const Dictionary extensions = in_texture_json["extensions"];
	if (!extensions.has("KHR_texture_transform")) {
		return;
	}
	const Dictionary transform = extensions["KHR_texture_transform"];
	if (transform.has("offset")) {
		const Array offset = transform["offset"];
		if (offset.size() == 2) {
			in_material->set_uv1_offset(Vector3(offset[0], offset[1], 0.0f));
		}
	}
	if (transform.has("scale")) {
		const Array scale = transform["scale"];
		if (scale.size() == 2) {
			in_material->set_uv1_scale(Vector3(scale[0], scale[1], 1.0f));
		}
	}
}

// doubleSided, alphaMode and alphaCutoff.
static void apply_surface_options(const Dictionary &in_json, const Ref<BaseMaterial3D> &in_material) {
	if (in_json.has("doubleSided")) {
		const bool double_sided = in_json["doubleSided"];
		if (double_sided) {
			in_material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
		}
	}
	if (in_json.has("alphaMode")) {
		const String mode = in_json["alphaMode"];
		if (mode == "BLEND") {
			in_material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA_DEPTH_PRE_PASS);
		} else if (mode == "MASK") {
			in_material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR);
		}
	}
	in_material->set_alpha_scissor_threshold(in_json.has("alphaCutoff") ? (float)in_json["alphaCutoff"] : 0.5f);
}

} // namespace gltf_material_import

Error GLTFDocument::_parse_materials(Ref<GLTFState> in_state_arg) {
	GLTFMaterialImport importer(*this, in_state_arg);
	return importer.run();
}

Error GLTFMaterialImport::run() {
	if (!_state->json.has("materials")) {
		return OK;
	}
	const Array materials = _state->json["materials"];
	for (int i = 0; i < materials.size(); i++) {
		RETURN_IF_ERROR(_import_material(i));
	}
	print_verbose("Total materials: " + itos(_state->materials.size()));
	return OK;
}

Error GLTFMaterialImport::_import_material(int in_index) {
	Build build;
	const Array materials = _state->json["materials"];
	build.json = materials[in_index];
	build.material.instantiate();
	const bool named = build.json.has("name") && !String(build.json["name"]).is_empty();
	build.material->set_name(named ? String(build.json["name"]) : vformat("material_%s", itos(in_index)));

	const Dictionary extensions = build.json.has("extensions") ? (Dictionary)build.json["extensions"] : Dictionary();
	_read_extension_flags(build, extensions);
	if (extensions.has("KHR_materials_pbrSpecularGlossiness")) {
		RETURN_IF_ERROR(_read_spec_gloss(build, extensions["KHR_materials_pbrSpecularGlossiness"]));
	} else if (build.json.has("pbrMetallicRoughness")) {
		RETURN_IF_ERROR(_read_metal_rough(build, build.json["pbrMetallicRoughness"]));
	}
	_read_normal_texture(build);
	_read_occlusion_texture(build);
	RETURN_IF_ERROR(_read_emissive_factor(build));
	_read_emissive_texture(build);
	gltf_material_import::apply_surface_options(build.json, build.material);

	if (build.json.has("extras")) {
		gltf_extras_to_meta(build.json["extras"], build.material);
	}
	if (_document._texture_map_mode == GLTFDocument::TEXTURE_MAP_MODE_REMAP_TO_STANDARD_MATERIAL) {
		if (build.primary_uv != -1) {
			build.material->set_meta("_gltf_primary_texture_coord", build.primary_uv);
		}
		if (build.secondary_uv != -1) {
			build.material->set_meta("_gltf_secondary_texture_coord", build.secondary_uv);
		}
	}
	_state->materials.push_back(build.material);
	return OK;
}

void GLTFMaterialImport::_read_extension_flags(Build &io_build, const Dictionary &in_extensions) {
	if (in_extensions.has("KHR_materials_unlit")) {
		io_build.material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	}
	if (in_extensions.has("KHR_materials_emissive_strength")) {
		const Dictionary strength = in_extensions["KHR_materials_emissive_strength"];
		if (strength.has("emissiveStrength")) {
			io_build.material->set_emission_energy_multiplier(strength["emissiveStrength"]);
		}
	}
}

// Glossiness files are converted to the metallic workflow as they load.
Error GLTFMaterialImport::_read_spec_gloss(Build &io_build, const Dictionary &in_json) {
	PRINT_WARNING("Material uses a specular and glossiness workflow. Textures will be converted to roughness and metallic workflow, which may not be 100% accurate.");
	Ref<GLTFSpecGloss> spec_gloss;
	spec_gloss.instantiate();
	if (in_json.has("diffuseTexture")) {
		_read_diffuse_texture(io_build, spec_gloss, in_json["diffuseTexture"]);
	}
	RETURN_IF_ERROR(_read_spec_gloss_factors(io_build, spec_gloss, in_json));
	if (in_json.has("specularGlossinessTexture")) {
		_read_spec_gloss_texture(io_build, spec_gloss, in_json["specularGlossinessTexture"]);
	}
	gltf_spec_gloss_to_rough_metal(spec_gloss, io_build.material);
	return OK;
}

void GLTFMaterialImport::_read_diffuse_texture(Build &io_build, const Ref<GLTFSpecGloss> &io_spec_gloss, const Dictionary &in_json) {
	if (in_json.has("index")) {
		_apply_sampler(io_build, in_json["index"]);
		const Ref<Texture2D> texture = _document._get_texture(_state, in_json["index"], GLTFDocument::TEXTURE_TYPE_GENERIC);
		if (texture.is_valid()) {
			io_spec_gloss->set_diffuse_img(texture->get_image());
			io_build.material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, texture);
		}
	}
	io_build.primary_uv = in_json.has("texCoord") ? (int)in_json["texCoord"] : 0;
}

Error GLTFMaterialImport::_read_spec_gloss_factors(Build &io_build, const Ref<GLTFSpecGloss> &io_spec_gloss, const Dictionary &in_json) {
	if (in_json.has("diffuseFactor")) {
		const Array factor = in_json["diffuseFactor"];
		RETURN_VALUE_IF(factor.size() != 4, ERR_PARSE_ERROR);
		const Color color = Color(factor[0], factor[1], factor[2], factor[3]).linear_to_srgb();
		io_spec_gloss->set_diffuse_factor(color);
		io_build.material->set_albedo(color);
	}
	if (in_json.has("specularFactor")) {
		const Array factor = in_json["specularFactor"];
		RETURN_VALUE_IF(factor.size() != 3, ERR_PARSE_ERROR);
		io_spec_gloss->set_specular_factor(Color(factor[0], factor[1], factor[2]));
	}
	if (in_json.has("glossinessFactor")) {
		io_spec_gloss->set_gloss_factor(in_json["glossinessFactor"]);
		io_build.material->set_roughness(1.0f - CLAMP(io_spec_gloss->get_gloss_factor(), 0.0f, 1.0f));
	}
	return OK;
}

void GLTFMaterialImport::_read_spec_gloss_texture(Build &io_build, const Ref<GLTFSpecGloss> &io_spec_gloss, const Dictionary &in_json) {
	if (in_json.has("index")) {
		const Ref<Texture2D> texture = _document._get_texture(_state, in_json["index"], GLTFDocument::TEXTURE_TYPE_GENERIC);
		if (texture.is_valid()) {
			io_spec_gloss->set_spec_gloss_img(texture->get_image());
		}
	}
	_claim_primary_uv(io_build, in_json, "glTF: File uses different UV maps for specular/glossiness and diffuse textures. Orblit does not support this. Using diffuse texture's UV map only and ignoring specular/glossiness texture's UV map.");
}

Error GLTFMaterialImport::_read_metal_rough(Build &io_build, const Dictionary &in_json) {
	const Ref<StandardMaterial3D> &material = io_build.material;
	if (in_json.has("baseColorFactor")) {
		const Array factor = in_json["baseColorFactor"];
		RETURN_VALUE_IF(factor.size() != 4, ERR_PARSE_ERROR);
		material->set_albedo(Color(factor[0], factor[1], factor[2], factor[3]).linear_to_srgb());
	}
	if (in_json.has("baseColorTexture")) {
		_read_base_color_texture(io_build, in_json);
	}
	material->set_metallic(in_json.has("metallicFactor") ? (float)in_json["metallicFactor"] : 1.0f);
	material->set_roughness(in_json.has("roughnessFactor") ? (float)in_json["roughnessFactor"] : 1.0f);
	if (in_json.has("metallicRoughnessTexture")) {
		_read_metal_rough_texture(io_build, in_json["metallicRoughnessTexture"]);
	}
	return OK;
}

// A base color texture replaces the factor. Without a factor the albedo is white.
void GLTFMaterialImport::_read_base_color_texture(Build &io_build, const Dictionary &in_json) {
	const Dictionary texture_json = in_json["baseColorTexture"];
	if (texture_json.has("index")) {
		const GLTFTextureIndex index = texture_json["index"];
		io_build.material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, _document._get_texture(_state, index, GLTFDocument::TEXTURE_TYPE_GENERIC));
		_apply_sampler(io_build, index);
	}
	io_build.primary_uv = texture_json.has("texCoord") ? (int)texture_json["texCoord"] : 0;
	if (!in_json.has("baseColorFactor")) {
		io_build.material->set_albedo(Color(1, 1, 1));
	}
	gltf_material_import::apply_texture_transform(texture_json, io_build.material);
}

// glTF packs metalness in blue and roughness in green.
void GLTFMaterialImport::_read_metal_rough_texture(Build &io_build, const Dictionary &in_json) {
	const Ref<StandardMaterial3D> &material = io_build.material;
	if (in_json.has("index")) {
		const Ref<Texture2D> texture = _document._get_texture(_state, in_json["index"], GLTFDocument::TEXTURE_TYPE_GENERIC);
		material->set_texture(BaseMaterial3D::TEXTURE_METALLIC, texture);
		material->set_metallic_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_BLUE);
		material->set_texture(BaseMaterial3D::TEXTURE_ROUGHNESS, texture);
		material->set_roughness_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_GREEN);
	}
	_claim_primary_uv(io_build, in_json, "glTF: File uses different UV maps for metallic/roughness and base color textures. Orblit does not support this. Using base color texture's UV map only and ignoring metallic/roughness texture's UV map.");
}

void GLTFMaterialImport::_read_normal_texture(Build &io_build) {
	if (!io_build.json.has("normalTexture")) {
		return;
	}
	const Dictionary texture_json = io_build.json["normalTexture"];
	if (texture_json.has("index")) {
		io_build.material->set_texture(BaseMaterial3D::TEXTURE_NORMAL, _document._get_texture(_state, texture_json["index"], GLTFDocument::TEXTURE_TYPE_NORMAL));
		io_build.material->set_feature(BaseMaterial3D::FEATURE_NORMAL_MAPPING, true);
	}
	_claim_primary_uv(io_build, texture_json, "glTF: File uses different UV maps for normal and base color textures. Orblit does not support this. Using base color texture's UV map only and ignoring normal texture's UV map.");
	if (texture_json.has("scale")) {
		io_build.material->set_normal_scale(texture_json["scale"]);
	}
}

// Occlusion may use a UV map of its own, which becomes UV2.
void GLTFMaterialImport::_read_occlusion_texture(Build &io_build) {
	if (!io_build.json.has("occlusionTexture")) {
		return;
	}
	const Dictionary texture_json = io_build.json["occlusionTexture"];
	const Ref<StandardMaterial3D> &material = io_build.material;
	if (texture_json.has("index")) {
		material->set_texture(BaseMaterial3D::TEXTURE_AMBIENT_OCCLUSION, _document._get_texture(_state, texture_json["index"], GLTFDocument::TEXTURE_TYPE_GENERIC));
		material->set_ao_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_RED);
		material->set_feature(BaseMaterial3D::FEATURE_AMBIENT_OCCLUSION, true);
	}
	if (!texture_json.has("texCoord")) {
		return;
	}
	const int set = texture_json["texCoord"];
	if (io_build.primary_uv == -1) {
		io_build.primary_uv = set;
	} else if (set != io_build.primary_uv) {
		io_build.secondary_uv = set;
		material->set_flag(BaseMaterial3D::FLAG_AO_ON_UV2, true);
	}
}

Error GLTFMaterialImport::_read_emissive_factor(Build &io_build) {
	if (!io_build.json.has("emissiveFactor")) {
		return OK;
	}
	const Array factor = io_build.json["emissiveFactor"];
	RETURN_VALUE_IF(factor.size() != 3, ERR_PARSE_ERROR);
	io_build.material->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
	io_build.material->set_emission(Color(factor[0], factor[1], factor[2]).linear_to_srgb());
	return OK;
}

// glTF multiplies the factor with the texture. Without a factor it is white.
void GLTFMaterialImport::_read_emissive_texture(Build &io_build) {
	if (!io_build.json.has("emissiveTexture")) {
		return;
	}
	const Dictionary texture_json = io_build.json["emissiveTexture"];
	const Ref<StandardMaterial3D> &material = io_build.material;
	if (texture_json.has("index")) {
		material->set_texture(BaseMaterial3D::TEXTURE_EMISSION, _document._get_texture(_state, texture_json["index"], GLTFDocument::TEXTURE_TYPE_GENERIC));
		material->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
		material->set_emission_operator(BaseMaterial3D::EMISSION_OP_MULTIPLY);
		if (!io_build.json.has("emissiveFactor")) {
			material->set_emission(Color(1, 1, 1));
		}
	}
	if (texture_json.has("texCoord")) {
		_claim_secondary_emission(io_build, texture_json["texCoord"]);
	}
}

// Emission takes UV2 only if occlusion has not claimed it for another set.
void GLTFMaterialImport::_claim_secondary_emission(Build &io_build, int in_set) {
	if (io_build.primary_uv == -1) {
		io_build.primary_uv = in_set;
		return;
	}
	if (in_set == io_build.primary_uv) {
		return;
	}
	if (in_set != io_build.secondary_uv && io_build.secondary_uv != -1) {
		PRINT_WARNING("glTF: File uses different UV maps for emission, occlusion, and primary textures (baseColor/normal/etc). Orblit does not support this, it only supports up to two UV maps. Using occlusion texture's UV map only and ignoring emission texture's UV map.");
		return;
	}
	io_build.secondary_uv = in_set;
	io_build.material->set_flag(BaseMaterial3D::FLAG_EMISSION_ON_UV2, true);
}

void GLTFMaterialImport::_apply_sampler(const Build &in_build, GLTFTextureIndex in_texture) {
	const Ref<GLTFTextureSampler> sampler = _document._get_sampler_for_texture(_state, in_texture);
	if (sampler.is_valid()) {
		in_build.material->set_texture_filter(sampler->get_filter_mode());
		in_build.material->set_flag(BaseMaterial3D::FLAG_USE_TEXTURE_REPEAT, sampler->get_wrap_mode());
	}
}

// The first texture picks the UV map. A later one on another map gets a warning.
void GLTFMaterialImport::_claim_primary_uv(Build &io_build, const Dictionary &in_texture_json, const char *in_warning) {
	if (!in_texture_json.has("texCoord")) {
		return;
	}
	const int set = in_texture_json["texCoord"];
	if (io_build.primary_uv == -1) {
		io_build.primary_uv = set;
	} else if (set != io_build.primary_uv) {
		PRINT_WARNING(in_warning);
	}
}
