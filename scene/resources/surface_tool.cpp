/**************************************************************************/
/*  surface_tool.cpp                                                      */

#include "surface_tool.h"

#include "core/containers/a_hash_map.h"
#include "core/object/class_registry.h"
#include "scene/resources/mesh_tools.h"

static constexpr int SURFACE_CUSTOM_CHANNELS = RenderingSystemEnums::ARRAY_CUSTOM_COUNT;
static constexpr uint64_t SURFACE_CUSTOM_MASKS[SURFACE_CUSTOM_CHANNELS] = { Mesh::ARRAY_FORMAT_CUSTOM0, Mesh::ARRAY_FORMAT_CUSTOM1, Mesh::ARRAY_FORMAT_CUSTOM2, Mesh::ARRAY_FORMAT_CUSTOM3 };
static constexpr int SURFACE_CUSTOM_SHIFTS[SURFACE_CUSTOM_CHANNELS] = { Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM1_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM2_SHIFT, Mesh::ARRAY_FORMAT_CUSTOM3_SHIFT };

// The packed arrays of one surface, read side by side one vertex at a time.
struct SurfaceColumns final {
	Vector<Vector3> positions;
	Vector<Vector3> normals;
	Vector<float> tangents;
	Vector<Color> colors;
	Vector<Vector2> uvs;
	Vector<Vector2> uv2s;
	Vector<int> bones;
	Vector<float> weights;
	Vector<float> customs[SURFACE_CUSTOM_CHANNELS];
	// Never zero, so MSVC can see that no division by it is.
	int64_t vertices = 1;

	explicit SurfaceColumns(const Array &in_arrays);

	[[nodiscard]] bool is_complete() const;
	uint64_t get_format() const;
	void read(int in_at, SurfaceTool::Vertex &r_vertex) const;

	int get_influences() const { return bones.is_empty() || weights.is_empty() ? 0 : bones.size() / vertices; }
	// An empty column is absent. Any other needs `in_width` values for each vertex.
	bool covers(int64_t in_size, int in_width) const { return in_size == 0 || in_size >= vertices * in_width; }
};

SurfaceColumns::SurfaceColumns(const Array &in_arrays) {
	positions = in_arrays[RenderingSystemEnums::ARRAY_VERTEX];
	vertices = MAX(positions.size(), 1);
	normals = in_arrays[RenderingSystemEnums::ARRAY_NORMAL];
	tangents = in_arrays[RenderingSystemEnums::ARRAY_TANGENT];
	colors = in_arrays[RenderingSystemEnums::ARRAY_COLOR];
	uvs = in_arrays[RenderingSystemEnums::ARRAY_TEX_UV];
	uv2s = in_arrays[RenderingSystemEnums::ARRAY_TEX_UV2];
	bones = in_arrays[RenderingSystemEnums::ARRAY_BONES];
	weights = in_arrays[RenderingSystemEnums::ARRAY_WEIGHTS];
	for (int i = 0; i < SURFACE_CUSTOM_CHANNELS; i++) {
		const Variant &column = in_arrays[RenderingSystemEnums::ARRAY_CUSTOM0 + i];
		CONTINUE_IF_MSG(column.get_type() == Variant::PACKED_BYTE_ARRAY, "Extracting Byte/Half formats is not supported");
		if (column.get_type() == Variant::PACKED_FLOAT32_ARRAY) {
			customs[i] = column;
		}
	}
}

bool SurfaceColumns::is_complete() const {
	const bool attributes = covers(normals.size(), 1) && covers(tangents.size(), 4) && covers(colors.size(), 1) && covers(uvs.size(), 1) && covers(uv2s.size(), 1);
	const bool skin = bones.is_empty() || weights.is_empty() || (get_influences() > 0 && covers(weights.size(), get_influences()));
	for (const Vector<float> &custom : customs) {
		// A color holds four components at most.
		if (!covers(custom.size(), 1) || custom.size() / vertices > 4) {
			return false;
		}
	}
	return attributes && skin;
}

uint64_t SurfaceColumns::get_format() const {
	uint64_t found = RenderingSystemEnums::ARRAY_FORMAT_VERTEX;
	found |= normals.is_empty() ? 0 : uint64_t(RenderingSystemEnums::ARRAY_FORMAT_NORMAL);
	found |= tangents.is_empty() ? 0 : uint64_t(RenderingSystemEnums::ARRAY_FORMAT_TANGENT);
	found |= colors.is_empty() ? 0 : uint64_t(RenderingSystemEnums::ARRAY_FORMAT_COLOR);
	found |= uvs.is_empty() ? 0 : uint64_t(RenderingSystemEnums::ARRAY_FORMAT_TEX_UV);
	found |= uv2s.is_empty() ? 0 : uint64_t(RenderingSystemEnums::ARRAY_FORMAT_TEX_UV2);
	found |= weights.is_empty() ? 0 : uint64_t(RenderingSystemEnums::ARRAY_FORMAT_WEIGHTS);
	found |= bones.is_empty() || weights.is_empty() ? 0 : uint64_t(RenderingSystemEnums::ARRAY_FORMAT_BONES);
	found |= get_influences() == 8 ? uint64_t(RenderingSystemEnums::ARRAY_FLAG_USE_8_BONE_WEIGHTS) : 0;
	for (int i = 0; i < SURFACE_CUSTOM_CHANNELS; i++) {
		const int width = customs[i].size() / vertices;
		if (width > 0) {
			// The float formats are in order of width, starting at one.
			found |= SURFACE_CUSTOM_MASKS[i] | (uint64_t(SurfaceTool::CUSTOM_R_FLOAT + width - 1) << SURFACE_CUSTOM_SHIFTS[i]);
		}
	}
	return found;
}

void SurfaceColumns::read(int in_at, SurfaceTool::Vertex &r_vertex) const {
	r_vertex.vertex = positions[in_at];
	r_vertex.normal = normals.is_empty() ? Vector3() : normals[in_at];
	r_vertex.color = colors.is_empty() ? Color() : colors[in_at];
	r_vertex.uv = uvs.is_empty() ? Vector2() : uvs[in_at];
	r_vertex.uv2 = uv2s.is_empty() ? Vector2() : uv2s[in_at];
	if (!tangents.is_empty()) {
		const float *tangent = tangents.ptr() + in_at * 4;
		r_vertex.tangent = Vector4(tangent[0], tangent[1], tangent[2], tangent[3]);
	}
	const int influences = get_influences();
	if (influences > 0) {
		r_vertex.bones = bones.slice(in_at * influences, (in_at + 1) * influences);
		r_vertex.weights = weights.slice(in_at * influences, (in_at + 1) * influences);
	}
	for (int i = 0; i < SURFACE_CUSTOM_CHANNELS; i++) {
		const int width = customs[i].size() / vertices;
		for (int k = 0; k < width; k++) {
			r_vertex.custom[i][k] = customs[i][in_at * width + k];
		}
	}
}

// The vertices and indices of one surface's arrays, and the format they imply.
static uint64_t _read_surface_arrays(const Array &in_arrays, LocalVector<SurfaceTool::Vertex> &out_vertices, LocalVector<int> &out_indices) {
	uint64_t found = 0;
	SurfaceTool::create_vertex_array_from_arrays(in_arrays, out_vertices, &found);
	RETURN_VALUE_IF(out_vertices.is_empty(), 0);

	out_indices.clear();
	const Vector<int> indices = in_arrays[RenderingSystemEnums::ARRAY_INDEX];
	for (const int index : indices) {
		out_indices.push_back(index);
	}
	return indices.is_empty() ? found : found | RenderingSystemEnums::ARRAY_FORMAT_INDEX;
}

struct SurfaceInfluence final {
	int bone = 0;
	float weight = 0.0;
	// Sorting puts the strongest first.
	bool operator<(const SurfaceInfluence &in_other) const { return weight > in_other.weight; }
};

// Keeps the strongest influences and makes them add up to one, or pads with
// unweighted ones.
static void _fit_influences(SurfaceTool::Vertex &io_vertex, int in_count) {
	if (io_vertex.weights.size() <= in_count) {
		io_vertex.bones.resize_initialized(in_count);
		io_vertex.weights.resize_initialized(in_count);
		return;
	}

	Vector<SurfaceInfluence> influences;
	for (int i = 0; i < io_vertex.weights.size(); i++) {
		influences.push_back({ io_vertex.bones[i], io_vertex.weights[i] });
	}
	influences.sort();
	influences.resize(in_count);

	float total = 0.0;
	for (const SurfaceInfluence &influence : influences) {
		total += influence.weight;
	}
	io_vertex.bones.resize(in_count);
	io_vertex.weights.resize(in_count);
	for (int i = 0; i < in_count; i++) {
		io_vertex.bones.write[i] = influences[i].bone;
		io_vertex.weights.write[i] = total > 0 ? influences[i].weight / total : 0;
	}
}

// A triangle's corners in ascending order, so winding and first corner do not matter.
static Vector3i _sorted_corners(const int *in_triangle) {
	Vector3i corners(in_triangle[0], in_triangle[1], in_triangle[2]);
	if (corners.x > corners.y) {
		SWAP(corners.x, corners.y);
	}
	if (corners.y > corners.z) {
		SWAP(corners.y, corners.z);
	}
	if (corners.x > corners.y) {
		SWAP(corners.x, corners.y);
	}
	return corners;
}

uint32_t SurfaceTool::TriangleHasher::hash(const int *in_triangle) {
	return HashMapHasherDefault::hash(_sorted_corners(in_triangle));
}

bool SurfaceTool::TriangleHasher::compare(const int *in_lhs, const int *in_rhs) {
	return _sorted_corners(in_lhs) == _sorted_corners(in_rhs);
}

// Drops triangles that repeat another or that use a vertex twice.
void SurfaceTool::_drop_repeated_triangles(PackedInt32Array &io_indices) {
	const int triangles = io_indices.size() / 3;
	int *indices = io_indices.ptrw();
	// Keys point at kept triangles, which are never written over again.
	AHashMap<const int *, bool, TriangleHasher, TriangleHasher> kept;
	for (int i = 0; i < triangles; i++) {
		const int *triangle = indices + i * 3;
		const bool is_flat = triangle[0] == triangle[1] || triangle[1] == triangle[2] || triangle[2] == triangle[0];
		if (is_flat || kept.has(triangle)) {
			continue;
		}
		int *slot = indices + kept.size() * 3;
		memmove(slot, triangle, 3 * sizeof(int));
		kept.insert_new(slot, true);
	}
	io_indices.resize(kept.size() * 3);
}

void SurfaceTool::strip_mesh_arrays(PackedVector3Array &out_vertices, PackedInt32Array &out_indices) {
	// Equal positions are welded first, so that triangles compare by index.
	Vector3 *points = out_vertices.ptrw();
	uint32_t *corners = reinterpret_cast<uint32_t *>(out_indices.ptrw());
	const Span<uint8_t> bytes(reinterpret_cast<uint8_t *>(points), out_vertices.size() * sizeof(Vector3));
	const Span<uint32_t> indices(corners, out_indices.size());
	LocalVector<uint32_t> remap;
	remap.resize(out_vertices.size());
	const uint32_t unique = MeshTools::generate_vertex_remap(remap.ptr(), indices, bytes, sizeof(Vector3));
	MeshTools::remap_vertices(reinterpret_cast<uint8_t *>(points), bytes, sizeof(Vector3), remap);
	MeshTools::remap_indices(corners, indices, remap);
	out_vertices.resize(unique);
	_drop_repeated_triangles(out_indices);
}

bool SurfaceTool::Vertex::operator==(const Vertex &in_vertex) const {
	for (int i = 0; i < SURFACE_CUSTOM_CHANNELS; i++) {
		if (custom[i] != in_vertex.custom[i]) {
			return false;
		}
	}
	const bool shape = vertex == in_vertex.vertex && normal == in_vertex.normal && tangent == in_vertex.tangent && smooth_group == in_vertex.smooth_group;
	const bool surface = color == in_vertex.color && uv == in_vertex.uv && uv2 == in_vertex.uv2;
	return shape && surface && bones == in_vertex.bones && weights == in_vertex.weights;
}

template <typename T>
static uint32_t _hash_vertex_member(const T &in_member, uint32_t in_hash) {
	return hash_murmur3_buffer(&in_member, sizeof(T), in_hash);
}

uint32_t SurfaceTool::VertexHasher::hash(const Vertex &in_vtx) {
	// Members are hashed one by one. With double precision the padding between
	// them holds unset bytes.
	uint32_t h = hash_murmur3_buffer(in_vtx.bones.ptr(), in_vtx.bones.size() * sizeof(int));
	h = hash_murmur3_buffer(in_vtx.weights.ptr(), in_vtx.weights.size() * sizeof(float), h);
	h = _hash_vertex_member(in_vtx.vertex, h);
	h = _hash_vertex_member(in_vtx.normal, h);
	h = _hash_vertex_member(in_vtx.tangent, h);
	h = _hash_vertex_member(in_vtx.uv, h);
	h = _hash_vertex_member(in_vtx.uv2, h);
	h = _hash_vertex_member(in_vtx.color, h);
	h = _hash_vertex_member(in_vtx.custom, h);
	return hash_fmix32(hash_murmur3_one_32(in_vtx.smooth_group, h));
}

bool SurfaceTool::SmoothGroupVertex::operator==(const SmoothGroupVertex &in_vertex) const {
	return vertex == in_vertex.vertex && smooth_group == in_vertex.smooth_group;
}

uint32_t SurfaceTool::SmoothGroupVertexHasher::hash(const SmoothGroupVertex &in_vtx) {
	return hash_fmix32(hash_murmur3_one_32(in_vtx.smooth_group, HashMapHasherDefault::hash(in_vtx.vertex)));
}

void SurfaceTool::begin(Mesh::PrimitiveType in_primitive) {
	// The weight count is chosen before the surface starts, so it outlives the reset.
	const SkinWeightCount chosen = skin_weights;
	clear();
	skin_weights = chosen;
	primitive = in_primitive;
	begun = true;
	first = true;
}

void SurfaceTool::add_vertex(const Vector3 &in_vertex) {
	RETURN_IF(!begun);

	Vertex added;
	added.vertex = in_vertex;
	added.normal = last_normal;
	added.tangent = last_tangent;
	added.color = last_color;
	added.uv = last_uv;
	added.uv2 = last_uv2;
	added.bones = last_bones;
	added.weights = last_weights;
	added.smooth_group = last_smooth_group;
	for (int i = 0; i < SURFACE_CUSTOM_CHANNELS; i++) {
		added.custom[i] = last_custom[i];
	}

	if (format & (Mesh::ARRAY_FORMAT_BONES | Mesh::ARRAY_FORMAT_WEIGHTS)) {
		const int count = _get_influence_count();
		if (added.weights.size() != count || added.bones.size() != count) {
			RETURN_IF(added.weights.size() != added.bones.size());
			_fit_influences(added, count);
		}
	}

	vertex_array.push_back(added);
	first = false;
	format |= Mesh::ARRAY_FORMAT_VERTEX;
}

// An attribute joins the surface with its first vertex. Later ones only change it.
bool SurfaceTool::_accepts(uint64_t in_attribute) const {
	return begun && (first || (format & in_attribute));
}

void SurfaceTool::set_color(Color in_color) {
	RETURN_IF(!_accepts(Mesh::ARRAY_FORMAT_COLOR));
	format |= Mesh::ARRAY_FORMAT_COLOR;
	last_color = in_color;
}

void SurfaceTool::set_normal(const Vector3 &in_normal) {
	RETURN_IF(!_accepts(Mesh::ARRAY_FORMAT_NORMAL));
	format |= Mesh::ARRAY_FORMAT_NORMAL;
	last_normal = in_normal;
}

void SurfaceTool::set_tangent(const Plane &in_tangent_arg) {
	RETURN_IF(!_accepts(Mesh::ARRAY_FORMAT_TANGENT));
	format |= Mesh::ARRAY_FORMAT_TANGENT;
	const Vector3 &axis = in_tangent_arg.normal;
	last_tangent = Vector4(axis.x, axis.y, axis.z, in_tangent_arg.d);
}

void SurfaceTool::set_uv(const Vector2 &in_uv) {
	RETURN_IF(!_accepts(Mesh::ARRAY_FORMAT_TEX_UV));
	format |= Mesh::ARRAY_FORMAT_TEX_UV;
	last_uv = in_uv;
}

void SurfaceTool::set_uv2(const Vector2 &in_uv2) {
	RETURN_IF(!_accepts(Mesh::ARRAY_FORMAT_TEX_UV2));
	format |= Mesh::ARRAY_FORMAT_TEX_UV2;
	last_uv2 = in_uv2;
}

void SurfaceTool::set_custom(int in_channel_index, const Color &in_custom) {
	RETURN_IF_BAD_INDEX(in_channel_index, SURFACE_CUSTOM_CHANNELS);
	RETURN_IF(last_custom_format[in_channel_index] == CUSTOM_MAX);
	RETURN_IF(!_accepts(SURFACE_CUSTOM_MASKS[in_channel_index]));
	format |= SURFACE_CUSTOM_MASKS[in_channel_index];
	last_custom[in_channel_index] = in_custom;
}

int SurfaceTool::_get_influence_count() const {
	return skin_weights == SKIN_8_WEIGHTS ? 8 : 4;
}

uint64_t SurfaceTool::_get_skin_flag() const {
	return skin_weights == SKIN_8_WEIGHTS ? uint64_t(Mesh::ARRAY_FLAG_USE_8_BONE_WEIGHTS) : 0;
}

void SurfaceTool::set_bones(const Vector<int> &in_bones) {
	RETURN_IF(!_accepts(Mesh::ARRAY_FORMAT_BONES));
	format |= Mesh::ARRAY_FORMAT_BONES | _get_skin_flag();
	last_bones = in_bones;
}

void SurfaceTool::set_weights(const Vector<float> &in_weights) {
	RETURN_IF(!_accepts(Mesh::ARRAY_FORMAT_WEIGHTS));
	format |= Mesh::ARRAY_FORMAT_WEIGHTS | _get_skin_flag();
	last_weights = in_weights;
}

void SurfaceTool::set_smooth_group(uint32_t in_group_arg) {
	last_smooth_group = in_group_arg;
}

void SurfaceTool::_add_triangle_fan(const Vector<Vector3> &in_vertices, const Vector<Vector2> &in_uvs, const Vector<Color> &in_colors, const Vector<Vector2> &in_uv2s, const Vector<Vector3> &in_normals, const TypedArray<Plane> &in_tangents_arg) {
	add_triangle_fan(in_vertices, in_uvs, in_colors, in_uv2s, in_normals, Variant(in_tangents_arg));
}

void SurfaceTool::add_triangle_fan(const Vector<Vector3> &in_vertices, const Vector<Vector2> &in_uvs, const Vector<Color> &in_colors, const Vector<Vector2> &in_uv2s, const Vector<Vector3> &in_normals, const Vector<Plane> &in_tangents_arg) {
	RETURN_IF(!begun);
	RETURN_IF(primitive != Mesh::PRIMITIVE_TRIANGLES);
	RETURN_IF(in_vertices.size() < 3);

	for (int i = 1; i + 1 < in_vertices.size(); i++) {
		for (const int corner : { 0, i, i + 1 }) {
			if (corner < in_colors.size()) {
				set_color(in_colors[corner]);
			}
			if (corner < in_uvs.size()) {
				set_uv(in_uvs[corner]);
			}
			if (corner < in_uv2s.size()) {
				set_uv2(in_uv2s[corner]);
			}
			if (corner < in_normals.size()) {
				set_normal(in_normals[corner]);
			}
			if (corner < in_tangents_arg.size()) {
				set_tangent(in_tangents_arg[corner]);
			}
			add_vertex(in_vertices[corner]);
		}
	}
}

void SurfaceTool::add_index(int in_index) {
	RETURN_IF(!begun);
	RETURN_IF(in_index < 0);

	format |= Mesh::ARRAY_FORMAT_INDEX;
	index_array.push_back(in_index);
}

// One member of every vertex, as the packed array a surface takes.
template <typename T>
static Vector<T> _gather_vertex_member(const LocalVector<SurfaceTool::Vertex> &in_vertices, T SurfaceTool::Vertex::*in_member) {
	Vector<T> values;
	values.resize(in_vertices.size());
	T *out = values.ptrw();
	for (uint32_t i = 0; i < in_vertices.size(); i++) {
		out[i] = in_vertices[i].*in_member;
	}
	return values;
}

// Bones or weights. A vertex without exactly `in_count` of them is left at zero.
template <typename T>
static Vector<T> _gather_influences(const LocalVector<SurfaceTool::Vertex> &in_vertices, Vector<T> SurfaceTool::Vertex::*in_member, int in_count, const char *in_what) {
	Vector<T> values;
	values.resize_initialized(in_vertices.size() * in_count);
	T *out = values.ptrw();
	for (uint32_t i = 0; i < in_vertices.size(); i++) {
		const Vector<T> &held = in_vertices[i].*in_member;
		if (held.size() != in_count) {
			PRINT_ERROR_ONCE(vformat("Invalid %s size %d vs count %d", in_what, held.size(), in_count));
			continue;
		}
		memcpy(out + i * in_count, held.ptr(), in_count * sizeof(T));
	}
	return values;
}

static Vector<float> _gather_tangent_floats(const LocalVector<SurfaceTool::Vertex> &in_vertices) {
	Vector<float> values;
	values.resize(in_vertices.size() * 4);
	float *out = values.ptrw();
	for (const SurfaceTool::Vertex &vertex : in_vertices) {
		for (int i = 0; i < 4; i++) {
			*out++ = vertex.tangent[i];
		}
	}
	return values;
}

// The first `in_width` components of one custom channel.
static Vector<float> _pack_custom_floats(const LocalVector<SurfaceTool::Vertex> &in_vertices, int in_channel, int in_width) {
	Vector<float> values;
	values.resize(in_vertices.size() * in_width);
	float *out = values.ptrw();
	for (const SurfaceTool::Vertex &vertex : in_vertices) {
		for (int i = 0; i < in_width; i++) {
			*out++ = vertex.custom[in_channel][i];
		}
	}
	return values;
}

static Vector<uint8_t> _pack_custom_halves(const LocalVector<SurfaceTool::Vertex> &in_vertices, int in_channel, int in_width) {
	Vector<uint8_t> values;
	values.resize(in_vertices.size() * in_width * sizeof(uint16_t));
	uint16_t *out = reinterpret_cast<uint16_t *>(values.ptrw());
	for (const SurfaceTool::Vertex &vertex : in_vertices) {
		for (int i = 0; i < in_width; i++) {
			*out++ = Math::make_half_float(vertex.custom[in_channel][i]);
		}
	}
	return values;
}

// One byte per component, scaled to 0 to 255, or to -127 to 127 when signed.
static Vector<uint8_t> _pack_custom_bytes(const LocalVector<SurfaceTool::Vertex> &in_vertices, int in_channel, bool in_signed) {
	const double scale = in_signed ? 127.0 : 255.0;
	const int32_t low = in_signed ? -128 : 0;
	const int32_t high = in_signed ? 127 : 255;
	Vector<uint8_t> values;
	values.resize(in_vertices.size() * 4);
	uint8_t *out = values.ptrw();
	for (const SurfaceTool::Vertex &vertex : in_vertices) {
		for (int i = 0; i < 4; i++) {
			*out++ = uint8_t(CLAMP(int32_t(vertex.custom[in_channel][i] * scale), low, high));
		}
	}
	return values;
}

static Variant _pack_custom(const LocalVector<SurfaceTool::Vertex> &in_vertices, int in_channel, SurfaceTool::CustomFormat in_format) {
	switch (in_format) {
		case SurfaceTool::CUSTOM_RGBA8_UNORM:
			return _pack_custom_bytes(in_vertices, in_channel, false);
		case SurfaceTool::CUSTOM_RGBA8_SNORM:
			return _pack_custom_bytes(in_vertices, in_channel, true);
		case SurfaceTool::CUSTOM_RG_HALF:
			return _pack_custom_halves(in_vertices, in_channel, 2);
		case SurfaceTool::CUSTOM_RGBA_HALF:
			return _pack_custom_halves(in_vertices, in_channel, 4);
		case SurfaceTool::CUSTOM_R_FLOAT:
			return _pack_custom_floats(in_vertices, in_channel, 1);
		case SurfaceTool::CUSTOM_RG_FLOAT:
			return _pack_custom_floats(in_vertices, in_channel, 2);
		case SurfaceTool::CUSTOM_RGB_FLOAT:
			return _pack_custom_floats(in_vertices, in_channel, 3);
		case SurfaceTool::CUSTOM_RGBA_FLOAT:
			return _pack_custom_floats(in_vertices, in_channel, 4);
		default:
			return Variant();
	}
}

Variant SurfaceTool::_commit_array(Mesh::ArrayType in_type) const {
	switch (in_type) {
		case Mesh::ARRAY_VERTEX:
			return _gather_vertex_member(vertex_array, &Vertex::vertex);
		case Mesh::ARRAY_NORMAL:
			return _gather_vertex_member(vertex_array, &Vertex::normal);
		case Mesh::ARRAY_TANGENT:
			return _gather_tangent_floats(vertex_array);
		case Mesh::ARRAY_COLOR:
			return _gather_vertex_member(vertex_array, &Vertex::color);
		case Mesh::ARRAY_TEX_UV:
			return _gather_vertex_member(vertex_array, &Vertex::uv);
		case Mesh::ARRAY_TEX_UV2:
			return _gather_vertex_member(vertex_array, &Vertex::uv2);
		case Mesh::ARRAY_BONES:
			return _gather_influences(vertex_array, &Vertex::bones, _get_influence_count(), "bones");
		case Mesh::ARRAY_WEIGHTS:
			return _gather_influences(vertex_array, &Vertex::weights, _get_influence_count(), "weight");
		case Mesh::ARRAY_INDEX:
			return index_array.is_empty() ? Variant() : Variant(Vector<int>(index_array.span()));
		default: {
			const int channel = in_type - Mesh::ARRAY_CUSTOM0;
			return _pack_custom(vertex_array, channel, last_custom_format[channel]);
		}
	}
}

Array SurfaceTool::commit_to_arrays() {
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	for (int i = 0; i < Mesh::ARRAY_MAX; i++) {
		if (format & (1ULL << i)) {
			arrays[i] = _commit_array(Mesh::ArrayType(i));
		}
	}
	return arrays;
}

Ref<ArrayMesh> SurfaceTool::commit(const Ref<ArrayMesh> &in_existing, uint64_t in_compress_flags) {
	Ref<ArrayMesh> mesh = in_existing;
	if (mesh.is_null()) {
		mesh.instantiate();
	}
	if (vertex_array.is_empty()) {
		return mesh;
	}

	// Only the compression flags come from the caller. The rest follows the arrays.
	uint64_t flags = in_compress_flags & ~((uint64_t(1) << RenderingSystemEnums::ARRAY_COMPRESS_FLAGS_BASE) - 1);
	for (int i = 0; i < SURFACE_CUSTOM_CHANNELS; i++) {
		if (last_custom_format[i] != CUSTOM_MAX) {
			flags |= uint64_t(last_custom_format[i]) << SURFACE_CUSTOM_SHIFTS[i];
		}
	}

	const int surface = mesh->get_surface_count();
	mesh->add_surface_from_arrays(primitive, commit_to_arrays(), Array(), Dictionary(), flags);
	if (material.is_valid()) {
		mesh->surface_set_material(surface, material);
	}
	return mesh;
}

void SurfaceTool::index() {
	if (!index_array.is_empty()) {
		return;
	}

	// Each vertex moves down to its slot, so the keys stay valid.
	AHashMap<Vertex &, int, VertexHasher> welded(vertex_array.size());
	for (Vertex &vertex : vertex_array) {
		const int *found = welded.getptr(vertex);
		if (found) {
			index_array.push_back(*found);
			continue;
		}
		const int slot = welded.size();
		vertex_array[slot] = vertex;
		welded.insert_new(vertex_array[slot], slot);
		index_array.push_back(slot);
	}

	vertex_array.resize(welded.size());
	format |= Mesh::ARRAY_FORMAT_INDEX;
}

bool SurfaceTool::_are_indices_valid() const {
	for (const int index : index_array) {
		if (uint32_t(index) >= vertex_array.size()) {
			return false;
		}
	}
	return true;
}

void SurfaceTool::deindex() {
	if (index_array.is_empty()) {
		return;
	}
	// Checked before anything changes, so a bad index leaves the surface as it was.
	RETURN_IF(!_are_indices_valid());

	LocalVector<Vertex> expanded;
	expanded.reserve(index_array.size());
	for (const int index : index_array) {
		expanded.push_back(vertex_array[index]);
	}
	vertex_array = std::move(expanded);
	index_array.clear();
	format &= ~Mesh::ARRAY_FORMAT_INDEX;
}

void SurfaceTool::create_vertex_array_from_arrays(const Array &in_arrays, LocalVector<SurfaceTool::Vertex> &ret, uint64_t *out_format) {
	RETURN_IF(in_arrays.size() < RenderingSystemEnums::ARRAY_MAX);

	ret.clear();
	if (out_format) {
		*out_format = 0;
	}
	const SurfaceColumns columns(in_arrays);
	if (columns.positions.is_empty()) {
		return;
	}
	RETURN_IF_MSG(!columns.is_complete(), "Every surface array needs its values for each vertex.");

	ret.resize(columns.positions.size());
	for (uint32_t i = 0; i < ret.size(); i++) {
		columns.read(i, ret[i]);
	}
	if (out_format) {
		*out_format = columns.get_format();
	}
}

// How many values a custom format holds for each vertex.
static int _custom_width(SurfaceTool::CustomFormat in_format) {
	if (in_format >= SurfaceTool::CUSTOM_R_FLOAT) {
		return in_format - SurfaceTool::CUSTOM_R_FLOAT + 1;
	}
	return in_format == SurfaceTool::CUSTOM_RG_HALF ? 2 : 4;
}

// Takes the custom formats and the weight count that new arrays call for. A
// channel in `in_held` keeps its chosen format unless the arrays are wider.
void SurfaceTool::_adopt_format(uint64_t in_added, uint64_t in_held) {
	for (int i = 0; i < SURFACE_CUSTOM_CHANNELS; i++) {
		if (!(in_added & SURFACE_CUSTOM_MASKS[i])) {
			continue;
		}
		const CustomFormat added = CustomFormat((in_added >> SURFACE_CUSTOM_SHIFTS[i]) & RenderingSystemEnums::ARRAY_FORMAT_CUSTOM_MASK);
		if (!(in_held & SURFACE_CUSTOM_MASKS[i]) || _custom_width(added) > _custom_width(last_custom_format[i])) {
			last_custom_format[i] = added;
		}
	}
	if (in_added & Mesh::ARRAY_FLAG_USE_8_BONE_WEIGHTS) {
		skin_weights = SKIN_8_WEIGHTS;
	}
}

void SurfaceTool::create_from_arrays(const Array &in_arrays, Mesh::PrimitiveType in_primitive_type) {
	clear();
	primitive = in_primitive_type;
	format = _read_surface_arrays(in_arrays, vertex_array, index_array);
	_adopt_format(format, 0);
}

void SurfaceTool::create_from_triangle_arrays(const Array &in_arrays) {
	create_from_arrays(in_arrays, Mesh::PRIMITIVE_TRIANGLES);
}

void SurfaceTool::create_from(const Ref<Mesh> &in_existing, int in_surface) {
	RETURN_IF_MSG(in_existing.is_null(), "First argument in SurfaceTool::create_from() must be a valid object of type Mesh");

	create_from_arrays(in_existing->surface_get_arrays(in_surface), in_existing->surface_get_primitive_type(in_surface));
	material = in_existing->surface_get_material(in_surface);
}

static int _find_blend_shape(const Ref<Mesh> &in_mesh, const String &in_name) {
	for (int i = 0; i < in_mesh->get_blend_shape_count(); i++) {
		if (String(in_mesh->get_blend_shape_name(i)) == in_name) {
			return i;
		}
	}
	return -1;
}

void SurfaceTool::create_from_blend_shape(const Ref<Mesh> &in_existing, int in_surface, const String &in_blend_shape_name) {
	RETURN_IF_MSG(in_existing.is_null(), "First argument in SurfaceTool::create_from_blend_shape() must be a valid object of type Mesh");

	clear();
	primitive = in_existing->surface_get_primitive_type(in_surface);
	const Array shapes = in_existing->surface_get_blend_shape_arrays(in_surface);
	const int shape = _find_blend_shape(in_existing, in_blend_shape_name);
	RETURN_IF(shape < 0 || shape >= shapes.size());
	const Array morphed = shapes[shape];
	RETURN_IF(morphed.size() != RenderingSystemEnums::ARRAY_MAX);
	Array arrays = in_existing->surface_get_arrays(in_surface);
	RETURN_IF(arrays.size() != RenderingSystemEnums::ARRAY_MAX);

	// The shape moves positions, normals and tangents. Skin and indices stay.
	for (const int moved : { RenderingSystemEnums::ARRAY_VERTEX, RenderingSystemEnums::ARRAY_NORMAL, RenderingSystemEnums::ARRAY_TANGENT }) {
		arrays[moved] = morphed[moved];
	}
	_read_surface_arrays(arrays, vertex_array, index_array);
	material = in_existing->surface_get_material(in_surface);
	format = in_existing->surface_get_format(in_surface);
	_adopt_format(format, 0);
}

static void _transform_vertices(LocalVector<SurfaceTool::Vertex> &io_vertices, uint64_t in_format, const Transform3D &in_xform) {
	const real_t determinant = in_xform.basis.determinant();
	// A mirrored transform swaps the side the bitangent is on.
	const float flip = determinant < 0 ? -1.0f : 1.0f;
	// Normals stay at right angles to the surface under the inverse transpose.
	const Basis normal_basis = determinant != 0 ? in_xform.basis.inverse().transposed() : in_xform.basis;
	for (SurfaceTool::Vertex &vertex : io_vertices) {
		vertex.vertex = in_xform.xform(vertex.vertex);
		if (in_format & RenderingSystemEnums::ARRAY_FORMAT_NORMAL) {
			vertex.normal = normal_basis.xform(vertex.normal).normalized();
		}
		if (in_format & RenderingSystemEnums::ARRAY_FORMAT_TANGENT) {
			const Vector3 axis = in_xform.basis.xform(Vector3(vertex.tangent.x, vertex.tangent.y, vertex.tangent.z)).normalized();
			vertex.tangent = Vector4(axis.x, axis.y, axis.z, vertex.tangent.w * flip);
		}
	}
}

// Adds geometry after what is already held. When only one side is indexed, the
// other is numbered in order, or its triangles would be lost.
void SurfaceTool::_append(const LocalVector<Vertex> &in_vertices, const LocalVector<int> &in_indices) {
	const int from = vertex_array.size();
	const bool indexed = !index_array.is_empty() || !in_indices.is_empty();
	if (indexed && index_array.is_empty()) {
		for (int i = 0; i < from; i++) {
			index_array.push_back(i);
		}
	}
	for (const Vertex &vertex : in_vertices) {
		vertex_array.push_back(vertex);
	}
	for (const int index : in_indices) {
		index_array.push_back(index + from);
	}
	if (indexed && in_indices.is_empty()) {
		for (int i = from; i < int(vertex_array.size()); i++) {
			index_array.push_back(i);
		}
	}
	if (indexed) {
		format |= Mesh::ARRAY_FORMAT_INDEX;
	}
}

// Vertices with four influences gain four unweighted ones on an eight weight surface.
void SurfaceTool::_widen_skin() {
	if (skin_weights != SKIN_8_WEIGHTS || !(format & Mesh::ARRAY_FORMAT_BONES)) {
		return;
	}
	format |= Mesh::ARRAY_FLAG_USE_8_BONE_WEIGHTS;
	for (Vertex &vertex : vertex_array) {
		if (vertex.bones.size() == 4) {
			_fit_influences(vertex, 8);
		}
	}
}

void SurfaceTool::append_from(const Ref<Mesh> &in_existing, int in_surface, const Transform3D &in_xform) {
	RETURN_IF_MSG(in_existing.is_null(), "First argument in SurfaceTool::append_from() must be a valid object of type Mesh");

	if (vertex_array.is_empty()) {
		primitive = in_existing->surface_get_primitive_type(in_surface);
		format = 0;
	}

	LocalVector<Vertex> added;
	LocalVector<int> added_indices;
	const uint64_t added_format = _read_surface_arrays(in_existing->surface_get_arrays(in_surface), added, added_indices);
	_transform_vertices(added, added_format, in_xform);
	_append(added, added_indices);
	_adopt_format(added_format, format);
	format |= added_format;
	_widen_skin();

	if (index_array.size() % 3) {
		PRINT_WARNING("SurfaceTool: Index array not a multiple of 3.");
	}
}

static Vector4 _corner_tangent(const float *in_tangents, uint32_t in_corner) {
	const float *tangent = in_tangents + in_corner * 4;
	return Vector4(tangent[0], tangent[1], tangent[2], tangent[3]);
}

// Gives each vertex the tangent of its corners. With splitting, a vertex whose
// corners disagree is copied, one copy for each distinct tangent.
void SurfaceTool::_apply_corner_tangents(const float *in_tangents, bool in_split) {
	for (uint32_t at = 0; at < index_array.size(); at++) {
		vertex_array[index_array[at]].tangent = _corner_tangent(in_tangents, at);
	}
	if (!in_split) {
		return;
	}

	// For each vertex, its next copy. -1 ends the chain.
	LocalVector<int> next_copy;
	next_copy.resize(vertex_array.size());
	for (int &next : next_copy) {
		next = -1;
	}
	for (uint32_t at = 0; at < index_array.size(); at++) {
		const Vector4 wanted = _corner_tangent(in_tangents, at);
		const int original = index_array[at];
		int found = original;
		while (found >= 0 && vertex_array[found].tangent != wanted) {
			found = next_copy[found];
		}
		if (found < 0) {
			found = vertex_array.size();
			Vertex copy = vertex_array[original];
			copy.tangent = wanted;
			vertex_array.push_back(copy);
			next_copy.push_back(next_copy[original]);
			next_copy[original] = found;
		}
		index_array[at] = found;
	}
}

void SurfaceTool::_generate_tangents_bind() {
	generate_tangents(/*split*/ false);
}

// The inputs are single precision, whatever precision the vertices use.
static LocalVector<MeshTools::TangentVertex> _tangent_inputs(const LocalVector<SurfaceTool::Vertex> &in_vertices) {
	LocalVector<MeshTools::TangentVertex> inputs;
	inputs.resize(in_vertices.size());
	for (uint32_t i = 0; i < in_vertices.size(); i++) {
		const SurfaceTool::Vertex &vertex = in_vertices[i];
		for (int axis = 0; axis < 3; axis++) {
			inputs[i].position[axis] = vertex.vertex[axis];
			inputs[i].normal[axis] = vertex.normal[axis];
		}
		inputs[i].uv[0] = vertex.uv.x;
		inputs[i].uv[1] = vertex.uv.y;
	}
	return inputs;
}

void SurfaceTool::generate_tangents(bool in_split) {
	RETURN_IF_MSG(!(format & Mesh::ARRAY_FORMAT_TEX_UV), "UVs are required to generate tangents.");
	RETURN_IF(!(format & Mesh::ARRAY_FORMAT_NORMAL));
	RETURN_IF(primitive != Mesh::PRIMITIVE_TRIANGLES);

	if (vertex_array.is_empty()) {
		format |= Mesh::ARRAY_FORMAT_TANGENT;
		return;
	}

	const bool indexed = !index_array.is_empty();
	const uint32_t corners = indexed ? index_array.size() : vertex_array.size();
	RETURN_IF(corners % 3 != 0);
	RETURN_IF(!_are_indices_valid());

	const LocalVector<MeshTools::TangentVertex> inputs = _tangent_inputs(vertex_array);
	LocalVector<float> tangents;
	tangents.resize(corners * 4);
	if (indexed) {
		MeshTools::generate_tangents(tangents.ptr(), Span<uint32_t>(reinterpret_cast<const uint32_t *>(index_array.ptr()), corners), inputs);
		_apply_corner_tangents(tangents.ptr(), in_split);
	} else {
		MeshTools::generate_tangents(tangents.ptr(), inputs);
		for (uint32_t i = 0; i < corners; i++) {
			vertex_array[i].tangent = _corner_tangent(tangents.ptr(), i);
		}
	}
	format |= Mesh::ARRAY_FORMAT_TANGENT;
}

// Each face gives its normal to its corners. Corners in a smoothing group share
// the sum of the faces around their position.
void SurfaceTool::_smooth_normals(bool in_flip) {
	AHashMap<SmoothGroupVertex, Vector3, SmoothGroupVertexHasher> sums(vertex_array.size());
	for (uint32_t at = 0; at < vertex_array.size(); at += 3) {
		Vertex *face = &vertex_array[at];
		const Vector3 normal = Plane(face[in_flip ? 2 : 0].vertex, face[1].vertex, face[in_flip ? 0 : 2].vertex).normal;
		for (int corner = 0; corner < 3; corner++) {
			if (face[corner].smooth_group == UINT32_MAX) {
				face[corner].normal = normal;
				continue;
			}
			Vector3 *sum = sums.getptr(face[corner]);
			if (sum) {
				*sum += normal;
			} else {
				sums.insert_new(face[corner], normal);
			}
		}
	}

	for (Vertex &vertex : vertex_array) {
		if (vertex.smooth_group != UINT32_MAX) {
			// A position that is not a number never matches its own entry.
			const Vector3 *sum = sums.getptr(vertex);
			vertex.normal = sum ? sum->normalized() : Vector3();
		}
	}
}

void SurfaceTool::generate_normals(bool in_flip) {
	RETURN_IF(primitive != Mesh::PRIMITIVE_TRIANGLES);
	const bool was_indexed = !index_array.is_empty();
	// Checked before unwelding, so a refused surface stays as it was.
	RETURN_IF((was_indexed ? index_array.size() : vertex_array.size()) % 3 != 0);
	RETURN_IF(!_are_indices_valid());

	deindex();
	_smooth_normals(in_flip);
	format |= Mesh::ARRAY_FORMAT_NORMAL;
	if (was_indexed) {
		index();
	}
}

void SurfaceTool::set_material(const Ref<Material> &in_material) {
	material = in_material;
}

Ref<Material> SurfaceTool::get_material() const {
	return material;
}

void SurfaceTool::clear() {
	begun = false;
	primitive = Mesh::PRIMITIVE_LINES;
	format = 0;
	vertex_array.clear();
	index_array.clear();
	material.unref();
	last_bones.clear();
	last_weights.clear();
	last_smooth_group = 0;
	skin_weights = SKIN_4_WEIGHTS;
	for (CustomFormat &custom_format : last_custom_format) {
		custom_format = CUSTOM_MAX;
	}
}

void SurfaceTool::set_skin_weight_count(SkinWeightCount in_weights) {
	RETURN_IF(begun);
	skin_weights = in_weights;
}

SurfaceTool::SkinWeightCount SurfaceTool::get_skin_weight_count() const {
	return skin_weights;
}

void SurfaceTool::set_custom_format(int in_channel_index, CustomFormat in_format_arg) {
	RETURN_IF_BAD_INDEX(in_channel_index, SURFACE_CUSTOM_CHANNELS);
	RETURN_IF(!begun);
	RETURN_IF_BAD_INDEX(in_format_arg, CUSTOM_MAX + 1);
	last_custom_format[in_channel_index] = in_format_arg;
}

SurfaceTool::CustomFormat SurfaceTool::get_custom_format(int in_channel_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_channel_index, SURFACE_CUSTOM_CHANNELS, CUSTOM_MAX);
	return last_custom_format[in_channel_index];
}

Mesh::PrimitiveType SurfaceTool::get_primitive_type() const {
	return primitive;
}

void SurfaceTool::optimize_indices_for_cache() {
	RETURN_IF(index_array.is_empty());
	RETURN_IF(primitive != Mesh::PRIMITIVE_TRIANGLES);
	RETURN_IF(index_array.size() % 3 != 0);

	uint32_t *indices = reinterpret_cast<uint32_t *>(index_array.ptr());
	MeshTools::optimize_vertex_cache(indices, Span<uint32_t>(indices, index_array.size()), vertex_array.size());
}

AABB SurfaceTool::get_aabb() const {
	RETURN_VALUE_IF(vertex_array.is_empty(), AABB());

	AABB bounds(vertex_array[0].vertex, Vector3());
	for (const Vertex &vertex : vertex_array) {
		bounds.expand_to(vertex.vertex);
	}
	return bounds;
}

void SurfaceTool::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_skin_weight_count", "count"), &SurfaceTool::set_skin_weight_count);
	ClassRegistry::bind_method(D_METHOD("get_skin_weight_count"), &SurfaceTool::get_skin_weight_count);

	ClassRegistry::bind_method(D_METHOD("set_custom_format", "channel_index", "format"), &SurfaceTool::set_custom_format);
	ClassRegistry::bind_method(D_METHOD("get_custom_format", "channel_index"), &SurfaceTool::get_custom_format);

	ClassRegistry::bind_method(D_METHOD("begin", "primitive"), &SurfaceTool::begin);

	ClassRegistry::bind_method(D_METHOD("add_vertex", "vertex"), &SurfaceTool::add_vertex);
	ClassRegistry::bind_method(D_METHOD("set_color", "color"), &SurfaceTool::set_color);
	ClassRegistry::bind_method(D_METHOD("set_normal", "normal"), &SurfaceTool::set_normal);
	ClassRegistry::bind_method(D_METHOD("set_tangent", "tangent"), &SurfaceTool::set_tangent);
	ClassRegistry::bind_method(D_METHOD("set_uv", "uv"), &SurfaceTool::set_uv);
	ClassRegistry::bind_method(D_METHOD("set_uv2", "uv2"), &SurfaceTool::set_uv2);
	ClassRegistry::bind_method(D_METHOD("set_bones", "bones"), &SurfaceTool::set_bones);
	ClassRegistry::bind_method(D_METHOD("set_weights", "weights"), &SurfaceTool::set_weights);
	ClassRegistry::bind_method(D_METHOD("set_custom", "channel_index", "custom_color"), &SurfaceTool::set_custom);
	ClassRegistry::bind_method(D_METHOD("set_smooth_group", "index"), &SurfaceTool::set_smooth_group);

	ClassRegistry::bind_method(D_METHOD("add_triangle_fan", "vertices", "uvs", "colors", "uv2s", "normals", "tangents"), &SurfaceTool::_add_triangle_fan, DEFVAL(Vector<Vector2>()), DEFVAL(Vector<Color>()), DEFVAL(Vector<Vector2>()), DEFVAL(Vector<Vector3>()), DEFVAL(TypedArray<Plane>()));

	ClassRegistry::bind_method(D_METHOD("add_index", "index"), &SurfaceTool::add_index);

	ClassRegistry::bind_method(D_METHOD("index"), &SurfaceTool::index);
	ClassRegistry::bind_method(D_METHOD("deindex"), &SurfaceTool::deindex);
	ClassRegistry::bind_method(D_METHOD("generate_normals", "flip"), &SurfaceTool::generate_normals, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("generate_tangents"), &SurfaceTool::_generate_tangents_bind);

	ClassRegistry::bind_method(D_METHOD("optimize_indices_for_cache"), &SurfaceTool::optimize_indices_for_cache);

	ClassRegistry::bind_method(D_METHOD("get_aabb"), &SurfaceTool::get_aabb);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &SurfaceTool::set_material);
	ClassRegistry::bind_method(D_METHOD("get_primitive_type"), &SurfaceTool::get_primitive_type);

	ClassRegistry::bind_method(D_METHOD("clear"), &SurfaceTool::clear);

	ClassRegistry::bind_method(D_METHOD("create_from", "existing", "surface"), &SurfaceTool::create_from);
	ClassRegistry::bind_method(D_METHOD("create_from_arrays", "arrays", "primitive_type"), &SurfaceTool::create_from_arrays, DEFVAL(Mesh::PRIMITIVE_TRIANGLES));
	ClassRegistry::bind_method(D_METHOD("create_from_blend_shape", "existing", "surface", "blend_shape"), &SurfaceTool::create_from_blend_shape);
	ClassRegistry::bind_method(D_METHOD("append_from", "existing", "surface", "transform"), &SurfaceTool::append_from);
	ClassRegistry::bind_method(D_METHOD("commit", "existing", "flags"), &SurfaceTool::commit, DEFVAL(Variant()), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("commit_to_arrays"), &SurfaceTool::commit_to_arrays);

	BIND_ENUM_VALUE(CUSTOM_RGBA8_UNORM);
	BIND_ENUM_VALUE(CUSTOM_RGBA8_SNORM);
	BIND_ENUM_VALUE(CUSTOM_RG_HALF);
	BIND_ENUM_VALUE(CUSTOM_RGBA_HALF);
	BIND_ENUM_VALUE(CUSTOM_R_FLOAT);
	BIND_ENUM_VALUE(CUSTOM_RG_FLOAT);
	BIND_ENUM_VALUE(CUSTOM_RGB_FLOAT);
	BIND_ENUM_VALUE(CUSTOM_RGBA_FLOAT);
	BIND_ENUM_VALUE(CUSTOM_MAX);
	BIND_ENUM_VALUE(SKIN_4_WEIGHTS);
	BIND_ENUM_VALUE(SKIN_8_WEIGHTS);
}

SurfaceTool::SurfaceTool() {
	clear();
}
