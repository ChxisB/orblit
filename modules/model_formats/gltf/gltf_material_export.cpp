/**************************************************************************/
/*  gltf_material_export.cpp                                              */

#include "gltf_material_export.h"

#include "gltf_extras.h"

#include "scene/resources/image_texture.h"

namespace gltf_material_export {

static Ref<Image> decompressed_copy(const Ref<Image> &in_image) {
	Ref<Image> image = in_image->duplicate();
	if (image->is_compressed()) {
		image->decompress();
	}
	return image;
}

static bool has_image(const Ref<Texture2D> &in_texture) {
	return in_texture.is_valid() && in_texture->get_image().is_valid();
}

// KHR_texture_transform, or nothing when the material leaves its UVs alone.
static Dictionary uv1_transform(const Ref<BaseMaterial3D> &in_material) {
	const Vector3 offset = in_material->get_uv1_offset();
	const Vector3 scale = in_material->get_uv1_scale();
	Dictionary transform;
	// Orblit has no texture rotation to write.
	if (Vector2(offset.x, offset.y) != Vector2(0.0, 0.0)) {
		transform["offset"] = Array{ offset.x, offset.y };
	}
	if (Vector2(scale.x, scale.y) != Vector2(1.0, 1.0)) {
		transform["scale"] = Array{ scale.x, scale.y };
	}
	Dictionary extensions;
	if (!transform.is_empty()) {
		extensions["KHR_texture_transform"] = transform;
	}
	return extensions;
}

// A material without a name takes the name of its file.
static String name_of(const Ref<Material> &in_material) {
	String name = in_material->get_name();
	if (!name.is_empty()) {
		return name;
	}
	const String path = in_material->get_path();
	if (!path.is_empty() && !path.contains("::")) {
		name = path.get_file().get_basename();
	}
	return name;
}

// One texture's part of the packed image, The image is null when unused.
struct Layer {
	Ref<Image> image;
	BaseMaterial3D::TextureChannel channel = BaseMaterial3D::TEXTURE_CHANNEL_RED;

	// A grayscale channel leaves the default value alone.
	float read(int in_x, int in_y) const {
		if (image.is_null() || channel > BaseMaterial3D::TEXTURE_CHANNEL_ALPHA) {
			return 1.0f;
		}
		return image->get_pixel(in_x, in_y)[channel];
	}

	void match_size(const Size2i &in_size) {
		if (image.is_valid() && image->get_size() != in_size) {
			image->resize(in_size.x, in_size.y, Image::INTERPOLATE_LANCZOS);
		}
	}
};

// Occlusion in red, roughness in green and metalness in blue.
static Ref<Image> pack_layers(Layer &io_red, Layer &io_green, Layer &io_blue, const Size2i &in_size) {
	Ref<Image> packed;
	packed.instantiate();
	packed->initialize_data(in_size.x, in_size.y, false, Image::FORMAT_RGBA8);
	io_red.match_size(in_size);
	io_green.match_size(in_size);
	io_blue.match_size(in_size);
	for (int y = 0; y < in_size.y; y++) {
		for (int x = 0; x < in_size.x; x++) {
			packed->set_pixel(x, y, Color(io_red.read(x, y), io_green.read(x, y), io_blue.read(x, y)));
		}
	}
	packed->generate_mipmaps();
	return packed;
}

// Stored normal maps hold only red and green. Rebuild blue from them.
static void rebuild_blue(const Ref<Image> &in_normals) {
	for (int y = 0; y < in_normals->get_height(); y++) {
		for (int x = 0; x < in_normals->get_width(); x++) {
			Color color = in_normals->get_pixel(x, y);
			const Vector2 xy = Vector2(color.r, color.g) * 2.0f - Vector2(1.0f, 1.0f);
			color.b = Math::sqrt(MAX(0.0f, 1.0f - xy.dot(xy)));
			in_normals->set_pixel(x, y, color);
		}
	}
}

} // namespace gltf_material_export

Error GLTFDocument::_serialize_materials(Ref<GLTFState> in_state_arg) {
	GLTFMaterialExport exporter(*this, in_state_arg);
	return exporter.run();
}

Error GLTFMaterialExport::run() {
	Array materials;
	for (int i = 0; i < _state->materials.size(); i++) {
		Dictionary json;
		_export_material(_state->materials[i], json);
		materials.push_back(json);
	}
	if (materials.is_empty()) {
		return OK;
	}
	_state->json["materials"] = materials;
	print_verbose("Total materials: " + itos(_state->materials.size()));
	return OK;
}

// Keys are added in the order they appear in the file.
void GLTFMaterialExport::_export_material(const Ref<Material> &in_material, Dictionary &io_json) {
	if (in_material.is_null()) {
		return;
	}
	Build build;
	build.name = gltf_material_export::name_of(in_material);
	build.json = io_json;
	if (!build.name.is_empty()) {
		build.json["name"] = _document._gen_unique_name(_state, build.name);
	}
	build.material = in_material;
	if (build.material.is_null()) {
		return;
	}
	_write_base_color(build);
	build.metal_rough["metallicFactor"] = build.material->get_metallic();
	build.metal_rough["roughnessFactor"] = build.material->get_roughness();
	if (_document._image_format != "None") {
		_write_orm(build);
	}
	build.json["pbrMetallicRoughness"] = build.metal_rough;
	_write_normal_map(build);
	_write_emission(build);
	_write_surface_options(build);
	_write_extensions(build);
	gltf_meta_to_extras(in_material, build.json);
}

// Names the texture if it has none, then lists it in the file.
GLTFTextureIndex GLTFMaterialExport::_add_texture(const Build &in_build, const Ref<Texture2D> &in_texture, const String &in_path, const char *in_suffix) {
	if (in_texture->get_name().is_empty()) {
		in_texture->set_name(in_path.is_empty() ? in_build.name + in_suffix : in_path.get_file().get_basename());
	}
	return _document._set_texture(_state, in_texture, in_build.material->get_texture_filter(), in_build.material->get_flag(BaseMaterial3D::FLAG_USE_TEXTURE_REPEAT));
}

void GLTFMaterialExport::_write_base_color(Build &io_build) {
	const Color albedo = io_build.material->get_albedo().srgb_to_linear();
	io_build.metal_rough["baseColorFactor"] = Array{ albedo.r, albedo.g, albedo.b, albedo.a };
	if (_document._image_format == "None") {
		return;
	}
	const Ref<Texture2D> texture = io_build.material->get_texture(BaseMaterial3D::TEXTURE_ALBEDO);
	if (!gltf_material_export::has_image(texture)) {
		return;
	}
	const GLTFTextureIndex index = _add_texture(io_build, texture, texture->get_path(), "_albedo");
	if (index == -1) {
		return;
	}
	Dictionary reference;
	reference["index"] = index;
	const Dictionary extensions = gltf_material_export::uv1_transform(io_build.material);
	if (!extensions.is_empty()) {
		reference["extensions"] = extensions;
		_state->use_khr_texture_transform = true;
	}
	io_build.metal_rough["baseColorTexture"] = reference;
}

// A material either has separate occlusion, roughness and metalness textures,
// which are packed here, or one ORM texture used as it is.
void GLTFMaterialExport::_write_orm(Build &io_build) {
	OrmSources sources = _find_orm_sources(io_build.material);
	GLTFTextureIndex index = -1;
	if (sources.occlusion || sources.roughness || sources.metallic) {
		index = _pack_orm_texture(io_build, sources);
	} else {
		const Ref<Texture2D> packed = io_build.material->get_texture(BaseMaterial3D::TEXTURE_ORM);
		if (gltf_material_export::has_image(packed)) {
			sources = OrmSources{ true, true, true };
			index = _add_texture(io_build, packed, packed->get_path(), "_orm");
		}
	}
	if (index != -1) {
		_write_orm_references(io_build, sources, index);
	}
}

GLTFMaterialExport::OrmSources GLTFMaterialExport::_find_orm_sources(const Ref<BaseMaterial3D> &in_material) {
	OrmSources sources;
	sources.roughness = gltf_material_export::has_image(in_material->get_texture(BaseMaterial3D::TEXTURE_ROUGHNESS));
	sources.occlusion = in_material->get_feature(BaseMaterial3D::FEATURE_AMBIENT_OCCLUSION) && in_material->get_texture(BaseMaterial3D::TEXTURE_AMBIENT_OCCLUSION).is_valid();
	sources.metallic = gltf_material_export::has_image(in_material->get_texture(BaseMaterial3D::TEXTURE_METALLIC));
	return sources;
}

// Every layer is scaled to one size. The albedo's wins, then metalness,
// roughness and occlusion. The result is named after its file when they all
// share one.
GLTFTextureIndex GLTFMaterialExport::_pack_orm_texture(const Build &in_build, const OrmSources &in_sources) {
	const Ref<BaseMaterial3D> &material = in_build.material;
	HashSet<String> paths;
	Size2i size;
	gltf_material_export::Layer layers[3];
	const struct {
		bool used;
		BaseMaterial3D::TextureParam texture;
		BaseMaterial3D::TextureChannel channel;
	} inputs[3] = {
		{ in_sources.occlusion, BaseMaterial3D::TEXTURE_AMBIENT_OCCLUSION, material->get_ao_texture_channel() },
		{ in_sources.roughness, BaseMaterial3D::TEXTURE_ROUGHNESS, material->get_roughness_texture_channel() },
		{ in_sources.metallic, BaseMaterial3D::TEXTURE_METALLIC, material->get_metallic_texture_channel() },
	};
	for (int i = 0; i < 3; i++) {
		if (!inputs[i].used) {
			continue;
		}
		const Ref<Texture2D> texture = material->get_texture(inputs[i].texture);
		size = Size2i(texture->get_width(), texture->get_height());
		layers[i].image = gltf_material_export::decompressed_copy(texture->get_image());
		layers[i].channel = inputs[i].channel;
		if (!texture->get_path().is_empty()) {
			paths.insert(texture->get_path());
		}
	}
	const Ref<Texture2D> albedo = material->get_texture(BaseMaterial3D::TEXTURE_ALBEDO);
	if (gltf_material_export::has_image(albedo)) {
		size = Size2i(albedo->get_width(), albedo->get_height());
	}
	Ref<ImageTexture> packed;
	packed.instantiate();
	packed->set_image(gltf_material_export::pack_layers(layers[0], layers[1], layers[2], size));
	return _add_texture(in_build, packed, paths.size() == 1 ? *paths.begin() : String(), "_orm");
}

void GLTFMaterialExport::_write_orm_references(Build &io_build, const OrmSources &in_sources, GLTFTextureIndex in_texture) {
	if (in_sources.occlusion) {
		Dictionary occlusion;
		occlusion["index"] = in_texture;
		if (io_build.material->get_flag(BaseMaterial3D::FLAG_AO_ON_UV2)) {
			occlusion["texCoord"] = 1;
		}
		io_build.json["occlusionTexture"] = occlusion;
	}
	if (!in_sources.roughness && !in_sources.metallic) {
		return;
	}
	Dictionary reference;
	reference["index"] = in_texture;
	const Dictionary extensions = gltf_material_export::uv1_transform(io_build.material);
	if (!extensions.is_empty()) {
		reference["extensions"] = extensions;
		_state->use_khr_texture_transform = true;
	}
	io_build.metal_rough["metallicRoughnessTexture"] = reference;
}

void GLTFMaterialExport::_write_normal_map(Build &io_build) {
	const Ref<BaseMaterial3D> &material = io_build.material;
	if (!material->get_feature(BaseMaterial3D::FEATURE_NORMAL_MAPPING) || _document._image_format == "None") {
		return;
	}
	const Ref<Texture2D> source = material->get_texture(BaseMaterial3D::TEXTURE_NORMAL);
	if (!gltf_material_export::has_image(source)) {
		return;
	}
	const Ref<Image> normals = gltf_material_export::decompressed_copy(source->get_image());
	normals->convert(Image::FORMAT_RGBA8);
	gltf_material_export::rebuild_blue(normals);
	Ref<ImageTexture> rebuilt;
	rebuilt.instantiate();
	rebuilt->set_image(normals);
	const GLTFTextureIndex index = _add_texture(io_build, rebuilt, source->get_path(), "_normal");
	if (index == -1) {
		return;
	}
	Dictionary reference;
	reference["scale"] = material->get_normal_scale();
	reference["index"] = index;
	io_build.json["normalTexture"] = reference;
}

void GLTFMaterialExport::_write_emission(Build &io_build) {
	const Ref<BaseMaterial3D> &material = io_build.material;
	if (!material->get_feature(BaseMaterial3D::FEATURE_EMISSION)) {
		return;
	}
	const Color emission = material->get_emission().linear_to_srgb();
	io_build.json["emissiveFactor"] = Array{ emission.r, emission.g, emission.b };
	if (_document._image_format == "None") {
		return;
	}
	const Ref<Texture2D> texture = material->get_texture(BaseMaterial3D::TEXTURE_EMISSION);
	if (!gltf_material_export::has_image(texture)) {
		return;
	}
	const GLTFTextureIndex index = _add_texture(io_build, texture, texture->get_path(), "_emission");
	if (index == -1) {
		return;
	}
	Dictionary reference;
	reference["index"] = index;
	if (material->get_flag(BaseMaterial3D::FLAG_EMISSION_ON_UV2)) {
		reference["texCoord"] = 1;
	}
	io_build.json["emissiveTexture"] = reference;
}

void GLTFMaterialExport::_write_surface_options(Build &io_build) {
	const Ref<BaseMaterial3D> &material = io_build.material;
	if (material->get_cull_mode() == BaseMaterial3D::CULL_DISABLED) {
		io_build.json["doubleSided"] = true;
	}
	if (material->get_transparency() == BaseMaterial3D::TRANSPARENCY_ALPHA_SCISSOR) {
		io_build.json["alphaMode"] = "MASK";
		io_build.json["alphaCutoff"] = material->get_alpha_scissor_threshold();
	} else if (material->get_transparency() != BaseMaterial3D::TRANSPARENCY_DISABLED) {
		io_build.json["alphaMode"] = "BLEND";
	}
}

void GLTFMaterialExport::_write_extensions(Build &io_build) {
	const Ref<BaseMaterial3D> &material = io_build.material;
	Dictionary extensions;
	if (material->get_shading_mode() == BaseMaterial3D::SHADING_MODE_UNSHADED) {
		extensions["KHR_materials_unlit"] = Dictionary();
		_state->add_used_extension("KHR_materials_unlit");
	}
	const float energy = material->get_emission_energy_multiplier();
	if (material->get_feature(BaseMaterial3D::FEATURE_EMISSION) && !Math::is_equal_approx(energy, 1.0f)) {
		Dictionary strength;
		strength["emissiveStrength"] = energy;
		extensions["KHR_materials_emissive_strength"] = strength;
		_state->add_used_extension("KHR_materials_emissive_strength");
	}
	if (!extensions.is_empty()) {
		io_build.json["extensions"] = extensions;
	}
}
