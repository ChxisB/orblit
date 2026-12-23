/**************************************************************************/
/*  collada_import_mesh.cpp                                               */

#include "editor/import/spatial/collada_import.h"
#include "scene/resources/surface_tool.h"

struct ColladaImport::MeshBuild {
	const ColladaMeshRequest &request;
	const Ref<ImporterMesh> &mesh;
	ColladaSkinWeights skin_weights;
};

namespace {

// Moves skinned vertices into the space of the skeleton.
void apply_transform(const Transform3D &in_xform, Vector<Collada::Vertex> &r_vertices) {
	Collada::Vertex *vertices = r_vertices.ptrw();
	for (int i = 0; i < r_vertices.size(); i++) {
		vertices[i].vertex = in_xform.xform(vertices[i].vertex);
		vertices[i].normal = in_xform.basis.xform(vertices[i].normal).normalized();
		vertices[i].tangent.normal = in_xform.basis.xform(vertices[i].tangent.normal).normalized();
	}
}

struct VertexFormat {
	const ColladaSurface &surface;
	bool skinned = false;
	bool dummy_tangents = false;
};

void set_tangent(SurfaceTool &r_tool, const Collada::Vertex &in_vertex, const VertexFormat &in_format) {
	const bool has_normal = in_format.surface.has_normal;
	if (has_normal && in_format.surface.has_tangent) {
		r_tool.set_tangent(in_vertex.tangent);
		return;
	}
	if (!in_format.dummy_tangents) {
		return;
	}
	if (!has_normal) {
		r_tool.set_tangent(Plane(1.0, 0.0, 0.0, 1.0)); // The normals are generated later.
		return;
	}
	const Vector3 &normal = in_vertex.normal;
	const Vector3 tangent = Vector3(normal.z, -normal.x, normal.y).cross(normal.normalized()).normalized();
	r_tool.set_tangent(Plane(tangent.x, tangent.y, tangent.z, 1.0));
}

void set_skin(SurfaceTool &r_tool, const Collada::Vertex &in_vertex) {
	Vector<int> bones;
	Vector<float> weights;
	bones.resize(RenderingSystemEnums::ARRAY_WEIGHTS_SIZE);
	weights.resize(RenderingSystemEnums::ARRAY_WEIGHTS_SIZE);
	for (int i = 0; i < RenderingSystemEnums::ARRAY_WEIGHTS_SIZE; i++) {
		const bool used = i < in_vertex.weights.size();
		bones.write[i] = used ? in_vertex.weights[i].bone_idx : 0;
		weights.write[i] = used ? in_vertex.weights[i].weight : 0;
	}
	r_tool.set_bones(bones);
	r_tool.set_weights(weights);
}

// SurfaceTool takes a vertex's position last, after everything that goes with it.
void add_vertex(SurfaceTool &r_tool, const Collada::Vertex &in_vertex, const VertexFormat &in_format) {
	if (in_format.surface.has_normal) {
		r_tool.set_normal(in_vertex.normal);
	}
	set_tangent(r_tool, in_vertex, in_format);
	if (in_format.surface.has_uv) {
		r_tool.set_uv(Vector2(in_vertex.uv.x, in_vertex.uv.y));
	}
	if (in_format.surface.has_uv2) {
		r_tool.set_uv2(Vector2(in_vertex.uv2.x, in_vertex.uv2.y));
	}
	if (in_format.surface.has_color) {
		r_tool.set_color(in_vertex.color);
	}
	if (in_format.skinned) {
		set_skin(r_tool, in_vertex);
	}
	r_tool.add_vertex(in_vertex.vertex);
}

// Fills in the normals the file lacks, and tangents too when the import asks for them.
Array commit_arrays(const VertexFormat &in_format, bool in_generate_tangents) {
	Ref<SurfaceTool> tool;
	tool.instantiate();
	tool->begin(Mesh::PRIMITIVE_TRIANGLES);
	for (const Collada::Vertex &vertex : in_format.surface.vertices) {
		add_vertex(**tool, vertex, in_format);
	}
	for (const int index : in_format.surface.indices) {
		tool->add_index(index);
	}
	if (!in_format.surface.has_normal) {
		tool->generate_normals();
	}
	if (in_generate_tangents) {
		tool->generate_tangents();
	}
	Array arrays = tool->commit_to_arrays();
	arrays.resize(RenderingSystemEnums::ARRAY_MAX);
	return arrays;
}

// A mesh with no depth is taken to be 2D.
bool is_flat(const Vector<Collada::Vertex> &in_vertices) {
	for (const Collada::Vertex &vertex : in_vertices) {
		if (!Math::is_zero_approx(vertex.vertex.z)) {
			return false;
		}
	}
	return true;
}

// Compressed vertices keep the tangent as an angle around the normal, so it must be square to it.
bool tangents_are_square(const Array &in_arrays) {
	const Vector<Vector3> normals = in_arrays[Mesh::ARRAY_NORMAL];
	const Vector<float> tangents = in_arrays[Mesh::ARRAY_TANGENT];
	for (int i = 0; i < normals.size(); i++) {
		const Vector3 tangent(tangents[i * 4 + 0], tangents[i * 4 + 1], tangents[i * 4 + 2]);
		if (std::abs(tangent.dot(normals[i])) > 0.0001) {
			return false;
		}
	}
	return true;
}

// The same surface of every morph target, holding only the arrays a blend shape may hold.
Error read_morph_arrays(const Vector<Ref<ImporterMesh>> &in_meshes, int in_surface, Array &r_shapes) {
	for (const Ref<ImporterMesh> &mesh : in_meshes) {
		Array arrays = mesh->get_surface_arrays(in_surface);
		// A target with fewer surfaces than the base mesh gives nothing back.
		RETURN_VALUE_IF(arrays.size() < Mesh::ARRAY_MAX, ERR_INVALID_DATA);
		for (int i = 0; i < Mesh::ARRAY_MAX; i++) {
			if (!(Mesh::ARRAY_FORMAT_BLEND_SHAPE_MASK & (1ULL << i))) {
				arrays[i] = Variant();
			}
		}
		r_shapes.push_back(arrays);
	}
	return OK;
}

} // namespace

Error ColladaImport::_add_blend_shapes(const Collada::MorphControllerData *in_morph_data, const Ref<ImporterMesh> &in_mesh) {
	RETURN_VALUE_IF(!in_morph_data->targets.has("MORPH_TARGET"), ERR_INVALID_DATA);
	const String mt = in_morph_data->targets["MORPH_TARGET"];
	RETURN_VALUE_IF(!in_morph_data->sources.has(mt), ERR_INVALID_DATA);
	for (const String &target : in_morph_data->sources[mt].sarray) {
		RETURN_VALUE_IF(!collada.state.mesh_data_map.has(target), ERR_INVALID_DATA);
		in_mesh->add_blend_shape(collada.state.mesh_data_map[target].name);
	}
	if (in_morph_data->mode == "RELATIVE") {
		in_mesh->set_blend_shape_mode(Mesh::BLEND_SHAPE_MODE_RELATIVE);
	} else if (in_morph_data->mode == "NORMALIZED") {
		in_mesh->set_blend_shape_mode(Mesh::BLEND_SHAPE_MODE_NORMALIZED);
	}
	return OK;
}

Error ColladaImport::_create_surface(const MeshBuild &in_build, const Collada::MeshData::Primitives &in_primitives, int in_surface) {
	const ColladaMeshRequest &request = in_build.request;
	const ColladaPrimitiveSource source = { collada, *request.data, in_primitives, in_build.skin_weights, request.optimize, request.xform.basis.determinant() < 0 };
	ColladaSurface surface;
	RETURN_IF_ERROR(collada_read_surface(source, surface));
	if (request.skin) {
		apply_transform(request.xform, surface.vertices);
	}

	const Ref<Material> material = _bound_material(in_primitives.material, *request.materials);

	// Tangents cannot be generated without UVs, so those surfaces get made up ones.
	const bool may_need_tangents = !surface.has_tangent && force_make_tangents;
	const bool generate_tangents = may_need_tangents && surface.has_uv;
	const VertexFormat format = { surface, request.skin != nullptr, may_need_tangents && !surface.has_uv };
	const Array arrays = commit_arrays(format, generate_tangents);

	// Skinned, morphed and 2D meshes stay uncompressed.
	const bool compress = request.compress && in_build.mesh->get_blend_shape_count() == 0 && !request.skin && !is_flat(surface.vertices) && (!may_need_tangents || tangents_are_square(arrays));
	const uint64_t flags = compress ? uint64_t(RenderingSystemEnums::ARRAY_FLAG_COMPRESS_ATTRIBUTES) : 0;

	Array shapes;
	RETURN_IF_ERROR(read_morph_arrays(request.morph_meshes, in_surface, shapes));

	const String name = material.is_valid() ? material->get_name() : String();
	const Ref<Material> mesh_material = request.keep_materials ? material : Ref<Material>();
	in_build.mesh->add_surface(Mesh::PRIMITIVE_TRIANGLES, arrays, shapes, Dictionary(), mesh_material, name, flags);
	return OK;
}

Error ColladaImport::_create_mesh_surfaces(const ColladaMeshRequest &in_request, const Ref<ImporterMesh> &in_mesh) {
	if (in_request.morph) {
		RETURN_IF_ERROR(_add_blend_shapes(in_request.morph, in_mesh));
	}
	const Vector<Collada::MeshData::Primitives> &primitives = in_request.data->primitives;
	MeshBuild build = { in_request, in_mesh, {} };
	if (in_request.skin && !primitives.is_empty()) {
		RETURN_IF_ERROR(collada_read_skin_weights(*in_request.skin, in_request.bone_remap, build.skin_weights));
	}
	for (int i = 0; i < primitives.size(); i++) {
		RETURN_IF_ERROR(_create_surface(build, primitives[i], i));
	}
	return OK;
}
