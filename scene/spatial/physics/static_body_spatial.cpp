/**************************************************************************/
/*  static_body_spatial.cpp                                                    */

#include "static_body_spatial.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/physics_material.h"

#ifndef NAVIGATION_SPATIAL_DISABLED
#include "core/math/convex_hull.h"
#include "scene/resources/navigation_mesh.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/capsule_shape_spatial.h"
#include "scene/resources/spatial/concave_polygon_shape_spatial.h"
#include "scene/resources/spatial/convex_polygon_shape_spatial.h"
#include "scene/resources/spatial/cylinder_shape_spatial.h"
#include "scene/resources/spatial/height_map_shape_spatial.h"
#include "scene/resources/spatial/navigation_mesh_source_geometry_data_spatial.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/spatial/shape_spatial.h"
#include "scene/resources/spatial/sphere_shape_spatial.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"

Callable StaticBody3D::_navmesh_source_geometry_parsing_callback;
RID StaticBody3D::_navmesh_source_geometry_parser;
#endif // NAVIGATION_SPATIAL_DISABLED

void StaticBody3D::set_physics_material_override(const Ref<PhysicsMaterial> &in_physics_material_override) {
	if (physics_material_override.is_valid()) {
		physics_material_override->disconnect_changed(member_callable(this, &StaticBody3D::_reload_physics_characteristics));
	}

	physics_material_override = in_physics_material_override;

	if (physics_material_override.is_valid()) {
		physics_material_override->connect_changed(member_callable(this, &StaticBody3D::_reload_physics_characteristics));
	}
	_reload_physics_characteristics();
}

Ref<PhysicsMaterial> StaticBody3D::get_physics_material_override() const {
	return physics_material_override;
}

void StaticBody3D::set_constant_linear_velocity(const Vector3 &in_vel) {
	constant_linear_velocity = in_vel;

	PhysicsSystem3D::get_singleton()->body_set_state(get_rid(), PS3DE::BODY_STATE_LINEAR_VELOCITY, constant_linear_velocity);
}

void StaticBody3D::set_constant_angular_velocity(const Vector3 &in_vel) {
	constant_angular_velocity = in_vel;

	PhysicsSystem3D::get_singleton()->body_set_state(get_rid(), PS3DE::BODY_STATE_ANGULAR_VELOCITY, constant_angular_velocity);
}

Vector3 StaticBody3D::get_constant_linear_velocity() const {
	return constant_linear_velocity;
}

Vector3 StaticBody3D::get_constant_angular_velocity() const {
	return constant_angular_velocity;
}

void StaticBody3D::_reload_physics_characteristics() {
	if (physics_material_override.is_null()) {
		PhysicsSystem3D::get_singleton()->body_set_param(get_rid(), PS3DE::BODY_PARAM_BOUNCE, 0);
		PhysicsSystem3D::get_singleton()->body_set_param(get_rid(), PS3DE::BODY_PARAM_FRICTION, 1);
	} else {
		PhysicsSystem3D::get_singleton()->body_set_param(get_rid(), PS3DE::BODY_PARAM_BOUNCE, physics_material_override->computed_bounce());
		PhysicsSystem3D::get_singleton()->body_set_param(get_rid(), PS3DE::BODY_PARAM_FRICTION, physics_material_override->computed_friction());
	}
}

#ifndef NAVIGATION_SPATIAL_DISABLED
void StaticBody3D::navmesh_parse_init() {
	RETURN_IF_NULL(NavigationSystem3D::get_singleton());
	if (!_navmesh_source_geometry_parser.is_valid()) {
		_navmesh_source_geometry_parsing_callback = static_callable(&StaticBody3D::navmesh_parse_source_geometry);
		_navmesh_source_geometry_parser = NavigationSystem3D::get_singleton()->source_geometry_parser_create();
		NavigationSystem3D::get_singleton()->source_geometry_parser_set_callback(_navmesh_source_geometry_parser, _navmesh_source_geometry_parsing_callback);
	}
}

void StaticBody3D::navmesh_parse_source_geometry(const Ref<NavigationMesh> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, Entity *in_node_arg) {
	StaticBody3D *static_body = Object::cast_to<StaticBody3D>(in_node_arg);

	if (static_body == nullptr) {
		return;
	}

	NavigationMesh::ParsedGeometryType parsed_geometry_type = in_navigation_mesh->get_parsed_geometry_type();
	uint32_t parsed_collision_mask = in_navigation_mesh->get_collision_mask();

	if ((parsed_geometry_type == NavigationMesh::PARSED_GEOMETRY_STATIC_COLLIDERS || parsed_geometry_type == NavigationMesh::PARSED_GEOMETRY_BOTH) && (static_body->get_collision_layer() & parsed_collision_mask)) {
		List<uint32_t> shape_owners;
		static_body->get_shape_owners(&shape_owners);
		for (uint32_t shape_owner : shape_owners) {
			if (static_body->is_shape_owner_disabled(shape_owner)) {
				continue;
			}
			const int shape_count = static_body->shape_owner_get_shape_count(shape_owner);
			for (int shape_index = 0; shape_index < shape_count; shape_index++) {
				Ref<Shape3D> s = static_body->shape_owner_get_shape(shape_owner, shape_index);
				if (s.is_null()) {
					continue;
				}

				const Transform3D transform = static_body->get_global_transform() * static_body->shape_owner_get_transform(shape_owner);

				BoxShape3D *box = Object::cast_to<BoxShape3D>(*s);
				if (box) {
					Array arr;
					arr.resize(RenderingSystemEnums::ARRAY_MAX);
					BoxMesh::create_mesh_array(arr, box->get_size());
					in_source_geometry_data->add_mesh_array(arr, transform);
				}

				CapsuleShape3D *capsule = Object::cast_to<CapsuleShape3D>(*s);
				if (capsule) {
					Array arr;
					arr.resize(RenderingSystemEnums::ARRAY_MAX);
					CapsuleMesh::create_mesh_array(arr, capsule->get_radius(), capsule->get_height());
					in_source_geometry_data->add_mesh_array(arr, transform);
				}

				CylinderShape3D *cylinder = Object::cast_to<CylinderShape3D>(*s);
				if (cylinder) {
					Array arr;
					arr.resize(RenderingSystemEnums::ARRAY_MAX);
					CylinderMesh::create_mesh_array(arr, cylinder->get_radius(), cylinder->get_radius(), cylinder->get_height());
					in_source_geometry_data->add_mesh_array(arr, transform);
				}

				SphereShape3D *sphere = Object::cast_to<SphereShape3D>(*s);
				if (sphere) {
					Array arr;
					arr.resize(RenderingSystemEnums::ARRAY_MAX);
					SphereMesh::create_mesh_array(arr, sphere->get_radius(), sphere->get_radius() * 2.0);
					in_source_geometry_data->add_mesh_array(arr, transform);
				}

				ConcavePolygonShape3D *concave_polygon = Object::cast_to<ConcavePolygonShape3D>(*s);
				if (concave_polygon) {
					in_source_geometry_data->add_faces(concave_polygon->get_faces(), transform);
				}

				ConvexPolygonShape3D *convex_polygon = Object::cast_to<ConvexPolygonShape3D>(*s);
				if (convex_polygon) {
					Vector<Vector3> varr = Variant(convex_polygon->get_points());
					Geometry3D::MeshData md;

					Error err = ConvexHullComputer::convex_hull(varr, md);

					if (err == OK) {
						PackedVector3Array faces;

						for (const Geometry3D::MeshData::Face &face : md.faces) {
							for (uint32_t k = 2; k < face.indices.size(); ++k) {
								faces.push_back(md.vertices[face.indices[0]]);
								faces.push_back(md.vertices[face.indices[k - 1]]);
								faces.push_back(md.vertices[face.indices[k]]);
							}
						}

						in_source_geometry_data->add_faces(faces, transform);
					}
				}

				HeightMapShape3D *heightmap_shape = Object::cast_to<HeightMapShape3D>(*s);
				if (heightmap_shape) {
					int heightmap_depth = heightmap_shape->get_map_depth();
					int heightmap_width = heightmap_shape->get_map_width();

					if (heightmap_depth >= 2 && heightmap_width >= 2) {
						const Vector<real_t> &map_data = heightmap_shape->get_map_data();

						Vector2 heightmap_gridsize(heightmap_width - 1, heightmap_depth - 1);
						Vector3 start = Vector3(heightmap_gridsize.x, 0, heightmap_gridsize.y) * -0.5;

						Vector<Vector3> vertex_array;
						vertex_array.resize((heightmap_depth - 1) * (heightmap_width - 1) * 6);
						Vector3 *vertex_array_ptrw = vertex_array.ptrw();
						const real_t *map_data_ptr = map_data.ptr();
						int vertex_index = 0;

						for (int d = 0; d < heightmap_depth - 1; d++) {
							for (int w = 0; w < heightmap_width - 1; w++) {
								vertex_array_ptrw[vertex_index] = start + Vector3(w, map_data_ptr[(heightmap_width * d) + w], d);
								vertex_array_ptrw[vertex_index + 1] = start + Vector3(w + 1, map_data_ptr[(heightmap_width * d) + w + 1], d);
								vertex_array_ptrw[vertex_index + 2] = start + Vector3(w, map_data_ptr[(heightmap_width * d) + heightmap_width + w], d + 1);
								vertex_array_ptrw[vertex_index + 3] = start + Vector3(w + 1, map_data_ptr[(heightmap_width * d) + w + 1], d);
								vertex_array_ptrw[vertex_index + 4] = start + Vector3(w + 1, map_data_ptr[(heightmap_width * d) + heightmap_width + w + 1], d + 1);
								vertex_array_ptrw[vertex_index + 5] = start + Vector3(w, map_data_ptr[(heightmap_width * d) + heightmap_width + w], d + 1);
								vertex_index += 6;
							}
						}
						if (vertex_array.size() > 0) {
							in_source_geometry_data->add_faces(vertex_array, transform);
						}
					}
				}
			}
		}
	}
}
#endif // NAVIGATION_SPATIAL_DISABLED

void StaticBody3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_constant_linear_velocity", "vel"), &StaticBody3D::set_constant_linear_velocity);
	ClassRegistry::bind_method(D_METHOD("set_constant_angular_velocity", "vel"), &StaticBody3D::set_constant_angular_velocity);
	ClassRegistry::bind_method(D_METHOD("get_constant_linear_velocity"), &StaticBody3D::get_constant_linear_velocity);
	ClassRegistry::bind_method(D_METHOD("get_constant_angular_velocity"), &StaticBody3D::get_constant_angular_velocity);

	ClassRegistry::bind_method(D_METHOD("set_physics_material_override", "physics_material_override"), &StaticBody3D::set_physics_material_override);
	ClassRegistry::bind_method(D_METHOD("get_physics_material_override"), &StaticBody3D::get_physics_material_override);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "physics_material_override", PROPERTY_HINT_RESOURCE_TYPE, PhysicsMaterial::get_static_class_name()), "set_physics_material_override", "get_physics_material_override");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "constant_linear_velocity", PROPERTY_HINT_NONE, "suffix:m/s"), "set_constant_linear_velocity", "get_constant_linear_velocity");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "constant_angular_velocity", PROPERTY_HINT_NONE, U"radians_as_degrees,suffix:\u00B0/s"), "set_constant_angular_velocity", "get_constant_angular_velocity");
}

StaticBody3D::StaticBody3D(PS3DE::BodyMode in_mode) :
		PhysicsBody3D(in_mode) {
}
