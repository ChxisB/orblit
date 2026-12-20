/**************************************************************************/
/*  nav_mesh_generator_spatial.cpp                                             */

#include "nav_mesh_generator_spatial.h"

#include "core/config/project_settings.h"
#include "core/os/thread.h"
#include "scene/resources/navigation_mesh.h"
#include "scene/resources/spatial/navigation_mesh_source_geometry_data_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/stage/stage.h"

#include <Recast.h>

NavMeshGenerator3D *NavMeshGenerator3D::singleton = nullptr;
Mutex NavMeshGenerator3D::baking_navmesh_mutex;
Mutex NavMeshGenerator3D::generator_task_mutex;
RWLock NavMeshGenerator3D::generator_parsers_rwlock;
bool NavMeshGenerator3D::use_threads = true;
bool NavMeshGenerator3D::baking_use_multiple_threads = true;
bool NavMeshGenerator3D::baking_use_high_priority_threads = true;
HashMap<Ref<NavigationMesh>, NavMeshGenerator3D::NavMeshGeneratorTask3D *> NavMeshGenerator3D::baking_navmeshes;
HashMap<WorkerThreadPool::TaskID, NavMeshGenerator3D::NavMeshGeneratorTask3D *> NavMeshGenerator3D::generator_tasks;
LocalVector<NavMeshGeometryParser3D *> NavMeshGenerator3D::generator_parsers;

static const char *_navmesh_bake_state_msgs[(size_t)NavMeshGenerator3D::NavMeshBakeState::BAKE_STATE_MAX] = {
	"",
	"Setting up configuration...",
	"Calculating grid size...",
	"Creating heightfield...",
	"Marking walkable triangles...",
	"Constructing compact heightfield...", // step 5
	"Eroding walkable area...",
	"Sample partitioning...",
	"Creating contours...",
	"Creating polymesh...",
	"Converting to native navigation mesh...", // step 10
	"Baking cleanup...",
	"Baking finished.",
};

NavMeshGenerator3D *NavMeshGenerator3D::get_singleton() {
	return singleton;
}

NavMeshGenerator3D::NavMeshGenerator3D() {
	RETURN_IF(singleton != nullptr);
	singleton = this;

	baking_use_multiple_threads = GET_PROJECT_SETTING("navigation/baking/thread_model/baking_use_multiple_threads");
	baking_use_high_priority_threads = GET_PROJECT_SETTING("navigation/baking/thread_model/baking_use_high_priority_threads");

	// Using threads might cause problems on certain exports or with the Editor on certain devices.
	// This is the main switch to turn threaded navmesh baking off should the need arise.
	use_threads = baking_use_multiple_threads;
}

NavMeshGenerator3D::~NavMeshGenerator3D() {
	cleanup();
}

void NavMeshGenerator3D::sync() {
	if (generator_tasks.is_empty()) {
		return;
	}

	MutexLock baking_navmesh_lock(baking_navmesh_mutex);
	{
		MutexLock generator_task_lock(generator_task_mutex);

		LocalVector<WorkerThreadPool::TaskID> finished_task_ids;

		for (KeyValue<WorkerThreadPool::TaskID, NavMeshGeneratorTask3D *> &E : generator_tasks) {
			if (WorkerThreadPool::get_singleton()->is_task_completed(E.key)) {
				WorkerThreadPool::get_singleton()->wait_for_task_completion(E.key);
				finished_task_ids.push_back(E.key);

				NavMeshGeneratorTask3D *generator_task = E.value;
				ASSERT_IN_DEV_BUILD(generator_task->status == NavMeshGeneratorTask3D::TaskStatus::BAKING_FINISHED);

				baking_navmeshes.erase(generator_task->navigation_mesh);
				if (generator_task->callback.is_valid()) {
					generator_emit_callback(generator_task->callback);
				}
				generator_task->navigation_mesh->emit_changed();
				heap_delete(generator_task);
			}
		}

		for (WorkerThreadPool::TaskID finished_task_id : finished_task_ids) {
			generator_tasks.erase(finished_task_id);
		}
	}
}

void NavMeshGenerator3D::cleanup() {
	MutexLock baking_navmesh_lock(baking_navmesh_mutex);
	{
		MutexLock generator_task_lock(generator_task_mutex);

		baking_navmeshes.clear();

		for (KeyValue<WorkerThreadPool::TaskID, NavMeshGeneratorTask3D *> &E : generator_tasks) {
			WorkerThreadPool::get_singleton()->wait_for_task_completion(E.key);
			NavMeshGeneratorTask3D *generator_task = E.value;
			heap_delete(generator_task);
		}
		generator_tasks.clear();

		generator_parsers_rwlock.write_lock();
		generator_parsers.clear();
		generator_parsers_rwlock.write_unlock();
	}
}

void NavMeshGenerator3D::finish() {
	cleanup();
}

void NavMeshGenerator3D::parse_source_geometry_data(Ref<NavigationMesh> in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, Entity *in_root_node, const Callable &in_callback) {
	RETURN_IF(!Thread::is_main_thread());
	RETURN_IF(in_navigation_mesh.is_null());
	RETURN_IF_NULL(in_root_node);
	RETURN_IF(!in_root_node->is_inside_stage());
	RETURN_IF(in_source_geometry_data.is_null());

	generator_parse_source_geometry_data(in_navigation_mesh, in_source_geometry_data, in_root_node);

	if (in_callback.is_valid()) {
		generator_emit_callback(in_callback);
	}
}

void NavMeshGenerator3D::bake_from_source_geometry_data(Ref<NavigationMesh> in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, const Callable &in_callback) {
	RETURN_IF(in_navigation_mesh.is_null());
	RETURN_IF(in_source_geometry_data.is_null());

	if (!in_source_geometry_data->has_data()) {
		in_navigation_mesh->clear();
		if (in_callback.is_valid()) {
			generator_emit_callback(in_callback);
		}
		in_navigation_mesh->emit_changed();
		return;
	}

	if (is_baking(in_navigation_mesh)) {
		RETURN_AFTER_ERROR_MSG("NavigationMesh is already baking. Wait for current bake to finish.");
	}
	baking_navmesh_mutex.lock();
	NavMeshGeneratorTask3D generator_task;
	baking_navmeshes.insert(in_navigation_mesh, &generator_task);
	baking_navmesh_mutex.unlock();

	generator_task.navigation_mesh = in_navigation_mesh;
	generator_task.source_geometry_data = in_source_geometry_data;
	generator_task.status = NavMeshGeneratorTask3D::TaskStatus::BAKING_STARTED;

	generator_bake_from_source_geometry_data(&generator_task);

	baking_navmesh_mutex.lock();
	baking_navmeshes.erase(in_navigation_mesh);
	baking_navmesh_mutex.unlock();

	if (in_callback.is_valid()) {
		generator_emit_callback(in_callback);
	}

	in_navigation_mesh->emit_changed();
}

void NavMeshGenerator3D::bake_from_source_geometry_data_async(Ref<NavigationMesh> in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, const Callable &in_callback) {
	RETURN_IF(in_navigation_mesh.is_null());
	RETURN_IF(in_source_geometry_data.is_null());

	if (!in_source_geometry_data->has_data()) {
		in_navigation_mesh->clear();
		if (in_callback.is_valid()) {
			generator_emit_callback(in_callback);
		}
		in_navigation_mesh->emit_changed();
		return;
	}

	if (!use_threads) {
		bake_from_source_geometry_data(in_navigation_mesh, in_source_geometry_data, in_callback);
		return;
	}

	if (is_baking(in_navigation_mesh)) {
		RETURN_AFTER_ERROR_MSG("NavigationMesh is already baking. Wait for current bake to finish.");
		return;
	}
	baking_navmesh_mutex.lock();
	NavMeshGeneratorTask3D *generator_task = heap_new(NavMeshGeneratorTask3D);
	baking_navmeshes.insert(in_navigation_mesh, generator_task);
	baking_navmesh_mutex.unlock();

	generator_task->navigation_mesh = in_navigation_mesh;
	generator_task->source_geometry_data = in_source_geometry_data;
	generator_task->callback = in_callback;
	generator_task->status = NavMeshGeneratorTask3D::TaskStatus::BAKING_STARTED;
	generator_task->thread_task_id = WorkerThreadPool::get_singleton()->add_native_task(&NavMeshGenerator3D::generator_thread_bake, generator_task, NavMeshGenerator3D::baking_use_high_priority_threads, CACHED_NAME("NavMeshGeneratorBake3D"));
	MutexLock generator_task_lock(generator_task_mutex);
	generator_tasks.insert(generator_task->thread_task_id, generator_task);
}

bool NavMeshGenerator3D::is_baking(Ref<NavigationMesh> in_navigation_mesh) {
	MutexLock baking_navmesh_lock(baking_navmesh_mutex);
	return baking_navmeshes.has(in_navigation_mesh);
}

String NavMeshGenerator3D::get_baking_state_msg(Ref<NavigationMesh> in_navigation_mesh) {
	String bake_state_msg;
	MutexLock baking_navmesh_lock(baking_navmesh_mutex);
	if (baking_navmeshes.has(in_navigation_mesh)) {
		bake_state_msg = _navmesh_bake_state_msgs[baking_navmeshes[in_navigation_mesh]->bake_state];
	} else {
		bake_state_msg = _navmesh_bake_state_msgs[NavMeshBakeState::BAKE_STATE_NONE];
	}
	return bake_state_msg;
}

void NavMeshGenerator3D::generator_thread_bake(void *in_arg) {
	NavMeshGeneratorTask3D *generator_task = static_cast<NavMeshGeneratorTask3D *>(in_arg);

	generator_bake_from_source_geometry_data(generator_task);

	generator_task->status = NavMeshGeneratorTask3D::TaskStatus::BAKING_FINISHED;
}

void NavMeshGenerator3D::generator_parse_geometry_node(const Ref<NavigationMesh> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, Entity *in_node_arg, bool in_recurse_children) {
	generator_parsers_rwlock.read_lock();
	for (const NavMeshGeometryParser3D *parser : generator_parsers) {
		if (!parser->callback.is_valid()) {
			continue;
		}
		parser->callback.call(in_navigation_mesh, in_source_geometry_data, in_node_arg);
	}
	generator_parsers_rwlock.read_unlock();

	if (in_recurse_children) {
		// Internal children are the parent's own drawing. A parent that wants a
		// bake to read them has a parser of its own.
		for (int i = 0; i < in_node_arg->get_child_count(false); i++) {
			generator_parse_geometry_node(in_navigation_mesh, in_source_geometry_data, in_node_arg->get_child(i, false), in_recurse_children);
		}
	}
}

void NavMeshGenerator3D::set_generator_parsers(const LocalVector<NavMeshGeometryParser3D *> &in_parsers) {
	RWLockWrite write_lock(generator_parsers_rwlock);
	generator_parsers = in_parsers;
}

void NavMeshGenerator3D::generator_parse_source_geometry_data(const Ref<NavigationMesh> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, Entity *in_root_node) {
	Vector<Entity *> parse_nodes;

	if (in_navigation_mesh->get_source_geometry_mode() == NavigationMesh::SOURCE_GEOMETRY_ROOT_NODE_CHILDREN) {
		parse_nodes.push_back(in_root_node);
	} else {
		parse_nodes = in_root_node->get_stage()->get_entities_in_group(in_navigation_mesh->get_source_group_name());
	}

	Transform3D root_node_transform = Transform3D();
	if (Object::cast_to<Entity3D>(in_root_node)) {
		root_node_transform = Object::cast_to<Entity3D>(in_root_node)->get_global_transform().affine_inverse();
	}

	in_source_geometry_data->clear();
	in_source_geometry_data->root_node_transform = root_node_transform;

	bool recurse_children = in_navigation_mesh->get_source_geometry_mode() != NavigationMesh::SOURCE_GEOMETRY_GROUPS_EXPLICIT;

	for (Entity *parse_node : parse_nodes) {
		generator_parse_geometry_node(in_navigation_mesh, in_source_geometry_data, parse_node, recurse_children);
	}
}

void NavMeshGenerator3D::generator_bake_from_source_geometry_data(NavMeshGeneratorTask3D *in_generator_task) {
	Ref<NavigationMesh> in_navigation_mesh = in_generator_task->navigation_mesh;
	const Ref<NavigationMeshSourceGeometryData3D> &in_source_geometry_data = in_generator_task->source_geometry_data;

	if (in_navigation_mesh.is_null() || in_source_geometry_data.is_null()) {
		return;
	}

	Vector<float> source_geometry_vertices;
	Vector<int> source_geometry_indices;
	Vector<NavigationMeshSourceGeometryData3D::ProjectedObstruction> projected_obstructions;

	in_source_geometry_data->get_data(
			source_geometry_vertices,
			source_geometry_indices,
			projected_obstructions);

	if (source_geometry_vertices.size() < 3 || source_geometry_indices.size() < 3) {
		return;
	}

	rcHeightfield *hf = nullptr;
	rcCompactHeightfield *chf = nullptr;
	rcContourSet *cset = nullptr;
	rcPolyMesh *poly_mesh = nullptr;
	rcPolyMeshDetail *detail_mesh = nullptr;
	rcContext ctx;

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_CONFIGURATION; // step #1

	const float *verts = source_geometry_vertices.ptr();
	const int nverts = source_geometry_vertices.size() / 3;
	const int *tris = source_geometry_indices.ptr();
	const int ntris = source_geometry_indices.size() / 3;

	float bmin[3], bmax[3];
	rcCalcBounds(verts, nverts, bmin, bmax);

	rcConfig cfg;
	memset(&cfg, 0, sizeof(cfg));

	cfg.cs = in_navigation_mesh->get_cell_size();
	cfg.ch = in_navigation_mesh->get_cell_height();
	if (in_navigation_mesh->get_border_size() > 0.0) {
		cfg.borderSize = (int)Math::ceil(in_navigation_mesh->get_border_size() / cfg.cs);
	}
	cfg.walkableSlopeAngle = in_navigation_mesh->get_agent_max_slope();
	cfg.walkableHeight = (int)Math::ceil(in_navigation_mesh->get_agent_height() / cfg.ch);
	cfg.walkableClimb = (int)Math::floor(in_navigation_mesh->get_agent_max_climb() / cfg.ch);
	cfg.walkableRadius = (int)Math::ceil(in_navigation_mesh->get_agent_radius() / cfg.cs);
	cfg.maxEdgeLen = (int)(in_navigation_mesh->get_edge_max_length() / in_navigation_mesh->get_cell_size());
	cfg.maxSimplificationError = in_navigation_mesh->get_edge_max_error();
	cfg.minRegionArea = (int)(in_navigation_mesh->get_region_min_size() * in_navigation_mesh->get_region_min_size());
	cfg.mergeRegionArea = (int)(in_navigation_mesh->get_region_merge_size() * in_navigation_mesh->get_region_merge_size());
	cfg.maxVertsPerPoly = (int)in_navigation_mesh->get_vertices_per_polygon();
	cfg.detailSampleDist = MAX(in_navigation_mesh->get_cell_size() * in_navigation_mesh->get_detail_sample_distance(), 0.1f);
	cfg.detailSampleMaxError = in_navigation_mesh->get_cell_height() * in_navigation_mesh->get_detail_sample_max_error();

	if (in_navigation_mesh->get_border_size() > 0.0 && !Math::is_zero_approx(Math::fmod(in_navigation_mesh->get_border_size(), in_navigation_mesh->get_cell_size()))) {
		PRINT_WARNING("Property border_size is ceiled to cell_size voxel units and loses precision.");
	}
	if (!Math::is_equal_approx((float)cfg.walkableHeight * cfg.ch, in_navigation_mesh->get_agent_height())) {
		PRINT_WARNING("Property agent_height is ceiled to cell_height voxel units and loses precision.");
	}
	if (!Math::is_equal_approx((float)cfg.walkableClimb * cfg.ch, in_navigation_mesh->get_agent_max_climb())) {
		PRINT_WARNING("Property agent_max_climb is floored to cell_height voxel units and loses precision.");
	}
	if (!Math::is_equal_approx((float)cfg.walkableRadius * cfg.cs, in_navigation_mesh->get_agent_radius())) {
		PRINT_WARNING("Property agent_radius is ceiled to cell_size voxel units and loses precision.");
	}
	if (!Math::is_equal_approx((float)cfg.maxEdgeLen * cfg.cs, in_navigation_mesh->get_edge_max_length())) {
		PRINT_WARNING("Property edge_max_length is rounded to cell_size voxel units and loses precision.");
	}
	if (!Math::is_equal_approx((float)cfg.minRegionArea, in_navigation_mesh->get_region_min_size() * in_navigation_mesh->get_region_min_size())) {
		PRINT_WARNING("Property region_min_size is converted to int and loses precision.");
	}
	if (!Math::is_equal_approx((float)cfg.mergeRegionArea, in_navigation_mesh->get_region_merge_size() * in_navigation_mesh->get_region_merge_size())) {
		PRINT_WARNING("Property region_merge_size is converted to int and loses precision.");
	}
	if (!Math::is_equal_approx((float)cfg.maxVertsPerPoly, in_navigation_mesh->get_vertices_per_polygon())) {
		PRINT_WARNING("Property vertices_per_polygon is converted to int and loses precision.");
	}
	if (in_navigation_mesh->get_cell_size() * in_navigation_mesh->get_detail_sample_distance() < 0.1f) {
		PRINT_WARNING("Property detail_sample_distance is clamped to 0.1 world units as the resulting value from multiplying with cell_size is too low.");
	}

	cfg.bmin[0] = bmin[0];
	cfg.bmin[1] = bmin[1];
	cfg.bmin[2] = bmin[2];
	cfg.bmax[0] = bmax[0];
	cfg.bmax[1] = bmax[1];
	cfg.bmax[2] = bmax[2];

	AABB baking_aabb = in_navigation_mesh->get_filter_baking_aabb();
	if (baking_aabb.has_volume()) {
		Vector3 baking_aabb_offset = in_navigation_mesh->get_filter_baking_aabb_offset();
		cfg.bmin[0] = baking_aabb.position[0] + baking_aabb_offset.x;
		cfg.bmin[1] = baking_aabb.position[1] + baking_aabb_offset.y;
		cfg.bmin[2] = baking_aabb.position[2] + baking_aabb_offset.z;
		cfg.bmax[0] = cfg.bmin[0] + baking_aabb.size[0];
		cfg.bmax[1] = cfg.bmin[1] + baking_aabb.size[1];
		cfg.bmax[2] = cfg.bmin[2] + baking_aabb.size[2];
	}

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_CALC_GRID_SIZE; // step #2
	rcCalcGridSize(cfg.bmin, cfg.bmax, cfg.cs, &cfg.width, &cfg.height);

	// ~30000000 seems to be around sweetspot where Editor baking breaks
	if ((cfg.width * cfg.height) > 30000000 && GET_PROJECT_SETTING("navigation/baking/use_crash_prevention_checks")) {
		RETURN_AFTER_ERROR_MSG("Baking interrupted."
							   "\nNavigationMesh baking process would likely crash the engine."
							   "\nSource geometry is suspiciously big for the current Cell Size and Cell Height in the NavMesh Resource bake settings."
							   "\nIf baking does not crash the engine or fail, the resulting NavigationMesh will create serious pathfinding performance issues."
							   "\nIt is advised to increase Cell Size and/or Cell Height in the NavMesh Resource bake settings or reduce the size / scale of the source geometry."
							   "\nIf you would like to try baking anyway, disable the 'navigation/baking/use_crash_prevention_checks' project setting.");
		return;
	}

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_CREATE_HEIGHTFIELD; // step #3
	hf = rcAllocHeightfield();

	RETURN_IF_NULL(hf);
	RETURN_IF(!rcCreateHeightfield(&ctx, *hf, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch));

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_MARK_WALKABLE_TRIANGLES; // step #4
	{
		Vector<unsigned char> tri_areas;
		tri_areas.resize(ntris);

		RETURN_IF(tri_areas.is_empty());

		memset(tri_areas.ptrw(), 0, ntris * sizeof(unsigned char));
		rcMarkWalkableTriangles(&ctx, cfg.walkableSlopeAngle, verts, nverts, tris, ntris, tri_areas.ptrw());

		RETURN_IF(!rcRasterizeTriangles(&ctx, verts, nverts, tris, tri_areas.ptr(), ntris, *hf, cfg.walkableClimb));
	}

	if (in_navigation_mesh->get_filter_low_hanging_obstacles()) {
		rcFilterLowHangingWalkableObstacles(&ctx, cfg.walkableClimb, *hf);
	}
	if (in_navigation_mesh->get_filter_ledge_spans()) {
		rcFilterLedgeSpans(&ctx, cfg.walkableHeight, cfg.walkableClimb, *hf);
	}
	if (in_navigation_mesh->get_filter_walkable_low_height_spans()) {
		rcFilterWalkableLowHeightSpans(&ctx, cfg.walkableHeight, *hf);
	}

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_CONSTRUCT_COMPACT_HEIGHTFIELD; // step #5

	chf = rcAllocCompactHeightfield();

	RETURN_IF_NULL(chf);
	RETURN_IF(!rcBuildCompactHeightfield(&ctx, cfg.walkableHeight, cfg.walkableClimb, *hf, *chf));

	rcFreeHeightField(hf);
	hf = nullptr;

	// Add obstacles to the source geometry. Those will be affected by e.g. agent_radius.
	if (!projected_obstructions.is_empty()) {
		for (const NavigationMeshSourceGeometryData3D::ProjectedObstruction &projected_obstruction : projected_obstructions) {
			if (projected_obstruction.carve) {
				continue;
			}
			if (projected_obstruction.vertices.is_empty() || projected_obstruction.vertices.size() % 3 != 0) {
				continue;
			}

			const float *projected_obstruction_verts = projected_obstruction.vertices.ptr();
			const int projected_obstruction_nverts = projected_obstruction.vertices.size() / 3;

			rcMarkConvexPolyArea(&ctx, projected_obstruction_verts, projected_obstruction_nverts, projected_obstruction.elevation, projected_obstruction.elevation + projected_obstruction.height, RC_NULL_AREA, *chf);
		}
	}

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_ERODE_WALKABLE_AREA; // step #6

	RETURN_IF(!rcErodeWalkableArea(&ctx, cfg.walkableRadius, *chf));

	// Carve obstacles to the eroded geometry. Those will NOT be affected by e.g. agent_radius because that step is already done.
	if (!projected_obstructions.is_empty()) {
		for (const NavigationMeshSourceGeometryData3D::ProjectedObstruction &projected_obstruction : projected_obstructions) {
			if (!projected_obstruction.carve) {
				continue;
			}
			if (projected_obstruction.vertices.is_empty() || projected_obstruction.vertices.size() % 3 != 0) {
				continue;
			}

			const float *projected_obstruction_verts = projected_obstruction.vertices.ptr();
			const int projected_obstruction_nverts = projected_obstruction.vertices.size() / 3;

			rcMarkConvexPolyArea(&ctx, projected_obstruction_verts, projected_obstruction_nverts, projected_obstruction.elevation, projected_obstruction.elevation + projected_obstruction.height, RC_NULL_AREA, *chf);
		}
	}

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_SAMPLE_PARTITIONING; // step #7

	if (in_navigation_mesh->get_sample_partition_type() == NavigationMesh::SAMPLE_PARTITION_WATERSHED) {
		RETURN_IF(!rcBuildDistanceField(&ctx, *chf));
		RETURN_IF(!rcBuildRegions(&ctx, *chf, cfg.borderSize, cfg.minRegionArea, cfg.mergeRegionArea));
	} else if (in_navigation_mesh->get_sample_partition_type() == NavigationMesh::SAMPLE_PARTITION_MONOTONE) {
		RETURN_IF(!rcBuildRegionsMonotone(&ctx, *chf, cfg.borderSize, cfg.minRegionArea, cfg.mergeRegionArea));
	} else {
		RETURN_IF(!rcBuildLayerRegions(&ctx, *chf, cfg.borderSize, cfg.minRegionArea));
	}

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_CREATING_CONTOURS; // step #8

	cset = rcAllocContourSet();

	RETURN_IF_NULL(cset);
	RETURN_IF(!rcBuildContours(&ctx, *chf, cfg.maxSimplificationError, cfg.maxEdgeLen, *cset));

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_CREATING_POLYMESH; // step #9

	poly_mesh = rcAllocPolyMesh();
	RETURN_IF_NULL(poly_mesh);
	RETURN_IF(!rcBuildPolyMesh(&ctx, *cset, cfg.maxVertsPerPoly, *poly_mesh));

	detail_mesh = rcAllocPolyMeshDetail();
	RETURN_IF_NULL(detail_mesh);
	RETURN_IF(!rcBuildPolyMeshDetail(&ctx, *poly_mesh, *chf, cfg.detailSampleDist, cfg.detailSampleMaxError, *detail_mesh));

	rcFreeCompactHeightfield(chf);
	chf = nullptr;
	rcFreeContourSet(cset);
	cset = nullptr;

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_CONVERTING_NATIVE_NAVMESH; // step #10

	Vector<Vector3> nav_vertices;
	Vector<Vector<int>> nav_polygons;

	HashMap<Vector3, int> recast_vertex_to_native_index;
	LocalVector<int> recast_index_to_native_index;
	recast_index_to_native_index.resize(detail_mesh->nverts);

	for (int i = 0; i < detail_mesh->nverts; i++) {
		const float *v = &detail_mesh->verts[i * 3];
		const Vector3 vertex = Vector3(v[0], v[1], v[2]);
		int *existing_index_ptr = recast_vertex_to_native_index.getptr(vertex);
		if (!existing_index_ptr) {
			int new_index = recast_vertex_to_native_index.size();
			recast_index_to_native_index[i] = new_index;
			recast_vertex_to_native_index[vertex] = new_index;
			nav_vertices.push_back(vertex);
		} else {
			recast_index_to_native_index[i] = *existing_index_ptr;
		}
	}

	for (int i = 0; i < detail_mesh->nmeshes; i++) {
		const unsigned int *detail_mesh_m = &detail_mesh->meshes[i * 4];
		const unsigned int detail_mesh_bverts = detail_mesh_m[0];
		const unsigned int detail_mesh_m_btris = detail_mesh_m[2];
		const unsigned int detail_mesh_ntris = detail_mesh_m[3];
		const unsigned char *detail_mesh_tris = &detail_mesh->tris[detail_mesh_m_btris * 4];
		for (unsigned int j = 0; j < detail_mesh_ntris; j++) {
			Vector<int> nav_indices;
			nav_indices.resize(3);
			// Polygon order in recast is opposite than orblit's
			int index1 = ((int)(detail_mesh_bverts + detail_mesh_tris[j * 4 + 0]));
			int index2 = ((int)(detail_mesh_bverts + detail_mesh_tris[j * 4 + 2]));
			int index3 = ((int)(detail_mesh_bverts + detail_mesh_tris[j * 4 + 1]));

			nav_indices.write[0] = recast_index_to_native_index[index1];
			nav_indices.write[1] = recast_index_to_native_index[index2];
			nav_indices.write[2] = recast_index_to_native_index[index3];

			nav_polygons.push_back(nav_indices);
		}
	}

	in_navigation_mesh->set_data(nav_vertices, nav_polygons);

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_BAKE_CLEANUP; // step #11

	rcFreePolyMesh(poly_mesh);
	poly_mesh = nullptr;
	rcFreePolyMeshDetail(detail_mesh);
	detail_mesh = nullptr;

	in_generator_task->bake_state = NavMeshBakeState::BAKE_STATE_BAKE_FINISHED; // step #12
}

bool NavMeshGenerator3D::generator_emit_callback(const Callable &in_callback) {
	RETURN_VALUE_IF(!in_callback.is_valid(), false);

	Callable::CallError ce;
	Variant result;
	in_callback.callp(nullptr, 0, result, ce);

	return ce.error == Callable::CallError::CALL_OK;
}
