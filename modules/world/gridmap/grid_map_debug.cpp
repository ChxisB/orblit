/**************************************************************************/
/*  grid_map_debug.cpp                                                    */

// Debug drawing: the octant boxes and the navigation edge connections.

#include "grid_map.h"

#ifdef DEBUG_ENABLED

#include "core/object/callable_mp.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

#ifndef NAVIGATION_SPATIAL_DISABLED
#include "systems/navigation_spatial/navigation_system_spatial.h"
#endif // NAVIGATION_SPATIAL_DISABLED

void GridMap::set_debug_octant_color(const Color &in_color) {
	if (debug_octant_color == in_color) {
		return;
	}
	debug_octant_color = in_color;
	if (debug_octant_line_material.is_valid()) {
		debug_octant_line_material->set_albedo(debug_octant_color);
	}
}

void GridMap::set_debug_show_octants(bool in_enable) {
	if (debug_show_octants == in_enable) {
		return;
	}
	debug_show_octants = in_enable;
	_debug_update();
}

void GridMap::_debug_update() {
	if (debug_dirty || !is_inside_stage()) {
		return;
	}
	debug_dirty = true;

	member_callable(this, &GridMap::_debug_update_octants).call_deferred();
}

void GridMap::_ensure_debug_line_material() {
	if (debug_octant_line_material.is_valid()) {
		return;
	}
	debug_octant_line_material.instantiate();
	debug_octant_line_material->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	debug_octant_line_material->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
	debug_octant_line_material->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
	debug_octant_line_material->set_albedo(debug_octant_color);
}

// The twelve edges of one octant, shared by every octant box.
Array GridMap::_build_octant_line_mesh_arrays() const {
	AABB box;
	box.size = octant_size * cell_size;

	Vector<Vector3> vertices;
	vertices.resize(24);
	Vector3 *ends = vertices.ptrw();
	for (int i = 0; i < 12; i++) {
		box.get_edge(i, ends[i * 2], ends[i * 2 + 1]);
	}

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = vertices;
	return arrays;
}

void GridMap::_rebuild_debug_line_mesh() {
	const Array arrays = _build_octant_line_mesh_arrays();
	if (debug_octant_line_mesh_rid.is_null()) {
		debug_octant_line_mesh_rid = RS::get_singleton()->mesh_create();
	}
	RS::get_singleton()->mesh_clear(debug_octant_line_mesh_rid);
	RS::get_singleton()->mesh_add_surface_from_arrays(debug_octant_line_mesh_rid, RenderingSystemEnums::PRIMITIVE_LINES, arrays);
	RS::get_singleton()->mesh_surface_set_material(debug_octant_line_mesh_rid, 0, debug_octant_line_material->get_rid());
}

Transform3D GridMap::_debug_octant_transform(const OctantKey &in_key, const Transform3D &in_map_xform) const {
	return in_map_xform * Transform3D(Basis(), Vector3(in_key.x, in_key.y, in_key.z) * octant_size * cell_size);
}

void GridMap::_debug_update_octants() {
	debug_dirty = false;

	if (!debug_show_octants) {
		_debug_clear_octants();
		return;
	}
	// The map can leave the world between the request and this deferred call.
	if (!is_inside_world()) {
		return;
	}

	_ensure_debug_line_material();
	_rebuild_debug_line_mesh();

	const RID scenario = get_world_3d()->get_scenario();
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		if (!debug_octant_instances.has(E.key)) {
			const RID created = RS::get_singleton()->instance_create();
			RS::get_singleton()->instance_set_base(created, debug_octant_line_mesh_rid);
			RS::get_singleton()->instance_set_scenario(created, scenario);
			debug_octant_instances.insert(E.key, created);
		}

		const RID instance = debug_octant_instances[E.key];
		const Transform3D xform = _debug_octant_transform(E.key, get_global_transform());
		RS::get_singleton()->instance_set_scenario(instance, scenario);
		RS::get_singleton()->instance_set_transform(instance, xform);
		RS::get_singleton()->instance_set_visible(instance, is_visible_in_stage());
	}
}

void GridMap::_debug_clear_octants() {
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		const RID *instance = debug_octant_instances.getptr(E.key);
		if (instance) {
			RS::get_singleton()->free_rid(*instance);
		}
	}
	debug_octant_instances.clear();
}

#ifndef NAVIGATION_SPATIAL_DISABLED
void GridMap::_ensure_edge_connections(Octant &r_octant) {
	if (!r_octant.navigation_debug_edge_connections_instance.is_valid()) {
		r_octant.navigation_debug_edge_connections_instance = RenderingSystem::get_singleton()->instance_create();
	}
	if (r_octant.navigation_debug_edge_connections_mesh.is_null()) {
		r_octant.navigation_debug_edge_connections_mesh.instantiate();
	}
}

void GridMap::_hide_edge_connections(const Octant &in_octant) {
	if (in_octant.navigation_debug_edge_connections_instance.is_valid()) {
		RS::get_singleton()->instance_set_visible(in_octant.navigation_debug_edge_connections_instance, false);
	}
}

// Two triangles lying flat over each connection, as wide as the edge connection margin.
Vector<Vector3> GridMap::_edge_connection_triangles(const Octant &in_octant) const {
	auto *navigation = NavigationSystem3D::get_singleton();
	const float margin = navigation->map_get_edge_connection_margin(get_world_3d()->get_navigation_map());
	const float half_margin = margin * 0.5;

	Vector<Vector3> triangles;
	for (const KeyValue<IndexKey, Octant::NavigationCell> &E : in_octant.navigation_cell_ids) {
		if (!cell_map.has(E.key) || !E.value.region.is_valid()) {
			continue;
		}
		const int connection_count = navigation->region_get_connections_count(E.value.region);
		for (int i = 0; i < connection_count; i++) {
			const Vector3 start = navigation->region_get_connection_pathway_start(E.value.region, i);
			const Vector3 end = navigation->region_get_connection_pathway_end(E.value.region, i);
			const Vector3 side = start.direction_to(end).cross(Vector3(0, 1, 0)) * half_margin;

			triangles.append_array({ end + side, start - side, start + side });
			triangles.append_array({ end - side, end + side, start + side });
		}
	}
	return triangles;
}

void GridMap::_show_edge_connections(Octant &r_octant, const Vector<Vector3> &in_triangles) {
	auto *navigation = NavigationSystem3D::get_singleton();
	const Ref<StandardMaterial3D> material = navigation->get_debug_navigation_edge_connections_material();

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = in_triangles;

	const Ref<ArrayMesh> mesh = r_octant.navigation_debug_edge_connections_mesh;
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	mesh->surface_set_material(0, material);

	const RID instance = r_octant.navigation_debug_edge_connections_instance;
	RS::get_singleton()->instance_set_base(instance, mesh->get_rid());
	RS::get_singleton()->instance_set_visible(instance, is_visible_in_stage());
	if (is_inside_stage()) {
		RS::get_singleton()->instance_set_scenario(instance, get_world_3d()->get_scenario());
	}
	if (!navigation->get_debug_navigation_enable_edge_connections()) {
		RS::get_singleton()->instance_set_visible(instance, false);
	}
}

void GridMap::_update_octant_navigation_debug_edge_connections_mesh(const OctantKey &in_key) {
	RETURN_IF(!octant_map.has(in_key));
	Octant &octant = *octant_map[in_key];

	if (!NavigationSystem3D::get_singleton()->get_debug_navigation_enabled()) {
		_hide_edge_connections(octant);
		return;
	}
	if (!is_inside_stage()) {
		return;
	}
	if (!bake_navigation) {
		_hide_edge_connections(octant);
		return;
	}

	_ensure_edge_connections(octant);
	octant.navigation_debug_edge_connections_mesh->clear_surfaces();

	const Vector<Vector3> triangles = _edge_connection_triangles(octant);
	if (!triangles.is_empty()) {
		_show_edge_connections(octant, triangles);
	}
}

void GridMap::_update_navigation_debug_edge_connections() {
	if (!bake_navigation) {
		return;
	}
	for (const KeyValue<OctantKey, Octant *> &E : octant_map) {
		_update_octant_navigation_debug_edge_connections_mesh(E.key);
	}
}

void GridMap::_navigation_map_changed(RID in_map) {
	if (bake_navigation && is_inside_stage() && in_map == get_world_3d()->get_navigation_map()) {
		_update_navigation_debug_edge_connections();
	}
}
#endif // NAVIGATION_SPATIAL_DISABLED

#else // DEBUG_ENABLED

// Release builds keep the settings but draw nothing.
void GridMap::set_debug_octant_color(const Color &in_color) {
}

void GridMap::set_debug_show_octants(bool in_enable) {
}

#endif // DEBUG_ENABLED

bool GridMap::get_debug_show_octants() const {
	return debug_show_octants;
}

Color GridMap::get_debug_octant_color() const {
	return debug_octant_color;
}
