/**************************************************************************/
/*  importer_mesh_merge.cpp                                               */

#include "scene/resources/spatial/importer_mesh.h"

namespace {

// One surface of the merged mesh while the inputs are still being collected.
struct PendingSurface final {
	Mesh::PrimitiveType primitive = Mesh::PRIMITIVE_MAX;
	Array arrays;
	Ref<Material> material;
	uint64_t flags = 0;
};

// Keeps insertion order, which becomes the surface order of the merged mesh.
using PendingSurfaces = HashMap<String, PendingSurface>;

// Trades the second and third corner of every whole triangle, which turns each one around.
// `width` is how many elements one corner owns in this channel.
template <typename T>
void flip_triangles(Vector<T> &values, int corner_count, int width) {
	T *data = values.ptrw();
	for (int corner = 1; corner < corner_count - 1; corner += 3) {
		for (int i = corner * width; i < (corner + 1) * width; i++) {
			SWAP(data[i], data[i + width]);
		}
	}
}

template <typename Packed>
void flip_optional_channel(Array &arrays, int channel) {
	Packed values = arrays[channel];
	flip_triangles(values, values.size(), 1);
	arrays[channel] = values.is_empty() ? Variant() : Variant(values);
}

template <typename Packed>
void flip_custom_channel(Array &arrays, int channel, int vertex_count) {
	Packed values = arrays[channel];
	if (values.is_empty()) {
		return;
	}
	// A custom channel packs a fixed number of bytes or floats for each vertex.
	flip_triangles(values, vertex_count, values.size() / vertex_count);
	arrays[channel] = values;
}

// Without indices the order of the vertex data is the winding, so every channel has to move.
// Returns how many custom channels held a type that cannot be turned around.
int flip_unindexed(Array &arrays, PackedVector3Array &vertices, PackedVector3Array &normals, PackedFloat32Array &tangents) {
	flip_triangles(vertices, vertices.size(), 1);
	flip_triangles(normals, normals.size(), 1);
	flip_triangles(tangents, tangents.size() / 4, 4);
	flip_optional_channel<PackedColorArray>(arrays, Mesh::ARRAY_COLOR);
	flip_optional_channel<PackedVector2Array>(arrays, Mesh::ARRAY_TEX_UV);
	flip_optional_channel<PackedVector2Array>(arrays, Mesh::ARRAY_TEX_UV2);

	int rejected = 0;
	for (int channel = Mesh::ARRAY_CUSTOM0; channel <= Mesh::ARRAY_CUSTOM3; channel++) {
		const Variant::Type type = arrays[channel].get_type();
		if (type == Variant::PACKED_BYTE_ARRAY) {
			flip_custom_channel<PackedByteArray>(arrays, channel, vertices.size());
		} else if (type == Variant::PACKED_FLOAT32_ARRAY) {
			flip_custom_channel<PackedFloat32Array>(arrays, channel, vertices.size());
		} else {
			rejected++;
		}
	}
	return rejected;
}

void transform_directions(const Basis &basis, PackedVector3Array &normals, PackedFloat32Array &tangents) {
	for (Vector3 &normal : normals) {
		normal = basis.xform(normal).normalized();
	}
	float *data = tangents.ptrw();
	for (int i = 0; i + 3 < tangents.size(); i += 4) {
		// The fourth value picks the side of the binormal. A transform leaves it alone.
		const Vector3 turned = basis.xform(Vector3(data[i], data[i + 1], data[i + 2])).normalized();
		data[i] = turned.x;
		data[i + 1] = turned.y;
		data[i + 2] = turned.z;
	}
}

// Moves a surface into the merged mesh's space. Returns the count from flip_unindexed().
int bake_transform(Array &arrays, const Transform3D &xform) {
	PackedVector3Array vertices = arrays[Mesh::ARRAY_VERTEX];
	for (Vector3 &vertex : vertices) {
		vertex = xform.xform(vertex);
	}
	PackedVector3Array normals = arrays[Mesh::ARRAY_NORMAL];
	PackedFloat32Array tangents = arrays[Mesh::ARRAY_TANGENT];
	transform_directions(xform.basis, normals, tangents);

	int rejected = 0;
	// A mirrored transform turns triangles inside out, so their winding is turned back.
	if (xform.basis.determinant() < 0) {
		PackedInt32Array indices = arrays[Mesh::ARRAY_INDEX];
		if (indices.is_empty()) {
			rejected = flip_unindexed(arrays, vertices, normals, tangents);
		} else {
			flip_triangles(indices, indices.size(), 1);
			arrays[Mesh::ARRAY_INDEX] = indices;
		}
	}

	arrays[Mesh::ARRAY_VERTEX] = vertices;
	arrays[Mesh::ARRAY_NORMAL] = normals.is_empty() ? Variant() : Variant(normals);
	arrays[Mesh::ARRAY_TANGENT] = tangents.is_empty() ? Variant() : Variant(tangents);
	return rejected;
}

template <typename Packed>
void append_channel(Array &into, const Array &from, int channel) {
	Packed combined = into[channel];
	const Packed extra = from[channel];
	if (!combined.is_empty() || !extra.is_empty()) {
		combined.append_array(extra);
		into[channel] = combined;
	}
}

// Custom channels have no fixed type, so the type comes from whichever side has data.
void append_custom_channel(Array &into, const Array &from, int channel) {
	const Variant mine = into[channel];
	const Variant theirs = from[channel];
	const auto either_is = [&](Variant::Type type) { return mine.get_type() == type || theirs.get_type() == type; };
	if (either_is(Variant::PACKED_BYTE_ARRAY)) {
		PackedByteArray combined = mine;
		combined.append_array(PackedByteArray(theirs));
		into[channel] = combined;
	} else if (either_is(Variant::PACKED_FLOAT32_ARRAY)) {
		PackedFloat32Array combined = mine;
		combined.append_array(PackedFloat32Array(theirs));
		into[channel] = combined;
	}
}

void append_surface(Array &into, const Array &from) {
	PackedVector3Array vertices = into[Mesh::ARRAY_VERTEX];
	const int32_t first_new_vertex = vertices.size();
	vertices.append_array(from[Mesh::ARRAY_VERTEX]);
	into[Mesh::ARRAY_VERTEX] = vertices;

	append_channel<PackedVector3Array>(into, from, Mesh::ARRAY_NORMAL);
	append_channel<PackedFloat32Array>(into, from, Mesh::ARRAY_TANGENT);
	append_channel<PackedColorArray>(into, from, Mesh::ARRAY_COLOR);
	append_channel<PackedVector2Array>(into, from, Mesh::ARRAY_TEX_UV);
	append_channel<PackedVector2Array>(into, from, Mesh::ARRAY_TEX_UV2);
	for (int channel = Mesh::ARRAY_CUSTOM0; channel <= Mesh::ARRAY_CUSTOM3; channel++) {
		append_custom_channel(into, from, channel);
	}

	PackedInt32Array indices = into[Mesh::ARRAY_INDEX];
	PackedInt32Array extra = from[Mesh::ARRAY_INDEX];
	if (indices.is_empty() && extra.is_empty()) {
		return;
	}
	for (int32_t &index : extra) {
		index += first_new_vertex;
	}
	indices.append_array(extra);
	into[Mesh::ARRAY_INDEX] = indices;
}

// Surfaces of one name share a surface when their layout allows it. Skinned ones never do,
// because their bone indices only mean something next to their own skeleton.
bool can_share(const PendingSurface &existing, const PendingSurface &incoming) {
	constexpr uint64_t skin_flags = Mesh::ARRAY_FORMAT_BONES | Mesh::ARRAY_FORMAT_WEIGHTS;
	// Callers of ImporterMesh may leave the format flags unset, so the arrays are asked too.
	const bool has_skin_data = incoming.arrays[Mesh::ARRAY_BONES].get_type() != Variant::NIL || incoming.arrays[Mesh::ARRAY_WEIGHTS].get_type() != Variant::NIL;
	return !has_skin_data && (incoming.flags & skin_flags) == 0 && existing.primitive == incoming.primitive && existing.flags == incoming.flags;
}

void collect_surface(PendingSurfaces &pending, String name, const PendingSurface &incoming, bool deduplicate) {
	if (PendingSurface *existing = pending.getptr(name)) {
		if (deduplicate && can_share(*existing, incoming)) {
			append_surface(existing->arrays, incoming.arrays);
			return;
		}
		const String base = name;
		for (int64_t suffix = 2; pending.has(name); suffix++) {
			name = base + "_" + itos(suffix);
		}
	}
	pending[name] = incoming;
}

} // namespace

Ref<ImporterMesh> ImporterMesh::merge_importer_meshes(const TypedArray<ImporterMesh> &in_importer_meshes, const TypedArray<Transform3D> &in_relative_transforms, bool in_deduplicate_surfaces) {
	const int mesh_count = in_importer_meshes.size();
	Ref<ImporterMesh> merged_importer_mesh;
	RETURN_VALUE_IF(mesh_count == 0, merged_importer_mesh);
	RETURN_VALUE_IF(mesh_count != in_relative_transforms.size(), merged_importer_mesh);

	PendingSurfaces pending;
	for (int mesh_index = 0; mesh_index < mesh_count; mesh_index++) {
		const Ref<ImporterMesh> source = in_importer_meshes[mesh_index];
		// Scripts can put empty slots in the list.
		if (source.is_null()) {
			continue;
		}
		if (source->get_blend_shape_count() > 0) {
			PRINT_WARNING("ImporterMesh.merge_importer_meshes: Mesh " + itos(mesh_index) + " has blend shapes, which are not supported and will be discarded in the merged mesh.");
		}
		const Transform3D &relative_transform = in_relative_transforms[mesh_index];
		for (int surface_index = 0; surface_index < source->get_surface_count(); surface_index++) {
			if (source->get_surface_lod_count(surface_index) > 0) {
				PRINT_WARNING("ImporterMesh.merge_importer_meshes: Mesh " + itos(mesh_index) + " surface " + itos(surface_index) + " has LODs, which are not supported and will be discarded in the merged mesh.");
			}
			// A shallow copy, so the baked channels do not replace those of the source mesh.
			Array this_surface_arrays = source->get_surface_arrays(surface_index).duplicate(false);
			RETURN_VALUE_IF(this_surface_arrays.size() != Mesh::ARRAY_MAX, merged_importer_mesh);
			for (int rejected = bake_transform(this_surface_arrays, relative_transform); rejected > 0; rejected--) {
				PRINT_ERROR("Unsupported custom data format when merging ImporterMesh surfaces.");
			}

			const PendingSurface incoming{ source->get_surface_primitive_type(surface_index), this_surface_arrays, source->get_surface_material(surface_index), source->get_surface_format(surface_index) };
			String name = source->get_surface_name(surface_index);
			if (name.is_empty()) {
				name = String("surface_") + itos(surface_index);
			}
			collect_surface(pending, name, incoming, in_deduplicate_surfaces);
		}
	}

	merged_importer_mesh.instantiate();
	for (const KeyValue<String, PendingSurface> &entry : pending) {
		const PendingSurface &surface = entry.value;
		merged_importer_mesh->add_surface(surface.primitive, surface.arrays, TypedArray<Array>(), Dictionary(), surface.material, entry.key, surface.flags);
	}
	return merged_importer_mesh;
}
