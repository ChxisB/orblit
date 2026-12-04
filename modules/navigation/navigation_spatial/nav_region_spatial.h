/**************************************************************************/
/*  nav_region_spatial.h                                                       */

#pragma once

#include "nav_base_spatial.h"
#include "nav_utils_spatial.h"
#include "spatial/nav_region_iteration_spatial.h"

#include "core/object/worker_thread_pool.h"
#include "core/os/rw_lock.h"
#include "scene/resources/navigation_mesh.h"

class NavRegion3D : public NavBase3D {
	RWLock region_rwlock;

	NavMap3D *map = nullptr;
	Transform3D transform;
	bool enabled = true;

	bool use_edge_connections = true;

	AABB bounds;

	Ref<NavigationMesh> navmesh;

	Nav3D::PerformanceData performance_data;

	uint32_t iteration_id = 0;

	SelfList<NavRegion3D> sync_dirty_request_list_element;
	mutable RWLock iteration_rwlock;
	Ref<NavRegionIteration3D> iteration;

	NavRegionIterationBuild3D iteration_build;
	bool use_async_iterations = true;
	SelfList<NavRegion3D> async_list_element;
	WorkerThreadPool::TaskID iteration_build_thread_task_id = WorkerThreadPool::INVALID_TASK_ID;
	static void _build_iteration_threaded(void *in_arg);

	bool iteration_dirty = true;
	bool iteration_building = false;
	bool iteration_ready = false;

	void _build_iteration();
	void _sync_iteration();

public:
	NavRegion3D();
	~NavRegion3D();

	uint32_t get_iteration_id() const { return iteration_id; }

	void scratch_polygons();

	void set_enabled(bool in_enabled);
	bool get_enabled() const { return enabled; }

	void set_map(NavMap3D *in_map);
	NavMap3D *get_map() const {
		return map;
	}

	virtual void set_use_edge_connections(bool in_enabled) override;
	virtual bool get_use_edge_connections() const override { return use_edge_connections; }

	void set_transform(Transform3D transform);
	const Transform3D &get_transform() const {
		return transform;
	}

	void set_navigation_mesh(Ref<NavigationMesh> in_navigation_mesh);
	Ref<NavigationMesh> get_navigation_mesh() const { return navmesh; }

	const LocalVector<Nav3D::Polygon> &get_polygons() const;

	Vector3 get_closest_point_to_segment(const Vector3 &in_from, const Vector3 &in_to, bool in_use_collision) const;
	Nav3D::ClosestPointQueryResult get_closest_point_info(const Vector3 &in_point) const;
	Vector3 get_random_point(uint32_t in_navigation_layers, bool in_uniformly) const;

	real_t get_surface_area() const;
	AABB get_bounds() const;

	// NavBase properties.
	virtual void set_navigation_layers(uint32_t in_navigation_layers) override;
	virtual void set_enter_cost(real_t in_enter_cost) override;
	virtual void set_travel_cost(real_t in_travel_cost) override;
	virtual void set_owner_id(ObjectID in_owner_id) override;

	bool sync();
	void request_sync();
	void cancel_sync_request();

	void sync_async_tasks();
	void request_async_thread_join();
	void cancel_async_thread_join();

	Ref<NavRegionIteration3D> get_iteration();

	// Performance Monitor
	int get_pm_polygon_count() const { return performance_data.pm_polygon_count; }
	int get_pm_edge_count() const { return performance_data.pm_edge_count; }
	int get_pm_edge_merge_count() const { return performance_data.pm_edge_merge_count; }

	void set_use_async_iterations(bool in_enabled);
	bool get_use_async_iterations() const;
};
