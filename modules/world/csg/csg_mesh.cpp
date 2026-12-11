#include "csg_mesh.h"

#include "core/containers/a_hash_map.h"
#include "core/containers/local_vector.h"
#include "core/math/geometry_spatial.h"
#include "scene/resources/mesh_tools.h"

static Vector3 _csg_flat_normal(const CSGBrush::Face &in_face) {
	return Plane(in_face.vertices[0], in_face.vertices[1], in_face.vertices[2]).normal;
}

// Three normals per face, before inversion. Smooth faces share one per position.
static LocalVector<Vector3> _csg_normals_by_flag(const CSGBrush &in_brush) {
	AHashMap<Vector3, Vector3> shared;
	shared.reserve(in_brush.faces.size() * 3);
	for (const CSGBrush::Face &face : in_brush.faces) {
		if (!face.smooth) {
			continue;
		}
		const Vector3 flat = _csg_flat_normal(face);
		for (const Vector3 &vertex : face.vertices) {
			shared[vertex] += flat;
		}
	}

	LocalVector<Vector3> normals;
	normals.reserve(in_brush.faces.size() * 3);
	for (const CSGBrush::Face &face : in_brush.faces) {
		const Vector3 flat = _csg_flat_normal(face);
		for (const Vector3 &vertex : face.vertices) {
			normals.push_back(face.smooth ? shared[vertex].normalized() : flat);
		}
	}
	return normals;
}

// Joins the corners that meet between faces closer than an angle.
struct CSGAngleSmoothing {
	const CSGBrush &brush;
	float min_dot = 0.0;
	LocalVector<Vector3> flat{};
	LocalVector<Vector3> normals{};

	// Trades normals with the first matching corner of each later face.
	void join(int in_face, int in_corner);
};

void CSGAngleSmoothing::join(int in_face, int in_corner) {
	const Vector3 position = brush.faces[in_face].vertices[in_corner];
	Vector3 &own = normals[in_face * 3 + in_corner];
	for (int other = in_face + 1; other < brush.faces.size(); other++) {
		if (!(flat[in_face].dot(flat[other]) > min_dot)) {
			continue;
		}
		for (int corner = 0; corner < 3; corner++) {
			if (brush.faces[other].vertices[corner] == position) {
				own += flat[other];
				normals[other * 3 + corner] += flat[in_face];
				break;
			}
		}
	}
	own.normalize();
}

static LocalVector<Vector3> _csg_normals_by_angle(const CSGBrush &in_brush, float in_degrees) {
	CSGAngleSmoothing smoothing = { in_brush, Math::cos(Math::deg_to_rad(in_degrees)) };
	for (const CSGBrush::Face &face : in_brush.faces) {
		const Vector3 flat = _csg_flat_normal(face);
		smoothing.flat.push_back(flat);
		for (int corner = 0; corner < 3; corner++) {
			smoothing.normals.push_back(flat);
		}
	}
	// Angles this small leave every face flat.
	if (in_degrees <= 0.1) {
		return std::move(smoothing.normals);
	}
	for (int face = 0; face < in_brush.faces.size(); face++) {
		for (int corner = 0; corner < 3; corner++) {
			smoothing.join(face, corner);
		}
	}
	return std::move(smoothing.normals);
}

struct CSGSurface {
	LocalVector<Vector3> vertices;
	LocalVector<Vector3> normals;
	LocalVector<Vector2> uvs;

	void add(const CSGBrush::Face &in_face, const Vector3 *in_normals) {
		// An inverted face winds the other way and points its normals in.
		for (int i = 0; i < 3; i++) {
			const int corner = in_face.invert ? (3 - i) % 3 : i;
			vertices.push_back(in_face.vertices[corner]);
			normals.push_back(in_face.invert ? -in_normals[corner] : in_normals[corner]);
			uvs.push_back(in_face.uvs[corner]);
		}
	}
};

static Vector<float> _csg_tangents(const CSGSurface &in_surface) {
	// Tangents are generated in single precision, whatever the engine build uses.
	LocalVector<MeshTools::TangentVertex> input;
	input.resize(in_surface.vertices.size());
	for (uint32_t i = 0; i < input.size(); i++) {
		for (int axis = 0; axis < 3; axis++) {
			input[i].position[axis] = in_surface.vertices[i][axis];
			input[i].normal[axis] = in_surface.normals[i][axis];
		}
		input[i].uv[0] = in_surface.uvs[i].x;
		input[i].uv[1] = in_surface.uvs[i].y;
	}

	Vector<float> tangents;
	tangents.resize(input.size() * 4);
	tangents.fill(0);
	MeshTools::generate_tangents(tangents.ptrw(), input);
	return tangents;
}

static void _csg_add_surface(const Ref<ArrayMesh> &in_mesh, const CSGSurface &in_surface, bool in_tangents) {
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = Vector<Vector3>(in_surface.vertices);
	arrays[Mesh::ARRAY_NORMAL] = Vector<Vector3>(in_surface.normals);
	arrays[Mesh::ARRAY_TEX_UV] = Vector<Vector2>(in_surface.uvs);
	if (in_tangents) {
		arrays[Mesh::ARRAY_TANGENT] = _csg_tangents(in_surface);
	}
	in_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
}

Ref<ArrayMesh> csg_build_mesh(const CSGBrush &in_brush, const CSGMeshOptions &in_options) {
	const LocalVector<Vector3> normals = in_options.autosmooth ? _csg_normals_by_angle(in_brush, in_options.smoothing_angle) : _csg_normals_by_flag(in_brush);

	LocalVector<CSGSurface> surfaces;
	surfaces.resize(in_brush.materials.size());
	for (int i = 0; i < in_brush.faces.size(); i++) {
		const CSGBrush::Face &face = in_brush.faces[i];
		RETURN_VALUE_IF(face.material < 0 || face.material >= in_brush.materials.size(), Ref<ArrayMesh>());
		surfaces[face.material].add(face, &normals[i * 3]);
	}

	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	for (uint32_t i = 0; i < surfaces.size(); i++) {
		if (surfaces[i].vertices.is_empty()) {
			continue;
		}
		_csg_add_surface(mesh, surfaces[i], in_options.tangents);
		mesh->surface_set_material(mesh->get_surface_count() - 1, in_brush.materials[i]);
	}
	return mesh;
}
