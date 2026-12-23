/**************************************************************************/
/*  collada_import_material.cpp                                           */

#include "core/io/resource_loader.h"
#include "editor/import/spatial/collada_import.h"

// Appends the lowest number from 2 up that makes the name new.
String ColladaImport::_take_unique_name(HashSet<String> &r_taken, const String &in_base) {
	String name = in_base;
	for (int number = 2; r_taken.has(name); number++) {
		name = in_base + itos(number);
	}
	r_taken.insert(name);
	return name;
}

// The file of a channel's texture as a project path. Empty when the channel names none.
String ColladaImport::_texture_file(const Collada::Effect &in_effect, const Collada::Effect::Channel &in_channel) {
	if (in_channel.texture.is_empty()) {
		return String();
	}
	const String file = in_effect.get_texture_path(in_channel.texture, collada);
	return file.begins_with("/") ? file.replace_first("/", "res://") : file;
}

// A named texture that will not load is reported, so the import dialog can ask for it.
Ref<Texture2D> ColladaImport::_load_texture(const Collada::Effect &in_effect, const Collada::Effect::Channel &in_channel) {
	const String file = _texture_file(in_effect, in_channel);
	Ref<Texture2D> texture;
	if (!file.is_empty()) {
		texture = ResourceLoader::load(file, "Texture2D");
		if (texture.is_null()) {
			missing_textures.push_back(file.get_file());
		}
	}
	return texture;
}

// Each color channel is a texture or a plain color. The color counts only when the channel names
// no texture, whether or not that texture loads.
void ColladaImport::_set_channels(StandardMaterial3D &r_material, const Collada::Effect &in_effect) {
	if (const Ref<Texture2D> albedo = _load_texture(in_effect, in_effect.diffuse); albedo.is_valid()) {
		r_material.set_texture(StandardMaterial3D::TEXTURE_ALBEDO, albedo);
		r_material.set_albedo(Color(1, 1, 1, 1));
	} else if (in_effect.diffuse.texture.is_empty()) {
		r_material.set_albedo(in_effect.diffuse.color);
	}

	if (const Ref<Texture2D> metallic = _load_texture(in_effect, in_effect.specular); metallic.is_valid()) {
		r_material.set_texture(StandardMaterial3D::TEXTURE_METALLIC, metallic);
		r_material.set_specular(1.0);
	} else if (in_effect.specular.texture.is_empty()) {
		r_material.set_metallic(in_effect.specular.color.get_v());
	}

	if (const Ref<Texture2D> glow = _load_texture(in_effect, in_effect.emission); glow.is_valid()) {
		r_material.set_feature(StandardMaterial3D::FEATURE_EMISSION, true);
		r_material.set_texture(StandardMaterial3D::TEXTURE_EMISSION, glow);
		r_material.set_emission(Color(1, 1, 1, 1));
	} else if (in_effect.emission.texture.is_empty() && in_effect.emission.color != Color()) {
		r_material.set_feature(StandardMaterial3D::FEATURE_EMISSION, true);
		r_material.set_emission(in_effect.emission.color);
	}

	// A missing normal map is not reported.
	if (const String file = _texture_file(in_effect, in_effect.bump); !file.is_empty()) {
		const Ref<Texture2D> normal = ResourceLoader::load(file, "Texture2D");
		if (normal.is_valid()) {
			r_material.set_feature(StandardMaterial3D::FEATURE_NORMAL_MAPPING, true);
			r_material.set_texture(StandardMaterial3D::TEXTURE_NORMAL, normal);
		}
	}
}

Error ColladaImport::_create_material(const String &in_target) {
	RETURN_VALUE_IF(material_cache.has(in_target), ERR_ALREADY_EXISTS);
	RETURN_VALUE_IF(!collada.state.material_map.has(in_target), ERR_INVALID_PARAMETER);
	const Collada::Material &src_mat = collada.state.material_map[in_target];
	RETURN_VALUE_IF(!collada.state.effect_map.has(src_mat.instance_effect), ERR_INVALID_PARAMETER);
	const Collada::Effect &effect = collada.state.effect_map[src_mat.instance_effect];

	Ref<StandardMaterial3D> material;
	material.instantiate();
	String base = src_mat.name.is_empty() ? effect.name : src_mat.name;
	if (base.is_empty()) {
		base = "Material";
	}
	material->set_name(_take_unique_name(material_unique_names, base));

	_set_channels(**material, effect);

	const float roughness = (effect.shininess - 1.0) / 510;
	material->set_roughness(roughness);
	if (effect.double_sided) {
		material->set_cull_mode(StandardMaterial3D::CULL_DISABLED);
	}
	if (effect.unshaded) {
		material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	}

	material_cache[in_target] = material;
	return OK;
}

// The material an instance binds to a symbol of its mesh, built on first use.
// Null when the symbol is not bound or its material cannot be built.
Ref<Material> ColladaImport::_bound_material(const String &in_symbol, const HashMap<String, Collada::NodeGeometry::Material> &in_bindings) {
	const Collada::NodeGeometry::Material *binding = in_bindings.getptr(in_symbol);
	if (!binding) {
		if (!in_symbol.is_empty()) {
			PRINT_WARNING("Collada: Unreferenced material in geometry instance: " + in_symbol);
		}
		return Ref<Material>();
	}
	if (!material_cache.has(binding->target) && _create_material(binding->target) != OK) {
		return Ref<Material>();
	}
	return material_cache[binding->target];
}
