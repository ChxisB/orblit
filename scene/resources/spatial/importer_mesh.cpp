/**************************************************************************/
/*  importer_mesh.cpp                                                     */

#include "importer_mesh.h"

#include "core/object/class_registry.h"

String ImporterMesh::validate_blend_shape_name(const String &in_name_arg) {
	return in_name_arg.replace_char(':', '_');
}

void ImporterMesh::add_blend_shape(const String &in_name_arg) {
	RETURN_IF(surfaces.size() > 0);
	blend_shapes.push_back(validate_blend_shape_name(in_name_arg));
}

int ImporterMesh::get_blend_shape_count() const {
	return blend_shapes.size();
}

String ImporterMesh::get_blend_shape_name(int in_blend_shape) const {
	RETURN_VALUE_IF_BAD_INDEX(in_blend_shape, blend_shapes.size(), String());
	return blend_shapes[in_blend_shape];
}

void ImporterMesh::set_blend_shape_mode(Mesh::BlendShapeMode in_blend_shape_mode) {
	blend_shape_mode = in_blend_shape_mode;
}

Mesh::BlendShapeMode ImporterMesh::get_blend_shape_mode() const {
	return blend_shape_mode;
}

Array ImporterMesh::Surface::blend_shape_arrays() const {
	Array result;
	for (const BlendShape &shape : blend_shape_data) {
		result.push_back(shape.arrays);
	}
	return result;
}

Dictionary ImporterMesh::Surface::lod_dictionary() const {
	Dictionary result;
	for (const LOD &lod : lods) {
		result[lod.distance] = lod.indices;
	}
	return result;
}

void ImporterMesh::add_surface(Mesh::PrimitiveType in_primitive, const Array &in_arrays, const TypedArray<Array> &in_blend_shapes, const Dictionary &in_lods, const Ref<Material> &in_material, const String &in_surface_name, const uint64_t in_flags_arg) {
	RETURN_IF(in_blend_shapes.size() != blend_shapes.size());
	RETURN_IF(in_arrays.size() != Mesh::ARRAY_MAX);
	const int vertex_count = Vector<Vector3>(in_arrays[Mesh::ARRAY_VERTEX]).size();
	RETURN_IF(vertex_count == 0);

	Surface surface{ in_primitive, in_arrays, {}, {}, in_material, in_surface_name, in_flags_arg };
	for (int i = 0; i < blend_shapes.size(); i++) {
		const Array bsdata = in_blend_shapes[i];
		RETURN_IF(bsdata.size() != Mesh::ARRAY_MAX);
		const Vector<Vector3> vertex_data = bsdata[Mesh::ARRAY_VERTEX];
		RETURN_IF(vertex_data.size() != vertex_count);
		surface.blend_shape_data.push_back({ bsdata });
	}

	// The keys of the dictionary are the distances at which each level takes over.
	for (const KeyValue<Variant, Variant> &kv : in_lods) {
		CONTINUE_IF(!kv.key.is_num());
		const Surface::LOD lod{ kv.value, kv.key };
		CONTINUE_IF(lod.indices.is_empty());
		surface.lods.push_back(lod);
	}

	surfaces.push_back(surface);
	mesh.unref();
}

int ImporterMesh::get_surface_count() const {
	return surfaces.size();
}

Mesh::PrimitiveType ImporterMesh::get_surface_primitive_type(int in_surface) {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), Mesh::PRIMITIVE_MAX);
	return surfaces[in_surface].primitive;
}
Array ImporterMesh::get_surface_arrays(int in_surface) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), Array());
	return surfaces[in_surface].arrays;
}
String ImporterMesh::get_surface_name(int in_surface) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), String());
	return surfaces[in_surface].name;
}
void ImporterMesh::set_surface_name(int in_surface, const String &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_surface, surfaces.size());
	surfaces.write[in_surface].name = in_name_arg;
	mesh.unref();
}

Array ImporterMesh::get_surface_blend_shape_arrays(int in_surface, int in_blend_shape) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), Array());
	RETURN_VALUE_IF_BAD_INDEX(in_blend_shape, surfaces[in_surface].blend_shape_data.size(), Array());
	return surfaces[in_surface].blend_shape_data[in_blend_shape].arrays;
}
int ImporterMesh::get_surface_lod_count(int in_surface) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), 0);
	return surfaces[in_surface].lods.size();
}
Vector<int> ImporterMesh::get_surface_lod_indices(int in_surface, int in_lod) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), Vector<int>());
	RETURN_VALUE_IF_BAD_INDEX(in_lod, surfaces[in_surface].lods.size(), Vector<int>());

	return surfaces[in_surface].lods[in_lod].indices;
}

float ImporterMesh::get_surface_lod_size(int in_surface, int in_lod) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), 0);
	RETURN_VALUE_IF_BAD_INDEX(in_lod, surfaces[in_surface].lods.size(), 0);
	return surfaces[in_surface].lods[in_lod].distance;
}

uint64_t ImporterMesh::get_surface_format(int in_surface) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), 0);
	return surfaces[in_surface].flags;
}

Ref<Material> ImporterMesh::get_surface_material(int in_surface) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), Ref<Material>());
	return surfaces[in_surface].material;
}

void ImporterMesh::set_surface_material(int in_surface, const Ref<Material> &in_material) {
	RETURN_IF_BAD_INDEX(in_surface, surfaces.size());
	surfaces.write[in_surface].material = in_material;
	mesh.unref();
}

bool ImporterMesh::has_mesh() const {
	return mesh.is_valid();
}

void ImporterMesh::_append_to_mesh(const Surface &in_surface) {
	mesh->add_surface_from_arrays(in_surface.primitive, in_surface.arrays, in_surface.blend_shape_arrays(), in_surface.lod_dictionary(), in_surface.flags);
	const int added = mesh->get_surface_count() - 1;
	if (in_surface.material.is_valid()) {
		mesh->surface_set_material(added, in_surface.material);
	}
	if (!in_surface.name.is_empty()) {
		mesh->surface_set_name(added, in_surface.name);
	}
}

Ref<ArrayMesh> ImporterMesh::get_mesh(const Ref<ArrayMesh> &in_base) {
	RETURN_VALUE_IF(surfaces.is_empty(), Ref<ArrayMesh>());
	// Built once. Every change to the surfaces drops it.
	if (mesh.is_valid()) {
		return mesh;
	}

	mesh = in_base;
	if (mesh.is_null()) {
		mesh.instantiate();
	}
	mesh->set_name(get_name());
	if (has_meta("import_id")) {
		mesh->set_meta("import_id", get_meta("import_id"));
	}
	// Surfaces are checked against the shape list, so the shapes go in first.
	for (const String &shape : blend_shapes) {
		mesh->add_blend_shape(shape);
	}
	mesh->set_blend_shape_mode(blend_shape_mode);
	for (const Surface &surface : surfaces) {
		_append_to_mesh(surface);
	}
	mesh->set_lightmap_size_hint(lightmap_size_hint);
	if (shadow_mesh.is_valid()) {
		mesh->set_shadow_mesh(shadow_mesh->get_mesh());
	}
	return mesh;
}

Ref<ImporterMesh> ImporterMesh::from_mesh(const Ref<Mesh> &in_mesh) {
	Ref<ImporterMesh> result;
	result.instantiate();
	if (in_mesh.is_null()) {
		return result;
	}

	// Only an ArrayMesh knows surface names and the blend shape mode.
	const Ref<ArrayMesh> array_mesh = in_mesh;
	const int shape_count = in_mesh->get_blend_shape_count();
	if (shape_count > 0) {
		result->set_blend_shape_mode(array_mesh.is_valid() ? array_mesh->get_blend_shape_mode() : Mesh::BLEND_SHAPE_MODE_NORMALIZED);
		for (int i = 0; i < shape_count; i++) {
			result->add_blend_shape(in_mesh->get_blend_shape_name(i));
		}
	}

	for (int i = 0; i < in_mesh->get_surface_count(); i++) {
		const Ref<Material> material = in_mesh->surface_get_material(i);
		String name = array_mesh.is_valid() ? array_mesh->surface_get_name(i) : String();
		if (name.is_empty() && material.is_valid()) {
			name = material->get_name();
		}
		result->add_surface(in_mesh->surface_get_primitive_type(i), in_mesh->surface_get_arrays(i), in_mesh->surface_get_blend_shape_arrays(i), in_mesh->surface_get_lods(i), material, name, in_mesh->surface_get_format(i));
	}

	result->merge_meta_from(*in_mesh);
	result->set_name(in_mesh->get_name());
	return result;
}

void ImporterMesh::clear() {
	surfaces.clear();
	blend_shapes.clear();
	mesh.unref();
}

void ImporterMesh::_set_data(const Dictionary &in_data_arg) {
	clear();
	if (in_data_arg.has("blend_shape_names")) {
		blend_shapes = in_data_arg["blend_shape_names"];
	}
	const Array surface_arr = in_data_arg.get("surfaces", Array());
	for (int i = 0; i < surface_arr.size(); i++) {
		const Dictionary s = surface_arr[i];
		CONTINUE_IF(!s.has("primitive"));
		CONTINUE_IF(!s.has("arrays"));
		const Mesh::PrimitiveType prim = Mesh::PrimitiveType(int(s["primitive"]));
		CONTINUE_IF(prim >= Mesh::PRIMITIVE_MAX);

		// _get_data writes "blend_shapes". "b_shapes" is accepted in case data was made to match it.
		const Array shapes = s.get("blend_shapes", s.get("b_shapes", Array()));
		const Ref<Material> material = s.get("material", Ref<Material>());
		add_surface(prim, s["arrays"], shapes, s.get("lods", Dictionary()), material, s.get("name", String()), s.get("flags", 0));
	}
}

Dictionary ImporterMesh::_get_data() const {
	Dictionary data;
	if (!blend_shapes.is_empty()) {
		data["blend_shape_names"] = blend_shapes;
	}
	// The key order is what gets saved, so it must not move.
	Array surface_arr;
	for (const Surface &surface : surfaces) {
		Dictionary d;
		d["primitive"] = surface.primitive;
		d["arrays"] = surface.arrays;
		if (!surface.blend_shape_data.is_empty()) {
			d["blend_shapes"] = surface.blend_shape_arrays();
		}
		if (!surface.lods.is_empty()) {
			d["lods"] = surface.lod_dictionary();
		}
		if (surface.material.is_valid()) {
			d["material"] = surface.material;
		}
		if (!surface.name.is_empty()) {
			d["name"] = surface.name;
		}
		d["flags"] = surface.flags;
		surface_arr.push_back(d);
	}
	data["surfaces"] = surface_arr;
	return data;
}

void ImporterMesh::set_lightmap_size_hint(const Size2i &in_size_arg) {
	lightmap_size_hint = in_size_arg;
}

Size2i ImporterMesh::get_lightmap_size_hint() const {
	return lightmap_size_hint;
}

void ImporterMesh::register_members() {
	ClassRegistry::bind_static_method("ImporterMesh", D_METHOD("merge_importer_meshes", "importer_meshes", "relative_transforms", "deduplicate_surfaces"), &ImporterMesh::merge_importer_meshes, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("add_blend_shape", "name"), &ImporterMesh::add_blend_shape);
	ClassRegistry::bind_method(D_METHOD("get_blend_shape_count"), &ImporterMesh::get_blend_shape_count);
	ClassRegistry::bind_method(D_METHOD("get_blend_shape_name", "blend_shape_idx"), &ImporterMesh::get_blend_shape_name);

	ClassRegistry::bind_method(D_METHOD("set_blend_shape_mode", "mode"), &ImporterMesh::set_blend_shape_mode);
	ClassRegistry::bind_method(D_METHOD("get_blend_shape_mode"), &ImporterMesh::get_blend_shape_mode);

	ClassRegistry::bind_method(D_METHOD("add_surface", "primitive", "arrays", "blend_shapes", "lods", "material", "name", "flags"), &ImporterMesh::add_surface, DEFVAL(TypedArray<Array>()), DEFVAL(Dictionary()), DEFVAL(Ref<Material>()), DEFVAL(String()), DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("get_surface_count"), &ImporterMesh::get_surface_count);
	ClassRegistry::bind_method(D_METHOD("get_surface_primitive_type", "surface_idx"), &ImporterMesh::get_surface_primitive_type);
	ClassRegistry::bind_method(D_METHOD("get_surface_name", "surface_idx"), &ImporterMesh::get_surface_name);
	ClassRegistry::bind_method(D_METHOD("get_surface_arrays", "surface_idx"), &ImporterMesh::get_surface_arrays);
	ClassRegistry::bind_method(D_METHOD("get_surface_blend_shape_arrays", "surface_idx", "blend_shape_idx"), &ImporterMesh::get_surface_blend_shape_arrays);
	ClassRegistry::bind_method(D_METHOD("get_surface_lod_count", "surface_idx"), &ImporterMesh::get_surface_lod_count);
	ClassRegistry::bind_method(D_METHOD("get_surface_lod_size", "surface_idx", "lod_idx"), &ImporterMesh::get_surface_lod_size);
	ClassRegistry::bind_method(D_METHOD("get_surface_lod_indices", "surface_idx", "lod_idx"), &ImporterMesh::get_surface_lod_indices);
	ClassRegistry::bind_method(D_METHOD("get_surface_material", "surface_idx"), &ImporterMesh::get_surface_material);
	ClassRegistry::bind_method(D_METHOD("get_surface_format", "surface_idx"), &ImporterMesh::get_surface_format);

	ClassRegistry::bind_method(D_METHOD("set_surface_name", "surface_idx", "name"), &ImporterMesh::set_surface_name);
	ClassRegistry::bind_method(D_METHOD("set_surface_material", "surface_idx", "material"), &ImporterMesh::set_surface_material);

	ClassRegistry::bind_method(D_METHOD("generate_lods", "normal_merge_angle", "normal_split_angle", "bone_transform_array"), &ImporterMesh::_generate_lods_bind);
	ClassRegistry::bind_method(D_METHOD("get_mesh", "base_mesh"), &ImporterMesh::get_mesh, DEFVAL(Ref<ArrayMesh>()));
	ClassRegistry::bind_static_method("ImporterMesh", D_METHOD("from_mesh", "mesh"), &ImporterMesh::from_mesh);
	ClassRegistry::bind_method(D_METHOD("clear"), &ImporterMesh::clear);

	ClassRegistry::bind_method(D_METHOD("_set_data", "data"), &ImporterMesh::_set_data);
	ClassRegistry::bind_method(D_METHOD("_get_data"), &ImporterMesh::_get_data);

	ClassRegistry::bind_method(D_METHOD("set_lightmap_size_hint", "size"), &ImporterMesh::set_lightmap_size_hint);
	ClassRegistry::bind_method(D_METHOD("get_lightmap_size_hint"), &ImporterMesh::get_lightmap_size_hint);

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "_data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_data", "_get_data");
}
