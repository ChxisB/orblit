/**************************************************************************/
/*  grid_map_octants.cpp                                                  */

// An octant owns the server objects that draw, collide and navigate a block of cells.

#include "grid_map.h"

#include "core/config/engine.h"
#include "core/containers/a_hash_map.h"
#include "scene/stage/stage.h"
#include "systems/rendering/rendering_system.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "scene/resources/physics_material.h"
#include "scene/resources/spatial/shape_spatial.h"
#include "systems/physics_spatial/physics_system_spatial.h"
#endif // PHYSICS_SPATIAL_DISABLED

#ifndef NAVIGATION_SPATIAL_DISABLED
#include "systems/navigation_spatial/navigation_system_spatial.h"
#endif // NAVIGATION_SPATIAL_DISABLED

void GridMap::_place_instance(RID in_instance, RID in_scenario, const Transform3D &in_xform) {
	RS::get_singleton()->instance_set_scenario(in_instance, in_scenario);
	RS::get_singleton()->instance_set_transform(in_instance, in_xform);
}

void GridMap::_add_octant(const OctantKey &in_key) {
	Octant *octant = heap_new(Octant);
	octant->dirty = true;
#ifndef PHYSICS_SPATIAL_DISABLED
	_setup_body(*octant);
#endif // PHYSICS_SPATIAL_DISABLED
	octant_map[in_key] = octant;

	if (is_inside_world()) {
		_octant_enter_world(in_key);
		_octant_transform(in_key);
	}
}

#ifndef PHYSICS_SPATIAL_DISABLED
bool GridMap::_shows_collision_shapes() const {
	if (collision_visibility_mode != DEBUG_VISIBILITY_MODE_DEFAULT) {
		return collision_visibility_mode == DEBUG_VISIBILITY_MODE_FORCE_SHOW;
	}
	return !Engine::get_singleton()->is_editor_hint() && PhysicsSystem3D::get_singleton()->debug_is_enabled();
}

void GridMap::_setup_body(Octant &r_octant) const {
	r_octant.static_body = PhysicsSystem3D::get_singleton()->body_create();
	PhysicsSystem3D::get_singleton()->body_set_mode(r_octant.static_body, PS3DE::BODY_MODE_STATIC);
	PhysicsSystem3D::get_singleton()->body_attach_object_instance_id(r_octant.static_body, get_instance_id());
	_apply_collision_properties(r_octant.static_body);
	if (physics_material.is_valid()) {
		PhysicsSystem3D::get_singleton()->body_set_param(r_octant.static_body, PS3DE::BODY_PARAM_FRICTION, physics_material->computed_friction());
		PhysicsSystem3D::get_singleton()->body_set_param(r_octant.static_body, PS3DE::BODY_PARAM_BOUNCE, physics_material->computed_bounce());
	}

	if (_shows_collision_shapes()) {
		r_octant.collision_debug = RS::get_singleton()->mesh_create();
		r_octant.collision_debug_instance = RS::get_singleton()->instance_create();
		RS::get_singleton()->instance_set_base(r_octant.collision_debug_instance, r_octant.collision_debug);
	}
}

void GridMap::_add_cell_shapes(Octant &r_octant, const Transform3D &in_cell_xform, int in_item, Vector<Vector3> &r_debug_lines) const {
	const Vector<MeshLibrary::ShapeData> shapes = mesh_library->get_item_shapes(in_item);
	for (const MeshLibrary::ShapeData &shape_data : shapes) {
		if (shape_data.shape.is_null()) {
			continue;
		}
		const Transform3D xform = in_cell_xform * shape_data.local_transform;
		PhysicsSystem3D::get_singleton()->body_add_shape(r_octant.static_body, shape_data.shape->get_rid(), xform);
		if (r_octant.collision_debug.is_valid()) {
			Ref<Shape3D> shape = shape_data.shape;
			shape->add_vertices_to_array(r_debug_lines, xform);
		}
	}
}

void GridMap::_add_collision_debug_surface(RID in_mesh, const Vector<Vector3> &in_lines) {
	Stage *stage = Stage::get_singleton();

	Vector<Color> colors;
	colors.resize(in_lines.size());
	if (stage) {
		colors.fill(stage->get_debug_collisions_color());
	}

	Array arrays;
	arrays.resize(RenderingSystemEnums::ARRAY_MAX);
	arrays[RenderingSystemEnums::ARRAY_VERTEX] = in_lines;
	arrays[RenderingSystemEnums::ARRAY_COLOR] = colors;

	RS::get_singleton()->mesh_add_surface_from_arrays(in_mesh, RenderingSystemEnums::PRIMITIVE_LINES, arrays);
	if (stage) {
		RS::get_singleton()->mesh_surface_set_material(in_mesh, 0, stage->get_debug_collision_material()->get_rid());
	}
}
#endif // PHYSICS_SPATIAL_DISABLED

#ifndef NAVIGATION_SPATIAL_DISABLED
void GridMap::_free_navigation(Octant &r_octant) {
	for (KeyValue<IndexKey, Octant::NavigationCell> &E : r_octant.navigation_cell_ids) {
		if (E.value.region.is_valid()) {
			NavigationSystem3D::get_singleton()->free_rid(E.value.region);
			E.value.region = RID();
		}
		if (E.value.navigation_mesh_debug_instance.is_valid()) {
			RS::get_singleton()->free_rid(E.value.navigation_mesh_debug_instance);
			E.value.navigation_mesh_debug_instance = RID();
		}
	}
}

// A region with everything set but its map.
RID GridMap::_create_region(const Octant::NavigationCell &in_cell, const Ref<NavigationMesh> &in_navigation_mesh) const {
	const RID region = NavigationSystem3D::get_singleton()->region_create();
	NavigationSystem3D::get_singleton()->region_set_owner_id(region, get_instance_id());
	NavigationSystem3D::get_singleton()->region_set_navigation_layers(region, in_cell.navigation_layers);
	NavigationSystem3D::get_singleton()->region_set_navigation_mesh(region, in_navigation_mesh);
	NavigationSystem3D::get_singleton()->region_set_transform(region, get_global_transform() * in_cell.xform);
	return region;
}

void GridMap::_assign_region_map(RID in_region, RID in_world_map) const {
	NavigationSystem3D::get_singleton()->region_set_map(in_region, map_override.is_valid() ? map_override : in_world_map);
}

void GridMap::_add_cell_navigation(Octant &r_octant, const IndexKey &in_key, const Transform3D &in_cell_xform, int in_item) const {
	const Ref<NavigationMesh> navigation_mesh = mesh_library->get_item_navigation_mesh(in_item);
	if (navigation_mesh.is_null()) {
		return;
	}

	Octant::NavigationCell cell;
	cell.xform = in_cell_xform * mesh_library->get_item_navigation_mesh_transform(in_item);
	cell.navigation_layers = mesh_library->get_item_navigation_layers(in_item);

	if (bake_navigation) {
		cell.region = _create_region(cell, navigation_mesh);
		if (is_inside_stage()) {
			_assign_region_map(cell.region, get_world_3d()->get_navigation_map());
		}
#ifdef DEBUG_ENABLED
		Stage *stage = Stage::get_singleton();
		if (stage && stage->is_debugging_navigation_hint()) {
			const RID debug_mesh = navigation_mesh->get_debug_mesh()->get_rid();
			cell.navigation_mesh_debug_instance = RS::get_singleton()->instance_create();
			RS::get_singleton()->instance_set_base(cell.navigation_mesh_debug_instance, debug_mesh);
			if (is_inside_stage()) {
				_place_instance(cell.navigation_mesh_debug_instance, get_world_3d()->get_scenario(), get_global_transform() * cell.xform);
			}
		}
#endif // DEBUG_ENABLED
	}
	r_octant.navigation_cell_ids[in_key] = cell;
}

// Brings back the regions that leaving the world freed.
void GridMap::_restore_navigation(const OctantKey &in_key) {
	Octant &octant = *octant_map[in_key];
	const RID world_map = get_world_3d()->get_navigation_map();

	for (KeyValue<IndexKey, Octant::NavigationCell> &E : octant.navigation_cell_ids) {
		if (!cell_map.has(E.key) || E.value.region.is_valid()) {
			continue;
		}
		const Ref<NavigationMesh> navigation_mesh = mesh_library->get_item_navigation_mesh(cell_map[E.key].item);
		if (navigation_mesh.is_valid()) {
			const RID region = _create_region(E.value, navigation_mesh);
			_assign_region_map(region, world_map);
			E.value.region = region;
		}
	}

#ifdef DEBUG_ENABLED
	_ensure_edge_connections(octant);
	_update_octant_navigation_debug_edge_connections_mesh(in_key);
#endif // DEBUG_ENABLED
}
#endif // NAVIGATION_SPATIAL_DISABLED

void GridMap::_free_multimeshes(Octant &r_octant) {
	for (const Octant::MultimeshInstance &multimesh : r_octant.multimesh_instances) {
		RS::get_singleton()->free_rid(multimesh.instance);
		RS::get_singleton()->free_rid(multimesh.multimesh);
	}
	r_octant.multimesh_instances.clear();
}

// One multimesh draws every cell of the octant that holds the item.
void GridMap::_add_multimesh(Octant &r_octant, int in_item, const Vector<Octant::MultimeshInstance::Item> &in_placements) {
	Octant::MultimeshInstance drawn;

	drawn.multimesh = RS::get_singleton()->multimesh_create();
	RS::get_singleton()->multimesh_allocate_data(drawn.multimesh, in_placements.size(), RenderingSystemEnums::MULTIMESH_TRANSFORM_3D);
	RS::get_singleton()->multimesh_set_mesh(drawn.multimesh, mesh_library->get_item_mesh(in_item)->get_rid());
	for (const Octant::MultimeshInstance::Item &placement : in_placements) {
		RS::get_singleton()->multimesh_instance_set_transform(drawn.multimesh, placement.index, placement.transform);
	}
#ifdef TOOLS_ENABLED
	drawn.items = in_placements;
#endif

	drawn.instance = RS::get_singleton()->instance_create();
	RS::get_singleton()->instance_set_base(drawn.instance, drawn.multimesh);
	if (is_inside_stage()) {
		_place_instance(drawn.instance, get_world_3d()->get_scenario(), get_global_transform());
	}

	const RenderingSystemEnums::ShadowCastingSetting shadows = (RenderingSystemEnums::ShadowCastingSetting)mesh_library->get_item_mesh_cast_shadow(in_item);
	RS::get_singleton()->instance_geometry_set_cast_shadows_setting(drawn.instance, shadows);

	r_octant.multimesh_instances.push_back(drawn);
}

// Fills an emptied octant again from its cells.
void GridMap::_rebuild_octant(const OctantKey &in_key) {
	Octant &octant = *octant_map[in_key];
	AHashMap<int, Vector<Octant::MultimeshInstance::Item>> placements;
#ifndef PHYSICS_SPATIAL_DISABLED
	Vector<Vector3> debug_lines;
#endif // PHYSICS_SPATIAL_DISABLED

	for (const IndexKey &key : octant.cells) {
		CONTINUE_IF(!cell_map.has(key));
		const Cell &cell = cell_map[key];
		if (mesh_library.is_null() || !mesh_library->has_item(cell.item)) {
			continue;
		}

		const Transform3D xform = _cell_transform(key, cell);
		// Baked meshes draw the cells themselves.
		if (baked_meshes.is_empty() && mesh_library->get_item_mesh(cell.item).is_valid()) {
			Vector<Octant::MultimeshInstance::Item> &of_item = placements[cell.item];
			Octant::MultimeshInstance::Item placement;
			placement.index = of_item.size();
			placement.transform = xform * mesh_library->get_item_mesh_transform(cell.item);
			placement.key = key;
			of_item.push_back(placement);
		}
#ifndef PHYSICS_SPATIAL_DISABLED
		_add_cell_shapes(octant, xform, cell.item, debug_lines);
#endif // PHYSICS_SPATIAL_DISABLED
#ifndef NAVIGATION_SPATIAL_DISABLED
		_add_cell_navigation(octant, key, xform, cell.item);
#endif // NAVIGATION_SPATIAL_DISABLED
	}

#if defined(DEBUG_ENABLED) && !defined(NAVIGATION_SPATIAL_DISABLED)
	if (bake_navigation) {
		_update_octant_navigation_debug_edge_connections_mesh(in_key);
	}
#endif // defined(DEBUG_ENABLED) && !defined(NAVIGATION_SPATIAL_DISABLED)

	for (const KeyValue<int, Vector<Octant::MultimeshInstance::Item>> &E : placements) {
		_add_multimesh(octant, E.key, E.value);
	}

#ifndef PHYSICS_SPATIAL_DISABLED
	if (!debug_lines.is_empty()) {
		_add_collision_debug_surface(octant.collision_debug, debug_lines);
	}
#endif // PHYSICS_SPATIAL_DISABLED
}

// Returns true when the octant has no cells left and the caller must delete it.
bool GridMap::_octant_update(const OctantKey &in_key) {
	RETURN_VALUE_IF(!octant_map.has(in_key), false);
	Octant &octant = *octant_map[in_key];
	if (!octant.dirty) {
		return false;
	}

#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3D::get_singleton()->body_clear_shapes(octant.static_body);
	if (octant.collision_debug.is_valid()) {
		RS::get_singleton()->mesh_clear(octant.collision_debug);
	}
#endif // PHYSICS_SPATIAL_DISABLED
#ifndef NAVIGATION_SPATIAL_DISABLED
	_free_navigation(octant);
	octant.navigation_cell_ids.clear();
#endif // NAVIGATION_SPATIAL_DISABLED
	_free_multimeshes(octant);

	if (octant.cells.is_empty()) {
		_octant_clean_up(in_key);
		return true;
	}

	_rebuild_octant(in_key);
	octant.dirty = false;
	return false;
}

void GridMap::_octant_enter_world(const OctantKey &in_key) {
	RETURN_IF(!octant_map.has(in_key));
	Octant &octant = *octant_map[in_key];
	const RID scenario = get_world_3d()->get_scenario();

#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3D::get_singleton()->body_set_state(octant.static_body, PS3DE::BODY_STATE_TRANSFORM, get_global_transform());
	PhysicsSystem3D::get_singleton()->body_set_space(octant.static_body, get_world_3d()->get_space());
	if (octant.collision_debug_instance.is_valid()) {
		_place_instance(octant.collision_debug_instance, scenario, get_global_transform());
	}
#endif // PHYSICS_SPATIAL_DISABLED

	for (const Octant::MultimeshInstance &multimesh : octant.multimesh_instances) {
		_place_instance(multimesh.instance, scenario, get_global_transform());
	}

#ifndef NAVIGATION_SPATIAL_DISABLED
	if (bake_navigation && mesh_library.is_valid()) {
		_restore_navigation(in_key);
	}
#endif // NAVIGATION_SPATIAL_DISABLED
}

#ifdef DEBUG_ENABLED
void GridMap::_free_edge_connections(Octant &r_octant) {
	if (r_octant.navigation_debug_edge_connections_instance.is_valid()) {
		RenderingSystem::get_singleton()->free_rid(r_octant.navigation_debug_edge_connections_instance);
		r_octant.navigation_debug_edge_connections_instance = RID();
	}
	if (r_octant.navigation_debug_edge_connections_mesh.is_valid()) {
		r_octant.navigation_debug_edge_connections_mesh.unref();
	}
}
#endif // DEBUG_ENABLED

void GridMap::_octant_exit_world(const OctantKey &in_key) {
	// The servers may already be gone during shutdown.
	RETURN_IF_NULL(RenderingSystem::get_singleton());
#ifndef PHYSICS_SPATIAL_DISABLED
	RETURN_IF_NULL(PhysicsSystem3D::get_singleton());
#endif // PHYSICS_SPATIAL_DISABLED
#ifndef NAVIGATION_SPATIAL_DISABLED
	RETURN_IF_NULL(NavigationSystem3D::get_singleton());
#endif // NAVIGATION_SPATIAL_DISABLED

	RETURN_IF(!octant_map.has(in_key));
	Octant &octant = *octant_map[in_key];

#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3D::get_singleton()->body_set_state(octant.static_body, PS3DE::BODY_STATE_TRANSFORM, get_global_transform());
	PhysicsSystem3D::get_singleton()->body_set_space(octant.static_body, RID());
	if (octant.collision_debug_instance.is_valid()) {
		RS::get_singleton()->instance_set_scenario(octant.collision_debug_instance, RID());
	}
#endif // PHYSICS_SPATIAL_DISABLED

	for (const Octant::MultimeshInstance &multimesh : octant.multimesh_instances) {
		RS::get_singleton()->instance_set_scenario(multimesh.instance, RID());
	}

#ifndef NAVIGATION_SPATIAL_DISABLED
	_free_navigation(octant);
#endif // NAVIGATION_SPATIAL_DISABLED
#ifdef DEBUG_ENABLED
	if (bake_navigation) {
		_free_edge_connections(octant);
	}
	_debug_clear_octants();
#endif // DEBUG_ENABLED
}

void GridMap::_octant_clean_up(const OctantKey &in_key) {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
#ifndef PHYSICS_SPATIAL_DISABLED
	RETURN_IF_NULL(PhysicsSystem3D::get_singleton());
#endif // PHYSICS_SPATIAL_DISABLED
#ifndef NAVIGATION_SPATIAL_DISABLED
	RETURN_IF_NULL(NavigationSystem3D::get_singleton());
#endif // NAVIGATION_SPATIAL_DISABLED

	RETURN_IF(!octant_map.has(in_key));
	Octant &octant = *octant_map[in_key];

#ifdef DEBUG_ENABLED
	if (const RID *instance = debug_octant_instances.getptr(in_key)) {
		RS::get_singleton()->free_rid(*instance);
		debug_octant_instances.erase(in_key);
	}
#endif // DEBUG_ENABLED

#ifndef PHYSICS_SPATIAL_DISABLED
	if (octant.collision_debug.is_valid()) {
		RS::get_singleton()->free_rid(octant.collision_debug);
	}
	if (octant.collision_debug_instance.is_valid()) {
		RS::get_singleton()->free_rid(octant.collision_debug_instance);
	}
	PhysicsSystem3D::get_singleton()->free_rid(octant.static_body);
#endif // PHYSICS_SPATIAL_DISABLED
#ifndef NAVIGATION_SPATIAL_DISABLED
	_free_navigation(octant);
	octant.navigation_cell_ids.clear();
#endif // NAVIGATION_SPATIAL_DISABLED
#ifdef DEBUG_ENABLED
	if (bake_navigation) {
		_free_edge_connections(octant);
	}
	_debug_clear_octants();
#endif // DEBUG_ENABLED
	_free_multimeshes(octant);
}

void GridMap::_octant_transform(const OctantKey &in_key) {
	RETURN_IF(!octant_map.has(in_key));
	Octant &octant = *octant_map[in_key];

#ifndef PHYSICS_SPATIAL_DISABLED
	PhysicsSystem3D::get_singleton()->body_set_state(octant.static_body, PS3DE::BODY_STATE_TRANSFORM, get_global_transform());
	if (octant.collision_debug_instance.is_valid()) {
		RS::get_singleton()->instance_set_transform(octant.collision_debug_instance, get_global_transform());
	}
#endif // PHYSICS_SPATIAL_DISABLED

#ifndef NAVIGATION_SPATIAL_DISABLED
	if (bake_navigation) {
		for (const KeyValue<IndexKey, Octant::NavigationCell> &E : octant.navigation_cell_ids) {
			if (E.value.region.is_valid()) {
				NavigationSystem3D::get_singleton()->region_set_transform(E.value.region, get_global_transform() * E.value.xform);
			}
			if (E.value.navigation_mesh_debug_instance.is_valid()) {
				RS::get_singleton()->instance_set_transform(E.value.navigation_mesh_debug_instance, get_global_transform() * E.value.xform);
			}
		}
	}
#endif // NAVIGATION_SPATIAL_DISABLED

	for (const Octant::MultimeshInstance &multimesh : octant.multimesh_instances) {
		RS::get_singleton()->instance_set_transform(multimesh.instance, get_global_transform());
	}
}
