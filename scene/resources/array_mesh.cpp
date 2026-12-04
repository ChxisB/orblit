/**************************************************************************/
/*  array_mesh.cpp                                                        */

#include "core/object/class_registry.h"
#include "scene/resources/mesh.h"
#include "scene/resources/surface_tool.h"
#include "systems/rendering/rendering_system.h"

// Properties of one surface are named like "surface_3/name".
static bool _is_surface_property(const String &in_name) {
	return in_name.begins_with("surface_") && in_name.find_char('/') >= 0;
}

static int _surface_in(const String &in_name) {
	return in_name.substr(8, in_name.find_char('/') - 8).to_int();
}

bool ArrayMesh::_set(const StringName &in_name_arg, const Variant &in_value) {
	const String entry_name = in_name_arg;
	if (!_is_surface_property(entry_name)) {
		return false;
	}
	const String field = entry_name.get_slicec('/', 1);
	if (field == "material") {
		surface_set_material(_surface_in(entry_name), in_value);
	} else if (field == "name") {
		surface_set_name(_surface_in(entry_name), in_value);
	}
	return true;
}

bool ArrayMesh::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const String entry_name = in_name_arg;
	if (_is_generated() || !_is_surface_property(entry_name)) {
		return false;
	}
	const String field = entry_name.get_slicec('/', 1);
	if (field == "material") {
		out_ret = surface_get_material(_surface_in(entry_name));
	} else if (field == "name") {
		out_ret = surface_get_name(_surface_in(entry_name));
	}
	return true;
}

void ArrayMesh::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (_is_generated()) {
		return;
	}
	for (int i = 0; i < surfaces.size(); i++) {
		const String prefix = "surface_" + itos(i);
		const char *materials = surfaces[i].is_2d ? "CanvasItemMaterial,ShaderMaterial" : "BaseMaterial3D,ShaderMaterial";
		in_list_arg->push_back(PropertyInfo(Variant::STRING, prefix + "/name", PROPERTY_HINT_NO_NODEPATH, "", PROPERTY_USAGE_EDITOR));
		in_list_arg->push_back(PropertyInfo(Variant::OBJECT, prefix + "/material", PROPERTY_HINT_RESOURCE_TYPE, materials, PROPERTY_USAGE_EDITOR));
	}
}

void ArrayMesh::_set_blend_shape_names(const PackedStringArray &in_names) {
	RETURN_IF(surfaces.size() > 0);

	blend_shapes.resize(in_names.size());
	for (int i = 0; i < in_names.size(); i++) {
		blend_shapes.write[i] = in_names[i];
	}
	if (mesh.is_valid()) {
		RS::get_singleton()->mesh_set_blend_shape_count(mesh, blend_shapes.size());
	}
}

PackedStringArray ArrayMesh::_get_blend_shape_names() const {
	PackedStringArray names;
	names.resize(blend_shapes.size());
	for (int i = 0; i < blend_shapes.size(); i++) {
		names.write[i] = blend_shapes[i];
	}
	return names;
}

// The saved form of a surface keeps only what it has. The key order is part of
// the saved file.
static Dictionary _geometry_to_saved(const RenderingSystemTypes::SurfaceData &in_surface) {
	Dictionary saved;
	saved["format"] = in_surface.format;
	saved["primitive"] = in_surface.primitive;
	saved["vertex_data"] = in_surface.vertex_data;
	saved["vertex_count"] = in_surface.vertex_count;
	if (in_surface.skin_data.size()) {
		saved["skin_data"] = in_surface.skin_data;
	}
	if (in_surface.attribute_data.size()) {
		saved["attribute_data"] = in_surface.attribute_data;
	}
	saved["aabb"] = in_surface.aabb;
	saved["uv_scale"] = in_surface.uv_scale;
	if (in_surface.index_count) {
		saved["index_data"] = in_surface.index_data;
		saved["index_count"] = in_surface.index_count;
	}
	return saved;
}

static void _add_extras_to_saved(const RenderingSystemTypes::SurfaceData &in_surface, Dictionary &io_saved) {
	Array lods;
	for (const RenderingSystemTypes::SurfaceData::LOD &lod : in_surface.lods) {
		lods.push_back(lod.edge_length);
		lods.push_back(lod.index_data);
	}
	if (lods.size()) {
		io_saved["lods"] = lods;
	}

	Array bone_aabbs;
	for (const AABB &bounds : in_surface.bone_aabbs) {
		bone_aabbs.push_back(bounds);
	}
	if (bone_aabbs.size()) {
		io_saved["bone_aabbs"] = bone_aabbs;
	}

	if (in_surface.blend_shape_data.size()) {
		io_saved["blend_shapes"] = in_surface.blend_shape_data;
	}
}

Array ArrayMesh::_get_surfaces() const {
	Array result;
	if (mesh.is_null()) {
		return result;
	}
	for (int i = 0; i < surfaces.size(); i++) {
		const RenderingSystemTypes::SurfaceData data = RS::get_singleton()->mesh_get_surface(mesh, i);
		Dictionary saved = _geometry_to_saved(data);
		_add_extras_to_saved(data, saved);
		if (surfaces[i].material.is_valid()) {
			saved["material"] = surfaces[i].material;
		}
		if (!surfaces[i].name.is_empty()) {
			saved["name"] = surfaces[i].name;
		}
		if (surfaces[i].is_2d) {
			saved["2d"] = true;
		}
		result.push_back(saved);
	}
	return result;
}

namespace {

// A surface read back from its saved form, before the mesh takes it.
struct LoadedSurface {
	RenderingSystemTypes::SurfaceData data;
	Ref<Material> material;
	String name;
	bool is_2d = false;
};

} // namespace

static bool _try_load_geometry(const Dictionary &in_saved, RenderingSystemTypes::SurfaceData &out_data) {
	RETURN_VALUE_IF(!in_saved.has("format"), false);
	RETURN_VALUE_IF(!in_saved.has("primitive"), false);
	RETURN_VALUE_IF(!in_saved.has("vertex_data"), false);
	RETURN_VALUE_IF(!in_saved.has("vertex_count"), false);
	RETURN_VALUE_IF(!in_saved.has("aabb"), false);
	out_data.format = in_saved["format"];
	out_data.primitive = RenderingSystemEnums::PrimitiveType(int(in_saved["primitive"]));
	out_data.vertex_data = in_saved["vertex_data"];
	out_data.vertex_count = in_saved["vertex_count"];
	out_data.attribute_data = in_saved.get("attribute_data", PackedByteArray());
	out_data.skin_data = in_saved.get("skin_data", PackedByteArray());
	out_data.aabb = in_saved["aabb"];
	if (in_saved.has("uv_scale")) {
		out_data.uv_scale = in_saved["uv_scale"];
	}
	if (in_saved.has("index_data")) {
		RETURN_VALUE_IF(!in_saved.has("index_count"), false);
		out_data.index_data = in_saved["index_data"];
		out_data.index_count = in_saved["index_count"];
	}
	return true;
}

static bool _try_load_extras(const Dictionary &in_saved, RenderingSystemTypes::SurfaceData &io_data) {
	const Array lods = in_saved.get("lods", Array());
	RETURN_VALUE_IF(lods.size() & 1, false); // Pairs of edge length and indices.
	for (int i = 0; i < lods.size(); i += 2) {
		RenderingSystemTypes::SurfaceData::LOD lod;
		lod.edge_length = lods[i];
		lod.index_data = lods[i + 1];
		io_data.lods.push_back(lod);
	}

	const Array bone_aabbs = in_saved.get("bone_aabbs", Array());
	for (const Variant &bounds : bone_aabbs) {
		io_data.bone_aabbs.push_back(bounds);
	}
	io_data.blend_shape_data = in_saved.get("blend_shapes", PackedByteArray());
	return true;
}

static bool _try_load_surface(const Dictionary &in_saved, LoadedSurface &out_surface) {
	if (!_try_load_geometry(in_saved, out_surface.data) || !_try_load_extras(in_saved, out_surface.data)) {
		return false;
	}
	if (in_saved.has("material")) {
		out_surface.material = in_saved["material"];
		if (out_surface.material.is_valid()) {
			out_surface.data.material = out_surface.material->get_rid();
		}
	}
	out_surface.name = in_saved.get("name", String());
	out_surface.is_2d = in_saved.get("2d", false);
	return true;
}

ArrayMesh::Surface ArrayMesh::_describe(const RenderingSystemTypes::SurfaceData &in_data) {
	Surface surface;
	surface.aabb = in_data.aabb;
	surface.format = in_data.format;
	surface.primitive = PrimitiveType(in_data.primitive);
	surface.array_length = in_data.vertex_count;
	surface.index_array_length = in_data.index_count;
	return surface;
}

// Nothing changes unless every surface reads back.
void ArrayMesh::_set_surfaces(const Array &in_surfaces) {
	LocalVector<LoadedSurface> loaded;
	Vector<RenderingSystemTypes::SurfaceData> data;
	for (const Variant &saved : in_surfaces) {
		LoadedSurface surface;
		if (!_try_load_surface(saved, surface)) {
			return;
		}
		data.push_back(surface.data);
		loaded.push_back(surface);
	}

	if (mesh.is_valid()) {
		RS::get_singleton()->mesh_clear(mesh);
		for (const RenderingSystemTypes::SurfaceData &surface : data) {
			RS::get_singleton()->mesh_add_surface(mesh, surface);
		}
	} else {
		// One call for the whole mesh is cheaper and safe off the main thread.
		// This is the usual path while loading.
		mesh = RS::get_singleton()->mesh_create_from_surfaces(data, blend_shapes.size());
		RS::get_singleton()->mesh_set_blend_shape_mode(mesh, (RenderingSystemEnums::BlendShapeMode)blend_shape_mode);
		RS::get_singleton()->mesh_set_path(mesh, get_path());
	}

	surfaces.clear();
	clear_cache();
	for (const LoadedSurface &entry : loaded) {
		Surface surface = _describe(entry.data);
		surface.material = entry.material;
		surface.name = entry.name;
		surface.is_2d = entry.is_2d;
		surfaces.push_back(surface);
	}
	_recompute_aabb();
}

void ArrayMesh::_create_if_empty() const {
	if (!mesh.is_valid()) {
		mesh = RS::get_singleton()->mesh_create();
		RS::get_singleton()->mesh_set_blend_shape_mode(mesh, (RenderingSystemEnums::BlendShapeMode)blend_shape_mode);
		RS::get_singleton()->mesh_set_blend_shape_count(mesh, blend_shapes.size());
		RS::get_singleton()->mesh_set_path(mesh, get_path());
	}
}

void ArrayMesh::_recompute_aabb() {
	aabb = surfaces.is_empty() ? AABB() : surfaces[0].aabb;
	for (int i = 1; i < surfaces.size(); i++) {
		aabb.merge_with(surfaces[i].aabb);
	}
}

void ArrayMesh::reset_state() {
	clear_surfaces();
	clear_blend_shapes();

	aabb = AABB();
	blend_shape_mode = BLEND_SHAPE_MODE_RELATIVE;
	custom_aabb = AABB();
}

// Not bound: surface data has no scripting type.
void ArrayMesh::add_surface(BitField<ArrayFormat> in_format_arg, PrimitiveType in_primitive, const Vector<uint8_t> &in_array, const Vector<uint8_t> &in_attribute_array, const Vector<uint8_t> &in_skin_array, int in_vertex_count, const Vector<uint8_t> &in_index_array, int in_index_count, const AABB &in_aabb_arg, const Vector<uint8_t> &in_blend_shape_data, const Vector<AABB> &in_bone_aabbs, const Vector<RenderingSystemTypes::SurfaceData::LOD> &in_lods, const Vector4 in_uv_scale) {
	RETURN_IF(surfaces.size() == RenderingSystemEnums::MAX_MESH_SURFACES);
	_create_if_empty();

	RenderingSystemTypes::SurfaceData data;
	data.format = in_format_arg;
	data.primitive = RenderingSystemEnums::PrimitiveType(in_primitive);
	data.aabb = in_aabb_arg;
	data.vertex_count = in_vertex_count;
	data.vertex_data = in_array;
	data.attribute_data = in_attribute_array;
	data.skin_data = in_skin_array;
	data.index_count = in_index_count;
	data.index_data = in_index_array;
	data.blend_shape_data = in_blend_shape_data;
	data.bone_aabbs = in_bone_aabbs;
	data.lods = in_lods;
	data.uv_scale = in_uv_scale;

	Surface surface = _describe(data);
	surface.is_2d = in_format_arg & ARRAY_FLAG_USE_2D_VERTICES;
	surfaces.push_back(surface);
	_recompute_aabb();
	RenderingSystem::get_singleton()->mesh_add_surface(mesh, data);

	clear_cache();
	notify_property_list_changed();
	emit_changed();
}

void ArrayMesh::add_surface_from_arrays(PrimitiveType in_primitive, const Array &in_arrays, const TypedArray<Array> &in_blend_shapes, const Dictionary &in_lods, BitField<ArrayFormat> in_flags_arg) {
	RETURN_IF(in_blend_shapes.size() != blend_shapes.size());
	RETURN_IF(in_arrays.size() != ARRAY_MAX);

	RenderingSystemTypes::SurfaceData data;
	const Error err = RS::get_singleton()->mesh_create_surface_data_from_arrays(&data, (RenderingSystemEnums::PrimitiveType)in_primitive, in_arrays, in_blend_shapes, in_lods, in_flags_arg);
	RETURN_IF(err != OK);

	add_surface(data.format, PrimitiveType(data.primitive), data.vertex_data, data.attribute_data, data.skin_data, data.vertex_count, data.index_data, data.index_count, data.aabb, data.blend_shape_data, data.bone_aabbs, data.lods, data.uv_scale);
}

Array ArrayMesh::surface_get_arrays(int in_surface) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), Array());
	return RenderingSystem::get_singleton()->mesh_surface_get_arrays(mesh, in_surface);
}

TypedArray<Array> ArrayMesh::surface_get_blend_shape_arrays(int in_surface) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), TypedArray<Array>());
	return RenderingSystem::get_singleton()->mesh_surface_get_blend_shape_arrays(mesh, in_surface);
}

Dictionary ArrayMesh::surface_get_lods(int in_surface) const {
	RETURN_VALUE_IF_BAD_INDEX(in_surface, surfaces.size(), Dictionary());
	return RenderingSystem::get_singleton()->mesh_surface_get_lods(mesh, in_surface);
}

int ArrayMesh::get_surface_count() const {
	return surfaces.size();
}

// The wanted name with the first number from two that no shape has.
StringName ArrayMesh::_numbered_blend_shape_name(const StringName &in_wanted) const {
	int number = 2;
	StringName entry_name;
	do {
		entry_name = String(in_wanted) + " " + itos(number++);
	} while (blend_shapes.has(entry_name));
	return entry_name;
}

void ArrayMesh::add_blend_shape(const StringName &in_name_arg) {
	RETURN_IF_MSG(surfaces.size(), "Can't add a shape key count if surfaces are already created.");

	blend_shapes.push_back(blend_shapes.has(in_name_arg) ? _numbered_blend_shape_name(in_name_arg) : in_name_arg);
	if (mesh.is_valid()) {
		RS::get_singleton()->mesh_set_blend_shape_count(mesh, blend_shapes.size());
	}
}

int ArrayMesh::get_blend_shape_count() const {
	return blend_shapes.size();
}

StringName ArrayMesh::get_blend_shape_name(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, blend_shapes.size(), StringName());
	return blend_shapes[in_index];
}

void ArrayMesh::set_blend_shape_name(int in_index, const StringName &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_index, blend_shapes.size());

	const int holder = blend_shapes.find(in_name_arg);
	const bool taken = holder != -1 && holder != in_index;
	blend_shapes.write[in_index] = taken ? _numbered_blend_shape_name(in_name_arg) : in_name_arg;
}

void ArrayMesh::clear_blend_shapes() {
	RETURN_IF_MSG(surfaces.size(), "Can't set shape key count if surfaces are already created.");

	blend_shapes.clear();
	if (mesh.is_valid()) {
		RS::get_singleton()->mesh_set_blend_shape_count(mesh, 0);
	}
}

void ArrayMesh::set_blend_shape_mode(BlendShapeMode in_mode) {
	blend_shape_mode = in_mode;
	if (mesh.is_valid()) {
		RS::get_singleton()->mesh_set_blend_shape_mode(mesh, (RenderingSystemEnums::BlendShapeMode)in_mode);
	}
}

ArrayMesh::BlendShapeMode ArrayMesh::get_blend_shape_mode() const {
	return blend_shape_mode;
}

int ArrayMesh::surface_get_array_len(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, surfaces.size(), -1);
	return surfaces[in_idx_arg].array_length;
}

int ArrayMesh::surface_get_array_index_len(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, surfaces.size(), -1);
	return surfaces[in_idx_arg].index_array_length;
}

BitField<Mesh::ArrayFormat> ArrayMesh::surface_get_format(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, surfaces.size(), 0);
	return surfaces[in_idx_arg].format;
}

ArrayMesh::PrimitiveType ArrayMesh::surface_get_primitive_type(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, surfaces.size(), PRIMITIVE_LINES);
	return surfaces[in_idx_arg].primitive;
}

void ArrayMesh::surface_set_material(int in_idx_arg, const Ref<Material> &in_material) {
	RETURN_IF_BAD_INDEX(in_idx_arg, surfaces.size());
	if (surfaces[in_idx_arg].material == in_material) {
		return;
	}
	surfaces.write[in_idx_arg].material = in_material;
	RenderingSystem::get_singleton()->mesh_surface_set_material(mesh, in_idx_arg, in_material.is_null() ? RID() : in_material->get_rid());
	emit_changed();
}

Ref<Material> ArrayMesh::surface_get_material(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, surfaces.size(), Ref<Material>());
	return surfaces[in_idx_arg].material;
}

int ArrayMesh::surface_find_by_name(const String &in_name_arg) const {
	for (int i = 0; i < surfaces.size(); i++) {
		if (surfaces[i].name == in_name_arg) {
			return i;
		}
	}
	return -1;
}

void ArrayMesh::surface_set_name(int in_idx_arg, const String &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, surfaces.size());
	surfaces.write[in_idx_arg].name = in_name_arg;
	emit_changed();
}

String ArrayMesh::surface_get_name(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, surfaces.size(), String());
	return surfaces[in_idx_arg].name;
}

void ArrayMesh::surface_update_vertex_region(int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) {
	RETURN_IF_BAD_INDEX(in_surface, surfaces.size());
	RS::get_singleton()->mesh_surface_update_vertex_region(mesh, in_surface, in_offset_arg, in_data_arg);
	emit_changed();
}

void ArrayMesh::surface_update_attribute_region(int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) {
	RETURN_IF_BAD_INDEX(in_surface, surfaces.size());
	RS::get_singleton()->mesh_surface_update_attribute_region(mesh, in_surface, in_offset_arg, in_data_arg);
	emit_changed();
}

void ArrayMesh::surface_update_skin_region(int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) {
	RETURN_IF_BAD_INDEX(in_surface, surfaces.size());
	RS::get_singleton()->mesh_surface_update_skin_region(mesh, in_surface, in_offset_arg, in_data_arg);
	emit_changed();
}

// Changes the stored box only. The mesh's box and the renderer keep theirs.
void ArrayMesh::surface_set_custom_aabb(int in_idx_arg, const AABB &in_aabb_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, surfaces.size());
	surfaces.write[in_idx_arg].aabb = in_aabb_arg;
	emit_changed();
}

RID ArrayMesh::get_rid() const {
	_create_if_empty();
	return mesh;
}

AABB ArrayMesh::get_aabb() const {
	return aabb;
}

void ArrayMesh::clear_surfaces() {
	if (!mesh.is_valid()) {
		return;
	}
	RS::get_singleton()->mesh_clear(mesh);
	surfaces.clear();
	aabb = AABB();
}

void ArrayMesh::surface_remove(int in_surface) {
	RETURN_IF_BAD_INDEX(in_surface, surfaces.size());
	RS::get_singleton()->mesh_surface_remove(mesh, in_surface);
	surfaces.remove_at(in_surface);

	clear_cache();
	_recompute_aabb();
	notify_property_list_changed();
	emit_changed();
}

void ArrayMesh::set_custom_aabb(const AABB &in_custom) {
	_create_if_empty();
	custom_aabb = in_custom;
	RS::get_singleton()->mesh_set_custom_aabb(mesh, custom_aabb);
	emit_changed();
}

AABB ArrayMesh::get_custom_aabb() const {
	return custom_aabb;
}

// Tangents come from a rebuild of every surface in order.
void ArrayMesh::regen_normal_maps() {
	if (surfaces.is_empty()) {
		return;
	}
	const Ref<ArrayMesh> self(this);
	Vector<Ref<SurfaceTool>> tools;
	Vector<uint64_t> formats;
	for (int i = 0; i < get_surface_count(); i++) {
		Ref<SurfaceTool> tool;
		tool.instantiate();
		tool->create_from(self, i);
		tools.push_back(tool);
		formats.push_back(surface_get_format(i));
	}

	clear_surfaces();
	for (int i = 0; i < tools.size(); i++) {
		tools[i]->generate_tangents();
		tools[i]->commit(self, formats[i]);
	}
}

void ArrayMesh::set_shadow_mesh(const Ref<ArrayMesh> &in_mesh) {
	RETURN_IF_MSG(in_mesh == this, "Cannot set a mesh as its own shadow mesh.");
	shadow_mesh = in_mesh;
	RS::get_singleton()->mesh_set_shadow_mesh(mesh, shadow_mesh.is_valid() ? shadow_mesh->get_rid() : RID());
}

Ref<ArrayMesh> ArrayMesh::get_shadow_mesh() const {
	return shadow_mesh;
}

void ArrayMesh::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_blend_shape", "name"), &ArrayMesh::add_blend_shape);
	ClassRegistry::bind_method(D_METHOD("get_blend_shape_count"), &ArrayMesh::get_blend_shape_count);
	ClassRegistry::bind_method(D_METHOD("get_blend_shape_name", "index"), &ArrayMesh::get_blend_shape_name);
	ClassRegistry::bind_method(D_METHOD("set_blend_shape_name", "index", "name"), &ArrayMesh::set_blend_shape_name);
	ClassRegistry::bind_method(D_METHOD("clear_blend_shapes"), &ArrayMesh::clear_blend_shapes);
	ClassRegistry::bind_method(D_METHOD("set_blend_shape_mode", "mode"), &ArrayMesh::set_blend_shape_mode);
	ClassRegistry::bind_method(D_METHOD("get_blend_shape_mode"), &ArrayMesh::get_blend_shape_mode);

	ClassRegistry::bind_method(D_METHOD("add_surface_from_arrays", "primitive", "arrays", "blend_shapes", "lods", "flags"), &ArrayMesh::add_surface_from_arrays, DEFVAL(Array()), DEFVAL(Dictionary()), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("clear_surfaces"), &ArrayMesh::clear_surfaces);
	ClassRegistry::bind_method(D_METHOD("surface_remove", "surf_idx"), &ArrayMesh::surface_remove);
	ClassRegistry::bind_method(D_METHOD("surface_update_vertex_region", "surf_idx", "offset", "data"), &ArrayMesh::surface_update_vertex_region);
	ClassRegistry::bind_method(D_METHOD("surface_update_attribute_region", "surf_idx", "offset", "data"), &ArrayMesh::surface_update_attribute_region);
	ClassRegistry::bind_method(D_METHOD("surface_update_skin_region", "surf_idx", "offset", "data"), &ArrayMesh::surface_update_skin_region);
	ClassRegistry::bind_method(D_METHOD("surface_get_array_len", "surf_idx"), &ArrayMesh::surface_get_array_len);
	ClassRegistry::bind_method(D_METHOD("surface_get_array_index_len", "surf_idx"), &ArrayMesh::surface_get_array_index_len);
	ClassRegistry::bind_method(D_METHOD("surface_get_format", "surf_idx"), &ArrayMesh::surface_get_format);
	ClassRegistry::bind_method(D_METHOD("surface_get_primitive_type", "surf_idx"), &ArrayMesh::surface_get_primitive_type);
	ClassRegistry::bind_method(D_METHOD("surface_find_by_name", "name"), &ArrayMesh::surface_find_by_name);
	ClassRegistry::bind_method(D_METHOD("surface_set_name", "surf_idx", "name"), &ArrayMesh::surface_set_name);
	ClassRegistry::bind_method(D_METHOD("surface_get_name", "surf_idx"), &ArrayMesh::surface_get_name);
	ClassRegistry::bind_method(D_METHOD("regen_normal_maps"), &ArrayMesh::regen_normal_maps);
	ClassRegistry::set_method_flags(get_static_class_name(), StringName("regen_normal_maps"), METHOD_FLAGS_DEFAULT | METHOD_FLAG_EDITOR);
	ClassRegistry::bind_method(D_METHOD("lightmap_unwrap", "transform", "texel_size"), &ArrayMesh::lightmap_unwrap);
	ClassRegistry::set_method_flags(get_static_class_name(), StringName("lightmap_unwrap"), METHOD_FLAGS_DEFAULT | METHOD_FLAG_EDITOR);

	ClassRegistry::bind_method(D_METHOD("set_custom_aabb", "aabb"), &ArrayMesh::set_custom_aabb);
	ClassRegistry::bind_method(D_METHOD("get_custom_aabb"), &ArrayMesh::get_custom_aabb);

	ClassRegistry::bind_method(D_METHOD("set_shadow_mesh", "mesh"), &ArrayMesh::set_shadow_mesh);
	ClassRegistry::bind_method(D_METHOD("get_shadow_mesh"), &ArrayMesh::get_shadow_mesh);

	ClassRegistry::bind_method(D_METHOD("_set_blend_shape_names", "blend_shape_names"), &ArrayMesh::_set_blend_shape_names);
	ClassRegistry::bind_method(D_METHOD("_get_blend_shape_names"), &ArrayMesh::_get_blend_shape_names);

	ClassRegistry::bind_method(D_METHOD("_set_surfaces", "surfaces"), &ArrayMesh::_set_surfaces);
	ClassRegistry::bind_method(D_METHOD("_get_surfaces"), &ArrayMesh::_get_surfaces);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "_blend_shape_names", PROPERTY_HINT_NO_NODEPATH, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_blend_shape_names", "_get_blend_shape_names");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "_surfaces", PROPERTY_HINT_NO_NODEPATH, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_surfaces", "_get_surfaces");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "blend_shape_mode", PROPERTY_HINT_ENUM, "Normalized,Relative"), "set_blend_shape_mode", "get_blend_shape_mode");
	ADD_PROPERTY(PropertyInfo(Variant::AABB, "custom_aabb", PROPERTY_HINT_NO_NODEPATH, "suffix:m"), "set_custom_aabb", "get_custom_aabb");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "shadow_mesh", PROPERTY_HINT_RESOURCE_TYPE, ArrayMesh::get_static_class_name()), "set_shadow_mesh", "get_shadow_mesh");
}

void ArrayMesh::reload_from_file() {
	RenderingSystem::get_singleton()->mesh_clear(mesh);
	surfaces.clear();
	clear_blend_shapes();
	clear_cache();

	Resource::reload_from_file();

	notify_property_list_changed();
}

// The renderer's mesh is made when it is first needed.
ArrayMesh::ArrayMesh() {
}

ArrayMesh::~ArrayMesh() {
	if (mesh.is_valid()) {
		RETURN_IF_NULL(RenderingSystem::get_singleton());
		RenderingSystem::get_singleton()->free_rid(mesh);
	}
}
