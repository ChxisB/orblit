/**************************************************************************/
/*  mesh_instance_planar.cpp                                                  */

#include "mesh_instance_planar.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

#ifndef NAVIGATION_PLANAR_DISABLED
#include "scene/resources/planar/navigation_mesh_source_geometry_data_planar.h"
#include "scene/resources/planar/navigation_polygon.h"
#include "systems/navigation_planar/navigation_system_planar.h"

#include <plugins/clipper2/include/clipper2/clipper.h>
#endif // NAVIGATION_PLANAR_DISABLED

Callable MeshInstance2D::_navmesh_source_geometry_parsing_callback;
RID MeshInstance2D::_navmesh_source_geometry_parser;

void MeshInstance2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			if (mesh.is_valid()) {
				draw_mesh(mesh, texture);
			}
		} break;
	}
}

void MeshInstance2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mesh", "mesh"), &MeshInstance2D::set_mesh);
	ClassRegistry::bind_method(D_METHOD("get_mesh"), &MeshInstance2D::get_mesh);

	ClassRegistry::bind_method(D_METHOD("set_texture", "texture"), &MeshInstance2D::set_texture);
	ClassRegistry::bind_method(D_METHOD("get_texture"), &MeshInstance2D::get_texture);

	ADD_SIGNAL(MethodInfo("texture_changed"));

	// Specify all types for explicit ordering in the inspector,
	// but list generic Mesh last to allow extended types to show up at the end.
	// Keep the order in sync with MeshInstance3D's `mesh` property.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mesh", PROPERTY_HINT_RESOURCE_TYPE, "BoxMesh,SphereMesh,CapsuleMesh,CylinderMesh,PrismMesh,TorusMesh,PlaneMesh,QuadMesh,TextMesh,RibbonTrailMesh,TubeTrailMesh,PointMesh,ArrayMesh,ImmediateMesh,PlaceholderMesh,Mesh", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT), "set_mesh", "get_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_texture", "get_texture");
}

void MeshInstance2D::set_mesh(const Ref<Mesh> &in_mesh) {
	if (mesh == in_mesh) {
		return;
	}

	if (mesh.is_valid()) {
		mesh->disconnect_changed(member_callable((CanvasItem *)this, &CanvasItem::queue_redraw));
	}

	mesh = in_mesh;

	if (mesh.is_valid()) {
		// If mesh is a PrimitiveMesh, calling get_rid on it can trigger a changed callback
		// so do this before connecting to the change signal.
		mesh->get_rid();
		mesh->connect_changed(member_callable((CanvasItem *)this, &CanvasItem::queue_redraw));
	}

	queue_redraw();
	update_configuration_warnings();
}

Ref<Mesh> MeshInstance2D::get_mesh() const {
	return mesh;
}

void MeshInstance2D::set_texture(const Ref<Texture2D> &in_texture) {
	if (in_texture == texture) {
		return;
	}
	texture = in_texture;
	queue_redraw();
	emit_signal(SCENE_NAME(texture_changed));
}

Ref<Texture2D> MeshInstance2D::get_texture() const {
	return texture;
}

#ifdef DEBUG_ENABLED
Rect2 MeshInstance2D::_edit_get_rect() const {
	if (mesh.is_valid()) {
		AABB aabb = mesh->get_aabb();
		return Rect2(aabb.position.x, aabb.position.y, aabb.size.x, aabb.size.y);
	}

	return Entity2D::_edit_get_rect();
}

bool MeshInstance2D::_edit_use_rect() const {
	return mesh.is_valid();
}
#endif // DEBUG_ENABLED

#ifndef NAVIGATION_PLANAR_DISABLED
void MeshInstance2D::navmesh_parse_init() {
	RETURN_IF_NULL(NavigationSystem2D::get_singleton());
	if (!_navmesh_source_geometry_parser.is_valid()) {
		_navmesh_source_geometry_parsing_callback = static_callable(&MeshInstance2D::navmesh_parse_source_geometry);
		_navmesh_source_geometry_parser = NavigationSystem2D::get_singleton()->source_geometry_parser_create();
		NavigationSystem2D::get_singleton()->source_geometry_parser_set_callback(_navmesh_source_geometry_parser, _navmesh_source_geometry_parsing_callback);
	}
}

void MeshInstance2D::navmesh_parse_source_geometry(const Ref<NavigationPolygon> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData2D> in_source_geometry_data, Entity *in_node_arg) {
	MeshInstance2D *mesh_instance = Object::cast_to<MeshInstance2D>(in_node_arg);

	if (mesh_instance == nullptr) {
		return;
	}

	NavigationPolygon::ParsedGeometryType parsed_geometry_type = in_navigation_mesh->get_parsed_geometry_type();

	if (!(parsed_geometry_type == NavigationPolygon::PARSED_GEOMETRY_MESH_INSTANCES || parsed_geometry_type == NavigationPolygon::PARSED_GEOMETRY_BOTH)) {
		return;
	}

	Ref<Mesh> mesh = mesh_instance->get_mesh();
	if (mesh.is_null()) {
		return;
	}

	const Transform2D mesh_instance_xform = in_source_geometry_data->root_node_transform * mesh_instance->get_global_transform();

	using namespace Clipper2Lib;

	PathsD subject_paths, dummy_clip_paths;

	for (int i = 0; i < mesh->get_surface_count(); i++) {
		if (mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}

		if (!(mesh->surface_get_format(i) & Mesh::ARRAY_FLAG_USE_2D_VERTICES)) {
			continue;
		}

		PathD subject_path;

		int index_count = 0;
		if (mesh->surface_get_format(i) & Mesh::ARRAY_FORMAT_INDEX) {
			index_count = mesh->surface_get_array_index_len(i);
		} else {
			index_count = mesh->surface_get_array_len(i);
		}

		CONTINUE_IF((index_count == 0 || (index_count % 3) != 0));

		Array a = mesh->surface_get_arrays(i);

		Vector<Vector2> mesh_vertices = a[Mesh::ARRAY_VERTEX];

		if (mesh->surface_get_format(i) & Mesh::ARRAY_FORMAT_INDEX) {
			Vector<int> mesh_indices = a[Mesh::ARRAY_INDEX];
			for (int vertex_index : mesh_indices) {
				const Vector2 &vertex = mesh_vertices[vertex_index];
				const PointD &point = PointD(vertex.x, vertex.y);
				subject_path.push_back(point);
			}
		} else {
			for (const Vector2 &vertex : mesh_vertices) {
				const PointD &point = PointD(vertex.x, vertex.y);
				subject_path.push_back(point);
			}
		}
		subject_paths.push_back(subject_path);
	}

	PathsD path_solution;

	path_solution = Union(subject_paths, dummy_clip_paths, FillRule::NonZero);

	//path_solution = RamerDouglasPeucker(path_solution, 0.025);

	for (const PathD &scaled_path : path_solution) {
		Vector<Vector2> shape_outline;
		for (const PointD &scaled_point : scaled_path) {
			shape_outline.push_back(Point2(static_cast<real_t>(scaled_point.x), static_cast<real_t>(scaled_point.y)));
		}

		for (int i = 0; i < shape_outline.size(); i++) {
			shape_outline.write[i] = mesh_instance_xform.xform(shape_outline[i]);
		}

		in_source_geometry_data->add_obstruction_outline(shape_outline);
	}
}
#endif // NAVIGATION_PLANAR_DISABLED

PackedStringArray MeshInstance2D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity2D::get_configuration_warnings();
	if (mesh.is_null()) {
		warnings.push_back(RTR("MeshInstance2D requires a Mesh to render anything. Please add a mesh resource for it!"));
	}
	return warnings;
}
