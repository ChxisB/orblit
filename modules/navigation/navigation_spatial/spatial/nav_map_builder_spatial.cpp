/**************************************************************************/
/*  nav_map_builder_spatial.cpp                                                */

#include "nav_map_builder_spatial.h"

#include "../nav_link_spatial.h"
#include "nav_map_iteration_spatial.h"
#include "nav_region_iteration_spatial.h"

#include "core/config/project_settings.h"

using namespace Nav3D;

namespace {

struct EdgeSpan {
	real_t low = 0.0;
	real_t high = 0.0;
	uint32_t index = 0;

	bool operator<(const EdgeSpan &in_other) const {
		return low < in_other.low || (low == in_other.low && index < in_other.index);
	}
};

// Finds the free edges that can reach one another. They are sorted along the widest axis of the map, so an edge only meets the edges whose span along that axis is within the margin. A map with many regions has thousands of free edges and comparing every pair is quadratic.
class FreeEdgeIndex {
	LocalVector<EdgeSpan> sorted;
	LocalVector<Vector2> spans;
	real_t window = 0.0;
	real_t longest = 0.0;

	static int widest_axis(const LocalVector<Connection> &in_edges, real_t &out_largest_coordinate) {
		Vector3 low = in_edges[0].pathway_start;
		Vector3 high = low;
		for (const Connection &edge : in_edges) {
			low = low.min(edge.pathway_start).min(edge.pathway_end);
			high = high.max(edge.pathway_start).max(edge.pathway_end);
		}
		out_largest_coordinate = MAX(MAX(Math::abs(low.x), Math::abs(low.y)), MAX(Math::abs(low.z), MAX(Math::abs(high.x), MAX(Math::abs(high.y), Math::abs(high.z)))));
		return (high - low).max_axis_index();
	}

	uint32_t first_with_low_at_least(real_t in_low) const {
		uint32_t begin = 0;
		uint32_t end = sorted.size();
		while (begin < end) {
			const uint32_t middle = (begin + end) / 2;
			if (sorted[middle].low < in_low) {
				begin = middle + 1;
			} else {
				end = middle;
			}
		}
		return begin;
	}

public:
	FreeEdgeIndex(const LocalVector<Connection> &in_edges, real_t in_margin) {
		if (in_edges.is_empty()) {
			return;
		}
		real_t largest_coordinate = 0.0;
		const int axis = widest_axis(in_edges, largest_coordinate);
		// The span test is a superset of the distance test. The padding covers rounding in the distance test.
		window = in_margin + (largest_coordinate + 1.0) * 1e-5;
		sorted.resize(in_edges.size());
		spans.resize(in_edges.size());
		for (uint32_t i = 0; i < in_edges.size(); i++) {
			const real_t start = in_edges[i].pathway_start[axis];
			const real_t end = in_edges[i].pathway_end[axis];
			spans[i] = Vector2(MIN(start, end), MAX(start, end));
			sorted[i] = { spans[i].x, spans[i].y, i };
			longest = MAX(longest, spans[i].y - spans[i].x);
		}
		sorted.sort();
	}

	// Writes the other edges that may connect to in_edge, in the order they are stored.
	void find_near(uint32_t in_edge, LocalVector<uint32_t> &out_near) const {
		out_near.clear();
		const Vector2 span = spans[in_edge];
		const real_t last_low = span.y + window;
		for (uint32_t at = first_with_low_at_least(span.x - window - longest); at < sorted.size() && sorted[at].low <= last_low; at++) {
			if (sorted[at].index != in_edge && sorted[at].high >= span.x - window) {
				out_near.push_back(sorted[at].index);
			}
		}
		out_near.sort();
	}
};

// Two edges connect when the part of the other edge that lies beside this one is closer than the margin at both ends.
bool try_connect_edges(const Connection &in_edge, const Connection &in_other, real_t in_margin_squared, Connection &out_connection) {
	const Vector3 &edge_p1 = in_edge.pathway_start;
	const Vector3 &edge_p2 = in_edge.pathway_end;
	const Vector3 &other_edge_p1 = in_other.pathway_start;
	const Vector3 &other_edge_p2 = in_other.pathway_end;

	// Compute the projection of the opposite edge on the current one
	const Vector3 edge_vector = edge_p2 - edge_p1;
	const real_t projected_p1_ratio = edge_vector.dot(other_edge_p1 - edge_p1) / (edge_vector.length_squared());
	const real_t projected_p2_ratio = edge_vector.dot(other_edge_p2 - edge_p1) / (edge_vector.length_squared());
	if ((projected_p1_ratio < 0.0 && projected_p2_ratio < 0.0) || (projected_p1_ratio > 1.0 && projected_p2_ratio > 1.0)) {
		return false;
	}

	// Check if the two edges are close to each other enough and compute a pathway between the two regions.
	const Vector3 self1 = edge_vector * CLAMP(projected_p1_ratio, 0.0, 1.0) + edge_p1;
	Vector3 other1;
	if (projected_p1_ratio >= 0.0 && projected_p1_ratio <= 1.0) {
		other1 = other_edge_p1;
	} else {
		other1 = other_edge_p1.lerp(other_edge_p2, (1.0 - projected_p1_ratio) / (projected_p2_ratio - projected_p1_ratio));
	}
	if (other1.distance_squared_to(self1) > in_margin_squared) {
		return false;
	}

	const Vector3 self2 = edge_vector * CLAMP(projected_p2_ratio, 0.0, 1.0) + edge_p1;
	Vector3 other2;
	if (projected_p2_ratio >= 0.0 && projected_p2_ratio <= 1.0) {
		other2 = other_edge_p2;
	} else {
		other2 = other_edge_p1.lerp(other_edge_p2, (0.0 - projected_p1_ratio) / (projected_p2_ratio - projected_p1_ratio));
	}
	if (other2.distance_squared_to(self2) > in_margin_squared) {
		return false;
	}

	out_connection = in_other;
	out_connection.pathway_start = (self1 + other1) / 2.0;
	out_connection.pathway_end = (self2 + other2) / 2.0;
	return true;
}

} // namespace

PointKey NavMapBuilder3D::get_point_key(const Vector3 &in_pos_arg, const Vector3 &in_cell_size) {
	const int x = static_cast<int>(Math::floor(in_pos_arg.x / in_cell_size.x));
	const int y = static_cast<int>(Math::floor(in_pos_arg.y / in_cell_size.y));
	const int z = static_cast<int>(Math::floor(in_pos_arg.z / in_cell_size.z));

	PointKey p;
	p.key = 0;
	p.x = x;
	p.y = y;
	p.z = z;
	return p;
}

void NavMapBuilder3D::build_navmap_iteration(NavMapIterationBuild3D &out_build) {
	PerformanceData &performance_data = out_build.performance_data;

	performance_data.pm_polygon_count = 0;
	performance_data.pm_edge_count = 0;
	performance_data.pm_edge_merge_count = 0;
	performance_data.pm_edge_connection_count = 0;
	performance_data.pm_edge_free_count = 0;

	_build_step_gather_region_polygons(out_build);

	_build_step_find_edge_connection_pairs(out_build);

	_build_step_merge_edge_connection_pairs(out_build);

	_build_step_edge_connection_margin_connections(out_build);

	_build_step_navlink_connections(out_build);

	_build_update_map_iteration(out_build);
}

void NavMapBuilder3D::_build_step_gather_region_polygons(NavMapIterationBuild3D &out_build) {
	PerformanceData &performance_data = out_build.performance_data;
	NavMapIteration3D *map_iteration = out_build.map_iteration;

	const LocalVector<Ref<NavRegionIteration3D>> &regions = map_iteration->region_iterations;
	HashMap<const NavBaseIteration3D *, LocalVector<Connection>> &region_external_connections = map_iteration->external_region_connections;

	map_iteration->navbases_polygons_external_connections.clear();

	// Remove regions connections.
	region_external_connections.clear();

	// Copy all region polygons in the map.
	int polygon_count = 0;
	for (const Ref<NavRegionIteration3D> &region : regions) {
		const uint32_t polygons_size = region->navmesh_polygons.size();
		polygon_count += polygons_size;

		region_external_connections[region.ptr()] = LocalVector<Connection>();
		map_iteration->navbases_polygons_external_connections[region.ptr()] = LocalVector<LocalVector<Connection>>();
		map_iteration->navbases_polygons_external_connections[region.ptr()].resize(polygons_size);
	}

	performance_data.pm_polygon_count = polygon_count;
	out_build.polygon_count = polygon_count;
}

void NavMapBuilder3D::_build_step_find_edge_connection_pairs(NavMapIterationBuild3D &out_build) {
	PerformanceData &performance_data = out_build.performance_data;
	NavMapIteration3D *map_iteration = out_build.map_iteration;
	int polygon_count = out_build.polygon_count;

	HashMap<EdgeKey, EdgeConnectionPair, EdgeKey> &connection_pairs_map = out_build.iter_connection_pairs_map;

	// Group all edges per key.
	connection_pairs_map.clear();
	connection_pairs_map.reserve(polygon_count);
	int free_edges_count = 0; // How many ConnectionPairs have only one Connection.
	int edge_merge_error_count = 0;

	for (const Ref<NavRegionIteration3D> &region : map_iteration->region_iterations) {
		for (const ConnectableEdge &connectable_edge : region->get_external_edges()) {
			const EdgeKey &ek = connectable_edge.ek;

			HashMap<EdgeKey, EdgeConnectionPair, EdgeKey>::Iterator pair_it = connection_pairs_map.find(ek);
			if (!pair_it) {
				pair_it = connection_pairs_map.insert(ek, EdgeConnectionPair());
				performance_data.pm_edge_count += 1;
				++free_edges_count;
			}
			EdgeConnectionPair &pair = pair_it->value;
			if (pair.size < 2) {
				// Add the polygon/edge tuple to this key.
				Connection new_connection;
				new_connection.polygon = &region->navmesh_polygons[connectable_edge.polygon_index];
				new_connection.edge = connectable_edge.edge;
				new_connection.pathway_start = connectable_edge.pathway_start;
				new_connection.pathway_end = connectable_edge.pathway_end;

				pair.connections[pair.size] = new_connection;
				++pair.size;
				if (pair.size == 2) {
					--free_edges_count;
				}

			} else {
				// The edge is already connected with another edge, skip.
				edge_merge_error_count++;
			}
		}
	}

	if (edge_merge_error_count > 0 && GET_PROJECT_SETTING_CACHED(bool, "navigation/spatial/warnings/navmesh_edge_merge_errors")) {
		PRINT_WARNING("Navigation map synchronization had " + itos(edge_merge_error_count) + " edge error(s).\nMore than 2 edges tried to occupy the same map rasterization space.\nThis causes a logical error in the navigation mesh geometry and is commonly caused by overlap or too densely placed edges.\nConsider baking with a higher 'cell_size', greater geometry margin, and less detailed bake objects to cause fewer edges.\nConsider lowering the 'navigation/spatial/merge_rasterizer_cell_scale' in the project settings.\nThis warning can be toggled under 'navigation/spatial/warnings/navmesh_edge_merge_errors' in the project settings.");
	}

	out_build.free_edge_count = free_edges_count;
}

void NavMapBuilder3D::_build_step_merge_edge_connection_pairs(NavMapIterationBuild3D &out_build) {
	PerformanceData &performance_data = out_build.performance_data;

	HashMap<EdgeKey, EdgeConnectionPair, EdgeKey> &connection_pairs_map = out_build.iter_connection_pairs_map;
	LocalVector<Connection> &free_edges = out_build.iter_free_edges;
	int free_edges_count = out_build.free_edge_count;
	bool use_edge_connections = out_build.use_edge_connections;

	free_edges.clear();
	free_edges.reserve(free_edges_count);

	NavMapIteration3D *map_iteration = out_build.map_iteration;

	HashMap<const NavBaseIteration3D *, LocalVector<LocalVector<Nav3D::Connection>>> &navbases_polygons_external_connections = map_iteration->navbases_polygons_external_connections;

	for (const KeyValue<EdgeKey, EdgeConnectionPair> &pair_it : connection_pairs_map) {
		const EdgeConnectionPair &pair = pair_it.value;
		if (pair.size == 2) {
			// Connect edge that are shared in different polygons.
			const Connection &c1 = pair.connections[0];
			const Connection &c2 = pair.connections[1];

			navbases_polygons_external_connections[c1.polygon->owner][c1.polygon->id].push_back(c2);
			navbases_polygons_external_connections[c2.polygon->owner][c2.polygon->id].push_back(c1);
			performance_data.pm_edge_connection_count += 1;

		} else {
			CRASH_IF_MSG(pair.size != 1, vformat("Number of connection != 1. Found: %d", pair.size));
			if (use_edge_connections && pair.connections[0].polygon->owner->get_use_edge_connections()) {
				free_edges.push_back(pair.connections[0]);
			}
		}
	}
}

void NavMapBuilder3D::_build_step_edge_connection_margin_connections(NavMapIterationBuild3D &out_build) {
	PerformanceData &performance_data = out_build.performance_data;
	NavMapIteration3D *map_iteration = out_build.map_iteration;

	real_t edge_connection_margin = out_build.edge_connection_margin;

	LocalVector<Connection> &free_edges = out_build.iter_free_edges;
	HashMap<const NavBaseIteration3D *, LocalVector<Connection>> &region_external_connections = map_iteration->external_region_connections;

	HashMap<const NavBaseIteration3D *, LocalVector<LocalVector<Nav3D::Connection>>> &navbases_polygons_external_connections = map_iteration->navbases_polygons_external_connections;

	// Find the compatible near edges.
	//
	// Note:
	// Considering that the edges must be compatible (for obvious reasons)
	// to be connected, create new polygons to remove that small gap is
	// not really useful and would result in wasteful computation during
	// connection, integration and path finding.
	performance_data.pm_edge_free_count = free_edges.size();

	const real_t edge_connection_margin_squared = edge_connection_margin * edge_connection_margin;

	const FreeEdgeIndex index(free_edges, edge_connection_margin);
	LocalVector<uint32_t> near_edges;

	for (uint32_t i = 0; i < free_edges.size(); i++) {
		const Connection &free_edge = free_edges[i];
		index.find_near(i, near_edges);

		for (const uint32_t j : near_edges) {
			Connection new_connection;
			if (free_edge.polygon->owner == free_edges[j].polygon->owner || !try_connect_edges(free_edge, free_edges[j], edge_connection_margin_squared, new_connection)) {
				continue;
			}

			// Add the connection to the region_connection map.
			region_external_connections[free_edge.polygon->owner].push_back(new_connection);
			navbases_polygons_external_connections[free_edge.polygon->owner][free_edge.polygon->id].push_back(new_connection);
			performance_data.pm_edge_connection_count += 1;
		}
	}
}

void NavMapBuilder3D::_build_step_navlink_connections(NavMapIterationBuild3D &out_build) {
	NavMapIteration3D *map_iteration = out_build.map_iteration;

	real_t link_connection_radius = out_build.link_connection_radius;

	const LocalVector<Ref<NavLinkIteration3D>> &links = map_iteration->link_iterations;

	int polygon_count = out_build.polygon_count;

	real_t link_connection_radius_sqr = link_connection_radius * link_connection_radius;

	HashMap<const NavBaseIteration3D *, LocalVector<LocalVector<Nav3D::Connection>>> &navbases_polygons_external_connections = map_iteration->navbases_polygons_external_connections;
	LocalVector<Nav3D::Polygon> &navlink_polygons = map_iteration->navlink_polygons;
	navlink_polygons.clear();
	navlink_polygons.resize(links.size());
	uint32_t navlink_index = 0;

	// Search for polygons within range of a nav link.
	for (const Ref<NavLinkIteration3D> &link : links) {
		polygon_count++;
		Polygon &new_polygon = navlink_polygons[navlink_index++];

		new_polygon.id = 0;
		new_polygon.owner = link.ptr();

		const Vector3 link_start_pos = link->get_start_position();
		const Vector3 link_end_pos = link->get_end_position();

		Polygon *closest_start_polygon = nullptr;
		real_t closest_start_sqr_dist = link_connection_radius_sqr;
		Vector3 closest_start_point;

		Polygon *closest_end_polygon = nullptr;
		real_t closest_end_sqr_dist = link_connection_radius_sqr;
		Vector3 closest_end_point;

		for (const Ref<NavRegionIteration3D> &region : map_iteration->region_iterations) {
			AABB region_bounds = region->get_bounds().grow(link_connection_radius);
			if (!region_bounds.has_point(link_start_pos) && !region_bounds.has_point(link_end_pos)) {
				continue;
			}

			for (Polygon &polyon : region->navmesh_polygons) {
				for (uint32_t point_id = 2; point_id < polyon.vertices.size(); point_id += 1) {
					const Face3 face(polyon.vertices[0], polyon.vertices[point_id - 1], polyon.vertices[point_id]);

					{
						const Vector3 start_point = face.get_closest_point_to(link_start_pos);
						const real_t sqr_dist = start_point.distance_squared_to(link_start_pos);

						// Pick the polygon that is within our radius and is closer than anything we've seen yet.
						if (sqr_dist < closest_start_sqr_dist) {
							closest_start_sqr_dist = sqr_dist;
							closest_start_point = start_point;
							closest_start_polygon = &polyon;
						}
					}

					{
						const Vector3 end_point = face.get_closest_point_to(link_end_pos);
						const real_t sqr_dist = end_point.distance_squared_to(link_end_pos);

						// Pick the polygon that is within our radius and is closer than anything we've seen yet.
						if (sqr_dist < closest_end_sqr_dist) {
							closest_end_sqr_dist = sqr_dist;
							closest_end_point = end_point;
							closest_end_polygon = &polyon;
						}
					}
				}
			}
		}

		// If we have both a start and end point, then create a synthetic polygon to route through.
		if (closest_start_polygon && closest_end_polygon) {
			new_polygon.vertices.resize(4);

			// Build a set of vertices that create a thin polygon going from the start to the end point.
			new_polygon.vertices[0] = closest_start_point;
			new_polygon.vertices[1] = closest_start_point;
			new_polygon.vertices[2] = closest_end_point;
			new_polygon.vertices[3] = closest_end_point;

			// Setup connections to go forward in the link.
			{
				Connection entry_connection;
				entry_connection.polygon = &new_polygon;
				entry_connection.edge = -1;
				entry_connection.pathway_start = new_polygon.vertices[0];
				entry_connection.pathway_end = new_polygon.vertices[1];
				navbases_polygons_external_connections[closest_start_polygon->owner][closest_start_polygon->id].push_back(entry_connection);

				Connection exit_connection;
				exit_connection.polygon = closest_end_polygon;
				exit_connection.edge = -1;
				exit_connection.pathway_start = new_polygon.vertices[2];
				exit_connection.pathway_end = new_polygon.vertices[3];
				navbases_polygons_external_connections[link.ptr()].push_back(LocalVector<Nav3D::Connection>());
				navbases_polygons_external_connections[link.ptr()][new_polygon.id].push_back(exit_connection);
			}

			// If the link is bi-directional, create connections from the end to the start.
			if (link->is_bidirectional()) {
				Connection entry_connection;
				entry_connection.polygon = &new_polygon;
				entry_connection.edge = -1;
				entry_connection.pathway_start = new_polygon.vertices[2];
				entry_connection.pathway_end = new_polygon.vertices[3];
				navbases_polygons_external_connections[closest_end_polygon->owner][closest_end_polygon->id].push_back(entry_connection);

				Connection exit_connection;
				exit_connection.polygon = closest_start_polygon;
				exit_connection.edge = -1;
				exit_connection.pathway_start = new_polygon.vertices[0];
				exit_connection.pathway_end = new_polygon.vertices[1];
				navbases_polygons_external_connections[link.ptr()].push_back(LocalVector<Nav3D::Connection>());
				navbases_polygons_external_connections[link.ptr()][new_polygon.id].push_back(exit_connection);
			}
		}
	}

	out_build.polygon_count = polygon_count;
}

void NavMapBuilder3D::_build_update_map_iteration(NavMapIterationBuild3D &out_build) {
	NavMapIteration3D *map_iteration = out_build.map_iteration;

	map_iteration->navmesh_polygon_count = out_build.polygon_count;

	uint32_t navmesh_polygon_count = out_build.polygon_count;
	uint32_t total_polygon_count = navmesh_polygon_count;

	map_iteration->path_query_slots_mutex.lock();
	for (NavMeshQueries3D::PathQuerySlot &in_path_query_slot : map_iteration->path_query_slots) {
		in_path_query_slot.traversable_polys.clear();
		in_path_query_slot.traversable_polys.reserve(navmesh_polygon_count * 0.25);
		in_path_query_slot.path_corridor.clear();

		in_path_query_slot.path_corridor.resize(total_polygon_count);

		in_path_query_slot.poly_to_id.clear();
		in_path_query_slot.poly_to_id.reserve(total_polygon_count);

		int polygon_id = 0;
		for (Ref<NavRegionIteration3D> &region : map_iteration->region_iterations) {
			for (const Polygon &polygon : region->navmesh_polygons) {
				in_path_query_slot.poly_to_id[&polygon] = polygon_id;
				polygon_id++;
			}
		}

		for (const Polygon &polygon : map_iteration->navlink_polygons) {
			in_path_query_slot.poly_to_id[&polygon] = polygon_id;
			polygon_id++;
		}

		ASSERT_IN_DEV_BUILD(in_path_query_slot.path_corridor.size() == in_path_query_slot.poly_to_id.size());
	}

	map_iteration->path_query_slots_mutex.unlock();
}
