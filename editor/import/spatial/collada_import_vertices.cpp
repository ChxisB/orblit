/**************************************************************************/
/*  collada_import_vertices.cpp                                           */

#include "core/containers/rb_set.h"
#include "editor/import/spatial/collada_import.h"

namespace {

using Source = Collada::MeshData::Source;
using Weight = Collada::Vertex::Weight;

// One attribute of a primitive list: its values and where its index sits in each corner.
struct Attribute {
	const Source *source = nullptr;
	int offset = 0;
};

struct Attributes {
	Attribute position, normal, binormal, tangent, uv, uv2, color;
};

// An attribute is named by the primitive list itself, or else by the vertices element it draws from.
Error find_attribute(const ColladaPrimitiveSource &in_from, const String &in_semantic, Attribute &r_attribute) {
	const Collada::MeshData::Primitives::SourceRef &vertex = in_from.p.sources["VERTEX"];
	String id;
	if (const Collada::MeshData::Primitives::SourceRef *own = in_from.p.sources.getptr(in_semantic)) {
		id = own->source;
		r_attribute.offset = own->offset;
	} else if (const String *shared = in_from.meshdata.vertices[vertex.source].sources.getptr(in_semantic)) {
		id = *shared;
		r_attribute.offset = vertex.offset;
	}
	if (id.is_empty()) {
		return OK;
	}
	RETURN_VALUE_IF(!in_from.meshdata.sources.has(id), ERR_INVALID_DATA);
	r_attribute.source = &in_from.meshdata.sources[id];
	return OK;
}

Error find_attributes(const ColladaPrimitiveSource &in_from, Attributes &r_attributes) {
	const Collada::MeshData &meshdata = in_from.meshdata;
	const Collada::MeshData::Primitives &p = in_from.p;
	RETURN_VALUE_IF(!p.sources.has("VERTEX"), ERR_INVALID_DATA);
	const String vertex_src_id = p.sources["VERTEX"].source;
	RETURN_VALUE_IF(!meshdata.vertices.has(vertex_src_id), ERR_INVALID_DATA);
	RETURN_VALUE_IF(!meshdata.vertices[vertex_src_id].sources.has("POSITION"), ERR_INVALID_DATA);
	const String position_src_id = meshdata.vertices[vertex_src_id].sources["POSITION"];
	RETURN_VALUE_IF(!meshdata.sources.has(position_src_id), ERR_INVALID_DATA);
	r_attributes.position = { &meshdata.sources[position_src_id], p.sources["VERTEX"].offset };

	const struct {
		const char *semantic;
		Attribute &attribute;
	} optional[] = {
		{ "NORMAL", r_attributes.normal },
		{ "TEXBINORMAL", r_attributes.binormal },
		{ "TEXTANGENT", r_attributes.tangent },
		{ "TEXCOORD0", r_attributes.uv },
		{ "TEXCOORD1", r_attributes.uv2 },
		{ "COLOR", r_attributes.color },
	};
	for (const auto &wanted : optional) {
		RETURN_IF_ERROR(find_attribute(in_from, wanted.semantic, wanted.attribute));
	}
	return OK;
}

// Where one corner of a polygon starts in the index list.
struct Corner {
	const Vector<float> &indices;
	int start = 0;
};

// The stride of a source that gives none, and the furthest value of an element that is read.
struct Shape {
	int stride = 3;
	int last = 2;
};

// Finds the element of a source that a corner points at, and checks that all of it is there.
Error find_element(const Attribute &in_attribute, const Corner &in_corner, Shape in_shape, const float *&r_values) {
	const int at = in_corner.start + in_attribute.offset;
	RETURN_VALUE_IF_BAD_INDEX(at, in_corner.indices.size(), ERR_INVALID_DATA);
	const Source &source = *in_attribute.source;
	const int first = (source.stride ? source.stride : in_shape.stride) * in_corner.indices[at];
	RETURN_VALUE_IF_BAD_INDEX(first, source.array.size(), ERR_INVALID_DATA);
	RETURN_VALUE_IF_BAD_INDEX(first + in_shape.last, source.array.size(), ERR_INVALID_DATA);
	r_values = source.array.ptr() + first;
	return OK;
}

Error read_vector3(const Attribute &in_attribute, const Corner &in_corner, Vector3 &r_value) {
	const float *values = nullptr;
	RETURN_IF_ERROR(find_element(in_attribute, in_corner, Shape(), values));
	r_value = Vector3(values[0], values[1], values[2]);
	return OK;
}

// Collada's V axis points up and the engine's points down.
Error read_uv(const Attribute &in_attribute, const Corner &in_corner, Vector3 &r_uv) {
	const float *values = nullptr;
	RETURN_IF_ERROR(find_element(in_attribute, in_corner, { 2, 1 }, values));
	r_uv = Vector3(values[0], 1.0 - values[1], 0);
	return OK;
}

// Colors are RGB unless the stride leaves room for alpha.
Error read_color(const Attribute &in_attribute, const Corner &in_corner, Color &r_color) {
	const bool has_alpha = in_attribute.source->stride > 3;
	const float *values = nullptr;
	RETURN_IF_ERROR(find_element(in_attribute, in_corner, { 3, has_alpha ? 3 : 2 }, values));
	r_color = Color(values[0], values[1], values[2], has_alpha ? values[3] : 1.0);
	return OK;
}

// The file gives a binormal. The engine keeps only which side of the tangent it is on.
Error read_tangent(const Attributes &in_attributes, const Corner &in_corner, Collada::Vertex &r_vertex) {
	Vector3 binormal;
	RETURN_IF_ERROR(read_vector3(in_attributes.binormal, in_corner, binormal));
	RETURN_IF_ERROR(read_vector3(in_attributes.tangent, in_corner, r_vertex.tangent.normal));
	r_vertex.tangent.d = r_vertex.normal.cross(r_vertex.tangent.normal).dot(binormal) > 0 ? 1 : -1;
	return OK;
}

Error read_surface_values(const Attributes &in_attributes, const Corner &in_corner, Collada::Vertex &r_vertex) {
	if (in_attributes.normal.source) {
		RETURN_IF_ERROR(read_vector3(in_attributes.normal, in_corner, r_vertex.normal));
		if (in_attributes.tangent.source && in_attributes.binormal.source) {
			RETURN_IF_ERROR(read_tangent(in_attributes, in_corner, r_vertex));
		}
	}
	if (in_attributes.uv.source) {
		RETURN_IF_ERROR(read_uv(in_attributes.uv, in_corner, r_vertex.uv));
	}
	if (in_attributes.uv2.source) {
		RETURN_IF_ERROR(read_uv(in_attributes.uv2, in_corner, r_vertex.uv2));
	}
	if (in_attributes.color.source) {
		RETURN_IF_ERROR(read_color(in_attributes.color, in_corner, r_vertex.color));
	}
	return OK;
}

void turn_to_y_up(Collada::Vertex &r_vertex) {
	const Vector3 binormal = collada_z_up_to_y_up(r_vertex.normal.cross(r_vertex.tangent.normal) * r_vertex.tangent.d);
	r_vertex.vertex = collada_z_up_to_y_up(r_vertex.vertex);
	r_vertex.normal = collada_z_up_to_y_up(r_vertex.normal);
	r_vertex.tangent.normal = collada_z_up_to_y_up(r_vertex.tangent.normal);
	r_vertex.tangent.d = r_vertex.normal.cross(r_vertex.tangent.normal).dot(binormal) > 0 ? 1 : -1;
}

// Reads the corners of a primitive list in order, giving equal vertices one index.
struct CornerReader {
	const ColladaPrimitiveSource &from;
	const Attributes &attributes;
	RBSet<Collada::Vertex> vertex_set{};
	int corner = 0;

	Error read(int &r_index);
};

Error CornerReader::read(int &r_index) {
	const Collada::MeshData::Primitives &p = from.p;
	const Corner at = { p.indices, corner * p.vertex_size };
	RETURN_VALUE_IF_BAD_INDEX(at.start, p.indices.size(), ERR_INVALID_DATA);

	Collada::Vertex vertex;
	// Differing uids keep equal corners apart.
	vertex.uid = from.weld ? 0 : corner;
	corner++;

	RETURN_IF_ERROR(read_vector3(attributes.position, at, vertex.vertex));
	const int position = p.indices[at.start + attributes.position.offset];
	if (position >= 0 && position < from.weights.size()) {
		vertex.weights = from.weights[position];
	}
	RETURN_IF_ERROR(read_surface_values(attributes, at, vertex));

	if (collada_is_z_up(from.collada)) {
		turn_to_y_up(vertex);
	}
	vertex.fix_unit_scale(from.collada);

	// An equal vertex that is already there keeps its own index.
	vertex.idx = vertex_set.size();
	r_index = vertex_set.insert(vertex)->get().idx;
	return OK;
}

// Cuts a polygon into a fan. Collada fronts wind counter clockwise and the engine's clockwise,
// unless the transform mirrors the mesh.
Error read_polygon(CornerReader &r_reader, int in_corners, Vector<int> &r_indices) {
	int first = 0;
	int previous = 0;
	for (int i = 0; i < in_corners; i++) {
		int index = 0;
		RETURN_IF_ERROR(r_reader.read(index));
		if (i == 0) {
			first = index;
		}
		if (i >= 2) {
			r_indices.push_back(first);
			r_indices.push_back(r_reader.from.mirrored ? previous : index);
			r_indices.push_back(r_reader.from.mirrored ? index : previous);
		}
		previous = index;
	}
	return OK;
}

// Keeps the four heaviest influences and scales them to sum to one. A vertex with none follows bone 0.
void limit_influences(Vector<Weight> &r_weights) {
	r_weights.sort();
	if (r_weights.size() > 4) {
		r_weights.resize(4);
	}
	float total = 0;
	for (const Weight &influence : r_weights) {
		total += influence.weight;
	}
	if (total == 0) {
		r_weights.clear();
		r_weights.push_back({ 0, 1.0 });
		return;
	}
	for (int i = 0; i < r_weights.size(); i++) {
		r_weights.write[i].weight /= total;
	}
}

// The layout of a skin's influence list.
struct SkinReader {
	const Collada::SkinControllerData &skin;
	const Vector<int> &bone_remap;
	const Collada::SkinControllerData::Source *weight_src = nullptr;
	int weight_ofs = 0;
	int joint_ofs = 0;

	Error read(int in_first, int in_count, Vector<Weight> &r_weights) const;
};

Error SkinReader::read(int in_first, int in_count, Vector<Weight> &r_weights) const {
	const Vector<float> &indices = skin.weights.indices;
	const int stride = skin.weights.sources.size();
	for (int i = 0; i < in_count; i++) {
		const int read_from = in_first + i * stride;
		RETURN_VALUE_IF_BAD_INDEX(read_from + stride - 1, indices.size(), ERR_INVALID_DATA);
		// The offsets come from the file and may point outside the list.
		RETURN_VALUE_IF_BAD_INDEX(read_from + weight_ofs, indices.size(), ERR_INVALID_DATA);
		RETURN_VALUE_IF_BAD_INDEX(read_from + joint_ofs, indices.size(), ERR_INVALID_DATA);
		const int weight_index = indices[read_from + weight_ofs];
		RETURN_VALUE_IF_NULL(weight_src, ERR_INVALID_DATA);
		RETURN_VALUE_IF_BAD_INDEX(weight_index, weight_src->array.size(), ERR_INVALID_DATA);

		const int bone_index = indices[read_from + joint_ofs];
		if (bone_index == -1) {
			continue; // Joint -1 is the bind shape, which has no bone.
		}
		RETURN_VALUE_IF_BAD_INDEX(bone_index, bone_remap.size(), ERR_INVALID_DATA);
		r_weights.push_back({ bone_remap[bone_index], weight_src->array[weight_index] });
	}
	return OK;
}

} // namespace

Error collada_read_skin_weights(const Collada::SkinControllerData &in_skin, const Vector<int> &in_bone_remap, ColladaSkinWeights &r_weights) {
	SkinReader reader = { in_skin, in_bone_remap };
	if (const auto *weight = in_skin.weights.sources.getptr("WEIGHT")) {
		reader.weight_ofs = weight->offset;
		reader.weight_src = in_skin.sources.getptr(weight->source);
	}
	if (const auto *joint = in_skin.weights.sources.getptr("JOINT")) {
		reader.joint_ofs = joint->offset;
	}

	int first = 0;
	for (const float set : in_skin.weights.sets) {
		const int count = set;
		Vector<Weight> influences;
		RETURN_IF_ERROR(reader.read(first, count, influences));
		limit_influences(influences);
		r_weights.push_back(influences);
		first += in_skin.weights.sources.size() * count;
	}
	return OK;
}

Error collada_read_surface(const ColladaPrimitiveSource &in_source, ColladaSurface &r_surface) {
	Attributes attributes;
	RETURN_IF_ERROR(find_attributes(in_source, attributes));

	const Collada::MeshData::Primitives &p = in_source.p;
	CornerReader reader = { in_source, attributes };
	for (int in_j = 0; in_j < p.count; in_j++) {
		int corners = 3;
		if (p.polygons.size()) {
			RETURN_VALUE_IF_BAD_INDEX(in_j, p.polygons.size(), ERR_INVALID_DATA);
			corners = p.polygons[in_j];
		}
		RETURN_IF_ERROR(read_polygon(reader, corners, r_surface.indices));
	}

	r_surface.vertices.resize(reader.vertex_set.size());
	Collada::Vertex *vertices = r_surface.vertices.ptrw();
	for (const Collada::Vertex &vertex : reader.vertex_set) {
		vertices[vertex.idx] = vertex;
	}
	r_surface.has_normal = attributes.normal.source;
	r_surface.has_tangent = attributes.tangent.source && attributes.binormal.source;
	r_surface.has_uv = attributes.uv.source;
	r_surface.has_uv2 = attributes.uv2.source;
	r_surface.has_color = attributes.color.source;
	return OK;
}
