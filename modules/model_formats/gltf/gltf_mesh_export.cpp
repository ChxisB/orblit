/**************************************************************************/
/*  gltf_mesh_export.cpp                                                  */

#include "gltf_mesh_export.h"

#include "gltf_extras.h"

namespace gltf_mesh_export {

// The glTF mode of each Mesh::PrimitiveType, in the order of the enum. Line
// loops (2) and triangle fans (6) have no counterpart.
static const int MODE_OF_PRIMITIVE[Mesh::PRIMITIVE_MAX] = { 0, 1, 3, 4, 5 };

// Four numbers per vertex, out of data that holds in_stride of them.
template <typename Quad, typename Data>
static Vector<Quad> take_quads(const Data &in_data, int in_count, int in_stride, int in_offset) {
	Vector<Quad> quads;
	quads.resize(in_count);
	Quad *out = quads.ptrw();
	for (int i = 0; i < in_count; i++) {
		const int start = i * in_stride + in_offset;
		out[i] = Quad(in_data[start], in_data[start + 1], in_data[start + 2], in_data[start + 3]);
	}
	return quads;
}

// Weights that cannot be scaled fall back to the first joint.
static bool is_unusable_total(float in_total) {
	return Math::is_zero_approx(in_total) || !Math::is_finite(in_total);
}

// Floats per vertex in a custom channel. Formats other than floats read as four.
static int custom_width(uint64_t in_format, int in_channel) {
	const int shift = Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT + in_channel * Mesh::ARRAY_FORMAT_CUSTOM_BITS;
	switch ((in_format >> shift) & Mesh::ARRAY_FORMAT_CUSTOM_MASK) {
		case Mesh::ARRAY_CUSTOM_R_FLOAT:
			return 1;
		case Mesh::ARRAY_CUSTOM_RG_FLOAT:
			return 2;
		case Mesh::ARRAY_CUSTOM_RGB_FLOAT:
			return 3;
		default:
			return 4;
	}
}

// The mesh instance may override the material the surface was imported with.
static Ref<Material> surface_material(const Ref<GLTFMesh> &in_mesh, int in_surface) {
	const Array overrides = in_mesh->get_instance_materials();
	Ref<Material> material;
	if (in_surface < overrides.size()) {
		const Variant listed = overrides.get(in_surface);
		material = listed;
	}
	if (material.is_null()) {
		material = in_mesh->get_mesh()->get_surface_material(in_surface);
	}
	return material;
}

} // namespace gltf_mesh_export

Error GLTFDocument::_serialize_meshes(Ref<GLTFState> in_state_arg) {
	GLTFMeshExport exporter(in_state_arg);
	return exporter.run();
}

Error GLTFMeshExport::run() {
	Array meshes;
	for (int i = 0; i < _state->meshes.size(); i++) {
		print_verbose("glTF: Serializing mesh: " + itos(i));
		RETURN_IF_ERROR(_export_mesh(_state->meshes[i], meshes));
	}
	if (meshes.is_empty()) {
		return OK;
	}
	_state->json["meshes"] = meshes;
	print_verbose("glTF: Total meshes: " + itos(meshes.size()));
	return OK;
}

Error GLTFMeshExport::_export_mesh(const Ref<GLTFMesh> &in_mesh, Array &io_meshes) {
	const Ref<ImporterMesh> surfaces = in_mesh->get_mesh();
	if (surfaces.is_null()) {
		return OK;
	}
	Array shape_names;
	for (int i = 0; i < surfaces->get_blend_shape_count(); i++) {
		shape_names.push_back(surfaces->get_blend_shape_name(i));
	}
	Array primitives;
	for (int i = 0; i < surfaces->get_surface_count(); i++) {
		Surface surface;
		surface.index = i;
		Dictionary primitive;
		RETURN_IF_ERROR(_export_surface(in_mesh, surface, primitive));
		primitives.push_back(primitive);
	}

	Dictionary mesh;
	if (!shape_names.is_empty()) {
		Dictionary extras;
		extras["targetNames"] = shape_names;
		mesh["extras"] = extras;
	}
	gltf_meta_to_extras(surfaces, mesh);
	_write_weights(in_mesh, shape_names.size(), mesh);
	mesh["primitives"] = primitives;
	if (!in_mesh->get_name().is_empty()) {
		mesh["name"] = in_mesh->get_name();
	}
	io_meshes.push_back(mesh);
	return OK;
}

// Every blend shape gets a weight, even the ones the mesh never set.
void GLTFMeshExport::_write_weights(const Ref<GLTFMesh> &in_mesh, int in_shape_count, Dictionary &io_mesh) {
	if (in_shape_count == 0) {
		return;
	}
	const Vector<float> stored = in_mesh->get_blend_weights();
	Array weights;
	weights.resize(in_shape_count);
	for (int i = 0; i < in_shape_count; i++) {
		weights[i] = i < stored.size() ? stored[i] : 0.0f;
	}
	io_mesh["weights"] = weights;
}

// The calls run in the order their data lands in the buffer.
Error GLTFMeshExport::_export_surface(const Ref<GLTFMesh> &in_mesh, Surface &io_surface, Dictionary &out_primitive) {
	const Ref<ImporterMesh> surfaces = in_mesh->get_mesh();
	io_surface.type = surfaces->get_surface_primitive_type(io_surface.index);
	RETURN_VALUE_IF_BAD_INDEX(io_surface.type, Mesh::PRIMITIVE_MAX, FAILED);
	out_primitive["mode"] = gltf_mesh_export::MODE_OF_PRIMITIVE[io_surface.type];
	io_surface.arrays = surfaces->get_surface_arrays(io_surface.index);
	io_surface.format = surfaces->get_surface_format(io_surface.index);
	io_surface.shapes_hold_positions = surfaces->get_blend_shape_mode() == Mesh::BLEND_SHAPE_MODE_NORMALIZED;

	RETURN_IF_ERROR(_write_vertices(io_surface));
	_write_custom_channels(io_surface);
	_write_colors(io_surface);
	_write_joints(io_surface);
	_write_skin_weights(io_surface);
	_write_indices(io_surface, out_primitive);
	out_primitive["attributes"] = io_surface.attributes;

	Array targets;
	_write_morph_targets(io_surface, surfaces, targets);
	_write_material(gltf_mesh_export::surface_material(in_mesh, io_surface.index), out_primitive);
	if (!targets.is_empty()) {
		out_primitive["targets"] = targets;
	}
	return OK;
}

Error GLTFMeshExport::_write_vertices(Surface &io_surface) {
	const Vector<Vector3> positions = io_surface.arrays[Mesh::ARRAY_VERTEX];
	RETURN_VALUE_IF(positions.is_empty(), ERR_INVALID_DATA);
	io_surface.vertex_count = positions.size();
	io_surface.attributes["POSITION"] = GLTFAccessor::encode_new_accessor_from_vector3s(_state, positions, GLTFBufferView::TARGET_ARRAY_BUFFER);
	_write_tangents(io_surface);
	_write_normals(io_surface);
	const Vector<Vector2> uvs = io_surface.arrays[Mesh::ARRAY_TEX_UV];
	if (!uvs.is_empty()) {
		io_surface.attributes["TEXCOORD_0"] = GLTFAccessor::encode_new_accessor_from_vector2s(_state, uvs, GLTFBufferView::TARGET_ARRAY_BUFFER);
	}
	const Vector<Vector2> second_uvs = io_surface.arrays[Mesh::ARRAY_TEX_UV2];
	if (!second_uvs.is_empty()) {
		io_surface.attributes["TEXCOORD_1"] = GLTFAccessor::encode_new_accessor_from_vector2s(_state, second_uvs, GLTFBufferView::TARGET_ARRAY_BUFFER);
	}
	return OK;
}

// glTF has no tangent type, so the four floats go out as colors.
void GLTFMeshExport::_write_tangents(Surface &io_surface) {
	const Vector<real_t> tangents = io_surface.arrays[Mesh::ARRAY_TANGENT];
	if (tangents.is_empty()) {
		return;
	}
	const Vector<Color> quads = gltf_mesh_export::take_quads<Color>(tangents, tangents.size() / 4, 4, 0);
	io_surface.attributes["TANGENT"] = GLTFAccessor::encode_new_accessor_from_colors(_state, quads, GLTFBufferView::TARGET_ARRAY_BUFFER);
}

void GLTFMeshExport::_write_normals(Surface &io_surface) {
	Vector<Vector3> normals = io_surface.arrays[Mesh::ARRAY_NORMAL];
	if (normals.is_empty()) {
		return;
	}
	for (Vector3 &normal : normals) {
		normal.normalize();
	}
	io_surface.attributes["NORMAL"] = GLTFAccessor::encode_new_accessor_from_vector3s(_state, normals, GLTFBufferView::TARGET_ARRAY_BUFFER);
}

// CUSTOM0 to CUSTOM3 travel as pairs in texture coordinate sets 2 to 9.
void GLTFMeshExport::_write_custom_channels(Surface &io_surface) {
	for (int channel = 0; channel < 4; channel++) {
		const Vector<float> values = io_surface.arrays[Mesh::ARRAY_CUSTOM0 + channel];
		if (values.is_empty()) {
			continue;
		}
		const int first_set = 2 + 2 * channel;
		_pad_texture_coords(io_surface, first_set);
		const int width = gltf_mesh_export::custom_width(io_surface.format, channel);
		_write_pairs(io_surface, first_set, values, width);
		_write_pairs(io_surface, first_set + 1, values, width);
	}
}

// glTF numbers texture coordinate sets without gaps, so the missing ones below
// in_first_set are filled with zeros.
void GLTFMeshExport::_pad_texture_coords(Surface &io_surface, int in_first_set) {
	for (int set = 0; set < in_first_set; set++) {
		const String key = vformat("TEXCOORD_%d", set);
		if (io_surface.attributes.has(key)) {
			continue;
		}
		Vector<Vector2> zeros;
		zeros.resize(io_surface.vertex_count);
		io_surface.attributes[key] = GLTFAccessor::encode_new_accessor_from_vector2s(_state, zeros, GLTFBufferView::TARGET_ARRAY_BUFFER);
	}
}

// An even set holds lanes 0 and 1 of the channel, an odd set lanes 2 and 3.
// Lanes past the channel width are zero.
void GLTFMeshExport::_write_pairs(Surface &io_surface, int in_set, const Vector<float> &in_values, int in_width) {
	const int lane = (in_set % 2) * 2;
	Vector<Vector2> pairs;
	pairs.resize(io_surface.vertex_count);
	Vector2 *out = pairs.ptrw();
	for (int i = 0; i < io_surface.vertex_count; i++) {
		const float x = lane < in_width ? in_values[i * in_width + lane] : 0.0f;
		const float y = lane + 1 < in_width ? in_values[i * in_width + lane + 1] : 0.0f;
		out[i] = Vector2(x, y);
	}
	io_surface.attributes[vformat("TEXCOORD_%d", in_set)] = GLTFAccessor::encode_new_accessor_from_vector2s(_state, pairs, GLTFBufferView::TARGET_ARRAY_BUFFER);
}

void GLTFMeshExport::_write_colors(Surface &io_surface) {
	const Vector<Color> colors = io_surface.arrays[Mesh::ARRAY_COLOR];
	if (!colors.is_empty()) {
		io_surface.attributes["COLOR_0"] = GLTFAccessor::encode_new_accessor_from_colors(_state, colors, GLTFBufferView::TARGET_ARRAY_BUFFER);
	}
}

// A surface has four or eight joints per vertex. Eight become two glTF sets.
void GLTFMeshExport::_write_joints(Surface &io_surface) {
	const Vector<int32_t> joints = io_surface.arrays[Mesh::ARRAY_BONES];
	const int count = io_surface.vertex_count;
	if (joints.size() / 4 == count) {
		const Vector<Vector4i> quads = gltf_mesh_export::take_quads<Vector4i>(joints, count, 4, 0);
		io_surface.attributes["JOINTS_0"] = GLTFAccessor::encode_new_accessor_from_vector4is(_state, quads, GLTFBufferView::TARGET_ARRAY_BUFFER);
		return;
	}
	if (joints.size() / 8 < count) {
		return;
	}
	const Vector<Vector4i> first = gltf_mesh_export::take_quads<Vector4i>(joints, count, 8, 0);
	const Vector<Vector4i> second = gltf_mesh_export::take_quads<Vector4i>(joints, count, 8, 4);
	io_surface.attributes["JOINTS_0"] = GLTFAccessor::encode_new_accessor_from_vector4is(_state, first, GLTFBufferView::TARGET_ARRAY_BUFFER);
	io_surface.attributes["JOINTS_1"] = GLTFAccessor::encode_new_accessor_from_vector4is(_state, second, GLTFBufferView::TARGET_ARRAY_BUFFER);
}

// glTF wants the weights of each vertex to sum to one.
void GLTFMeshExport::_write_skin_weights(Surface &io_surface) {
	const PackedRealArray weights = io_surface.arrays[Mesh::ARRAY_WEIGHTS];
	const int count = io_surface.vertex_count;
	const bool eight = weights.size() / 4 != count;
	if (eight && weights.size() / 8 < count) {
		return;
	}
	const int stride = eight ? 8 : 4;
	Vector<Vector4> first = gltf_mesh_export::take_quads<Vector4>(weights, count, stride, 0);
	Vector<Vector4> second = eight ? gltf_mesh_export::take_quads<Vector4>(weights, count, stride, 4) : Vector<Vector4>();
	for (int i = 0; i < count; i++) {
		const Vector4 a = first[i];
		const Vector4 b = eight ? second[i] : Vector4();
		const float total = eight ? a.x + a.y + a.z + a.w + b.x + b.y + b.z + b.w : a.x + a.y + a.z + a.w;
		const bool unusable = gltf_mesh_export::is_unusable_total(total);
		first.write[i] = unusable ? Vector4(1, 0, 0, 0) : a / total;
		if (eight) {
			second.write[i] = unusable ? Vector4() : b / total;
		}
	}
	io_surface.attributes["WEIGHTS_0"] = GLTFAccessor::encode_new_accessor_from_vector4s(_state, first, GLTFBufferView::TARGET_ARRAY_BUFFER);
	if (eight) {
		io_surface.attributes["WEIGHTS_1"] = GLTFAccessor::encode_new_accessor_from_vector4s(_state, second, GLTFBufferView::TARGET_ARRAY_BUFFER);
	}
}

// glTF winds front faces counter-clockwise, so triangles are turned around.
// Unindexed triangles get an index list for that.
void GLTFMeshExport::_write_indices(const Surface &in_surface, Dictionary &io_primitive) {
	Vector<int32_t> indices = in_surface.arrays[Mesh::ARRAY_INDEX];
	const bool triangles = in_surface.type == Mesh::PRIMITIVE_TRIANGLES;
	if (!indices.is_empty()) {
		for (int i = 0; triangles && i < indices.size(); i += 3) {
			SWAP(indices.write[i], indices.write[i + 2]);
		}
	} else if (triangles) {
		indices.resize(in_surface.vertex_count);
		for (int i = 0; i < in_surface.vertex_count; i += 3) {
			indices.write[i] = i;
			indices.write[i + 1] = i + 2;
			indices.write[i + 2] = i + 1;
		}
	} else {
		return;
	}
	io_primitive["indices"] = GLTFAccessor::encode_new_accessor_from_int32s(_state, indices, GLTFBufferView::TARGET_ELEMENT_ARRAY_BUFFER);
}

void GLTFMeshExport::_write_morph_targets(const Surface &in_surface, const Ref<ImporterMesh> &in_mesh, Array &out_targets) {
	if (in_mesh->get_blend_shape_count() > 0) {
		print_verbose("glTF: Mesh has targets");
	}
	static const MorphChannel POSITION = { "POSITION", Mesh::ARRAY_VERTEX, 1.0f };
	static const MorphChannel NORMAL = { "NORMAL", Mesh::ARRAY_NORMAL, 0.001f };
	for (int i = 0; i < in_mesh->get_blend_shape_count(); i++) {
		const Array shape = in_mesh->get_surface_blend_shape_arrays(in_surface.index, i);
		Dictionary target;
		_write_vector_offsets(in_surface, shape, POSITION, target);
		_write_vector_offsets(in_surface, shape, NORMAL, target);
		_write_tangent_offsets(in_surface, shape, target);
		out_targets.push_back(target);
	}
}

// A shape that does not match the base surface in size is left out.
void GLTFMeshExport::_write_vector_offsets(const Surface &in_surface, const Array &in_shape, const MorphChannel &in_channel, Dictionary &io_target) {
	Vector<Vector3> offsets = in_shape[in_channel.slot];
	const Vector<Vector3> base = in_surface.arrays[in_channel.slot];
	if (offsets.is_empty() || offsets.size() != base.size()) {
		return;
	}
	if (in_surface.shapes_hold_positions) {
		for (int i = 0; i < offsets.size(); i++) {
			offsets.write[i] = offsets[i] - base[i];
		}
	}
	_write_sparse_offsets(in_surface, in_channel, offsets, io_target);
}

// Tangents are stored as offsets in either blend shape mode.
void GLTFMeshExport::_write_tangent_offsets(const Surface &in_surface, const Array &in_shape, Dictionary &io_target) {
	const Vector<real_t> shape = in_shape[Mesh::ARRAY_TANGENT];
	const Vector<real_t> base = in_surface.arrays[Mesh::ARRAY_TANGENT];
	if (shape.is_empty() || shape.size() != base.size()) {
		return;
	}
	Vector<Vector3> offsets;
	offsets.resize(shape.size() / 4);
	for (int i = 0; i < offsets.size(); i++) {
		offsets.write[i] = Vector3(shape[i * 4] - base[i * 4], shape[i * 4 + 1] - base[i * 4 + 1], shape[i * 4 + 2] - base[i * 4 + 2]);
	}
	static const MorphChannel TANGENT = { "TANGENT", Mesh::ARRAY_TANGENT, 0.001f };
	_write_sparse_offsets(in_surface, TANGENT, offsets, io_target);
}

void GLTFMeshExport::_write_sparse_offsets(const Surface &in_surface, const MorphChannel &in_channel, const Vector<Vector3> &in_offsets, Dictionary &io_target) {
	const GLTFAccessorIndex base_accessor = in_surface.attributes[in_channel.attribute];
	if (base_accessor == -1) {
		return;
	}
	const GLTFAccessorIndex accessor = GLTFAccessor::encode_new_sparse_accessor_from_vec3s(_state, in_offsets, Vector<Vector3>(), in_channel.rounding, GLTFBufferView::TARGET_ARRAY_BUFFER);
	if (accessor != -1) {
		io_target[in_channel.attribute] = accessor;
	}
}

// A material is listed once however many surfaces use it.
void GLTFMeshExport::_write_material(const Ref<Material> &in_material, Dictionary &io_primitive) {
	if (in_material.is_null()) {
		return;
	}
	const HashMap<Ref<Material>, GLTFMaterialIndex>::Iterator listed = _state->material_cache.find(in_material);
	if (listed && listed->value != -1) {
		io_primitive["material"] = listed->value;
		return;
	}
	const GLTFMaterialIndex index = _state->materials.size();
	_state->materials.push_back(in_material);
	_state->material_cache.insert(in_material, index);
	io_primitive["material"] = index;
}
