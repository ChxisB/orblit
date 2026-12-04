/**************************************************************************/
/*  grid_map_navmesh.cpp                                                  */

// Feeds the cells of a GridMap to navigation mesh baking.

#include "grid_map.h"

#ifndef NAVIGATION_SPATIAL_DISABLED

#include "core/object/callable_mp.h"
#include "scene/resources/spatial/navigation_mesh_source_geometry_data_spatial.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"
#include "systems/rendering/rendering_system.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "core/math/convex_hull.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

Callable GridMap::_navmesh_source_geometry_parsing_callback;
RID GridMap::_navmesh_source_geometry_parser;

void GridMap::navmesh_parse_init() {
	RETURN_IF_NULL(NavigationSystem3D::get_singleton());
	if (_navmesh_source_geometry_parser.is_valid()) {
		return;
	}
	_navmesh_source_geometry_parsing_callback = static_callable(&GridMap::navmesh_parse_source_geometry);
	_navmesh_source_geometry_parser = NavigationSystem3D::get_singleton()->source_geometry_parser_create();
	NavigationSystem3D::get_singleton()->source_geometry_parser_set_callback(_navmesh_source_geometry_parser, _navmesh_source_geometry_parsing_callback);
}

static void _parse_meshes(const GridMap &in_map, NavigationMeshSourceGeometryData3D &r_source) {
	const Array meshes = in_map.get_meshes();
	const Transform3D map_xform = in_map.get_global_transform();
	for (int i = 0; i < meshes.size(); i += 2) {
		const Ref<Mesh> mesh = meshes[i + 1];
		if (mesh.is_valid()) {
			r_source.add_mesh(mesh, map_xform * (Transform3D)meshes[i]);
		}
	}
}

#ifndef PHYSICS_SPATIAL_DISABLED
static void _add_convex_hull(NavigationMeshSourceGeometryData3D &r_source, const Vector<Vector3> &in_points, const Transform3D &in_xform) {
	Geometry3D::MeshData hull;
	if (ConvexHullComputer::convex_hull(in_points, hull) != OK) {
		return;
	}

	// Each face becomes a fan of triangles.
	PackedVector3Array triangles;
	for (const Geometry3D::MeshData::Face &face : hull.faces) {
		for (uint32_t k = 2; k < face.indices.size(); ++k) {
			triangles.push_back(hull.vertices[face.indices[0]]);
			triangles.push_back(hull.vertices[face.indices[k - 1]]);
			triangles.push_back(hull.vertices[face.indices[k]]);
		}
	}
	r_source.add_faces(triangles, in_xform);
}

// The heights are a grid of samples one unit apart, centered on the shape.
static void _add_height_map(NavigationMeshSourceGeometryData3D &r_source, const Dictionary &in_data, const Transform3D &in_xform) {
	const int depth = in_data["depth"];
	const int width = in_data["width"];
	if (depth < 2 || width < 2) {
		return;
	}

	const Vector<real_t> &heights = in_data["heights"];
	const Vector3 start = Vector3(width - 1, 0, depth - 1) * -0.5;
	auto sample = [&](int in_w, int in_d) {
		return start + Vector3(in_w, heights[width * in_d + in_w], in_d);
	};

	Vector<Vector3> triangles;
	triangles.resize((depth - 1) * (width - 1) * 6);
	Vector3 *next = triangles.ptrw();
	for (int d = 0; d < depth - 1; d++) {
		for (int w = 0; w < width - 1; w++) {
			*next++ = sample(w, d);
			*next++ = sample(w + 1, d);
			*next++ = sample(w, d + 1);
			*next++ = sample(w + 1, d);
			*next++ = sample(w + 1, d + 1);
			*next++ = sample(w, d + 1);
		}
	}
	r_source.add_faces(triangles, in_xform);
}

// The mesh arrays of a sphere, box, capsule or cylinder shape.
static Array _primitive_arrays(PS3DE::ShapeType in_type, const Variant &in_data) {
	Array arrays;
	arrays.resize(RenderingSystemEnums::ARRAY_MAX);
	if (in_type == PS3DE::SHAPE_SPHERE) {
		const real_t radius = in_data;
		SphereMesh::create_mesh_array(arrays, radius, radius * 2.0);
		return arrays;
	}
	if (in_type == PS3DE::SHAPE_BOX) {
		const Vector3 half_size = in_data;
		BoxMesh::create_mesh_array(arrays, half_size * 2.0);
		return arrays;
	}

	const Dictionary round = in_data;
	const real_t radius = round["radius"];
	const real_t height = round["height"];
	if (in_type == PS3DE::SHAPE_CAPSULE) {
		CapsuleMesh::create_mesh_array(arrays, radius, height);
	} else {
		CylinderMesh::create_mesh_array(arrays, radius, radius, height);
	}
	return arrays;
}

static void _add_shape(NavigationMeshSourceGeometryData3D &r_source, RID in_shape, const Transform3D &in_xform) {
	const PS3DE::ShapeType type = PhysicsSystem3D::get_singleton()->shape_get_type(in_shape);
	const Variant data = PhysicsSystem3D::get_singleton()->shape_get_data(in_shape);

	switch (type) {
		case PS3DE::SHAPE_SPHERE:
		case PS3DE::SHAPE_BOX:
		case PS3DE::SHAPE_CAPSULE:
		case PS3DE::SHAPE_CYLINDER:
			r_source.add_mesh_array(_primitive_arrays(type, data), in_xform);
			break;
		case PS3DE::SHAPE_CONVEX_POLYGON:
			_add_convex_hull(r_source, data, in_xform);
			break;
		case PS3DE::SHAPE_CONCAVE_POLYGON: {
			const Dictionary concave = data;
			r_source.add_faces(Variant(concave["faces"]), in_xform);
		} break;
		case PS3DE::SHAPE_HEIGHTMAP:
			_add_height_map(r_source, data, in_xform);
			break;
		default:
			PRINT_WARNING("Unsupported collision shape type.");
			break;
	}
}

// World transforms and shapes, taken only from the octants inside the baking bounds when there are any.
Array GridMap::_shapes_to_bake(const AABB &in_baking_bounds) const {
	if (!in_baking_bounds.has_volume()) {
		return get_collision_shapes();
	}

	Array shapes;
	const TypedArray<Vector3i> octants = get_used_octants_in_bounds(in_baking_bounds);
	for (const Vector3i octant : octants) {
		const RID body = get_physics_body_from_octant_coord(octant);
		if (body.is_valid()) {
			_append_body_shapes(body, shapes);
		}
	}
	return shapes;
}
#endif // PHYSICS_SPATIAL_DISABLED

void GridMap::navmesh_parse_source_geometry(const Ref<NavigationMesh> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, Entity *in_node_arg) {
	const GridMap *map = Object::cast_to<GridMap>(in_node_arg);
	if (map == nullptr) {
		return;
	}

	const NavigationMesh::ParsedGeometryType parsed = in_navigation_mesh->get_parsed_geometry_type();
	if (parsed != NavigationMesh::PARSED_GEOMETRY_STATIC_COLLIDERS) {
		_parse_meshes(*map, **in_source_geometry_data);
	}
#ifndef PHYSICS_SPATIAL_DISABLED
	if (parsed == NavigationMesh::PARSED_GEOMETRY_MESH_INSTANCES || !(map->get_collision_layer() & in_navigation_mesh->get_collision_mask())) {
		return;
	}

	AABB baking_bounds = in_navigation_mesh->get_filter_baking_aabb();
	baking_bounds.position += in_navigation_mesh->get_filter_baking_aabb_offset();
	const Array shapes = map->_shapes_to_bake(baking_bounds);
	for (int i = 0; i < shapes.size(); i += 2) {
		_add_shape(**in_source_geometry_data, shapes[i + 1], shapes[i]);
	}
#endif // PHYSICS_SPATIAL_DISABLED
}

#endif // NAVIGATION_SPATIAL_DISABLED
