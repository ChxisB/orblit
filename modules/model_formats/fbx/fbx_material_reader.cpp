/**************************************************************************/
/*  fbx_material_reader.cpp                                               */

// FBXDocument: the file's materials as standard materials.

#include "fbx_convert.h"
#include "fbx_document.h"
#include "fbx_math.h"

#include "scene/resources/material.h"

namespace {

// A map holds a gray value, an RGB color or an RGBA color.
Color map_color(const ufbx_material_map &in_map) {
	if (in_map.value_components == 1) {
		const float gray = float(in_map.value_real);
		return Color(gray, gray, gray);
	}
	if (in_map.value_components == 3) {
		return Color(float(in_map.value_vec3.x), float(in_map.value_vec3.y), float(in_map.value_vec3.z));
	}
	return FBXConvert::to_color(in_map.value_vec4);
}

// The factor dims the color and leaves its alpha alone.
Color map_color(const ufbx_material_map &in_map, const ufbx_material_map &in_factor) {
	Color color = map_color(in_map);
	if (in_factor.has_value) {
		const float factor = float(in_factor.value_real);
		color.r *= factor;
		color.g *= factor;
		color.b *= factor;
	}
	return color;
}

// The first texture with an image file behind this one. A layered or shader
// texture has none of its own.
const ufbx_texture *file_texture_of(const ufbx_texture *in_texture) {
	if (!in_texture) {
		return nullptr;
	}
	for (const ufbx_texture *texture : in_texture->file_textures) {
		if (texture->file_index != UFBX_NO_INDEX) {
			return texture;
		}
	}
	return nullptr;
}

Ref<Image> decompressed_copy(const Ref<Texture2D> &in_texture) {
	if (in_texture.is_null()) {
		return Ref<Image>();
	}
	Ref<Image> image = in_texture->get_image();
	if (image.is_null()) {
		return Ref<Image>();
	}
	image = image->duplicate();
	image->decompress();
	return image;
}

} // namespace

Ref<Texture2D> FBXDocument::_get_file_texture(Ref<FBXState> in_state_arg, const ufbx_texture &in_texture, int in_texture_type) {
	return _get_texture(in_state_arg, GLTFTextureIndex(in_texture.file_index), in_texture_type);
}

// A material reads transparency from the albedo's alpha, so a separate opacity
// map is multiplied into a copy of the albedo. Returns in_albedo when that fails.
Ref<Texture2D> FBXDocument::_bake_opacity(Ref<FBXState> in_state_arg, const Ref<Texture2D> &in_albedo, const Ref<Texture2D> &in_opacity) {
	const Pair<uint64_t, uint64_t> key = { in_albedo->get_rid().get_id(), in_opacity->get_rid().get_id() };
	// Materials that share both maps share the result.
	if (const GLTFTextureIndex *baked = in_state_arg->albedo_transparency_textures.getptr(key)) {
		return *baked >= 0 ? _get_texture(in_state_arg, *baked, TEXTURE_TYPE_GENERIC) : in_albedo;
	}
	const Ref<Image> albedo = decompressed_copy(in_albedo);
	const Ref<Image> opacity = decompressed_copy(in_opacity);
	if (albedo.is_null() || opacity.is_null()) {
		return in_albedo;
	}
	FBXMath::multiply_alpha(albedo, opacity, Size2i(in_albedo->get_width(), in_albedo->get_height()));
	albedo->set_name(vformat("alpha_%d", in_state_arg->albedo_transparency_textures.size()));

	const GLTFImageIndex image = _parse_image_save_image(in_state_arg, -1, albedo);
	if (image < 0) {
		PRINT_WARNING(vformat("FBX: Could not save modified albedo texture from RID (%d, %d).", key.first, key.second));
		in_state_arg->albedo_transparency_textures[key] = -1;
		return in_albedo;
	}
	Ref<GLTFTexture> texture;
	texture.instantiate();
	texture->set_src_image(image);
	in_state_arg->textures.push_back(texture);
	const GLTFTextureIndex texture_index = in_state_arg->textures.size() - 1;
	in_state_arg->albedo_transparency_textures[key] = texture_index;
	return _get_texture(in_state_arg, texture_index, TEXTURE_TYPE_GENERIC);
}

Image::AlphaMode FBXDocument::_alpha_mode_of(Ref<FBXState> in_state_arg, const Ref<Texture2D> &in_texture) {
	const uint64_t id = in_texture->get_rid().get_id();
	if (const Image::AlphaMode *known = in_state_arg->alpha_mode_cache.getptr(id)) {
		return *known;
	}
	const Ref<Image> image = decompressed_copy(in_texture);
	// A texture with no image to read counts as opaque.
	const Image::AlphaMode mode = image.is_valid() ? image->detect_alpha() : Image::ALPHA_NONE;
	in_state_arg->alpha_mode_cache[id] = mode;
	return mode;
}

// The opacity map comes from the physical material or the classic one.
Ref<Texture2D> FBXDocument::_read_opacity_map(Ref<FBXState> in_state_arg, const ufbx_material &in_source) {
	for (const ufbx_texture *source : { in_source.pbr.opacity.texture, in_source.fbx.transparency_color.texture }) {
		if (const ufbx_texture *file = file_texture_of(source)) {
			const Ref<Texture2D> texture = _get_file_texture(in_state_arg, *file, TEXTURE_TYPE_GENERIC);
			if (texture.is_valid()) {
				return texture;
			}
		}
	}
	return Ref<Texture2D>();
}

void FBXDocument::_apply_albedo_map(Ref<FBXState> in_state_arg, const ufbx_material &in_source, Ref<StandardMaterial3D> in_material) {
	const ufbx_texture *base = file_texture_of(in_source.pbr.base_color.texture);
	if (!base) {
		return;
	}
	in_material->set_flag(BaseMaterial3D::FLAG_USE_TEXTURE_REPEAT, base->wrap_u == UFBX_WRAP_REPEAT && base->wrap_v == UFBX_WRAP_REPEAT);

	Ref<Texture2D> albedo = _get_file_texture(in_state_arg, *base, TEXTURE_TYPE_GENERIC);
	const Ref<Texture2D> opacity = _read_opacity_map(in_state_arg, in_source);
	if (albedo.is_valid() && opacity.is_valid() && albedo != opacity) {
		albedo = _bake_opacity(in_state_arg, albedo, opacity);
	}
	if (albedo.is_valid()) {
		const Image::AlphaMode alpha_mode = _alpha_mode_of(in_state_arg, albedo);
		if (alpha_mode == Image::ALPHA_BLEND) {
			in_material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA_DEPTH_PRE_PASS);
		} else if (alpha_mode == Image::ALPHA_BIT) {
			in_material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR);
		}
		in_material->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, albedo);
	}

	// Files disagree about how a color combines with a texture, so only the
	// factor tints a textured material.
	Color tint(1, 1, 1);
	if (in_source.pbr.base_factor.has_value) {
		tint *= float(in_source.pbr.base_factor.value_real);
	}
	in_material->set_albedo(tint.linear_to_srgb());

	// shortcut: UV rotation is dropped. Whether offset and scale need inverting
	// has not been checked against a file that uses them.
	in_material->set_uv1_offset(FBXConvert::to_vector3(base->uv_transform.translation));
	in_material->set_uv1_scale(FBXConvert::to_vector3(base->uv_transform.scale));
}

void FBXDocument::_apply_metal_rough(Ref<FBXState> in_state_arg, const ufbx_material &in_source, Ref<StandardMaterial3D> in_material) {
	if (!in_source.features.pbr.enabled) {
		return;
	}
	const ufbx_material_map &metalness = in_source.pbr.metalness;
	const ufbx_material_map &roughness = in_source.pbr.roughness;
	in_material->set_metallic(metalness.has_value ? float(metalness.value_real) : 1.0f);
	in_material->set_roughness(roughness.has_value ? float(roughness.value_real) : 1.0f);

	// A map takes over from the value, which then has to be one.
	if (const ufbx_texture *file = file_texture_of(metalness.texture)) {
		in_material->set_texture(BaseMaterial3D::TEXTURE_METALLIC, _get_file_texture(in_state_arg, *file, TEXTURE_TYPE_GENERIC));
		in_material->set_metallic_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_RED);
		in_material->set_metallic(1.0);
	}
	if (const ufbx_texture *file = file_texture_of(roughness.texture)) {
		in_material->set_texture(BaseMaterial3D::TEXTURE_ROUGHNESS, _get_file_texture(in_state_arg, *file, TEXTURE_TYPE_GENERIC));
		in_material->set_roughness_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_RED);
		in_material->set_roughness(1.0);
	}
}

void FBXDocument::_apply_surface_maps(Ref<FBXState> in_state_arg, const ufbx_material &in_source, Ref<StandardMaterial3D> in_material) {
	const ufbx_material_map &normal = in_source.pbr.normal_map;
	if (const ufbx_texture *file = file_texture_of(normal.texture)) {
		in_material->set_texture(BaseMaterial3D::TEXTURE_NORMAL, _get_file_texture(in_state_arg, *file, TEXTURE_TYPE_NORMAL));
		in_material->set_feature(BaseMaterial3D::FEATURE_NORMAL_MAPPING, true);
		if (normal.has_value) {
			in_material->set_normal_scale(normal.value_real);
		}
	}
	if (const ufbx_texture *file = file_texture_of(in_source.pbr.ambient_occlusion.texture)) {
		in_material->set_texture(BaseMaterial3D::TEXTURE_AMBIENT_OCCLUSION, _get_file_texture(in_state_arg, *file, TEXTURE_TYPE_GENERIC));
		in_material->set_ao_texture_channel(BaseMaterial3D::TEXTURE_CHANNEL_RED);
		in_material->set_feature(BaseMaterial3D::FEATURE_AMBIENT_OCCLUSION, true);
	}
	if (in_source.pbr.emission_color.has_value) {
		in_material->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
		in_material->set_emission(map_color(in_source.pbr.emission_color).linear_to_srgb());
		in_material->set_emission_energy_multiplier(float(in_source.pbr.emission_factor.value_real));
	}
	// The emission color adds to the map, so it goes to black.
	if (const ufbx_texture *file = file_texture_of(in_source.pbr.emission_color.texture)) {
		in_material->set_texture(BaseMaterial3D::TEXTURE_EMISSION, _get_file_texture(in_state_arg, *file, TEXTURE_TYPE_GENERIC));
		in_material->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
		in_material->set_emission(Color(0, 0, 0));
	}
}

Error FBXDocument::_parse_materials(Ref<FBXState> in_state_arg) {
	const ufbx_material_list &sources = in_state_arg->scene->materials;
	for (int material_i = 0; material_i < int(sources.count); material_i++) {
		const ufbx_material &source = *sources[material_i];

		Ref<StandardMaterial3D> material;
		material.instantiate();
		material->set_name(source.name.length > 0 ? FBXConvert::to_string(source.name) : vformat("material_%s", itos(material_i)));
		material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		if (source.pbr.base_color.has_value) {
			material->set_albedo(map_color(source.pbr.base_color, source.pbr.base_factor).linear_to_srgb());
		}

		_apply_albedo_map(in_state_arg, source, material);
		_apply_metal_rough(in_state_arg, source, material);
		_apply_surface_maps(in_state_arg, source, material);

		// Single sided stays unless the file enables two sides.
		if (source.features.double_sided.enabled) {
			material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
		}
		in_state_arg->materials.push_back(material);
	}
	print_verbose("Total materials: " + itos(in_state_arg->materials.size()));
	return OK;
}
