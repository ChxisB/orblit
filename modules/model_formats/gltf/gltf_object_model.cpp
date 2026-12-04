/**************************************************************************/
/*  gltf_object_model.cpp                                                 */

#include "gltf_object_model.h"

#include "extensions/gltf_document_extension.h"
#include "extensions/gltf_light.h"
#include "gltf_document.h"
#include "structures/gltf_camera.h"
#include "structures/gltf_mesh.h"
#include "structures/gltf_node.h"

#include "scene/resources/material.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"

namespace gltf_object_model_detail {

using Property = GLTFObjectModelProperty;

// A value of the glTF Object Model and the engine property that holds it.
// Import finds a row by pointer and export finds it by property.
// https://github.com/KhronosGroup/glTF/blob/main/specification/2.0/ObjectModel.adoc
struct Mapping {
	const char *pointer; // The segments below the glTF object.
	const char *property;
	Variant::Type variant_type;
	Property::GLTFObjectModelType model_type;
};

static constexpr Mapping NODE_MAPPINGS[] = {
	{ "translation", "position", Variant::VECTOR3, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT3 },
	{ "rotation", "quaternion", Variant::QUATERNION, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT4 },
	{ "scale", "scale", Variant::VECTOR3, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT3 },
	{ "matrix", "transform", Variant::TRANSFORM3D, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT4X4 },
	{ "globalMatrix", "global_transform", Variant::TRANSFORM3D, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT4X4 },
	{ "extensions/KHR_node_visibility/visible", "visible", Variant::BOOL, Property::GLTF_OBJECT_MODEL_TYPE_BOOL },
};

// Below `perspective` or `orthographic`. Either projection takes every name,
// and the engine's one `size` is written to both magnifications.
static constexpr Mapping CAMERA_MAPPINGS[] = {
	{ "xmag", "size", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "ymag", "size", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "yfov", "fov", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "zfar", "far", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "znear", "near", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
};

static constexpr Mapping LIGHT_MAPPINGS[] = {
	{ "color", "light_color", Variant::COLOR, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT3 },
	{ "intensity", "light_energy", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "range", "omni_range", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "spot/innerConeAngle", "spot_angle_attenuation", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "spot/outerConeAngle", "spot_angle", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
};

// Spot lights keep their range in a property of their own.
static constexpr Mapping SPOT_MAPPINGS[] = {
	{ "range", "spot_range", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
};

// The closest thing to occlusion strength is how much light the AO blocks.
static constexpr Mapping MATERIAL_MAPPINGS[] = {
	{ "alphaCutoff", "alpha_scissor_threshold", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "emissiveFactor", "emission", Variant::COLOR, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT3 },
	{ "extensions/KHR_materials_emissive_strength/emissiveStrength", "emission_energy_multiplier", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "normalTexture/scale", "normal_scale", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "occlusionTexture/strength", "ao_light_affect", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "pbrMetallicRoughness/baseColorFactor", "albedo_color", Variant::COLOR, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT4 },
	{ "pbrMetallicRoughness/metallicFactor", "metallic", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
	{ "pbrMetallicRoughness/roughnessFactor", "roughness", Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT },
};

// The engine transforms UVs once per material, not once per texture. Import
// lets the base color texture drive UV1, and a texture on UV2 drive UV2.
struct TextureSlot {
	const char *pointer;
	BaseMaterial3D::Flags uv2_flag; // FLAG_MAX for textures that stay on UV1.
	bool imports_uv1;
};

static constexpr TextureSlot TEXTURE_SLOTS[] = {
	{ "occlusionTexture", BaseMaterial3D::FLAG_AO_ON_UV2, false },
	{ "emissiveTexture", BaseMaterial3D::FLAG_EMISSION_ON_UV2, false },
	{ "normalTexture", BaseMaterial3D::FLAG_MAX, false },
	{ "pbrMetallicRoughness/metallicRoughnessTexture", BaseMaterial3D::FLAG_MAX, false },
	{ "pbrMetallicRoughness/baseColorTexture", BaseMaterial3D::FLAG_MAX, true },
};

// KHR_texture_transform also has a rotation, which the engine cannot apply.
struct TransformChannel {
	const char *pointer;
	const char *uv1_property;
	const char *uv2_property;
};

static constexpr TransformChannel TRANSFORM_CHANNELS[] = {
	{ "offset", "uv1_offset", "uv2_offset" },
	{ "scale", "uv1_scale", "uv2_scale" },
};

// The segments from `in_from` on, each followed by a slash, so that a prefix
// test matches whole segments.
static String _tail(const PackedStringArray &in_split, int in_from) {
	return String("/").join(in_split.slice(in_from)) + "/";
}

static PackedStringArray _join(const PackedStringArray &in_prefix, const char *in_pointer) {
	PackedStringArray pointer = in_prefix;
	pointer.append_array(String(in_pointer).split("/"));
	return pointer;
}

template <int N>
static const Mapping *_find_by_pointer(const Mapping (&in_mappings)[N], const String &in_tail) {
	for (const Mapping &mapping : in_mappings) {
		if (in_tail.begins_with(String(mapping.pointer) + "/")) {
			return &mapping;
		}
	}
	return nullptr;
}

static void _set_types(const Mapping &in_mapping, Ref<Property> &io_property) {
	io_property->set_types(in_mapping.variant_type, in_mapping.model_type);
	// glTF stores both of these as angles in radians.
	const String property = in_mapping.property;
	if (property == "fov") {
		GLTFCamera::set_fov_conversion_expressions(io_property);
	} else if (property == "spot_angle_attenuation") {
		GLTFLight::set_cone_inner_attenuation_conversion_expressions(io_property);
	}
}

static void _map_to(const Mapping &in_mapping, const EntityPath &in_path, Ref<Property> &io_property) {
	io_property->append_path_to_property(in_path, in_mapping.property);
	_set_types(in_mapping, io_property);
}

template <int N>
static void _write_mappings(const Mapping (&in_mappings)[N], const PackedStringArray &in_prefix, const String &in_property, Ref<Property> &io_result, Vector<PackedStringArray> &io_pointers) {
	for (const Mapping &mapping : in_mappings) {
		if (in_property == mapping.property) {
			io_pointers.push_back(_join(in_prefix, mapping.pointer));
			_set_types(mapping, io_result);
		}
	}
}

static bool _has_texture(const Dictionary &in_material, const char *in_pointer) {
	const PackedStringArray keys = String(in_pointer).split("/");
	Dictionary parent = in_material;
	if (keys.size() > 1) {
		parent = in_material.get(keys[0], Dictionary());
	}
	return parent.has(keys[keys.size() - 1]);
}

// Follows object properties as far as the path goes. A null object ends the
// walk and leaves no target.
static const Object *_walk_to_target(const Object *in_node, const Vector<StringName> &in_subpath, int &out_depth) {
	out_depth = 0;
	const Object *target = in_node;
	for (int i = 0; i < in_subpath.size() - 1; i++) {
		const Variant value = target->get(in_subpath[i]);
		if (value.get_type() != Variant::OBJECT) {
			break;
		}
		target = value;
		if (!target) {
			break;
		}
		out_depth++;
	}
	return target;
}

} // namespace gltf_object_model_detail

using namespace gltf_object_model_detail;

EntityPath GLTFObjectModel::_find_material_path(const Ref<GLTFState> &in_state, const Ref<Material> &in_material) {
	for (int mesh_index = 0; mesh_index < in_state->meshes.size(); mesh_index++) {
		const TypedArray<Material> materials = in_state->meshes[mesh_index]->get_instance_materials();
		for (int surface = 0; surface < materials.size(); surface++) {
			if (materials[surface] != Variant(in_material)) {
				continue;
			}
			for (const Ref<GLTFNode> &node : in_state->nodes) {
				if (node->mesh == mesh_index) {
					// For example `MyNode:mesh:surface_0/material`.
					const Vector<StringName> subpath = { "mesh", "surface_" + itos(surface) + "/material" };
					return EntityPath(node->get_scene_node_path(in_state).get_names(), subpath, false);
				}
			}
		}
	}
	return EntityPath();
}

bool GLTFObjectModel::_try_map_node(Import &io_import) {
	const int index = io_import.split[1].to_int();
	RETURN_VALUE_IF_BAD_INDEX_MSG(index, io_import.state->nodes.size(), false, vformat("glTF: Unable to find node %d for JSON pointer '%s'.", index, io_import.json_pointer));
	const EntityPath path = io_import.state->nodes[index]->get_scene_node_path(io_import.state);
	io_import.partial_paths.append(path);
	const String &property = io_import.split[2];
	RETURN_VALUE_IF(property == "extensions" && io_import.split.size() < 5, false);
	// The engine exposes one property per blend shape and none for the whole
	// list, which the animation importer handles by itself.
	if (property == "weights" && io_import.split.size() > 3) {
		io_import.result->append_path_to_property(path, "blend_shapes/morph_" + io_import.split[3]);
		io_import.result->set_types(Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT);
		return true;
	}
	const Mapping *mapping = _find_by_pointer(NODE_MAPPINGS, _tail(io_import.split, 2));
	if (mapping) {
		_map_to(*mapping, path, io_import.result);
	}
	return true;
}

bool GLTFObjectModel::_try_map_camera(Import &io_import) {
	const int index = io_import.split[1].to_int();
	const bool is_projection = io_import.split[2] == "orthographic" || io_import.split[2] == "perspective";
	for (const Ref<GLTFNode> &node : io_import.state->nodes) {
		if (node->camera != index) {
			continue;
		}
		const EntityPath path = node->get_scene_node_path(io_import.state);
		io_import.partial_paths.append(path);
		if (!is_projection) {
			continue;
		}
		RETURN_VALUE_IF(io_import.split.size() < 4, false);
		io_import.result->set_types(Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT);
		const Mapping *mapping = _find_by_pointer(CAMERA_MAPPINGS, _tail(io_import.split, 3));
		if (mapping) {
			_map_to(*mapping, path, io_import.result);
		}
	}
	return true;
}

bool GLTFObjectModel::_try_map_texture_transform(Import &io_import, const Ref<Material> &in_material, const EntityPath &in_material_path) {
	const Ref<BaseMaterial3D> base_material = in_material;
	const String tail = _tail(io_import.split, 2);
	for (const TextureSlot &slot : TEXTURE_SLOTS) {
		if (!tail.begins_with(String(slot.pointer) + "/")) {
			continue;
		}
		const bool on_uv2 = slot.uv2_flag != BaseMaterial3D::FLAG_MAX && base_material.is_valid() && base_material->get_flag(slot.uv2_flag);
		if (!on_uv2 && !slot.imports_uv1) {
			return true;
		}
		// The slot is followed by `extensions/KHR_texture_transform/<channel>`.
		const int transform_at = 2 + String(slot.pointer).get_slice_count("/");
		RETURN_VALUE_IF(io_import.split.size() < transform_at + 3, false);
		const String transform = _tail(io_import.split, transform_at);
		for (const TransformChannel &channel : TRANSFORM_CHANNELS) {
			if (transform.begins_with("extensions/KHR_texture_transform/" + String(channel.pointer) + "/")) {
				io_import.result->append_path_to_property(in_material_path, on_uv2 ? channel.uv2_property : channel.uv1_property);
				io_import.result->set_types(Variant::VECTOR3, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT2);
			}
		}
		return true;
	}
	return true;
}

bool GLTFObjectModel::_try_map_material(Import &io_import) {
	const int index = io_import.split[1].to_int();
	RETURN_VALUE_IF_BAD_INDEX_MSG(index, io_import.state->materials.size(), false, vformat("glTF: Unable to find material %d for JSON pointer '%s'.", index, io_import.json_pointer));
	const Ref<Material> material = io_import.state->materials[index];
	const EntityPath path = _find_material_path(io_import.state, material);
	if (path.is_empty()) {
		PRINT_WARNING(vformat("glTF: Unable to find a path to the material %d for JSON pointer '%s'. This is likely bad data but it's also possible this is intentional. Continuing anyway.", index, io_import.json_pointer));
		return true;
	}
	io_import.partial_paths.append(path);
	const Mapping *mapping = _find_by_pointer(MATERIAL_MAPPINGS, _tail(io_import.split, 2));
	if (mapping) {
		_map_to(*mapping, path, io_import.result);
		return true;
	}
	if (io_import.split[2] == "extensions") {
		RETURN_VALUE_IF(io_import.split.size() < 5, false);
		return true;
	}
	RETURN_VALUE_IF(io_import.split.size() < 4, false);
	return _try_map_texture_transform(io_import, material, path);
}

bool GLTFObjectModel::_try_map_light(Import &io_import) {
	const PackedStringArray &split = io_import.split;
	if (split[1] != "KHR_lights_punctual" || split[2] != "lights" || split.size() <= 4) {
		return true;
	}
	const int index = split[3].to_int();
	RETURN_VALUE_IF_BAD_INDEX_MSG(index, io_import.state->lights.size(), false, vformat("glTF: Unable to find light %d for JSON pointer '%s'.", index, io_import.json_pointer));
	const String tail = _tail(split, 4);
	const Mapping *mapping = io_import.state->lights[index]->light_type == "spot" ? _find_by_pointer(SPOT_MAPPINGS, tail) : nullptr;
	if (!mapping) {
		mapping = _find_by_pointer(LIGHT_MAPPINGS, tail);
	}
	for (const Ref<GLTFNode> &node : io_import.state->nodes) {
		if (node->light != index) {
			continue;
		}
		const EntityPath path = node->get_scene_node_path(io_import.state);
		io_import.partial_paths.append(path);
		io_import.result->set_types(Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT);
		RETURN_VALUE_IF(split[4] == "spot" && split.size() < 6, false);
		if (mapping) {
			_map_to(*mapping, path, io_import.result);
		}
	}
	return true;
}

// A mesh pointer is left to extensions, with the path to its first user.
void GLTFObjectModel::_map_mesh(Import &io_import) {
	const int index = io_import.split[1].to_int();
	for (const Ref<GLTFNode> &node : io_import.state->nodes) {
		if (node->mesh == index) {
			const Vector<StringName> subpath = { "mesh" };
			io_import.partial_paths.append(EntityPath(node->get_scene_node_path(io_import.state).get_names(), subpath, false));
			return;
		}
	}
}

bool GLTFObjectModel::_try_map(Import &io_import) {
	const String &owner = io_import.split[0];
	if (owner == "nodes") {
		return _try_map_node(io_import);
	}
	if (owner == "cameras") {
		return _try_map_camera(io_import);
	}
	if (owner == "materials") {
		return _try_map_material(io_import);
	}
	if (owner == "extensions") {
		return _try_map_light(io_import);
	}
	if (owner == "meshes") {
		_map_mesh(io_import);
	}
	return true;
}

// An extension sees the split pointer and the partial path. For
// `/nodes/3/extensions/MY_ext/prop` it only has to resolve `MY_ext/prop`.
void GLTFObjectModel::_map_through_extensions(Import &io_import) {
	Ref<Property> &result = io_import.result;
	for (const Ref<GLTFDocumentExtension> &extension : GLTFDocument::get_all_gltf_document_extensions()) {
		result = extension->import_object_model_property(io_import.state, io_import.split, io_import.partial_paths);
		if (result.is_valid() && result->has_node_paths()) {
			if (!result->has_json_pointers()) {
				result->set_json_pointers({ io_import.split });
			}
			return;
		}
	}
	if (result.is_valid() && result->has_node_paths()) {
		return;
	}
	if (io_import.split.has("KHR_texture_transform")) {
		PRINT_WARNING_VERBOSE(vformat("glTF: Texture transforms are only supported per material in Orblit. All KHR_texture_transform properties will be ignored except for the albedo texture. Ignoring JSON pointer '%s'.", io_import.json_pointer));
	} else {
		PRINT_WARNING(vformat("glTF: Animation contained JSON pointer '%s' which could not be resolved. This property will not be animated.", io_import.json_pointer));
	}
}

Ref<GLTFObjectModelProperty> GLTFObjectModel::import_property(const Ref<GLTFState> &in_state, const String &in_json_pointer) {
	RETURN_VALUE_IF_MSG(in_state.is_null(), Ref<Property>(), "Cannot import object model property because GLTFState is null.");
	if (in_state->object_model_properties.has(in_json_pointer)) {
		return in_state->object_model_properties[in_json_pointer];
	}
	Import import{ in_state, in_json_pointer, in_json_pointer.split("/", false), {}, {} };
	RETURN_VALUE_IF_MSG(import.split.size() < 3, Ref<Property>(), "glTF: Cannot use JSON pointer '" + in_json_pointer + "' because it does not contain enough elements. The only animatable properties are at least 3 levels deep (ex: '/nodes/0/translation' or '/materials/0/emissiveFactor').");
	import.result.instantiate();
	import.result->set_json_pointers({ import.split });
	if (!_try_map(import)) {
		return import.result;
	}
	if (!import.result->has_node_paths()) {
		_map_through_extensions(import);
	}
	in_state->object_model_properties[in_json_pointer] = import.result;
	return import.result;
}

bool GLTFObjectModel::_try_write_texture_transform(Export &io_export, int in_material_index, const char *in_channel, bool in_uv2) {
	const Array material_dicts = io_export.state->json.get("materials", Array());
	RETURN_VALUE_IF_BAD_INDEX(in_material_index, material_dicts.size(), false);
	const Dictionary material_dict = material_dicts[in_material_index];
	const Ref<BaseMaterial3D> material = io_export.state->materials[in_material_index];
	const PackedStringArray prefix = { "materials", itos(in_material_index) };
	// The engine's one transform drives every texture on that UV set.
	for (const TextureSlot &slot : TEXTURE_SLOTS) {
		const bool on_uv2 = slot.uv2_flag != BaseMaterial3D::FLAG_MAX && material->get_flag(slot.uv2_flag);
		if (on_uv2 == in_uv2 && _has_texture(material_dict, slot.pointer)) {
			PackedStringArray pointer = _join(prefix, slot.pointer);
			pointer.append_array({ "extensions", "KHR_texture_transform", in_channel });
			io_export.pointers.push_back(pointer);
		}
	}
	io_export.result->set_types(Variant::VECTOR3, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT2);
	return true;
}

bool GLTFObjectModel::_try_write_material(Export &io_export) {
	for (int i = 0; i < io_export.state->materials.size(); i++) {
		if (io_export.state->materials[i].ptr() != io_export.target) {
			continue;
		}
		_write_mappings(MATERIAL_MAPPINGS, { "materials", itos(i) }, io_export.property, io_export.result, io_export.pointers);
		for (const TransformChannel &channel : TRANSFORM_CHANNELS) {
			const bool is_uv2 = io_export.property == channel.uv2_property;
			if (is_uv2 || io_export.property == channel.uv1_property) {
				return _try_write_texture_transform(io_export, i, channel.pointer, is_uv2);
			}
		}
		break;
	}
	return true;
}

void GLTFObjectModel::_write_node(Export &io_export) {
	const Ref<GLTFNode> node = io_export.state->nodes[io_export.node_index];
	const String node_index = itos(io_export.node_index);
	const Camera3D *camera = Object::cast_to<Camera3D>(io_export.target);
	if (camera && node->camera >= 0) {
		const String projection = camera->get_projection() == Camera3D::PROJECTION_PERSPECTIVE ? "perspective" : "orthographic";
		io_export.result->set_types(Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT);
		_write_mappings(CAMERA_MAPPINGS, { "cameras", itos(node->camera), projection }, io_export.property, io_export.result, io_export.pointers);
	} else if (Object::cast_to<Light3D>(io_export.target) && node->light >= 0) {
		const PackedStringArray prefix = { "extensions", "KHR_lights_punctual", "lights", itos(node->light) };
		io_export.result->set_types(Variant::FLOAT, Property::GLTF_OBJECT_MODEL_TYPE_FLOAT);
		_write_mappings(LIGHT_MAPPINGS, prefix, io_export.property, io_export.result, io_export.pointers);
		_write_mappings(SPOT_MAPPINGS, prefix, io_export.property, io_export.result, io_export.pointers);
	} else if (Object::cast_to<MeshInstance3D>(io_export.target) && io_export.property.begins_with("blend_shapes/morph_")) {
		io_export.pointers.push_back({ "nodes", node_index, "weights", io_export.property.trim_prefix("blend_shapes/morph_") });
	}
	// Cameras, lights and meshes are nodes too, so their transform falls here.
	if (io_export.pointers.is_empty() && Object::cast_to<Entity3D>(io_export.target)) {
		_write_mappings(NODE_MAPPINGS, { "nodes", node_index }, io_export.property, io_export.result, io_export.pointers);
	}
}

Ref<GLTFObjectModelProperty> GLTFObjectModel::export_property(const Ref<GLTFState> &in_state, const EntityPath &in_node_path, const Entity *in_node, GLTFNodeIndex in_node_index) {
	const Vector<StringName> subpath = in_node_path.get_subnames();
	RETURN_VALUE_IF_MSG(subpath.is_empty(), Ref<Property>(), "glTF: Cannot export empty property. No property was specified in the EntityPath: " + String(in_node_path));
	int depth = 0;
	Export data{ in_state, in_node_index, _walk_to_target(in_node, subpath, depth), {}, {}, {} };
	data.property = subpath[depth];
	data.result.instantiate();
	data.result->set_node_paths({ in_node_path });
	if (!Object::cast_to<BaseMaterial3D>(data.target)) {
		_write_node(data);
	} else if (!_try_write_material(data)) {
		return data.result;
	}
	if (!data.pointers.is_empty()) {
		data.result->set_json_pointers(data.pointers);
		return data.result;
	}
	for (const Ref<GLTFDocumentExtension> &extension : GLTFDocument::get_all_gltf_document_extensions()) {
		data.result = extension->export_object_model_property(in_state, in_node_path, in_node, in_node_index, data.target, depth);
		if (data.result.is_valid() && data.result->has_json_pointers()) {
			if (!data.result->has_node_paths()) {
				data.result->set_node_paths({ in_node_path });
			}
			break;
		}
	}
	return data.result;
}
