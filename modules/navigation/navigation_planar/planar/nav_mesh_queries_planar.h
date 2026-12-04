/**************************************************************************/
/*  nav_mesh_queries_planar.h                                                 */

#pragma once

#include "../nav_utils_planar.h"

#include "core/containers/a_hash_map.h"
#include "systems/nav_heap.h"
#include "systems/navigation_planar/navigation_constants_planar.h"
#include "systems/navigation_planar/navigation_path_query_parameters_planar.h"
#include "systems/navigation_planar/navigation_path_query_result_planar.h"

using namespace NavigationDefaults2D;
using namespace NavigationEnums2D;

class NavMap2D;
struct NavMapIteration2D;

class NavMeshQueries2D {
public:
	struct PathQuerySlot {
		LocalVector<Nav2D::NavigationPoly> path_corridor;
		Heap<Nav2D::NavigationPoly *, Nav2D::NavPolyTravelCostGreaterThan, Nav2D::NavPolyHeapIndexer> traversable_polys;
		bool in_use = false;
		uint32_t slot_index = 0;
		AHashMap<const Nav2D::Polygon *, uint32_t> poly_to_id;
	};

	struct NavMeshPathQueryTask2D {
		enum TaskStatus {
			QUERY_STARTED,
			QUERY_FINISHED,
			QUERY_FAILED,
			CALLBACK_DISPATCHED,
			CALLBACK_FAILED,
		};

		// Parameters.
		Vector2 start_position;
		Vector2 target_position;
		uint32_t navigation_layers;
		BitField<PathMetadataFlags> metadata_flags = PathMetadataFlags::PATH_INCLUDE_ALL;
		PathfindingAlgorithm pathfinding_algorithm = PathfindingAlgorithm::PATHFINDING_ALGORITHM_ASTAR;
		PathPostProcessing path_postprocessing = PathPostProcessing::PATH_POSTPROCESSING_CORRIDORFUNNEL;
		bool simplify_path = false;
		real_t simplify_epsilon = 0.0;

		bool exclude_regions = false;
		bool include_regions = false;
		LocalVector<RID> excluded_regions;
		LocalVector<RID> included_regions;

		float path_return_max_length = 0.0;
		float path_return_max_radius = 0.0;
		int path_search_max_polygons = NavigationDefaults2D::path_search_max_polygons;
		float path_search_max_distance = 0.0;

		// Path building.
		Vector2 begin_position;
		Vector2 end_position;
		const Nav2D::Polygon *begin_polygon = nullptr;
		const Nav2D::Polygon *end_polygon = nullptr;
		uint32_t least_cost_id = 0;

		// Map.
		NavMap2D *map = nullptr;
		PathQuerySlot *path_query_slot = nullptr;

		// Path points.
		LocalVector<Vector2> path_points;
		LocalVector<int32_t> path_meta_point_types;
		LocalVector<RID> path_meta_point_rids;
		LocalVector<int64_t> path_meta_point_owners;
		float path_length = 0.0;

		Ref<NavigationPathQueryParameters2D> query_parameters;
		Ref<NavigationPathQueryResult2D> query_result;
		Callable callback;
		NavMeshPathQueryTask2D::TaskStatus status = NavMeshPathQueryTask2D::TaskStatus::QUERY_STARTED;

		void path_clear() {
			path_points.clear();
			path_meta_point_types.clear();
			path_meta_point_rids.clear();
			path_meta_point_owners.clear();
		}

		void path_reverse() {
			path_points.reverse();
			path_meta_point_types.reverse();
			path_meta_point_rids.reverse();
			path_meta_point_owners.reverse();
		}
	};

	static bool emit_callback(const Callable &in_callback);

	static Vector2 polygons_get_random_point(const LocalVector<Nav2D::Polygon> &in_polygons, uint32_t in_navigation_layers, bool in_uniformly);

	static Vector2 polygons_get_closest_point(const LocalVector<Nav2D::Polygon> &in_polygons, const Vector2 &in_point);
	static Nav2D::ClosestPointQueryResult polygons_get_closest_point_info(const LocalVector<Nav2D::Polygon> &in_polygons, const Vector2 &in_point);
	static RID polygons_get_closest_point_owner(const LocalVector<Nav2D::Polygon> &in_polygons, const Vector2 &in_point);

	static Vector2 map_iteration_get_closest_point(const NavMapIteration2D &in_map_iteration, const Vector2 &in_point);
	static RID map_iteration_get_closest_point_owner(const NavMapIteration2D &in_map_iteration, const Vector2 &in_point);
	static Nav2D::ClosestPointQueryResult map_iteration_get_closest_point_info(const NavMapIteration2D &in_map_iteration, const Vector2 &in_point);
	static Vector2 map_iteration_get_random_point(const NavMapIteration2D &in_map_iteration, uint32_t in_navigation_layers, bool in_uniformly);

	static void map_query_path(NavMap2D *in_map, const Ref<NavigationPathQueryParameters2D> &in_query_parameters, Ref<NavigationPathQueryResult2D> in_query_result, const Callable &in_callback);

	static void query_task_map_iteration_get_path(NavMeshPathQueryTask2D &in_query_task, const NavMapIteration2D &in_map_iteration);
	static void _query_task_push_back_point_with_metadata(NavMeshPathQueryTask2D &in_query_task, const Vector2 &in_point, const Nav2D::Polygon *in_point_polygon);
	static void _query_task_find_start_end_positions(NavMeshPathQueryTask2D &in_query_task, const NavMapIteration2D &in_map_iteration);
	static void _query_task_build_path_corridor(NavMeshPathQueryTask2D &in_query_task, const NavMapIteration2D &in_map_iteration);
	static void _query_task_post_process_corridorfunnel(NavMeshPathQueryTask2D &in_query_task);
	static void _query_task_post_process_edgecentered(NavMeshPathQueryTask2D &in_query_task);
	static void _query_task_post_process_nopostprocessing(NavMeshPathQueryTask2D &in_query_task);
	static void _query_task_clip_path(NavMeshPathQueryTask2D &in_query_task, const Nav2D::NavigationPoly *in_from_poly, const Vector2 &in_to_point, const Nav2D::NavigationPoly *in_to_poly);
	static void _query_task_simplified_path_points(NavMeshPathQueryTask2D &in_query_task);
	static bool _query_task_is_connection_owner_usable(const NavMeshPathQueryTask2D &in_query_task, const NavBaseIteration2D *in_owner);
	static void _query_task_process_path_result_limits(NavMeshPathQueryTask2D &in_query_task);

	static void _query_task_search_polygon_connections(NavMeshPathQueryTask2D &in_query_task, const Nav2D::Connection &in_connection, uint32_t in_least_cost_id, const Nav2D::NavigationPoly &in_least_cost_poly, real_t in_poly_enter_cost, const Vector2 &in_end_point);

	static void simplify_path_segment(int in_start_inx, int in_end_inx, const LocalVector<Vector2> &in_points_arg, real_t in_epsilon, LocalVector<uint32_t> &out_simplified_path_indices);
	static LocalVector<uint32_t> get_simplified_path_indices(const LocalVector<Vector2> &in_path, real_t in_epsilon);

	static float _calculate_path_length(const LocalVector<Vector2> &in_path, uint32_t in_start_index, uint32_t in_end_index);
};
