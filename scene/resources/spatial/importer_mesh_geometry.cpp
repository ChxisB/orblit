/**************************************************************************/
/*  importer_mesh_geometry.cpp                                            */

// Shadow, collision and navigation geometry derived from an ImporterMesh.

#include "scene/resources/spatial/importer_mesh.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "core/math/convex_hull.h"
#endif // PHYSICS_SPATIAL_DISABLED

namespace {

// Vertices that differ only in their looks collapse into one.
struct PositionWeld final {
	Vector<Vector3> positions;
	// The welded vertex each input vertex became.
	LocalVector<int> remap;
};

PositionWeld weld_positions(const Vector<Vector3> &vertices) {
	PositionWeld weld;
	HashMap<Vector3, int> seen;
	for (const Vector3 &vertex : vertices) {
		HashMap<Vector3, int>::Iterator found = seen.find(vertex);
		if (!found) {
			found = seen.insert(vertex, seen.size());
			weld.positions.push_back(vertex);
		}
		weld.remap.push_back(found->value);
	}
	return weld;
}

Vector<Vector3> face_corners(const Vector<Face3> &faces) {
	Vector<Vector3> corners;
	corners.resize(faces.size() * 3);
	Vector3 *out = corners.ptrw();
	for (const Face3 &face : faces) {
		for (const Vector3 &corner : face.vertex) {
			*out++ = corner;
		}
	}
	return corners;
}

// Rewrites indices for the welded vertices. False if one points outside the surface.
bool redirect_indices(const Vector<int> &indices, const LocalVector<int> &remap, Vector<int> &r_redirected) {
	const int vertex_count = remap.size();
	r_redirected.resize(indices.size());
	int *out = r_redirected.ptrw();
	for (int i = 0; i < indices.size(); i++) {
		const int index = indices[i];
		RETURN_VALUE_IF_BAD_INDEX(index, vertex_count, false);
		out[i] = remap[index];
	}
	return true;
}

} // namespace

bool ImporterMesh::_add_shadow_surface(const Surface &in_surface) {
	const PositionWeld weld = weld_positions(in_surface.arrays[RenderingSystemEnums::ARRAY_VERTEX]);
	Array arrays;
	arrays.resize(RenderingSystemEnums::ARRAY_MAX);
	arrays[RenderingSystemEnums::ARRAY_VERTEX] = weld.positions;

	Dictionary lods;
	const Vector<int> indices = in_surface.arrays[RenderingSystemEnums::ARRAY_INDEX];
	if (!indices.is_empty()) {
		Vector<int> redirected;
		if (!redirect_indices(indices, weld.remap, redirected)) {
			return false;
		}
		arrays[RenderingSystemEnums::ARRAY_INDEX] = redirected;
		// The same levels as the visible mesh keep a shadow in step with what casts it.
		for (const Surface::LOD &lod : in_surface.lods) {
			if (!redirect_indices(lod.indices, weld.remap, redirected)) {
				return false;
			}
			lods[lod.distance] = redirected;
		}
	}

	shadow_mesh->add_surface(in_surface.primitive, arrays, Array(), lods, Ref<Material>(), in_surface.name, in_surface.flags);
	return true;
}

void ImporterMesh::create_shadow_mesh() {
	shadow_mesh.unref();

	// Blend shapes and skins move vertices apart, so a welded copy could not follow them.
	if (!blend_shapes.is_empty()) {
		return;
	}
	for (const Surface &surface : surfaces) {
		const bool has_bones = surface.arrays[RenderingSystemEnums::ARRAY_BONES].get_type() != Variant::NIL;
		if (has_bones || surface.arrays[RenderingSystemEnums::ARRAY_WEIGHTS].get_type() != Variant::NIL) {
			return;
		}
	}

	shadow_mesh.instantiate();
	for (const Surface &surface : surfaces) {
		if (!_add_shadow_surface(surface)) {
			return;
		}
	}
}

Ref<ImporterMesh> ImporterMesh::get_shadow_mesh() const {
	return shadow_mesh;
}

Vector<Face3> ImporterMesh::get_faces() const {
	Vector<Face3> faces;
	for (const Surface &surface : surfaces) {
		if (surface.primitive != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}
		const Vector<Vector3> vertices = surface.arrays[Mesh::ARRAY_VERTEX];
		const Vector<int> indices = surface.arrays[Mesh::ARRAY_INDEX];
		const bool indexed = !indices.is_empty();
		const int corner_count = indexed ? indices.size() : vertices.size();
		// Corners left over after the last whole triangle are ignored.
		for (int first = 0; first + 2 < corner_count; first += 3) {
			Face3 face;
			for (int corner = 0; corner < 3; corner++) {
				face.vertex[corner] = vertices[indexed ? indices[first + corner] : first + corner];
			}
			faces.push_back(face);
		}
	}
	return faces;
}

#ifndef PHYSICS_SPATIAL_DISABLED
Vector<Ref<Shape3D>> ImporterMesh::convex_decompose(const Ref<MeshConvexDecompositionSettings> &in_settings) const {
	RETURN_VALUE_IF_NULL(Mesh::convex_decomposition_function, Vector<Ref<Shape3D>>());

	const Vector<Face3> faces = get_faces();
	const PositionWeld weld = weld_positions(face_corners(faces));
	const Vector<Vector<Vector3>> hulls = Mesh::convex_decomposition_function((real_t *)weld.positions.ptr(), weld.positions.size(), (const uint32_t *)weld.remap.ptr(), faces.size(), in_settings, nullptr);

	Vector<Ref<Shape3D>> shapes;
	for (const Vector<Vector3> &points : hulls) {
		Ref<ConvexPolygonShape3D> shape;
		shape.instantiate();
		shape->set_points(points);
		shapes.push_back(shape);
	}
	return shapes;
}

Ref<ConvexPolygonShape3D> ImporterMesh::create_convex_shape(bool in_clean, bool in_simplify) const {
	if (in_simplify) {
		Ref<MeshConvexDecompositionSettings> single_hull;
		single_hull.instantiate();
		single_hull->set_max_convex_hulls(1);
		const Vector<Ref<Shape3D>> shapes = convex_decompose(single_hull);
		if (shapes.size() == 1) {
			return shapes[0];
		}
		PRINT_ERROR("Convex shape simplification failed, falling back to simpler process.");
	}

	Vector<Vector3> points;
	for (const Surface &surface : surfaces) {
		const Array &a = surface.arrays;
		RETURN_VALUE_IF(a.is_empty(), Ref<ConvexPolygonShape3D>());
		points.append_array(Vector<Vector3>(a[Mesh::ARRAY_VERTEX]));
	}

	if (in_clean) {
		Geometry3D::MeshData hull;
		if (ConvexHullComputer::convex_hull(points, hull) == OK) {
			points = Vector<Vector3>(hull.vertices);
		} else {
			PRINT_ERROR("Convex shape cleaning failed, falling back to simpler process.");
		}
	}

	Ref<ConvexPolygonShape3D> shape = heap_new(ConvexPolygonShape3D);
	shape->set_points(points);
	return shape;
}

Ref<ConcavePolygonShape3D> ImporterMesh::create_trimesh_shape() const {
	const Vector<Face3> faces = get_faces();
	if (faces.is_empty()) {
		return Ref<ConcavePolygonShape3D>();
	}
	Ref<ConcavePolygonShape3D> shape = heap_new(ConcavePolygonShape3D);
	shape->set_faces(face_corners(faces));
	return shape;
}
#endif // PHYSICS_SPATIAL_DISABLED

Ref<NavigationMesh> ImporterMesh::create_navigation_mesh() {
	const Vector<Face3> faces = get_faces();
	if (faces.is_empty()) {
		return Ref<NavigationMesh>();
	}

	// Navigation needs neighboring triangles to share their vertices.
	const PositionWeld weld = weld_positions(face_corners(faces));
	Vector<Vector<int>> polygons;
	polygons.resize(faces.size());
	for (int i = 0; i < polygons.size(); i++) {
		polygons.write[i] = { weld.remap[i * 3], weld.remap[i * 3 + 1], weld.remap[i * 3 + 2] };
	}

	Ref<NavigationMesh> navigation;
	navigation.instantiate();
	navigation->set_data(weld.positions, polygons);
	return navigation;
}
