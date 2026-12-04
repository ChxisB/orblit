/**************************************************************************/
/*  navigation_region_spatial.cpp                                              */

#include "navigation_region_spatial.h"

#include "core/config/engine.h"
#include "core/math/random_pcg.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/spatial/navigation_mesh_source_geometry_data_spatial.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"
#include "systems/rendering/rendering_system.h"

RID NavigationRegion3D::get_rid() const {
	return region;
}

void NavigationRegion3D::set_enabled(bool in_enabled) {
	if (enabled == in_enabled) {
		return;
	}

	enabled = in_enabled;

	NavigationSystem3D::get_singleton()->region_set_enabled(region, enabled);

#ifdef DEBUG_ENABLED
	if (debug_instance.is_valid()) {
		if (!is_enabled()) {
			if (debug_mesh.is_valid()) {
				if (debug_mesh->get_surface_count() > 0) {
					RS::get_singleton()->instance_set_surface_override_material(debug_instance, 0, NavigationSystem3D::get_singleton()->get_debug_navigation_geometry_face_disabled_material()->get_rid());
				}
				if (debug_mesh->get_surface_count() > 1) {
					RS::get_singleton()->instance_set_surface_override_material(debug_instance, 1, NavigationSystem3D::get_singleton()->get_debug_navigation_geometry_edge_disabled_material()->get_rid());
				}
			}
		} else {
			if (debug_mesh.is_valid()) {
				if (debug_mesh->get_surface_count() > 0) {
					RS::get_singleton()->instance_set_surface_override_material(debug_instance, 0, RID());
				}
				if (debug_mesh->get_surface_count() > 1) {
					RS::get_singleton()->instance_set_surface_override_material(debug_instance, 1, RID());
				}
			}
		}
	}
#endif // DEBUG_ENABLED

	update_gizmos();
}

bool NavigationRegion3D::is_enabled() const {
	return enabled;
}

void NavigationRegion3D::set_use_edge_connections(bool in_enabled) {
	if (use_edge_connections == in_enabled) {
		return;
	}

	use_edge_connections = in_enabled;

	NavigationSystem3D::get_singleton()->region_set_use_edge_connections(region, use_edge_connections);
}

bool NavigationRegion3D::get_use_edge_connections() const {
	return use_edge_connections;
}

void NavigationRegion3D::set_navigation_layers(uint32_t in_navigation_layers) {
	if (navigation_layers == in_navigation_layers) {
		return;
	}

	navigation_layers = in_navigation_layers;

	NavigationSystem3D::get_singleton()->region_set_navigation_layers(region, navigation_layers);
}

uint32_t NavigationRegion3D::get_navigation_layers() const {
	return navigation_layers;
}

void NavigationRegion3D::set_navigation_layer_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1, "Navigation layer number must be between 1 and 32 inclusive.");
	RETURN_IF_MSG(in_layer_number > 32, "Navigation layer number must be between 1 and 32 inclusive.");

	uint32_t _navigation_layers = get_navigation_layers();

	if (in_value) {
		_navigation_layers |= 1 << (in_layer_number - 1);
	} else {
		_navigation_layers &= ~(1 << (in_layer_number - 1));
	}

	set_navigation_layers(_navigation_layers);
}

bool NavigationRegion3D::get_navigation_layer_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Navigation layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Navigation layer number must be between 1 and 32 inclusive.");

	return get_navigation_layers() & (1 << (in_layer_number - 1));
}

void NavigationRegion3D::set_enter_cost(real_t in_enter_cost) {
	RETURN_IF_MSG(in_enter_cost < 0.0, "The enter_cost must be positive.");
	if (Math::is_equal_approx(enter_cost, in_enter_cost)) {
		return;
	}

	enter_cost = in_enter_cost;

	NavigationSystem3D::get_singleton()->region_set_enter_cost(region, enter_cost);
}

real_t NavigationRegion3D::get_enter_cost() const {
	return enter_cost;
}

void NavigationRegion3D::set_travel_cost(real_t in_travel_cost) {
	RETURN_IF_MSG(in_travel_cost < 0.0, "The travel_cost must be positive.");
	if (Math::is_equal_approx(travel_cost, in_travel_cost)) {
		return;
	}

	travel_cost = in_travel_cost;

	NavigationSystem3D::get_singleton()->region_set_travel_cost(region, travel_cost);
}

real_t NavigationRegion3D::get_travel_cost() const {
	return travel_cost;
}

void NavigationRegion3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_region_enter_navigation_map();
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			_region_update_transform();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_region_exit_navigation_map();
		} break;
	}
}

void NavigationRegion3D::set_navigation_mesh(const Ref<NavigationMesh> &in_navigation_mesh) {
	if (navigation_mesh.is_valid()) {
		navigation_mesh->disconnect_changed(member_callable(this, &NavigationRegion3D::_navigation_mesh_changed));
	}

	navigation_mesh = in_navigation_mesh;

	if (navigation_mesh.is_valid()) {
		navigation_mesh->connect_changed(member_callable(this, &NavigationRegion3D::_navigation_mesh_changed));
	}

	_navigation_mesh_changed();
}

Ref<NavigationMesh> NavigationRegion3D::get_navigation_mesh() const {
	return navigation_mesh;
}

void NavigationRegion3D::set_navigation_map(RID in_navigation_map) {
	if (map_override == in_navigation_map) {
		return;
	}

	map_override = in_navigation_map;

	NavigationSystem3D::get_singleton()->region_set_map(region, map_override);
}

RID NavigationRegion3D::get_navigation_map() const {
	if (map_override.is_valid()) {
		return map_override;
	} else if (is_inside_stage()) {
		return get_world_3d()->get_navigation_map();
	}
	return RID();
}

void NavigationRegion3D::bake_navigation_mesh(bool in_on_thread) {
	RETURN_IF_MSG(!Thread::is_main_thread(), "The Stage can only be parsed on the main thread. Call this function from the main thread or use call_deferred().");
	RETURN_IF_MSG(navigation_mesh.is_null(), "Baking the navigation mesh requires a valid `NavigationMesh` resource.");

	Ref<NavigationMeshSourceGeometryData3D> source_geometry_data;
	source_geometry_data.instantiate();

	NavigationSystem3D::get_singleton()->parse_source_geometry_data(navigation_mesh, source_geometry_data, this);

	if (in_on_thread) {
		NavigationSystem3D::get_singleton()->bake_from_source_geometry_data_async(navigation_mesh, source_geometry_data, member_callable(this, &NavigationRegion3D::_bake_finished));
	} else {
		NavigationSystem3D::get_singleton()->bake_from_source_geometry_data(navigation_mesh, source_geometry_data, member_callable(this, &NavigationRegion3D::_bake_finished));
	}
}

void NavigationRegion3D::_bake_finished() {
	if (!Thread::is_main_thread()) {
		member_callable(this, &NavigationRegion3D::_bake_finished).call_deferred();
		return;
	}

	emit_signal(CACHED_NAME("bake_finished"));
}

bool NavigationRegion3D::is_baking() const {
	return NavigationSystem3D::get_singleton()->is_baking_navigation_mesh(navigation_mesh);
}

PackedStringArray NavigationRegion3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();

	if (is_visible_in_stage() && is_inside_stage()) {
		if (navigation_mesh.is_null()) {
			warnings.push_back(RTR("A NavigationMesh resource must be set or created for this node to work."));
		}
	}

	return warnings;
}

void NavigationRegion3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_rid"), &NavigationRegion3D::get_rid);

	ClassRegistry::bind_method(D_METHOD("set_navigation_mesh", "navigation_mesh"), &NavigationRegion3D::set_navigation_mesh);
	ClassRegistry::bind_method(D_METHOD("get_navigation_mesh"), &NavigationRegion3D::get_navigation_mesh);

	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &NavigationRegion3D::set_enabled);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &NavigationRegion3D::is_enabled);

	ClassRegistry::bind_method(D_METHOD("set_navigation_map", "navigation_map"), &NavigationRegion3D::set_navigation_map);
	ClassRegistry::bind_method(D_METHOD("get_navigation_map"), &NavigationRegion3D::get_navigation_map);

	ClassRegistry::bind_method(D_METHOD("set_use_edge_connections", "enabled"), &NavigationRegion3D::set_use_edge_connections);
	ClassRegistry::bind_method(D_METHOD("get_use_edge_connections"), &NavigationRegion3D::get_use_edge_connections);

	ClassRegistry::bind_method(D_METHOD("set_navigation_layers", "navigation_layers"), &NavigationRegion3D::set_navigation_layers);
	ClassRegistry::bind_method(D_METHOD("get_navigation_layers"), &NavigationRegion3D::get_navigation_layers);

	ClassRegistry::bind_method(D_METHOD("set_navigation_layer_value", "layer_number", "value"), &NavigationRegion3D::set_navigation_layer_value);
	ClassRegistry::bind_method(D_METHOD("get_navigation_layer_value", "layer_number"), &NavigationRegion3D::get_navigation_layer_value);

	ClassRegistry::bind_method(D_METHOD("set_enter_cost", "enter_cost"), &NavigationRegion3D::set_enter_cost);
	ClassRegistry::bind_method(D_METHOD("get_enter_cost"), &NavigationRegion3D::get_enter_cost);

	ClassRegistry::bind_method(D_METHOD("set_travel_cost", "travel_cost"), &NavigationRegion3D::set_travel_cost);
	ClassRegistry::bind_method(D_METHOD("get_travel_cost"), &NavigationRegion3D::get_travel_cost);

	ClassRegistry::bind_method(D_METHOD("bake_navigation_mesh", "on_thread"), &NavigationRegion3D::bake_navigation_mesh, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("is_baking"), &NavigationRegion3D::is_baking);

	ClassRegistry::bind_method(D_METHOD("get_bounds"), &NavigationRegion3D::get_bounds);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "navigation_mesh", PROPERTY_HINT_RESOURCE_TYPE, NavigationMesh::get_static_class_name()), "set_navigation_mesh", "get_navigation_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_edge_connections"), "set_use_edge_connections", "get_use_edge_connections");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "navigation_layers", PROPERTY_HINT_LAYERS_3D_NAVIGATION), "set_navigation_layers", "get_navigation_layers");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "enter_cost"), "set_enter_cost", "get_enter_cost");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "travel_cost"), "set_travel_cost", "get_travel_cost");

	ADD_SIGNAL(MethodInfo("navigation_mesh_changed"));
	ADD_SIGNAL(MethodInfo("bake_finished"));
}

void NavigationRegion3D::_navigation_mesh_changed() {
	_update_bounds();

	NavigationSystem3D::get_singleton()->region_set_navigation_mesh(region, navigation_mesh);

#ifdef DEBUG_ENABLED
	if (is_inside_stage() && NavigationSystem3D::get_singleton()->get_debug_navigation_enabled()) {
		if (navigation_mesh.is_valid()) {
			_update_debug_mesh();
			_update_debug_edge_connections_mesh();
		} else {
			if (debug_instance.is_valid()) {
				RS::get_singleton()->instance_set_visible(debug_instance, false);
			}
			if (debug_edge_connections_instance.is_valid()) {
				RS::get_singleton()->instance_set_visible(debug_edge_connections_instance, false);
			}
		}
	}

	_update_debug_edge_connections_mesh();
#endif // DEBUG_ENABLED

	emit_signal(CACHED_NAME("navigation_mesh_changed"));

	update_gizmos();
	update_configuration_warnings();
}

#ifdef DEBUG_ENABLED
void NavigationRegion3D::_navigation_map_changed(RID in_map) {
	if (is_inside_stage() && in_map == get_world_3d()->get_navigation_map()) {
		_update_debug_edge_connections_mesh();
	}
}
#endif // DEBUG_ENABLED

#ifdef DEBUG_ENABLED
void NavigationRegion3D::_navigation_debug_changed() {
	if (is_inside_stage()) {
		_update_debug_mesh();
		_update_debug_edge_connections_mesh();
	}
}
#endif // DEBUG_ENABLED

void NavigationRegion3D::_region_enter_navigation_map() {
	if (!is_inside_stage()) {
		return;
	}

	if (map_override.is_valid()) {
		NavigationSystem3D::get_singleton()->region_set_map(region, map_override);
	} else {
		NavigationSystem3D::get_singleton()->region_set_map(region, get_world_3d()->get_navigation_map());
	}

	NavigationSystem3D::get_singleton()->region_set_transform(region, get_global_transform());
	NavigationSystem3D::get_singleton()->region_set_enabled(region, enabled);

#ifdef DEBUG_ENABLED
	if (NavigationSystem3D::get_singleton()->get_debug_navigation_enabled()) {
		_update_debug_mesh();
	}
#endif // DEBUG_ENABLED
}

void NavigationRegion3D::_region_exit_navigation_map() {
	NavigationSystem3D::get_singleton()->region_set_map(region, RID());
#ifdef DEBUG_ENABLED
	if (debug_instance.is_valid()) {
		RS::get_singleton()->instance_set_visible(debug_instance, false);
	}
	if (debug_edge_connections_instance.is_valid()) {
		RS::get_singleton()->instance_set_visible(debug_edge_connections_instance, false);
	}
#endif // DEBUG_ENABLED
}

void NavigationRegion3D::_region_update_transform() {
	if (!is_inside_stage()) {
		return;
	}

	NavigationSystem3D::get_singleton()->region_set_transform(region, get_global_transform());
#ifdef DEBUG_ENABLED
	if (debug_instance.is_valid()) {
		RS::get_singleton()->instance_set_transform(debug_instance, get_global_transform());
	}
#endif // DEBUG_ENABLED
}

NavigationRegion3D::NavigationRegion3D() {
	set_notify_transform(true);

	region = NavigationSystem3D::get_singleton()->region_create();
	NavigationSystem3D::get_singleton()->region_set_owner_id(region, get_instance_id());
	NavigationSystem3D::get_singleton()->region_set_enter_cost(region, get_enter_cost());
	NavigationSystem3D::get_singleton()->region_set_travel_cost(region, get_travel_cost());
	NavigationSystem3D::get_singleton()->region_set_navigation_layers(region, navigation_layers);
	NavigationSystem3D::get_singleton()->region_set_use_edge_connections(region, use_edge_connections);
	NavigationSystem3D::get_singleton()->region_set_enabled(region, enabled);

#ifdef DEBUG_ENABLED
	NavigationSystem3D::get_singleton()->connect(CACHED_NAME("map_changed"), member_callable(this, &NavigationRegion3D::_navigation_map_changed));
	NavigationSystem3D::get_singleton()->connect(CACHED_NAME("navigation_debug_changed"), member_callable(this, &NavigationRegion3D::_navigation_debug_changed));
#endif // DEBUG_ENABLED
}

NavigationRegion3D::~NavigationRegion3D() {
	if (navigation_mesh.is_valid()) {
		navigation_mesh->disconnect_changed(member_callable(this, &NavigationRegion3D::_navigation_mesh_changed));
	}
	RETURN_IF_NULL(NavigationSystem3D::get_singleton());
	NavigationSystem3D::get_singleton()->free_rid(region);

#ifdef DEBUG_ENABLED
	NavigationSystem3D::get_singleton()->disconnect(CACHED_NAME("map_changed"), member_callable(this, &NavigationRegion3D::_navigation_map_changed));
	NavigationSystem3D::get_singleton()->disconnect(CACHED_NAME("navigation_debug_changed"), member_callable(this, &NavigationRegion3D::_navigation_debug_changed));

	RETURN_IF_NULL(RenderingSystem::get_singleton());
	if (debug_instance.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(debug_instance);
	}
	if (debug_mesh.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(debug_mesh->get_rid());
	}
	if (debug_edge_connections_instance.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(debug_edge_connections_instance);
	}
	if (debug_edge_connections_mesh.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(debug_edge_connections_mesh->get_rid());
	}
#endif // DEBUG_ENABLED
}

#ifdef DEBUG_ENABLED
void NavigationRegion3D::_update_debug_mesh() {
	if (Engine::get_singleton()->is_editor_hint()) {
		// don't update inside Editor as node 3d gizmo takes care of this
		// as collisions and selections for Editor Viewport need to be updated
		return;
	}

	if (!NavigationSystem3D::get_singleton()->get_debug_enabled() || !NavigationSystem3D::get_singleton()->get_debug_navigation_enabled()) {
		if (debug_instance.is_valid()) {
			RS::get_singleton()->instance_set_visible(debug_instance, false);
		}
		return;
	}

	if (navigation_mesh.is_null()) {
		if (debug_instance.is_valid()) {
			RS::get_singleton()->instance_set_visible(debug_instance, false);
		}
		return;
	}

	if (!debug_instance.is_valid()) {
		debug_instance = RenderingSystem::get_singleton()->instance_create();
	}

	if (debug_mesh.is_null()) {
		debug_mesh.instantiate();
	}

	debug_mesh->clear_surfaces();

	Vector<Vector3> vertices = navigation_mesh->get_vertices();
	if (vertices.is_empty()) {
		return;
	}

	int polygon_count = navigation_mesh->get_polygon_count();
	if (polygon_count == 0) {
		return;
	}

	bool enabled_geometry_face_random_color = NavigationSystem3D::get_singleton()->get_debug_navigation_enable_geometry_face_random_color();
	bool enabled_edge_lines = NavigationSystem3D::get_singleton()->get_debug_navigation_enable_edge_lines();

	int vertex_count = 0;
	int line_count = 0;

	for (int i = 0; i < polygon_count; i++) {
		const Vector<int> &polygon = navigation_mesh->get_polygon(i);
		int polygon_size = polygon.size();
		if (polygon_size < 3) {
			continue;
		}
		line_count += polygon_size * 2;
		vertex_count += (polygon_size - 2) * 3;
	}

	Vector<Vector3> face_vertex_array;
	face_vertex_array.resize(vertex_count);

	Vector<Color> face_color_array;
	if (enabled_geometry_face_random_color) {
		face_color_array.resize(vertex_count);
	}

	Vector<Vector3> line_vertex_array;
	if (enabled_edge_lines) {
		line_vertex_array.resize(line_count);
	}

	Color debug_navigation_geometry_face_color = NavigationSystem3D::get_singleton()->get_debug_navigation_geometry_face_color();

	RandomPCG rand;
	Color polygon_color = debug_navigation_geometry_face_color;

	int face_vertex_index = 0;
	int line_vertex_index = 0;

	Vector3 *face_vertex_array_ptrw = face_vertex_array.ptrw();
	Color *face_color_array_ptrw = face_color_array.ptrw();
	Vector3 *line_vertex_array_ptrw = line_vertex_array.ptrw();

	for (int polygon_index = 0; polygon_index < polygon_count; polygon_index++) {
		const Vector<int> &polygon_indices = navigation_mesh->get_polygon(polygon_index);
		int polygon_indices_size = polygon_indices.size();
		if (polygon_indices_size < 3) {
			continue;
		}

		if (enabled_geometry_face_random_color) {
			// Generate the polygon color, slightly randomly modified from the settings one.
			polygon_color.set_hsv(debug_navigation_geometry_face_color.get_h() + rand.random(-1.0, 1.0) * 0.1, debug_navigation_geometry_face_color.get_s(), debug_navigation_geometry_face_color.get_v() + rand.random(-1.0, 1.0) * 0.2);
			polygon_color.a = debug_navigation_geometry_face_color.a;
		}

		for (int polygon_indices_index = 0; polygon_indices_index < polygon_indices_size - 2; polygon_indices_index++) {
			face_vertex_array_ptrw[face_vertex_index] = vertices[polygon_indices[0]];
			face_vertex_array_ptrw[face_vertex_index + 1] = vertices[polygon_indices[polygon_indices_index + 1]];
			face_vertex_array_ptrw[face_vertex_index + 2] = vertices[polygon_indices[polygon_indices_index + 2]];
			if (enabled_geometry_face_random_color) {
				face_color_array_ptrw[face_vertex_index] = polygon_color;
				face_color_array_ptrw[face_vertex_index + 1] = polygon_color;
				face_color_array_ptrw[face_vertex_index + 2] = polygon_color;
			}
			face_vertex_index += 3;
		}

		if (enabled_edge_lines) {
			for (int polygon_indices_index = 0; polygon_indices_index < polygon_indices_size; polygon_indices_index++) {
				line_vertex_array_ptrw[line_vertex_index] = vertices[polygon_indices[polygon_indices_index]];
				line_vertex_index += 1;
				if (polygon_indices_index + 1 == polygon_indices_size) {
					line_vertex_array_ptrw[line_vertex_index] = vertices[polygon_indices[0]];
					line_vertex_index += 1;
				} else {
					line_vertex_array_ptrw[line_vertex_index] = vertices[polygon_indices[polygon_indices_index + 1]];
					line_vertex_index += 1;
				}
			}
		}
	}

	Ref<StandardMaterial3D> face_material = NavigationSystem3D::get_singleton()->get_debug_navigation_geometry_face_material();

	Array face_mesh_array;
	face_mesh_array.resize(Mesh::ARRAY_MAX);
	face_mesh_array[Mesh::ARRAY_VERTEX] = face_vertex_array;
	if (enabled_geometry_face_random_color) {
		face_mesh_array[Mesh::ARRAY_COLOR] = face_color_array;
	}
	debug_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, face_mesh_array);
	debug_mesh->surface_set_material(0, face_material);

	if (enabled_edge_lines) {
		Ref<StandardMaterial3D> line_material = NavigationSystem3D::get_singleton()->get_debug_navigation_geometry_edge_material();

		Array line_mesh_array;
		line_mesh_array.resize(Mesh::ARRAY_MAX);
		line_mesh_array[Mesh::ARRAY_VERTEX] = line_vertex_array;
		debug_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, line_mesh_array);
		debug_mesh->surface_set_material(1, line_material);
	}

	RS::get_singleton()->instance_set_base(debug_instance, debug_mesh->get_rid());
	if (is_inside_stage()) {
		RS::get_singleton()->instance_set_scenario(debug_instance, get_world_3d()->get_scenario());
		RS::get_singleton()->instance_set_transform(debug_instance, get_global_transform());
		RS::get_singleton()->instance_set_visible(debug_instance, is_visible_in_stage());
	}
	if (!is_enabled()) {
		if (debug_mesh.is_valid()) {
			if (debug_mesh->get_surface_count() > 0) {
				RS::get_singleton()->instance_set_surface_override_material(debug_instance, 0, NavigationSystem3D::get_singleton()->get_debug_navigation_geometry_face_disabled_material()->get_rid());
			}
			if (debug_mesh->get_surface_count() > 1) {
				RS::get_singleton()->instance_set_surface_override_material(debug_instance, 1, NavigationSystem3D::get_singleton()->get_debug_navigation_geometry_edge_disabled_material()->get_rid());
			}
		}
	} else {
		if (debug_mesh.is_valid()) {
			if (debug_mesh->get_surface_count() > 0) {
				RS::get_singleton()->instance_set_surface_override_material(debug_instance, 0, RID());
			}
			if (debug_mesh->get_surface_count() > 1) {
				RS::get_singleton()->instance_set_surface_override_material(debug_instance, 1, RID());
			}
		}
	}
}
#endif // DEBUG_ENABLED

#ifdef DEBUG_ENABLED
void NavigationRegion3D::_update_debug_edge_connections_mesh() {
	if (!NavigationSystem3D::get_singleton()->get_debug_enabled() || !NavigationSystem3D::get_singleton()->get_debug_navigation_enabled()) {
		if (debug_edge_connections_instance.is_valid()) {
			RS::get_singleton()->instance_set_visible(debug_edge_connections_instance, false);
		}
		return;
	}

	if (!is_inside_stage()) {
		return;
	}

	if (!use_edge_connections || !NavigationSystem3D::get_singleton()->map_get_use_edge_connections(get_world_3d()->get_navigation_map())) {
		if (debug_edge_connections_instance.is_valid()) {
			RS::get_singleton()->instance_set_visible(debug_edge_connections_instance, false);
		}
		return;
	}

	if (navigation_mesh.is_null()) {
		if (debug_edge_connections_instance.is_valid()) {
			RS::get_singleton()->instance_set_visible(debug_edge_connections_instance, false);
		}
		return;
	}

	if (!debug_edge_connections_instance.is_valid()) {
		debug_edge_connections_instance = RenderingSystem::get_singleton()->instance_create();
	}

	if (debug_edge_connections_mesh.is_null()) {
		debug_edge_connections_mesh.instantiate();
	}

	debug_edge_connections_mesh->clear_surfaces();

	float edge_connection_margin = NavigationSystem3D::get_singleton()->map_get_edge_connection_margin(get_world_3d()->get_navigation_map());
	float half_edge_connection_margin = edge_connection_margin * 0.5;
	int connections_count = NavigationSystem3D::get_singleton()->region_get_connections_count(region);

	if (connections_count == 0) {
		RS::get_singleton()->instance_set_visible(debug_edge_connections_instance, false);
		return;
	}

	Vector<Vector3> vertex_array;
	vertex_array.resize(connections_count * 6);
	Vector3 *vertex_array_ptrw = vertex_array.ptrw();
	int vertex_array_index = 0;

	for (int i = 0; i < connections_count; i++) {
		Vector3 connection_pathway_start = NavigationSystem3D::get_singleton()->region_get_connection_pathway_start(region, i);
		Vector3 connection_pathway_end = NavigationSystem3D::get_singleton()->region_get_connection_pathway_end(region, i);

		Vector3 direction_start_end = connection_pathway_start.direction_to(connection_pathway_end);
		Vector3 direction_end_start = connection_pathway_end.direction_to(connection_pathway_start);

		Vector3 start_right_dir = direction_start_end.cross(Vector3(0, 1, 0));
		Vector3 start_left_dir = -start_right_dir;

		Vector3 end_right_dir = direction_end_start.cross(Vector3(0, 1, 0));
		Vector3 end_left_dir = -end_right_dir;

		Vector3 left_start_pos = connection_pathway_start + (start_left_dir * half_edge_connection_margin);
		Vector3 right_start_pos = connection_pathway_start + (start_right_dir * half_edge_connection_margin);
		Vector3 left_end_pos = connection_pathway_end + (end_right_dir * half_edge_connection_margin);
		Vector3 right_end_pos = connection_pathway_end + (end_left_dir * half_edge_connection_margin);

		vertex_array_ptrw[vertex_array_index++] = connection_pathway_start;
		vertex_array_ptrw[vertex_array_index++] = connection_pathway_end;
		vertex_array_ptrw[vertex_array_index++] = left_start_pos;
		vertex_array_ptrw[vertex_array_index++] = right_start_pos;
		vertex_array_ptrw[vertex_array_index++] = left_end_pos;
		vertex_array_ptrw[vertex_array_index++] = right_end_pos;
	}

	if (vertex_array.is_empty()) {
		return;
	}

	Ref<StandardMaterial3D> edge_connections_material = NavigationSystem3D::get_singleton()->get_debug_navigation_edge_connections_material();

	Array mesh_array;
	mesh_array.resize(Mesh::ARRAY_MAX);
	mesh_array[Mesh::ARRAY_VERTEX] = vertex_array;

	debug_edge_connections_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, mesh_array);
	debug_edge_connections_mesh->surface_set_material(0, edge_connections_material);

	RS::get_singleton()->instance_set_base(debug_edge_connections_instance, debug_edge_connections_mesh->get_rid());
	RS::get_singleton()->instance_set_visible(debug_edge_connections_instance, is_visible_in_stage());
	if (is_inside_stage()) {
		RS::get_singleton()->instance_set_scenario(debug_edge_connections_instance, get_world_3d()->get_scenario());
	}

	bool enable_edge_connections = NavigationSystem3D::get_singleton()->get_debug_navigation_enable_edge_connections();
	if (!enable_edge_connections) {
		RS::get_singleton()->instance_set_visible(debug_edge_connections_instance, false);
	}
}
#endif // DEBUG_ENABLED

void NavigationRegion3D::_update_bounds() {
	if (navigation_mesh.is_null()) {
		bounds = AABB();
		return;
	}

	const Vector<Vector3> &vertices = navigation_mesh->get_vertices();
	if (vertices.is_empty()) {
		bounds = AABB();
		return;
	}

	const Transform3D gt = is_inside_stage() ? get_global_transform() : get_transform();

	AABB new_bounds;
	new_bounds.position = gt.xform(vertices[0]);

	for (const Vector3 &vertex : vertices) {
		new_bounds.expand_to(gt.xform(vertex));
	}
	bounds = new_bounds;
}
