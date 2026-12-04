/**************************************************************************/
/*  test_grid_map.h                                                       */

#pragma once

#include "../grid_map.h"

#include "core/object/message_queue.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"
#include "tests/test_macros.h"

namespace TestGridMap {

TEST_CASE("[Stage][GridMap][MeshLibrary] Octant querying") {
	Ref<MeshLibrary> mesh_library;
	mesh_library.instantiate();

	int item1 = 0;
	int item2 = 1;

	{
		Vector<int> item_list = mesh_library->get_item_list();
		CHECK(item_list.size() == 0);
	}

	mesh_library->create_item(item1);
	mesh_library->create_item(item2);

	int last_unused_item_id = mesh_library->get_last_unused_item_id();
	CHECK(last_unused_item_id == 2);

	mesh_library->set_item_name(item1, "Item1");
	mesh_library->set_item_name(item2, "Item2");

	Ref<BoxMesh> box_mesh;
	box_mesh.instantiate();
	box_mesh->set_size(Vector3(1.0, 1.0, 1.0));

	mesh_library->set_item_mesh(item1, box_mesh);
	mesh_library->set_item_mesh(item2, box_mesh);

	{
		Vector<int> item_list = mesh_library->get_item_list();
		CHECK(item_list.size() == 2);
		CHECK(item_list[0] == item1);
		CHECK(item_list[1] == item2);
	}

	GridMap *grid_map = heap_new(GridMap);
	grid_map->set_mesh_library(mesh_library);

	Stage::get_singleton()->get_root()->add_child(grid_map);

	grid_map->set_octant_size(8);
	grid_map->set_cell_size(Vector3(1.0, 1.0, 1.0));

	grid_map->set_cell_item(Vector3i(0, 0, 0), -1);

	CHECK(grid_map->get_used_cells().size() == 0);
	CHECK(grid_map->get_used_octants().size() == 0);

	grid_map->set_cell_item(Vector3i(0, 0, 0), item1);
	grid_map->set_cell_item(Vector3i(7, 7, 7), item2);

	CHECK(grid_map->get_used_cells().size() == 2);
	CHECK(grid_map->get_used_octants().size() == 1);
	CHECK(grid_map->get_used_octants()[0] == Vector3i(0, 0, 0));

	grid_map->set_cell_item(Vector3i(8, 8, 8), item2);

	CHECK(grid_map->get_used_cells().size() == 3);
	CHECK(grid_map->get_used_octants().size() == 2);
	CHECK(grid_map->get_used_octants()[0] == Vector3i(0, 0, 0));
	CHECK(grid_map->get_used_octants()[1] == Vector3i(1, 1, 1));

	AABB bounds;
	bounds.position = Vector3(0.0, 0.0, 0.0);
	bounds.size = Vector3(8.0, 8.0, 8.0);

	CHECK(grid_map->get_octants_in_bounds(bounds).size() == 1);
	CHECK(grid_map->get_used_octants_in_bounds(bounds).size() == 1);
	CHECK(grid_map->get_octants_in_bounds(bounds)[0] == Vector3i(0, 0, 0));

	// Edge margin is -CMP_EPSILON.
	bounds.size = Vector3(8.001, 8.001, 8.001);
	CHECK(grid_map->get_octants_in_bounds(bounds).size() == 8);
	CHECK(grid_map->get_used_octants_in_bounds(bounds).size() == 2);

	Stage::get_singleton()->get_root()->remove_child(grid_map);

	heap_delete(grid_map);
}

TEST_CASE("[Stage][GridMap] Octant queries take octant coordinates and rotations are checked") {
	GridMap *grid_map = heap_new(GridMap);
	grid_map->set_octant_size(8);
	grid_map->set_cell_item(Vector3i(9, 9, 9), 0);
	CHECK(grid_map->get_used_cells_in_octant(Vector3i(1, 1, 1)).size() == 1);
	CHECK(grid_map->get_used_cells_in_octant_by_item(Vector3i(1, 1, 1), 0).size() == 1);

	MUTE_ERROR_PRINTING;
	grid_map->set_cell_item(Vector3i(0, 0, 0), 0, 24);
	UNMUTE_ERROR_PRINTING;
	CHECK(grid_map->get_cell_item(Vector3i(0, 0, 0)) == GridMap::INVALID_CELL_ITEM);
	heap_delete(grid_map);
}

TEST_CASE("[Stage][GridMap] Cells survive a data round trip and leaving the stage") {
	Ref<MeshLibrary> mesh_library;
	mesh_library.instantiate();
	mesh_library->create_item(0);
	Ref<NavigationMesh> navigation_mesh;
	navigation_mesh.instantiate();
	navigation_mesh->set_vertices({ Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 0, 1) });
	navigation_mesh->add_polygon({ 0, 1, 2 });
	mesh_library->set_item_navigation_mesh(0, navigation_mesh);

	NavigationSystem3D *navigation = NavigationSystem3D::get_singleton();
	const RID map = navigation->map_create();
	navigation->map_set_active(map, true);
	Window *root = Stage::get_singleton()->get_root();
	GridMap *grid_map = heap_new(GridMap);
	grid_map->set_mesh_library(mesh_library);
	grid_map->set_bake_navigation(true);
	grid_map->set_navigation_map(map);
	grid_map->set_octant_size(4);
	root->add_child(grid_map);

	grid_map->set_cell_item(Vector3i(-1, 0, 0), 0, 5);
	grid_map->set_cell_item(Vector3i(0, 0, 0), 0);
	CHECK(grid_map->get_used_octants().size() == 2);
	CHECK(grid_map->get_octant_coords_from_cell_coords(Vector3i(-4, -5, 4)) == Vector3i(-1, -2, 1));

	const Variant data = grid_map->get("data");
	grid_map->clear();
	CHECK(grid_map->get_used_cells().size() == 0);
	grid_map->set("data", data);
	CHECK(grid_map->get_used_cells().size() == 2);
	CHECK(grid_map->get_cell_item_orientation(Vector3i(-1, 0, 0)) == 5);

	MessageQueue::get_singleton()->flush();
	navigation->physics_process(0.0);
	CHECK(navigation->map_get_regions(map).size() == 2);

	root->remove_child(grid_map);
	navigation->physics_process(0.0);
	CHECK(navigation->map_get_regions(map).size() == 0);
	root->add_child(grid_map);
	navigation->physics_process(0.0);
	CHECK(navigation->map_get_regions(map).size() == 2);

	// A debug redraw still queued when the map leaves the stage does nothing.
	grid_map->set_debug_show_octants(true);
	root->remove_child(grid_map);
	MessageQueue::get_singleton()->flush();

	heap_delete(grid_map);
	navigation->free_rid(map);
	navigation->physics_process(0.0);
}

} // namespace TestGridMap
