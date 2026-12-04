/**************************************************************************/
/*  navigation_link_spatial.cpp                                                */

#include "navigation_link_spatial.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/resources/mesh.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"
#include "systems/rendering/rendering_system.h"

#ifdef DEBUG_ENABLED
void NavigationLink3D::_update_debug_mesh() {
	if (!is_inside_stage()) {
		return;
	}

	if (Engine::get_singleton()->is_editor_hint()) {
		// don't update inside Editor as node 3d gizmo takes care of this
		// as collisions and selections for Editor Viewport need to be updated
		return;
	}

	if (!NavigationSystem3D::get_singleton()->get_debug_navigation_enabled()) {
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

	RID nav_map = get_world_3d()->get_navigation_map();
	real_t search_radius = NavigationSystem3D::get_singleton()->map_get_link_connection_radius(nav_map);
	Vector3 up_vector = NavigationSystem3D::get_singleton()->map_get_up(nav_map);
	Vector3::Axis up_axis = up_vector.max_axis_index();

	debug_mesh->clear_surfaces();

	Vector<Vector3> lines;

	// Draw line between the points.
	lines.push_back(start_position);
	lines.push_back(end_position);

	// Draw start position search radius
	for (int i = 0; i < 30; i++) {
		// Create a circle
		const float ra = Math::deg_to_rad((float)(i * 12));
		const float rb = Math::deg_to_rad((float)((i + 1) * 12));
		const Point2 a = Vector2(Math::sin(ra), Math::cos(ra)) * search_radius;
		const Point2 b = Vector2(Math::sin(rb), Math::cos(rb)) * search_radius;

		// Draw axis-aligned circle
		switch (up_axis) {
			case Vector3::AXIS_X:
				lines.append(start_position + Vector3(0, a.x, a.y));
				lines.append(start_position + Vector3(0, b.x, b.y));
				break;
			case Vector3::AXIS_Y:
				lines.append(start_position + Vector3(a.x, 0, a.y));
				lines.append(start_position + Vector3(b.x, 0, b.y));
				break;
			case Vector3::AXIS_Z:
				lines.append(start_position + Vector3(a.x, a.y, 0));
				lines.append(start_position + Vector3(b.x, b.y, 0));
				break;
		}
	}

	// Draw end position search radius
	for (int i = 0; i < 30; i++) {
		// Create a circle
		const float ra = Math::deg_to_rad((float)(i * 12));
		const float rb = Math::deg_to_rad((float)((i + 1) * 12));
		const Point2 a = Vector2(Math::sin(ra), Math::cos(ra)) * search_radius;
		const Point2 b = Vector2(Math::sin(rb), Math::cos(rb)) * search_radius;

		// Draw axis-aligned circle
		switch (up_axis) {
			case Vector3::AXIS_X:
				lines.append(end_position + Vector3(0, a.x, a.y));
				lines.append(end_position + Vector3(0, b.x, b.y));
				break;
			case Vector3::AXIS_Y:
				lines.append(end_position + Vector3(a.x, 0, a.y));
				lines.append(end_position + Vector3(b.x, 0, b.y));
				break;
			case Vector3::AXIS_Z:
				lines.append(end_position + Vector3(a.x, a.y, 0));
				lines.append(end_position + Vector3(b.x, b.y, 0));
				break;
		}
	}

	const Vector3 link_segment = end_position - start_position;
	const Vector3 up = Vector3(0.0, 1.0, 0.0);
	const float arror_len = 0.5;

	{
		Vector3 anchor = start_position + (link_segment * 0.75);
		Vector3 direction = start_position.direction_to(end_position);
		Vector3 arrow_dir = direction.cross(up);
		lines.push_back(anchor);
		lines.push_back(anchor + (arrow_dir - direction) * arror_len);

		arrow_dir = -direction.cross(up);
		lines.push_back(anchor);
		lines.push_back(anchor + (arrow_dir - direction) * arror_len);
	}

	if (is_bidirectional()) {
		Vector3 anchor = start_position + (link_segment * 0.25);
		Vector3 direction = end_position.direction_to(start_position);
		Vector3 arrow_dir = direction.cross(up);
		lines.push_back(anchor);
		lines.push_back(anchor + (arrow_dir - direction) * arror_len);

		arrow_dir = -direction.cross(up);
		lines.push_back(anchor);
		lines.push_back(anchor + (arrow_dir - direction) * arror_len);
	}

	Array mesh_array;
	mesh_array.resize(Mesh::ARRAY_MAX);
	mesh_array[Mesh::ARRAY_VERTEX] = lines;

	debug_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, mesh_array);

	RS::get_singleton()->instance_set_base(debug_instance, debug_mesh->get_rid());
	RS::get_singleton()->instance_set_scenario(debug_instance, get_world_3d()->get_scenario());
	RS::get_singleton()->instance_set_visible(debug_instance, is_visible_in_stage());

	Ref<StandardMaterial3D> link_material = NavigationSystem3D::get_singleton()->get_debug_navigation_link_connections_material();
	Ref<StandardMaterial3D> disabled_link_material = NavigationSystem3D::get_singleton()->get_debug_navigation_link_connections_disabled_material();

	if (enabled) {
		RS::get_singleton()->instance_set_surface_override_material(debug_instance, 0, link_material->get_rid());
	} else {
		RS::get_singleton()->instance_set_surface_override_material(debug_instance, 0, disabled_link_material->get_rid());
	}

	RS::get_singleton()->instance_set_transform(debug_instance, get_global_transform());
}
#endif // DEBUG_ENABLED

void NavigationLink3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_rid"), &NavigationLink3D::get_rid);

	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &NavigationLink3D::set_enabled);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &NavigationLink3D::is_enabled);

	ClassRegistry::bind_method(D_METHOD("set_navigation_map", "navigation_map"), &NavigationLink3D::set_navigation_map);
	ClassRegistry::bind_method(D_METHOD("get_navigation_map"), &NavigationLink3D::get_navigation_map);

	ClassRegistry::bind_method(D_METHOD("set_bidirectional", "bidirectional"), &NavigationLink3D::set_bidirectional);
	ClassRegistry::bind_method(D_METHOD("is_bidirectional"), &NavigationLink3D::is_bidirectional);

	ClassRegistry::bind_method(D_METHOD("set_navigation_layers", "navigation_layers"), &NavigationLink3D::set_navigation_layers);
	ClassRegistry::bind_method(D_METHOD("get_navigation_layers"), &NavigationLink3D::get_navigation_layers);

	ClassRegistry::bind_method(D_METHOD("set_navigation_layer_value", "layer_number", "value"), &NavigationLink3D::set_navigation_layer_value);
	ClassRegistry::bind_method(D_METHOD("get_navigation_layer_value", "layer_number"), &NavigationLink3D::get_navigation_layer_value);

	ClassRegistry::bind_method(D_METHOD("set_start_position", "position"), &NavigationLink3D::set_start_position);
	ClassRegistry::bind_method(D_METHOD("get_start_position"), &NavigationLink3D::get_start_position);

	ClassRegistry::bind_method(D_METHOD("set_end_position", "position"), &NavigationLink3D::set_end_position);
	ClassRegistry::bind_method(D_METHOD("get_end_position"), &NavigationLink3D::get_end_position);

	ClassRegistry::bind_method(D_METHOD("set_global_start_position", "position"), &NavigationLink3D::set_global_start_position);
	ClassRegistry::bind_method(D_METHOD("get_global_start_position"), &NavigationLink3D::get_global_start_position);

	ClassRegistry::bind_method(D_METHOD("set_global_end_position", "position"), &NavigationLink3D::set_global_end_position);
	ClassRegistry::bind_method(D_METHOD("get_global_end_position"), &NavigationLink3D::get_global_end_position);

	ClassRegistry::bind_method(D_METHOD("set_enter_cost", "enter_cost"), &NavigationLink3D::set_enter_cost);
	ClassRegistry::bind_method(D_METHOD("get_enter_cost"), &NavigationLink3D::get_enter_cost);

	ClassRegistry::bind_method(D_METHOD("set_travel_cost", "travel_cost"), &NavigationLink3D::set_travel_cost);
	ClassRegistry::bind_method(D_METHOD("get_travel_cost"), &NavigationLink3D::get_travel_cost);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "bidirectional"), "set_bidirectional", "is_bidirectional");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "navigation_layers", PROPERTY_HINT_LAYERS_3D_NAVIGATION), "set_navigation_layers", "get_navigation_layers");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "start_position"), "set_start_position", "get_start_position");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "end_position"), "set_end_position", "get_end_position");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "enter_cost"), "set_enter_cost", "get_enter_cost");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "travel_cost"), "set_travel_cost", "get_travel_cost");
}

void NavigationLink3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_link_enter_navigation_map();
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			_link_update_transform();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_link_exit_navigation_map();
		} break;

#ifdef DEBUG_ENABLED
		case NOTIFICATION_VISIBILITY_CHANGED: {
			_update_debug_mesh();
		} break;
#endif // DEBUG_ENABLED
	}
}

NavigationLink3D::NavigationLink3D() {
	link = NavigationSystem3D::get_singleton()->link_create();

	NavigationSystem3D::get_singleton()->link_set_owner_id(link, get_instance_id());
	NavigationSystem3D::get_singleton()->link_set_enter_cost(link, enter_cost);
	NavigationSystem3D::get_singleton()->link_set_travel_cost(link, travel_cost);
	NavigationSystem3D::get_singleton()->link_set_navigation_layers(link, navigation_layers);
	NavigationSystem3D::get_singleton()->link_set_bidirectional(link, bidirectional);
	NavigationSystem3D::get_singleton()->link_set_enabled(link, enabled);

	set_notify_transform(true);
}

NavigationLink3D::~NavigationLink3D() {
	RETURN_IF_NULL(NavigationSystem3D::get_singleton());
	NavigationSystem3D::get_singleton()->free_rid(link);
	link = RID();

#ifdef DEBUG_ENABLED
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	if (debug_instance.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(debug_instance);
	}
	if (debug_mesh.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(debug_mesh->get_rid());
	}
#endif // DEBUG_ENABLED
}

RID NavigationLink3D::get_rid() const {
	return link;
}

void NavigationLink3D::set_enabled(bool in_enabled) {
	if (enabled == in_enabled) {
		return;
	}

	enabled = in_enabled;

	NavigationSystem3D::get_singleton()->link_set_enabled(link, enabled);

#ifdef DEBUG_ENABLED
	if (debug_instance.is_valid() && debug_mesh.is_valid()) {
		if (enabled) {
			Ref<StandardMaterial3D> link_material = NavigationSystem3D::get_singleton()->get_debug_navigation_link_connections_material();
			RS::get_singleton()->instance_set_surface_override_material(debug_instance, 0, link_material->get_rid());
		} else {
			Ref<StandardMaterial3D> disabled_link_material = NavigationSystem3D::get_singleton()->get_debug_navigation_link_connections_disabled_material();
			RS::get_singleton()->instance_set_surface_override_material(debug_instance, 0, disabled_link_material->get_rid());
		}
	}
#endif // DEBUG_ENABLED

	update_gizmos();
}

void NavigationLink3D::set_navigation_map(RID in_navigation_map) {
	if (map_override == in_navigation_map) {
		return;
	}

	map_override = in_navigation_map;

	NavigationSystem3D::get_singleton()->link_set_map(link, map_override);
}

RID NavigationLink3D::get_navigation_map() const {
	if (map_override.is_valid()) {
		return map_override;
	} else if (is_inside_stage()) {
		return get_world_3d()->get_navigation_map();
	}
	return RID();
}

void NavigationLink3D::set_bidirectional(bool in_bidirectional) {
	if (bidirectional == in_bidirectional) {
		return;
	}

	bidirectional = in_bidirectional;

	NavigationSystem3D::get_singleton()->link_set_bidirectional(link, bidirectional);

#ifdef DEBUG_ENABLED
	_update_debug_mesh();
#endif // DEBUG_ENABLED

	update_gizmos();
}

void NavigationLink3D::set_navigation_layers(uint32_t in_navigation_layers) {
	if (navigation_layers == in_navigation_layers) {
		return;
	}

	navigation_layers = in_navigation_layers;

	NavigationSystem3D::get_singleton()->link_set_navigation_layers(link, navigation_layers);
}

void NavigationLink3D::set_navigation_layer_value(int in_layer_number, bool in_value) {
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

bool NavigationLink3D::get_navigation_layer_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Navigation layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Navigation layer number must be between 1 and 32 inclusive.");

	return get_navigation_layers() & (1 << (in_layer_number - 1));
}

void NavigationLink3D::set_start_position(Vector3 in_position) {
	if (start_position.is_equal_approx(in_position)) {
		return;
	}

	start_position = in_position;

	if (!is_inside_stage()) {
		return;
	}

	NavigationSystem3D::get_singleton()->link_set_start_position(link, get_global_transform().xform(start_position));

#ifdef DEBUG_ENABLED
	_update_debug_mesh();
#endif // DEBUG_ENABLED

	update_gizmos();
	update_configuration_warnings();
}

void NavigationLink3D::set_end_position(Vector3 in_position) {
	if (end_position.is_equal_approx(in_position)) {
		return;
	}

	end_position = in_position;

	if (!is_inside_stage()) {
		return;
	}

	NavigationSystem3D::get_singleton()->link_set_end_position(link, get_global_transform().xform(end_position));

#ifdef DEBUG_ENABLED
	_update_debug_mesh();
#endif // DEBUG_ENABLED

	update_gizmos();
	update_configuration_warnings();
}

void NavigationLink3D::set_global_start_position(Vector3 in_position) {
	if (is_inside_stage()) {
		set_start_position(to_local(in_position));
	} else {
		set_start_position(in_position);
	}
}

Vector3 NavigationLink3D::get_global_start_position() const {
	if (is_inside_stage()) {
		return to_global(start_position);
	} else {
		return start_position;
	}
}

void NavigationLink3D::set_global_end_position(Vector3 in_position) {
	if (is_inside_stage()) {
		set_end_position(to_local(in_position));
	} else {
		set_end_position(in_position);
	}
}

Vector3 NavigationLink3D::get_global_end_position() const {
	if (is_inside_stage()) {
		return to_global(end_position);
	} else {
		return end_position;
	}
}

void NavigationLink3D::set_enter_cost(real_t in_enter_cost) {
	RETURN_IF_MSG(in_enter_cost < 0.0, "The enter_cost must be positive.");
	if (Math::is_equal_approx(enter_cost, in_enter_cost)) {
		return;
	}

	enter_cost = in_enter_cost;

	NavigationSystem3D::get_singleton()->link_set_enter_cost(link, enter_cost);
}

void NavigationLink3D::set_travel_cost(real_t in_travel_cost) {
	RETURN_IF_MSG(in_travel_cost < 0.0, "The travel_cost must be positive.");
	if (Math::is_equal_approx(travel_cost, in_travel_cost)) {
		return;
	}

	travel_cost = in_travel_cost;

	NavigationSystem3D::get_singleton()->link_set_travel_cost(link, travel_cost);
}

PackedStringArray NavigationLink3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();

	if (start_position.is_equal_approx(end_position)) {
		warnings.push_back(RTR("NavigationLink3D start position should be different than the end position to be useful."));
	}

	return warnings;
}

void NavigationLink3D::_link_enter_navigation_map() {
	if (!is_inside_stage()) {
		return;
	}

	if (map_override.is_valid()) {
		NavigationSystem3D::get_singleton()->link_set_map(link, map_override);
	} else {
		NavigationSystem3D::get_singleton()->link_set_map(link, get_world_3d()->get_navigation_map());
	}

	NavigationSystem3D::get_singleton()->link_set_start_position(link, get_global_transform().xform(start_position));
	NavigationSystem3D::get_singleton()->link_set_end_position(link, get_global_transform().xform(end_position));
	NavigationSystem3D::get_singleton()->link_set_enabled(link, enabled);

#ifdef DEBUG_ENABLED
	if (NavigationSystem3D::get_singleton()->get_debug_navigation_enabled()) {
		_update_debug_mesh();
	}
#endif // DEBUG_ENABLED
}

void NavigationLink3D::_link_exit_navigation_map() {
	NavigationSystem3D::get_singleton()->link_set_map(link, RID());
#ifdef DEBUG_ENABLED
	if (debug_instance.is_valid()) {
		RS::get_singleton()->instance_set_visible(debug_instance, false);
	}
#endif // DEBUG_ENABLED
}

void NavigationLink3D::_link_update_transform() {
	if (!is_inside_stage()) {
		return;
	}

	NavigationSystem3D::get_singleton()->link_set_start_position(link, get_global_transform().xform(start_position));
	NavigationSystem3D::get_singleton()->link_set_end_position(link, get_global_transform().xform(end_position));
#ifdef DEBUG_ENABLED
	if (NavigationSystem3D::get_singleton()->get_debug_navigation_enabled()) {
		_update_debug_mesh();
	}
#endif // DEBUG_ENABLED
}
