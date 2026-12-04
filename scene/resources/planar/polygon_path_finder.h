/**************************************************************************/
/*  polygon_path_finder.h                                                 */

#pragma once

#include "core/io/resource.h"

class PolygonPathFinder : public Resource {
	ORBLIT_CLASS(PolygonPathFinder, Resource);

	struct Point {
		Vector2 pos;
		HashSet<int> connections;
		float distance = 0.0;
		float penalty = 0.0;
		int prev = 0;
	};

	union Edge {
		struct {
			int32_t points[2];
		};
		uint64_t key = 0;

		_FORCE_INLINE_ bool operator==(const Edge &in_edge) const {
			return key == in_edge.key;
		}
		_FORCE_INLINE_ static uint32_t hash(const Edge &in_edge) {
			return hash_one_uint64(in_edge.key);
		}
		bool touches(int in_point) const {
			return points[0] == in_point || points[1] == in_point;
		}

		Edge(int a = 0, int b = 0) {
			if (a > b) {
				SWAP(a, b);
			}
			points[0] = a;
			points[1] = b;
		}
	};

	// The place on the outline closest to some other place.
	struct OutlineSpot {
		Vector2 position;
		Edge edge = Edge(-1, -1);
		float distance_squared = 1e20f;
	};

	// One end of a requested path, moved onto the outline if it was outside.
	struct PathEnd {
		Vector2 position;
		Edge moved_to = Edge(-1, -1);
	};

	Vector2 outside_point;
	Rect2 bounds;

	// The last two points are scratch space for the ends of a path.
	Vector<Point> points;
	HashSet<Edge, Edge> edges;

	bool _is_point_inside(const Vector2 &in_point) const;
	bool _edge_crosses(const Edge &in_edge, const Vector2 &in_from, const Vector2 &in_to) const;
	OutlineSpot _find_outline_spot(const Vector2 &in_point) const;
	PathEnd _make_path_end(const Vector2 &in_point) const;
	bool _is_straight_path_clear(const PathEnd &in_start, const PathEnd &in_goal) const;
	bool _is_reachable(const PathEnd &in_end, int in_point) const;
	bool _is_pair_visible(int in_first, int in_second) const;

	void _store_points(const Vector<Vector2> &in_positions);
	void _connect_visible_pairs();
	void _load_connections(int in_point, const Vector<int> &in_others);
	void _link_path_ends(const PathEnd &in_start, const PathEnd &in_goal);
	void _unlink_path_ends();
	int _pick_cheapest(const HashSet<int> &in_open, const Vector2 &in_goal) const;
	bool _search_route();
	Vector<Vector2> _trace_route() const;

	void _set_data(const Dictionary &in_data_arg);
	Dictionary _get_data() const;

protected:
	static void register_members();

public:
	void setup(const Vector<Vector2> &in_points_arg, const Vector<int> &in_connections);
	Vector<Vector2> find_path(const Vector2 &in_from, const Vector2 &in_to);

	void set_point_penalty(int in_point, float in_penalty);
	float get_point_penalty(int in_point) const;

	bool is_point_inside(const Vector2 &in_point) const;
	Vector2 get_closest_point(const Vector2 &in_point) const;
	Vector<Vector2> get_intersections(const Vector2 &in_from, const Vector2 &in_to) const;
	Rect2 get_bounds() const;
};
