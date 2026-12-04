/**************************************************************************/
/*  navigation_region_planar.cpp                                              */

#include "navigation_region_planar.h"

#include "core/config/engine.h"
#include "core/math/random_pcg.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/planar/navigation_mesh_source_geometry_data_planar.h"
#include "scene/resources/world_planar.h"
#include "scene/stage/stage.h"
#include "systems/navigation_planar/navigation_system_planar.h"
#include "systems/rendering/rendering_system.h"

RID NavigationRegion2D::get_rid() const {
	return region;
}

void NavigationRegion2D::set_enabled(bool in_enabled) {
	if (enabled == in_enabled) {
		return;
	}

	enabled = in_enabled;

	NavigationSystem2D::get_singleton()->region_set_enabled(region, enabled);

#ifdef DEBUG_ENABLED
	if (Engine::get_singleton()->is_editor_hint() || NavigationSystem2D::get_singleton()->get_debug_navigation_enabled()) {
		queue_redraw();
	}
#endif // DEBUG_ENABLED
}

bool NavigationRegion2D::is_enabled() const {
	return enabled;
}

void NavigationRegion2D::set_use_edge_connections(bool in_enabled) {
	if (use_edge_connections == in_enabled) {
		return;
	}

	use_edge_connections = in_enabled;

	NavigationSystem2D::get_singleton()->region_set_use_edge_connections(region, use_edge_connections);
}

bool NavigationRegion2D::get_use_edge_connections() const {
	return use_edge_connections;
}

void NavigationRegion2D::set_navigation_layers(uint32_t in_navigation_layers) {
	if (navigation_layers == in_navigation_layers) {
		return;
	}

	navigation_layers = in_navigation_layers;

	NavigationSystem2D::get_singleton()->region_set_navigation_layers(region, navigation_layers);
}

uint32_t NavigationRegion2D::get_navigation_layers() const {
	return navigation_layers;
}

void NavigationRegion2D::set_navigation_layer_value(int in_layer_number, bool in_value) {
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

bool NavigationRegion2D::get_navigation_layer_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Navigation layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Navigation layer number must be between 1 and 32 inclusive.");

	return get_navigation_layers() & (1 << (in_layer_number - 1));
}

void NavigationRegion2D::set_enter_cost(real_t in_enter_cost) {
	RETURN_IF_MSG(in_enter_cost < 0.0, "The enter_cost must be positive.");
	if (Math::is_equal_approx(enter_cost, in_enter_cost)) {
		return;
	}

	enter_cost = in_enter_cost;

	NavigationSystem2D::get_singleton()->region_set_enter_cost(region, enter_cost);
}

real_t NavigationRegion2D::get_enter_cost() const {
	return enter_cost;
}

void NavigationRegion2D::set_travel_cost(real_t in_travel_cost) {
	RETURN_IF_MSG(in_travel_cost < 0.0, "The travel_cost must be positive.");
	if (Math::is_equal_approx(travel_cost, in_travel_cost)) {
		return;
	}

	travel_cost = in_travel_cost;

	NavigationSystem2D::get_singleton()->region_set_travel_cost(region, travel_cost);
}

real_t NavigationRegion2D::get_travel_cost() const {
	return travel_cost;
}

#ifdef DEBUG_ENABLED
Rect2 NavigationRegion2D::_edit_get_rect() const {
	return navigation_polygon.is_valid() ? navigation_polygon->_edit_get_rect() : Rect2();
}

bool NavigationRegion2D::_edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const {
	return navigation_polygon.is_valid() ? navigation_polygon->_edit_is_selected_on_click(in_point, in_tolerance) : false;
}
#endif // DEBUG_ENABLED

void NavigationRegion2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_region_enter_navigation_map();
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			_region_update_transform();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
#ifdef DEBUG_ENABLED
			_set_debug_visible(is_visible_in_stage());
#endif // DEBUG_ENABLED
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_region_exit_navigation_map();
#ifdef DEBUG_ENABLED
			_set_debug_visible(false);
#endif // DEBUG_ENABLED
		} break;

		case NOTIFICATION_DRAW: {
#ifdef DEBUG_ENABLED
			if (is_inside_stage() && (Engine::get_singleton()->is_editor_hint() || (NavigationSystem2D::get_singleton()->get_debug_enabled() && NavigationSystem2D::get_singleton()->get_debug_navigation_enabled())) && navigation_polygon.is_valid()) {
				_update_debug_mesh();
				_update_debug_edge_connections_mesh();
				_update_debug_baking_rect();
			}
#endif // DEBUG_ENABLED
		} break;
	}
}

void NavigationRegion2D::set_navigation_polygon(const Ref<NavigationPolygon> &in_navigation_polygon) {
	if (navigation_polygon.is_valid()) {
		navigation_polygon->disconnect_changed(member_callable(this, &NavigationRegion2D::_navigation_polygon_changed));
	}

	navigation_polygon = in_navigation_polygon;

	if (navigation_polygon.is_valid()) {
		navigation_polygon->connect_changed(member_callable(this, &NavigationRegion2D::_navigation_polygon_changed));
	}

	_navigation_polygon_changed();
}

Ref<NavigationPolygon> NavigationRegion2D::get_navigation_polygon() const {
	return navigation_polygon;
}

void NavigationRegion2D::set_navigation_map(RID in_navigation_map) {
	if (map_override == in_navigation_map) {
		return;
	}

	map_override = in_navigation_map;

	NavigationSystem2D::get_singleton()->region_set_map(region, map_override);
}

RID NavigationRegion2D::get_navigation_map() const {
	if (map_override.is_valid()) {
		return map_override;
	} else if (is_inside_stage()) {
		return get_world_2d()->get_navigation_map();
	}
	return RID();
}

void NavigationRegion2D::bake_navigation_polygon(bool in_on_thread) {
	RETURN_IF_MSG(!Thread::is_main_thread(), "The Stage can only be parsed on the main thread. Call this function from the main thread or use call_deferred().");
	RETURN_IF_MSG(navigation_polygon.is_null(), "Baking the navigation polygon requires a valid `NavigationPolygon` resource.");

	Ref<NavigationMeshSourceGeometryData2D> source_geometry_data;
	source_geometry_data.instantiate();

	NavigationSystem2D::get_singleton()->parse_source_geometry_data(navigation_polygon, source_geometry_data, this);

	if (in_on_thread) {
		NavigationSystem2D::get_singleton()->bake_from_source_geometry_data_async(navigation_polygon, source_geometry_data, member_callable(this, &NavigationRegion2D::_bake_finished));
	} else {
		NavigationSystem2D::get_singleton()->bake_from_source_geometry_data(navigation_polygon, source_geometry_data, member_callable(this, &NavigationRegion2D::_bake_finished));
	}
}

void NavigationRegion2D::_bake_finished() {
	if (!Thread::is_main_thread()) {
		member_callable(this, &NavigationRegion2D::_bake_finished).call_deferred();
		return;
	}

	emit_signal(CACHED_NAME("bake_finished"));
}

bool NavigationRegion2D::is_baking() const {
	return NavigationSystem2D::get_singleton()->is_baking_navigation_polygon(navigation_polygon);
}

void NavigationRegion2D::_navigation_polygon_changed() {
	_update_bounds();

	NavigationSystem2D::get_singleton()->region_set_navigation_polygon(region, navigation_polygon);

#ifdef DEBUG_ENABLED
	debug_mesh_dirty = true;

	if (navigation_polygon.is_null()) {
		_set_debug_visible(false);
	}

	if (is_inside_stage() && (Engine::get_singleton()->is_editor_hint() || get_stage()->is_debugging_navigation_hint())) {
		queue_redraw();
	}
#endif // DEBUG_ENABLED

	emit_signal(CACHED_NAME("navigation_polygon_changed"));

	update_configuration_warnings();
}

#ifdef DEBUG_ENABLED
void NavigationRegion2D::_navigation_map_changed(RID in_map) {
	if (is_inside_stage() && get_world_2d()->get_navigation_map() == in_map) {
		queue_redraw();
	}
}
#endif // DEBUG_ENABLED

#ifdef DEBUG_ENABLED
void NavigationRegion2D::_navigation_debug_changed() {
	if (is_inside_stage()) {
		queue_redraw();
	}
}
#endif // DEBUG_ENABLED

PackedStringArray NavigationRegion2D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity2D::get_configuration_warnings();

	if (is_visible_in_stage() && is_inside_stage()) {
		if (navigation_polygon.is_null()) {
			warnings.push_back(RTR("A NavigationPolygon resource must be set or created for this node to work. Please set a property or draw a polygon."));
		}
	}

	return warnings;
}

void NavigationRegion2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_rid"), &NavigationRegion2D::get_rid);

	ClassRegistry::bind_method(D_METHOD("set_navigation_polygon", "navigation_polygon"), &NavigationRegion2D::set_navigation_polygon);
	ClassRegistry::bind_method(D_METHOD("get_navigation_polygon"), &NavigationRegion2D::get_navigation_polygon);

	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &NavigationRegion2D::set_enabled);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &NavigationRegion2D::is_enabled);

	ClassRegistry::bind_method(D_METHOD("set_navigation_map", "navigation_map"), &NavigationRegion2D::set_navigation_map);
	ClassRegistry::bind_method(D_METHOD("get_navigation_map"), &NavigationRegion2D::get_navigation_map);

	ClassRegistry::bind_method(D_METHOD("set_use_edge_connections", "enabled"), &NavigationRegion2D::set_use_edge_connections);
	ClassRegistry::bind_method(D_METHOD("get_use_edge_connections"), &NavigationRegion2D::get_use_edge_connections);

	ClassRegistry::bind_method(D_METHOD("set_navigation_layers", "navigation_layers"), &NavigationRegion2D::set_navigation_layers);
	ClassRegistry::bind_method(D_METHOD("get_navigation_layers"), &NavigationRegion2D::get_navigation_layers);

	ClassRegistry::bind_method(D_METHOD("set_navigation_layer_value", "layer_number", "value"), &NavigationRegion2D::set_navigation_layer_value);
	ClassRegistry::bind_method(D_METHOD("get_navigation_layer_value", "layer_number"), &NavigationRegion2D::get_navigation_layer_value);

	ClassRegistry::bind_method(D_METHOD("set_enter_cost", "enter_cost"), &NavigationRegion2D::set_enter_cost);
	ClassRegistry::bind_method(D_METHOD("get_enter_cost"), &NavigationRegion2D::get_enter_cost);

	ClassRegistry::bind_method(D_METHOD("set_travel_cost", "travel_cost"), &NavigationRegion2D::set_travel_cost);
	ClassRegistry::bind_method(D_METHOD("get_travel_cost"), &NavigationRegion2D::get_travel_cost);

	ClassRegistry::bind_method(D_METHOD("bake_navigation_polygon", "on_thread"), &NavigationRegion2D::bake_navigation_polygon, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("is_baking"), &NavigationRegion2D::is_baking);

	ClassRegistry::bind_method(D_METHOD("_navigation_polygon_changed"), &NavigationRegion2D::_navigation_polygon_changed);

	ClassRegistry::bind_method(D_METHOD("get_bounds"), &NavigationRegion2D::get_bounds);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "navigation_polygon", PROPERTY_HINT_RESOURCE_TYPE, NavigationPolygon::get_static_class_name()), "set_navigation_polygon", "get_navigation_polygon");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_edge_connections"), "set_use_edge_connections", "get_use_edge_connections");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "navigation_layers", PROPERTY_HINT_LAYERS_2D_NAVIGATION), "set_navigation_layers", "get_navigation_layers");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "enter_cost"), "set_enter_cost", "get_enter_cost");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "travel_cost"), "set_travel_cost", "get_travel_cost");

	ADD_SIGNAL(MethodInfo("navigation_polygon_changed"));
	ADD_SIGNAL(MethodInfo("bake_finished"));
}

NavigationRegion2D::NavigationRegion2D() {
	set_notify_transform(true);
	set_hide_clip_children(true);

	region = NavigationSystem2D::get_singleton()->region_create();
	NavigationSystem2D::get_singleton()->region_set_owner_id(region, get_instance_id());
	NavigationSystem2D::get_singleton()->region_set_enter_cost(region, get_enter_cost());
	NavigationSystem2D::get_singleton()->region_set_travel_cost(region, get_travel_cost());
	NavigationSystem2D::get_singleton()->region_set_navigation_layers(region, navigation_layers);
	NavigationSystem2D::get_singleton()->region_set_use_edge_connections(region, use_edge_connections);
	NavigationSystem2D::get_singleton()->region_set_enabled(region, enabled);

#ifdef DEBUG_ENABLED
	NavigationSystem2D::get_singleton()->connect(CACHED_NAME("map_changed"), member_callable(this, &NavigationRegion2D::_navigation_map_changed));
	NavigationSystem2D::get_singleton()->connect(CACHED_NAME("navigation_debug_changed"), member_callable(this, &NavigationRegion2D::_navigation_debug_changed));
#endif // DEBUG_ENABLED
}

NavigationRegion2D::~NavigationRegion2D() {
	RETURN_IF_NULL(NavigationSystem2D::get_singleton());
	NavigationSystem2D::get_singleton()->free_rid(region);

#ifdef DEBUG_ENABLED
	NavigationSystem2D::get_singleton()->disconnect(CACHED_NAME("map_changed"), member_callable(this, &NavigationRegion2D::_navigation_map_changed));
	NavigationSystem2D::get_singleton()->disconnect(CACHED_NAME("navigation_debug_changed"), member_callable(this, &NavigationRegion2D::_navigation_debug_changed));
	if (debug_instance_rid.is_valid()) {
		RS::get_singleton()->free_rid(debug_instance_rid);
	}
	if (debug_mesh_rid.is_valid()) {
		RS::get_singleton()->free_rid(debug_mesh_rid);
	}
#endif // DEBUG_ENABLED
}

void NavigationRegion2D::_region_enter_navigation_map() {
	if (!is_inside_stage()) {
		return;
	}

	if (map_override.is_valid()) {
		NavigationSystem2D::get_singleton()->region_set_map(region, map_override);
	} else {
		NavigationSystem2D::get_singleton()->region_set_map(region, get_world_2d()->get_navigation_map());
	}

	NavigationSystem2D::get_singleton()->region_set_transform(region, get_global_transform());
	NavigationSystem2D::get_singleton()->region_set_enabled(region, enabled);

	queue_redraw();
}

void NavigationRegion2D::_region_exit_navigation_map() {
	NavigationSystem2D::get_singleton()->region_set_map(region, RID());
}

void NavigationRegion2D::_region_update_transform() {
	if (!is_inside_stage()) {
		return;
	}

	NavigationSystem2D::get_singleton()->region_set_transform(region, get_global_transform());

	queue_redraw();
}

#ifdef DEBUG_ENABLED
void NavigationRegion2D::_update_debug_mesh() {
	if (!is_inside_stage()) {
		_set_debug_visible(false);
		return;
	}

	const NavigationSystem2D *ns2d = NavigationSystem2D::get_singleton();
	RenderingSystem *rs = RenderingSystem::get_singleton();

	if (!debug_instance_rid.is_valid()) {
		debug_instance_rid = rs->canvas_item_create();
	}
	if (!debug_mesh_rid.is_valid()) {
		debug_mesh_rid = rs->mesh_create();
	}

	const Transform2D region_gt = get_global_transform();

	rs->canvas_item_set_parent(debug_instance_rid, get_world_2d()->get_canvas());
	rs->canvas_item_set_z_index(debug_instance_rid, RenderingSystemEnums::CANVAS_ITEM_Z_MAX - 2);
	rs->canvas_item_set_transform(debug_instance_rid, region_gt);

	if (!debug_mesh_dirty) {
		return;
	}

	rs->canvas_item_clear(debug_instance_rid);
	rs->mesh_clear(debug_mesh_rid);
	debug_mesh_dirty = false;

	const Vector<Vector2> &vertices = navigation_polygon->get_vertices();
	if (vertices.size() < 3) {
		return;
	}

	int polygon_count = navigation_polygon->get_polygon_count();
	if (polygon_count == 0) {
		return;
	}

	bool enabled_geometry_face_random_color = ns2d->get_debug_navigation_enable_geometry_face_random_color();
	bool enabled_edge_lines = ns2d->get_debug_navigation_enable_edge_lines();

	Color debug_face_color = ns2d->get_debug_navigation_geometry_face_color();
	Color debug_edge_color = ns2d->get_debug_navigation_geometry_edge_color();

	if (!enabled) {
		debug_face_color = ns2d->get_debug_navigation_geometry_face_disabled_color();
		debug_edge_color = ns2d->get_debug_navigation_geometry_edge_disabled_color();
	}

	int vertex_count = 0;
	int line_count = 0;

	for (int i = 0; i < polygon_count; i++) {
		const Vector<int> &polygon = navigation_polygon->get_polygon(i);
		int polygon_size = polygon.size();
		if (polygon_size < 3) {
			continue;
		}
		line_count += polygon_size * 2;
		vertex_count += (polygon_size - 2) * 3;
	}

	Vector<Vector2> face_vertex_array;
	face_vertex_array.resize(vertex_count);

	Vector<Color> face_color_array;
	if (enabled_geometry_face_random_color) {
		face_color_array.resize(vertex_count);
	}

	Vector<Vector2> line_vertex_array;
	if (enabled_edge_lines) {
		line_vertex_array.resize(line_count);
	}

	RandomPCG rand;
	Color polygon_color = debug_face_color;

	int face_vertex_index = 0;
	int line_vertex_index = 0;

	Vector2 *face_vertex_array_ptrw = face_vertex_array.ptrw();
	Color *face_color_array_ptrw = face_color_array.ptrw();
	Vector2 *line_vertex_array_ptrw = line_vertex_array.ptrw();

	for (int polygon_index = 0; polygon_index < polygon_count; polygon_index++) {
		const Vector<int> &polygon_indices = navigation_polygon->get_polygon(polygon_index);
		int polygon_indices_size = polygon_indices.size();
		if (polygon_indices_size < 3) {
			continue;
		}

		if (enabled_geometry_face_random_color) {
			// Generate the polygon color, slightly randomly modified from the settings one.
			polygon_color.set_hsv(debug_face_color.get_h() + rand.random(-1.0, 1.0) * 0.1, debug_face_color.get_s(), debug_face_color.get_v() + rand.random(-1.0, 1.0) * 0.2);
			polygon_color.a = debug_face_color.a;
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

	if (!enabled_geometry_face_random_color) {
		face_color_array.resize(face_vertex_array.size());
		face_color_array.fill(debug_face_color);
	}

	Array face_mesh_array;
	face_mesh_array.resize(Mesh::ARRAY_MAX);
	face_mesh_array[Mesh::ARRAY_VERTEX] = face_vertex_array;
	face_mesh_array[Mesh::ARRAY_COLOR] = face_color_array;

	rs->mesh_add_surface_from_arrays(debug_mesh_rid, RenderingSystemEnums::PRIMITIVE_TRIANGLES, face_mesh_array, Array(), Dictionary(), RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES);

	if (enabled_edge_lines) {
		Vector<Color> line_color_array;
		line_color_array.resize(line_vertex_array.size());
		line_color_array.fill(debug_edge_color);

		Array line_mesh_array;
		line_mesh_array.resize(Mesh::ARRAY_MAX);
		line_mesh_array[Mesh::ARRAY_VERTEX] = line_vertex_array;
		line_mesh_array[Mesh::ARRAY_COLOR] = line_color_array;

		rs->mesh_add_surface_from_arrays(debug_mesh_rid, RenderingSystemEnums::PRIMITIVE_LINES, line_mesh_array, Array(), Dictionary(), RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES);
	}

	rs->canvas_item_add_mesh(debug_instance_rid, debug_mesh_rid, Transform2D());
	rs->canvas_item_set_visible(debug_instance_rid, is_visible_in_stage());
}
#endif // DEBUG_ENABLED

#ifdef DEBUG_ENABLED
void NavigationRegion2D::_update_debug_edge_connections_mesh() {
	const NavigationSystem2D *ns2d = NavigationSystem2D::get_singleton();
	bool enable_edge_connections = use_edge_connections && ns2d->get_debug_navigation_enable_edge_connections() && ns2d->map_get_use_edge_connections(get_world_2d()->get_navigation_map());

	if (enable_edge_connections) {
		Color debug_edge_connection_color = ns2d->get_debug_navigation_edge_connection_color();
		// Draw the region edge connections.
		Transform2D xform = get_global_transform();
		real_t radius = ns2d->map_get_edge_connection_margin(get_world_2d()->get_navigation_map()) / 2.0;
		for (int i = 0; i < ns2d->region_get_connections_count(region); i++) {
			// Two main points
			Vector2 a = ns2d->region_get_connection_pathway_start(region, i);
			a = xform.affine_inverse().xform(a);
			Vector2 b = ns2d->region_get_connection_pathway_end(region, i);
			b = xform.affine_inverse().xform(b);
			draw_line(a, b, debug_edge_connection_color);

			// Draw a circle to illustrate the margins.
			real_t angle = a.angle_to_point(b);
			draw_arc(a, radius, angle + Math::PI / 2.0, angle - Math::PI / 2.0 + Math::TAU, 10, debug_edge_connection_color);
			draw_arc(b, radius, angle - Math::PI / 2.0, angle + Math::PI / 2.0, 10, debug_edge_connection_color);
		}
	}
}
#endif // DEBUG_ENABLED

#ifdef DEBUG_ENABLED
void NavigationRegion2D::_update_debug_baking_rect() {
	Rect2 baking_rect = get_navigation_polygon()->get_baking_rect();
	if (baking_rect.has_area()) {
		Vector2 baking_rect_offset = get_navigation_polygon()->get_baking_rect_offset();
		Rect2 debug_baking_rect = Rect2(baking_rect.position.x + baking_rect_offset.x, baking_rect.position.y + baking_rect_offset.y, baking_rect.size.x, baking_rect.size.y);
		Color debug_baking_rect_color = Color(0.8, 0.5, 0.7, 0.1);
		draw_rect(debug_baking_rect, debug_baking_rect_color);
	}
}
#endif // DEBUG_ENABLED

#ifdef DEBUG_ENABLED
void NavigationRegion2D::_set_debug_visible(bool in_visible) {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	RETURN_IF_NULL(rs);
	if (debug_instance_rid.is_valid()) {
		RS::get_singleton()->canvas_item_set_visible(debug_instance_rid, in_visible);
	}
}
#endif // DEBUG_ENABLED

void NavigationRegion2D::_update_bounds() {
	if (navigation_polygon.is_null()) {
		bounds = Rect2();
		return;
	}

	const Vector<Vector2> &vertices = navigation_polygon->get_vertices();
	if (vertices.is_empty()) {
		bounds = Rect2();
		return;
	}

	const Transform2D gt = is_inside_stage() ? get_global_transform() : get_transform();

	Rect2 new_bounds;
	new_bounds.position = gt.xform(vertices[0]);

	for (const Vector2 &vertex : vertices) {
		new_bounds.expand_to(gt.xform(vertex));
	}
	bounds = new_bounds;
}
