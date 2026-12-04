/**************************************************************************/
/*  gltf_mesh_import.cpp                                                  */

#include "gltf_mesh_import.h"

#include "gltf_extras.h"

#include "scene/resources/surface_tool.h"

namespace gltf_mesh_import {

// The glTF modes in order: points, lines, line loop, line strip, triangles,
// triangle strip and triangle fan. Orblit draws no loops or fans, so those
// arrive as plain lines and triangles.
static const Mesh::PrimitiveType PRIMITIVE_OF_MODE[7] = {
	Mesh::PRIMITIVE_POINTS,
	Mesh::PRIMITIVE_LINES,
	Mesh::PRIMITIVE_LINES,
	Mesh::PRIMITIVE_LINE_STRIP,
	Mesh::PRIMITIVE_TRIANGLES,
	Mesh::PRIMITIVE_TRIANGLE_STRIP,
	Mesh::PRIMITIVE_TRIANGLES,
};

// glTF winds front faces counter-clockwise. Orblit winds them clockwise.
static void rewind_triangles(Vector<int> &io_indices) {
	int *indices = io_indices.ptrw();
	for (int i = 0; i < io_indices.size(); i += 3) {
		SWAP(indices[i + 1], indices[i + 2]);
	}
}

// Two sets of four numbers per vertex become one run of eight.
template <typename T>
static Vector<T> join_sets(const Vector<T> &in_first, const Vector<T> &in_second) {
	Vector<T> joined;
	joined.resize(in_first.size() * 2);
	T *out = joined.ptrw();
	for (int i = 0; i < in_first.size(); i++) {
		const int vertex = i / 4;
		const int lane = i % 4;
		out[vertex * 8 + lane] = in_first[i];
		out[vertex * 8 + 4 + lane] = in_second[i];
	}
	return joined;
}

// The file may hold weights that do not sum to one.
static void normalize_weights(Vector<float> &io_weights, int in_per_vertex) {
	float *weights = io_weights.ptrw();
	for (int start = 0; start < io_weights.size(); start += in_per_vertex) {
		float total = 0.0;
		for (int i = 0; i < in_per_vertex; i++) {
			total += weights[start + i];
		}
		if (total <= 0.0) {
			continue;
		}
		for (int i = 0; i < in_per_vertex; i++) {
			weights[start + i] /= total;
		}
	}
}

// Writes pairs into every vertex of a wider channel, starting at in_offset.
static void spread_pairs(const Vector<Vector2> &in_pairs, int in_offset, int in_width, Vector<float> &io_values) {
	float *values = io_values.ptrw();
	const int count = io_values.size() / in_width;
	for (int i = 0; i < in_pairs.size() && i < count; i++) {
		values[i * in_width + in_offset + 0] = in_pairs[i].x;
		values[i * in_width + in_offset + 1] = in_pairs[i].y;
	}
}

static bool is_flat(const Vector<Vector3> &in_positions) {
	for (const Vector3 &position : in_positions) {
		if (!Math::is_zero_approx(position.z)) {
			return false;
		}
	}
	return true;
}

// Without texture coordinates there is no direction to derive, so any
// direction perpendicular to the normal does.
static void add_placeholder_tangents(Array &io_arrays, int in_vertex_count) {
	Vector<float> tangents;
	tangents.resize(in_vertex_count * 4);
	float *out = tangents.ptrw();
	const Vector<Vector3> normals = io_arrays[Mesh::ARRAY_NORMAL];
	for (int i = 0; i < in_vertex_count; i++) {
		const Vector3 normal = normals[i];
		const Vector3 tangent = Vector3(normal.z, -normal.x, normal.y).cross(normal.normalized()).normalized();
		out[i * 4 + 0] = tangent.x;
		out[i * 4 + 1] = tangent.y;
		out[i * 4 + 2] = tangent.z;
		out[i * 4 + 3] = 1.0;
	}
	io_arrays[Mesh::ARRAY_TANGENT] = tangents;
}

// Welds equal vertices. An eight bone skin is declared first so the weld
// compares all eight.
static Ref<SurfaceTool> weld_surface(const Array &in_arrays, const Dictionary &in_attributes) {
	Ref<SurfaceTool> welder;
	welder.instantiate();
	welder->create_from_triangle_arrays(in_arrays);
	if (in_attributes.has("JOINTS_0") && in_attributes.has("JOINTS_1")) {
		welder->set_skin_weight_count(SurfaceTool::SKIN_8_WEIGHTS);
	}
	welder->index();
	return welder;
}

// Compressed normals and tangents share one encoding, which only holds
// perpendicular pairs.
static bool can_compress_tangents(const Array &in_arrays, int in_mesh_index) {
	const Vector<Vector3> normals = in_arrays[Mesh::ARRAY_NORMAL];
	const Vector<float> tangents = in_arrays[Mesh::ARRAY_TANGENT];
	if (unlikely(tangents.size() < normals.size() * 4)) {
		PRINT_ERROR("glTF import: Mesh " + itos(in_mesh_index) + " has invalid tangents.");
		return false;
	}
	for (int i = 0; i < normals.size(); i++) {
		const Vector3 tangent(tangents[i * 4 + 0], tangents[i * 4 + 1], tangents[i * 4 + 2]);
		if (Math::abs(tangent.dot(normals[i])) > 0.0001) {
			return false;
		}
	}
	return true;
}

// Vertices past the last offset stay where they are.
static Error add_offsets(const Vector<Vector3> &in_offsets, Array &io_arrays, Mesh::ArrayType in_slot) {
	Vector<Vector3> moved = io_arrays[in_slot];
	RETURN_VALUE_IF(moved.is_empty(), ERR_PARSE_ERROR);
	Vector3 *out = moved.ptrw();
	for (int i = 0; i < MIN(in_offsets.size(), moved.size()); i++) {
		out[i] = in_offsets[i] + out[i];
	}
	io_arrays[in_slot] = moved;
	return OK;
}

// Offsets turn the tangent direction. The sign in w stays.
static Error add_tangent_offsets(const Vector<Vector3> &in_offsets, Array &io_arrays) {
	Vector<float> moved = io_arrays[Mesh::ARRAY_TANGENT];
	RETURN_VALUE_IF(moved.is_empty(), ERR_PARSE_ERROR);
	float *out = moved.ptrw();
	for (int i = 0; i < MIN(in_offsets.size(), moved.size() / 4); i++) {
		out[i * 4 + 0] = in_offsets[i].x + out[i * 4 + 0];
		out[i * 4 + 1] = in_offsets[i].y + out[i * 4 + 1];
		out[i * 4 + 2] = in_offsets[i].z + out[i * 4 + 2];
	}
	io_arrays[Mesh::ARRAY_TANGENT] = moved;
	return OK;
}

// A blend shape only carries the arrays it can move.
static void keep_blend_arrays(Array &io_arrays) {
	for (int slot = 0; slot < Mesh::ARRAY_MAX; slot++) {
		if (!(Mesh::ARRAY_FORMAT_BLEND_SHAPE_MASK & (1ULL << slot))) {
			io_arrays[slot] = Variant();
		}
	}
}

} // namespace gltf_mesh_import

Error GLTFDocument::_parse_meshes(Ref<GLTFState> in_state_arg) {
	GLTFMeshImport importer(*this, in_state_arg);
	return importer.run();
}

Error GLTFMeshImport::run() {
	if (!_state->json.has("meshes")) {
		return OK;
	}
	const Array meshes = _state->json["meshes"];
	for (int i = 0; i < meshes.size(); i++) {
		print_verbose("glTF: Parsing mesh: " + itos(i));
		MeshBuild mesh;
		mesh.index = i;
		RETURN_IF_ERROR(_import_mesh(mesh, meshes[i]));
	}
	print_verbose("glTF: Total meshes: " + itos(_state->meshes.size()));
	return OK;
}

Error GLTFMeshImport::_import_mesh(MeshBuild &io_mesh, const Dictionary &in_json) {
	RETURN_VALUE_IF(!in_json.has("primitives"), ERR_PARSE_ERROR);
	const Array primitives = in_json["primitives"];
	_name_mesh(io_mesh, in_json);
	for (int i = 0; i < primitives.size(); i++) {
		Primitive primitive;
		primitive.index = i;
		primitive.json = primitives[i];
		RETURN_IF_ERROR(_import_primitive(io_mesh, primitive));
	}
	_store_mesh(io_mesh, in_json);
	return OK;
}

void GLTFMeshImport::_name_mesh(MeshBuild &io_mesh, const Dictionary &in_json) {
	io_mesh.mesh.instantiate();
	io_mesh.extras = in_json.has("extras") ? (Dictionary)in_json["extras"] : Dictionary();
	gltf_extras_to_meta(io_mesh.extras, io_mesh.mesh);
	io_mesh.surfaces.instantiate();
	if (in_json.has("name") && !String(in_json["name"]).is_empty()) {
		io_mesh.name = in_json["name"];
		io_mesh.mesh->set_original_name(io_mesh.name);
	}
	io_mesh.surfaces->set_name(_document._gen_unique_name(_state, vformat("%s_%s", _state->scene_name, io_mesh.name)));
	io_mesh.mesh->set_name(io_mesh.surfaces->get_name());
}

void GLTFMeshImport::_store_mesh(const MeshBuild &in_mesh, const Dictionary &in_json) {
	Vector<float> weights;
	weights.resize(in_mesh.surfaces->get_blend_shape_count());
	weights.fill(0.0f);
	if (in_json.has("weights")) {
		const Array listed = in_json["weights"];
		for (int i = 0; i < MIN(listed.size(), weights.size()); i++) {
			weights.write[i] = listed[i];
		}
	}
	in_mesh.mesh->set_blend_weights(weights);
	in_mesh.mesh->set_instance_materials(in_mesh.instance_materials);
	in_mesh.mesh->set_mesh(in_mesh.surfaces);
	_state->meshes.push_back(in_mesh.mesh);
}

Error GLTFMeshImport::_import_primitive(MeshBuild &io_mesh, Primitive &io_primitive) {
	RETURN_VALUE_IF(!io_primitive.json.has("attributes"), ERR_PARSE_ERROR);
	io_primitive.attributes = io_primitive.json["attributes"];
	RETURN_IF_ERROR(_choose_material(io_mesh, io_primitive));
	RETURN_IF_ERROR(_read_geometry(io_mesh, io_primitive));
	_read_attributes(io_primitive);
	_read_custom_channels(io_primitive);
	_read_colors(io_primitive);
	RETURN_IF_ERROR(_read_joints(io_primitive));
	RETURN_IF_ERROR(_read_weights(io_primitive));
	RETURN_IF_ERROR(_finish_indices(io_mesh, io_primitive));
	_finish_surface(io_mesh, io_primitive);
	Array morphs;
	RETURN_IF_ERROR(_read_morphs(io_mesh, io_primitive, morphs));
	io_mesh.surfaces->add_surface(io_primitive.type, io_primitive.arrays, morphs, Dictionary(), io_primitive.material.resource, io_primitive.material.name, io_primitive.flags);
	return OK;
}

Error GLTFMeshImport::_choose_material(MeshBuild &io_mesh, Primitive &io_primitive) {
	if (_state->discard_meshes_and_materials) {
		return OK;
	}
	SurfaceMaterial &material = io_primitive.material;
	const bool tinted = io_primitive.attributes.has("COLOR_0");
	if (io_primitive.json.has("material")) {
		const int index = io_primitive.json["material"];
		RETURN_VALUE_IF_BAD_INDEX(index, _state->materials.size(), ERR_FILE_CORRUPT);
		const Ref<Material> listed = _state->materials[index];
		RETURN_VALUE_IF(listed.is_null(), ERR_FILE_CORRUPT);
		_read_uv_sets(listed, material);
		const Ref<BaseMaterial3D> base = listed;
		if (tinted && base.is_valid()) {
			base->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		}
		material.resource = listed;
	} else {
		Ref<StandardMaterial3D> created;
		created.instantiate();
		if (tinted) {
			created->set_flag(StandardMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
		}
		created->set_name(_document._gen_unique_name(_state, vformat("%s_%s", io_mesh.name, itos(io_primitive.index + 1))));
		material.resource = created;
	}
	io_mesh.instance_materials.append(material.resource);
	material.name = material.resource->get_name();
	return OK;
}

// The material importer notes which texture coordinate sets a material samples.
// The first goes to UV. UV2 takes the second, or set 0 when UV took another.
void GLTFMeshImport::_read_uv_sets(const Ref<Material> &in_material, SurfaceMaterial &io_material) {
	if (in_material->has_meta("_gltf_primary_texture_coord")) {
		const int set = in_material->get_meta("_gltf_primary_texture_coord");
		io_material.uv_attribute = "TEXCOORD_" + itos(set);
		if (set != 0) {
			io_material.uv2_attribute = "TEXCOORD_0";
		}
	}
	if (in_material->has_meta("_gltf_secondary_texture_coord")) {
		const int set = in_material->get_meta("_gltf_secondary_texture_coord");
		io_material.uv2_attribute = "TEXCOORD_" + itos(set);
	}
}

Error GLTFMeshImport::_read_geometry(const MeshBuild &in_mesh, Primitive &io_primitive) {
	if (io_primitive.json.has("mode")) {
		const int mode = io_primitive.json["mode"];
		RETURN_VALUE_IF_BAD_INDEX(mode, 7, ERR_FILE_CORRUPT);
		io_primitive.type = gltf_mesh_import::PRIMITIVE_OF_MODE[mode];
	}
	RETURN_VALUE_IF(!io_primitive.attributes.has("POSITION"), ERR_PARSE_ERROR);
	// Only the vertex count is needed here. The kept positions are read later.
	const int32_t file_vertices = _document._decode_accessor_as_vec3(_state, io_primitive.attributes["POSITION"]).size();
	RETURN_IF_ERROR(_select_vertices(in_mesh, io_primitive, file_vertices));
	RETURN_VALUE_IF(io_primitive.vertices.count <= 0, ERR_INVALID_DECLARATION);
	io_primitive.arrays.resize(Mesh::ARRAY_MAX);
	return OK;
}

Error GLTFMeshImport::_select_vertices(const MeshBuild &in_mesh, Primitive &io_primitive, int32_t in_file_vertices) {
	VertexSelection &selection = io_primitive.vertices;
	selection.count = in_file_vertices;
	if (!io_primitive.json.has("indices")) {
		return OK;
	}
	selection.indices = _document._decode_accessor_as_int32s(_state, io_primitive.json["indices"]);
	const int index_count = selection.indices.size();
	if (io_primitive.type == Mesh::PRIMITIVE_TRIANGLES) {
		RETURN_VALUE_IF_MSG(index_count % 3 != 0, ERR_PARSE_ERROR, "glTF import: Mesh " + itos(in_mesh.index) + " surface " + itos(io_primitive.index) + " in file " + _state->filename + " is invalid. Indexed triangle meshes MUST have an index array with a size that is a multiple of 3, but got " + itos(index_count) + " indices.");
		gltf_mesh_import::rewind_triangles(selection.indices);
	}
	return _keep_used_vertices(selection, in_file_vertices);
}

Error GLTFMeshImport::_keep_used_vertices(VertexSelection &io_selection, int32_t in_file_vertices) {
	Vector<bool> used;
	used.resize_initialized(in_file_vertices);
	bool *is_used = used.ptrw();
	for (const int index : io_selection.indices) {
		RETURN_VALUE_IF_BAD_INDEX(index, in_file_vertices, ERR_INVALID_DATA);
		is_used[index] = true;
	}
	io_selection.renumbered.resize_initialized(in_file_vertices);
	int *renumbered = io_selection.renumbered.ptrw();
	for (int vertex = 0; vertex < in_file_vertices; vertex++) {
		if (!is_used[vertex]) {
			continue;
		}
		renumbered[vertex] = io_selection.kept.size();
		io_selection.kept.push_back(vertex);
		for (int lane = 0; lane < 4; lane++) {
			io_selection.kept_lanes.push_back(vertex * 4 + lane);
		}
	}
	io_selection.count = io_selection.kept.size();
	return OK;
}

void GLTFMeshImport::_read_attributes(Primitive &io_primitive) {
	const Dictionary &attributes = io_primitive.attributes;
	const Vector<int> &kept = io_primitive.vertices.kept;
	const SurfaceMaterial &material = io_primitive.material;
	Array &arrays = io_primitive.arrays;
	arrays[Mesh::ARRAY_VERTEX] = _document._decode_accessor_as_vec3(_state, attributes["POSITION"], kept);
	if (attributes.has("NORMAL")) {
		arrays[Mesh::ARRAY_NORMAL] = _document._decode_accessor_as_vec3(_state, attributes["NORMAL"], kept);
	}
	if (attributes.has("TANGENT")) {
		arrays[Mesh::ARRAY_TANGENT] = _document._decode_accessor_as_float32s(_state, attributes["TANGENT"], io_primitive.vertices.kept_lanes);
	}
	if (attributes.has(material.uv_attribute)) {
		arrays[Mesh::ARRAY_TEX_UV] = _document._decode_accessor_as_vec2(_state, attributes[material.uv_attribute], kept);
	}
	if (attributes.has(material.uv2_attribute)) {
		arrays[Mesh::ARRAY_TEX_UV2] = _document._decode_accessor_as_vec2(_state, attributes[material.uv2_attribute], kept);
	}
}

// Fills CUSTOM0 to CUSTOM3. A channel comes from a "_CUSTOMn" attribute, or else
// from texture coordinate sets 2n+2 and 2n+3.
// The first channel with neither ends the search.
void GLTFMeshImport::_read_custom_channels(Primitive &io_primitive) {
	for (int channel = 0; channel < 4; channel++) {
		Vector<float> values;
		const int width = _read_custom_channel(io_primitive, channel, values);
		if (width == 0) {
			break;
		}
		io_primitive.arrays[Mesh::ARRAY_CUSTOM0 + channel] = values;
		const int shift = Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT + channel * Mesh::ARRAY_FORMAT_CUSTOM_BITS;
		io_primitive.flags |= (width == 2 ? Mesh::ARRAY_CUSTOM_RG_FLOAT : Mesh::ARRAY_CUSTOM_RGBA_FLOAT) << shift;
	}
}

void GLTFMeshImport::_read_colors(Primitive &io_primitive) {
	if (io_primitive.attributes.has("COLOR_0")) {
		io_primitive.arrays[Mesh::ARRAY_COLOR] = _document._decode_accessor_as_color(_state, io_primitive.attributes["COLOR_0"], io_primitive.vertices.kept);
	}
}

// Returns the numbers per vertex, or 0 when the file has nothing for the channel.
int GLTFMeshImport::_read_custom_channel(const Primitive &in_primitive, int in_channel, Vector<float> &out_values) {
	const Dictionary &attributes = in_primitive.attributes;
	const Vector<int> &kept = in_primitive.vertices.kept;
	const int count = in_primitive.vertices.count;
	const String custom_key = vformat("_CUSTOM%d", in_channel);
	if (attributes.has(custom_key)) {
		const Vector<Vector4> source = _document._decode_accessor_as_vec4(_state, attributes[custom_key], kept);
		out_values.resize_initialized(count * 4);
		float *values = out_values.ptrw();
		for (int i = 0; i < source.size() && i < count; i++) {
			for (int lane = 0; lane < 4; lane++) {
				values[i * 4 + lane] = source[i][lane];
			}
		}
		return 4;
	}
	const String low_key = vformat("TEXCOORD_%d", 2 + 2 * in_channel);
	const String high_key = vformat("TEXCOORD_%d", 3 + 2 * in_channel);
	const int width = attributes.has(high_key) ? 4 : (attributes.has(low_key) ? 2 : 0);
	if (width == 0) {
		return 0;
	}
	out_values.resize_initialized(count * width);
	if (attributes.has(low_key)) {
		gltf_mesh_import::spread_pairs(_document._decode_accessor_as_vec2(_state, attributes[low_key], kept), 0, width, out_values);
	}
	if (attributes.has(high_key)) {
		gltf_mesh_import::spread_pairs(_document._decode_accessor_as_vec2(_state, attributes[high_key], kept), 2, width, out_values);
	}
	return width;
}

Error GLTFMeshImport::_read_joints(Primitive &io_primitive) {
	const Dictionary &attributes = io_primitive.attributes;
	if (!attributes.has("JOINTS_0")) {
		return OK;
	}
	const Vector<int> &lanes = io_primitive.vertices.kept_lanes;
	const bool eight = attributes.has("JOINTS_1");
	Vector<int> joints = _document._decode_accessor_as_int32s(_state, attributes["JOINTS_0"], lanes);
	Vector<int> second;
	if (eight) {
		second = _document._decode_accessor_as_int32s(_state, attributes["JOINTS_1"], lanes);
		RETURN_VALUE_IF(joints.size() != second.size(), ERR_INVALID_DATA);
	}
	RETURN_VALUE_IF(joints.size() != 4 * io_primitive.vertices.count, ERR_INVALID_DATA);
	io_primitive.arrays[Mesh::ARRAY_BONES] = eight ? gltf_mesh_import::join_sets(joints, second) : joints;
	return OK;
}

// Orblit keeps 4 or 8 weights per vertex in one flat array.
Error GLTFMeshImport::_read_weights(Primitive &io_primitive) {
	const Dictionary &attributes = io_primitive.attributes;
	if (!attributes.has("WEIGHTS_0")) {
		return OK;
	}
	const Vector<int> &lanes = io_primitive.vertices.kept_lanes;
	const bool eight = attributes.has("WEIGHTS_1");
	Vector<float> weights = _document._decode_accessor_as_float32s(_state, attributes["WEIGHTS_0"], lanes);
	Vector<float> second;
	if (eight) {
		second = _document._decode_accessor_as_float32s(_state, attributes["WEIGHTS_1"], lanes);
		RETURN_VALUE_IF(weights.size() != second.size(), ERR_INVALID_DATA);
	}
	RETURN_VALUE_IF(weights.size() != 4 * io_primitive.vertices.count, ERR_INVALID_DATA);
	if (eight) {
		weights = gltf_mesh_import::join_sets(weights, second);
		io_primitive.flags |= Mesh::ARRAY_FLAG_USE_8_BONE_WEIGHTS;
	}
	gltf_mesh_import::normalize_weights(weights, eight ? 8 : 4);
	io_primitive.arrays[Mesh::ARRAY_WEIGHTS] = weights;
	return OK;
}

Error GLTFMeshImport::_finish_indices(const MeshBuild &in_mesh, Primitive &io_primitive) {
	Vector<int> &indices = io_primitive.vertices.indices;
	if (!indices.is_empty()) {
		int *write = indices.ptrw();
		for (int i = 0; i < indices.size(); i++) {
			write[i] = io_primitive.vertices.renumbered[write[i]];
		}
		io_primitive.arrays[Mesh::ARRAY_INDEX] = indices;
		return OK;
	}
	if (io_primitive.type != Mesh::PRIMITIVE_TRIANGLES) {
		return OK;
	}
	// Unindexed triangles still need rewinding, so they get an index list.
	const Vector<Vector3> positions = io_primitive.arrays[Mesh::ARRAY_VERTEX];
	RETURN_VALUE_IF(positions.is_empty(), ERR_PARSE_ERROR);
	const int count = positions.size();
	RETURN_VALUE_IF_MSG(count % 3 != 0, ERR_PARSE_ERROR, "glTF import: Mesh " + itos(in_mesh.index) + " surface " + itos(io_primitive.index) + " in file " + _state->filename + " is invalid. Non-indexed triangle meshes MUST have a vertex array with a size that is a multiple of 3, but got " + itos(count) + " vertices.");
	indices.resize(count);
	int *write = indices.ptrw();
	for (int i = 0; i < count; i++) {
		write[i] = i;
	}
	gltf_mesh_import::rewind_triangles(indices);
	io_primitive.arrays[Mesh::ARRAY_INDEX] = indices;
	return OK;
}

// Derives tangents, decides whether the attributes compress and welds equal
// vertices.
void GLTFMeshImport::_finish_surface(const MeshBuild &in_mesh, Primitive &io_primitive) {
	const Dictionary &attributes = io_primitive.attributes;
	const bool has_tangents = attributes.has("TANGENT");
	const bool has_uvs = attributes.has("TEXCOORD_0");
	const bool has_targets = io_primitive.json.has("targets");
	io_primitive.generate_tangents = _state->force_generate_tangents && io_primitive.type == Mesh::PRIMITIVE_TRIANGLES && !has_tangents && attributes.has("NORMAL");
	if (io_primitive.generate_tangents && !has_uvs) {
		gltf_mesh_import::add_placeholder_tangents(io_primitive.arrays, io_primitive.vertices.count);
	}
	// Flat meshes, skins, blend shapes and meshes without normals stay uncompressed.
	const bool skinned = attributes.has("JOINTS_0") || attributes.has("JOINTS_1");
	if (_state->force_disable_compression || gltf_mesh_import::is_flat(io_primitive.arrays[Mesh::ARRAY_VERTEX]) || !attributes.has("NORMAL") || has_targets || skinned) {
		io_primitive.flags &= ~RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES;
	}

	const Ref<SurfaceTool> welder = gltf_mesh_import::weld_surface(io_primitive.arrays, attributes);
	if (io_primitive.generate_tangents && has_uvs) {
		welder->generate_tangents(/*split*/ !has_targets);
	}
	io_primitive.arrays = welder->commit_to_arrays();

	const bool compressed = io_primitive.flags & RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES;
	if (compressed && (has_tangents || io_primitive.generate_tangents) && !gltf_mesh_import::can_compress_tangents(io_primitive.arrays, in_mesh.index)) {
		io_primitive.flags &= ~RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES;
	}
}

Error GLTFMeshImport::_read_morphs(const MeshBuild &in_mesh, const Primitive &in_primitive, Array &out_morphs) {
	if (!in_primitive.json.has("targets")) {
		return OK;
	}
	print_verbose("glTF: Mesh has targets");
	const Array targets = in_primitive.json["targets"];
	in_mesh.surfaces->set_blend_shape_mode(Mesh::BLEND_SHAPE_MODE_NORMALIZED);
	// Every primitive of a mesh shares the blend shapes, so the first one names them.
	if (in_primitive.index == 0) {
		_name_blend_shapes(in_mesh, targets.size());
	}
	for (int i = 0; i < targets.size(); i++) {
		Array morph;
		RETURN_IF_ERROR(_build_morph(in_primitive, targets[i], morph));
		out_morphs.push_back(morph);
	}
	return OK;
}

void GLTFMeshImport::_name_blend_shapes(const MeshBuild &in_mesh, int in_count) {
	const Array names = in_mesh.extras.has("targetNames") ? (Array)in_mesh.extras["targetNames"] : Array();
	for (int i = 0; i < in_count; i++) {
		const String given = i < names.size() ? (String)names[i] : String();
		in_mesh.surfaces->add_blend_shape(given.is_empty() ? "morph_" + itos(i) : given);
	}
}

// A target stores offsets from the base surface. The result is a whole surface,
// welded like the base one.
Error GLTFMeshImport::_build_morph(const Primitive &in_primitive, const Dictionary &in_target, Array &out_morph) {
	Array morph = in_primitive.arrays.duplicate();
	const Vector<int> &kept = in_primitive.vertices.kept;
	if (in_target.has("POSITION")) {
		RETURN_IF_ERROR(gltf_mesh_import::add_offsets(_document._decode_accessor_as_vec3(_state, in_target["POSITION"], kept), morph, Mesh::ARRAY_VERTEX));
	}
	if (in_target.has("NORMAL")) {
		RETURN_IF_ERROR(gltf_mesh_import::add_offsets(_document._decode_accessor_as_vec3(_state, in_target["NORMAL"], kept), morph, Mesh::ARRAY_NORMAL));
	}
	if (in_target.has("TANGENT")) {
		RETURN_IF_ERROR(gltf_mesh_import::add_tangent_offsets(_document._decode_accessor_as_vec3(_state, in_target["TANGENT"], kept), morph));
	}
	const Ref<SurfaceTool> welder = gltf_mesh_import::weld_surface(morph, in_primitive.attributes);
	if (in_primitive.generate_tangents) {
		welder->generate_tangents(/*split*/ false);
	}
	out_morph = welder->commit_to_arrays();
	gltf_mesh_import::keep_blend_arrays(out_morph);
	return OK;
}
