/**************************************************************************/
/*  polygon_path_finder.cpp                                               */

#include "polygon_path_finder.h"

#include "core/math/geometry_planar.h"
#include "core/object/class_registry.h"

bool PolygonPathFinder::_edge_crosses(const Edge &in_edge, const Vector2 &in_from, const Vector2 &in_to) const {
	return Geometry2D::segment_intersects_segment(points[in_edge.points[0]].pos, points[in_edge.points[1]].pos, in_from, in_to, nullptr);
}

// A ray to a place outside crosses the outline an odd number of times.
bool PolygonPathFinder::_is_point_inside(const Vector2 &in_point) const {
	int crossings = 0;
	for (const Edge &edge : edges) {
		crossings += _edge_crosses(edge, in_point, outside_point);
	}
	return crossings & 1;
}

void PolygonPathFinder::_store_points(const Vector<Vector2> &in_positions) {
	points.clear();
	points.resize(in_positions.size() + 2);
	bounds = Rect2();

	for (int i = 0; i < in_positions.size(); i++) {
		points.write[i].pos = in_positions[i];
		if (i == 0) {
			bounds.position = in_positions[0];
			outside_point = in_positions[0];
		} else {
			bounds.expand_to(in_positions[i]);
			outside_point = in_positions[i].max(outside_point);
		}
	}

	// An uneven offset keeps the ray clear of corners.
	outside_point.x += 20.451 + Math::randf() * 10.2039;
	outside_point.y += 21.193 + Math::randf() * 12.5412;
}

bool PolygonPathFinder::_is_pair_visible(int in_first, int in_second) const {
	const Vector2 from = points[in_first].pos;
	const Vector2 to = points[in_second].pos;
	if (!_is_point_inside(from * 0.5 + to * 0.5)) {
		return false;
	}
	for (const Edge &edge : edges) {
		if (!edge.touches(in_first) && !edge.touches(in_second) && _edge_crosses(edge, from, to)) {
			return false;
		}
	}
	return true;
}

// Outline edges are connected already. Add the pairs that see each other.
void PolygonPathFinder::_connect_visible_pairs() {
	const int count = points.size() - 2;
	for (int i = 0; i < count; i++) {
		for (int j = i + 1; j < count; j++) {
			if (!edges.has(Edge(i, j)) && _is_pair_visible(i, j)) {
				points.write[i].connections.insert(j);
				points.write[j].connections.insert(i);
			}
		}
	}
}

void PolygonPathFinder::setup(const Vector<Vector2> &in_points_arg, const Vector<int> &in_connections) {
	RETURN_IF(in_connections.size() & 1);

	edges.clear();
	_store_points(in_points_arg);

	const int point_count = in_points_arg.size();
	for (int i = 0; i < in_connections.size(); i += 2) {
		const Edge e(in_connections[i], in_connections[i + 1]);
		RETURN_IF_BAD_INDEX(e.points[0], point_count);
		RETURN_IF_BAD_INDEX(e.points[1], point_count);
		points.write[in_connections[i]].connections.insert(in_connections[i + 1]);
		points.write[in_connections[i + 1]].connections.insert(in_connections[i]);
		edges.insert(e);
	}

	_connect_visible_pairs();
}

PolygonPathFinder::OutlineSpot PolygonPathFinder::_find_outline_spot(const Vector2 &in_point) const {
	OutlineSpot spot;
	for (const Edge &edge : edges) {
		const Vector2 closest = Geometry2D::get_closest_point_to_segment(in_point, points[edge.points[0]].pos, points[edge.points[1]].pos);
		const float distance_squared = in_point.distance_squared_to(closest);
		if (distance_squared < spot.distance_squared) {
			spot = { closest, edge, distance_squared };
		}
	}
	return spot;
}

PolygonPathFinder::PathEnd PolygonPathFinder::_make_path_end(const Vector2 &in_point) const {
	if (_is_point_inside(in_point)) {
		return { in_point };
	}
	const OutlineSpot spot = _find_outline_spot(in_point);
	return { spot.position, spot.edge };
}

bool PolygonPathFinder::_is_straight_path_clear(const PathEnd &in_start, const PathEnd &in_goal) const {
	for (const Edge &edge : edges) {
		if (edge == in_start.moved_to || edge == in_goal.moved_to) {
			continue;
		}
		if (_edge_crosses(edge, in_start.position, in_goal.position)) {
			return false;
		}
	}
	return true;
}

// Whether a path end can walk straight to a point. Edges that meet the edge it
// was moved onto do not block it.
bool PolygonPathFinder::_is_reachable(const PathEnd &in_end, int in_point) const {
	const Vector2 target = points[in_point].pos;
	if (!_is_point_inside(in_end.position * 0.5 + target * 0.5)) {
		return false;
	}
	for (const Edge &edge : edges) {
		if (edge.touches(in_point) || edge.touches(in_end.moved_to.points[0]) || edge.touches(in_end.moved_to.points[1])) {
			continue;
		}
		if (_edge_crosses(edge, in_end.position, target)) {
			return false;
		}
	}
	return true;
}

void PolygonPathFinder::_link_path_ends(const PathEnd &in_start, const PathEnd &in_goal) {
	const int start = points.size() - 2;
	const PathEnd ends[2] = { in_start, in_goal };

	for (int end = 0; end < 2; end++) {
		Point &point = points.write[start + end];
		point.pos = ends[end].position;
		point.distance = 0;
		point.prev = -1;
		point.penalty = 0;
	}

	for (int i = 0; i < start; i++) {
		points.write[i].prev = -1;
		points.write[i].distance = 0;
		for (int end = 0; end < 2; end++) {
			if (_is_reachable(ends[end], i)) {
				points.write[i].connections.insert(start + end);
				points.write[start + end].connections.insert(i);
			}
		}
	}
}

void PolygonPathFinder::_unlink_path_ends() {
	const int start = points.size() - 2;
	for (int i = 0; i < points.size(); i++) {
		Point &point = points.write[i];
		if (i < start) {
			point.connections.erase(start);
			point.connections.erase(start + 1);
		} else {
			point.connections.clear();
		}
		point.prev = -1;
		point.distance = 0;
	}
}

// The open point with the lowest walked distance, remaining distance and
// penalty. The first one stands if none has a finite cost.
int PolygonPathFinder::_pick_cheapest(const HashSet<int> &in_open, const Vector2 &in_goal) const {
	int cheapest = *in_open.begin();
	float cheapest_cost = 1e30;
	for (const int index : in_open) {
		const Point &point = points[index];
		float cost = point.distance;
		cost += point.pos.distance_to(in_goal);
		cost += point.penalty;
		if (cost < cheapest_cost) {
			cheapest = index;
			cheapest_cost = cost;
		}
	}
	return cheapest;
}

// Walks out from the start, cheapest point first, and stops as soon as the
// goal is seen.
bool PolygonPathFinder::_search_route() {
	const int start = points.size() - 2;
	const int goal = start + 1;
	const Vector2 goal_position = points[goal].pos;

	HashSet<int> open;
	points.write[start].prev = start;
	for (const int neighbor : points[start].connections) {
		open.insert(neighbor);
		points.write[neighbor].distance = points[start].pos.distance_to(points[neighbor].pos);
		points.write[neighbor].prev = start;
	}

	while (!open.is_empty()) {
		const int current = _pick_cheapest(open, goal_position);
		for (const int neighbor : points[current].connections) {
			const float distance = points[current].pos.distance_to(points[neighbor].pos) + points[current].distance;
			const bool unseen = points[neighbor].prev == -1;
			if (unseen || points[neighbor].distance > distance) {
				points.write[neighbor].prev = current;
				points.write[neighbor].distance = distance;
			}
			if (unseen && neighbor == goal) {
				return true;
			}
			if (unseen) {
				open.insert(neighbor);
			}
		}
		open.erase(current);
	}

	print_verbose("Open list empty.");
	return false;
}

Vector<Vector2> PolygonPathFinder::_trace_route() const {
	const int start = points.size() - 2;
	int at = start + 1;
	Vector<Vector2> route = { points[at].pos };
	do {
		at = points[at].prev;
		route.push_back(points[at].pos);
	} while (at != start);
	route.reverse();
	return route;
}

Vector<Vector2> PolygonPathFinder::find_path(const Vector2 &in_from, const Vector2 &in_to) {
	const PathEnd start = _make_path_end(in_from);
	const PathEnd goal = _make_path_end(in_to);
	if (_is_straight_path_clear(start, goal)) {
		return { start.position, goal.position };
	}

	_link_path_ends(start, goal);
	const Vector<Vector2> path = _search_route() ? _trace_route() : Vector<Vector2>();
	_unlink_path_ends();
	return path;
}

void PolygonPathFinder::_load_connections(int in_point, const Vector<int> &in_others) {
	for (const int other : in_others) {
		RETURN_IF_BAD_INDEX(other, points.size() - 2);
		points.write[in_point].connections.insert(other);
	}
}

void PolygonPathFinder::_set_data(const Dictionary &in_data_arg) {
	RETURN_IF(!in_data_arg.has("points"));
	RETURN_IF(!in_data_arg.has("connections"));
	RETURN_IF(!in_data_arg.has("segments"));
	RETURN_IF(!in_data_arg.has("bounds"));

	const Vector<Vector2> positions = in_data_arg["points"];
	const Array connections = in_data_arg["connections"];
	const Vector<int> segments = in_data_arg["segments"];
	RETURN_IF(connections.size() != positions.size());
	RETURN_IF(segments.size() & 1);

	edges.clear();
	_store_points(positions);
	for (int i = 0; i < positions.size(); i++) {
		_load_connections(i, connections[i]);
	}

	const Vector<real_t> penalties = in_data_arg.get("penalties", Vector<real_t>());
	if (penalties.size() == positions.size()) {
		for (int i = 0; i < positions.size(); i++) {
			points.write[i].penalty = penalties[i];
		}
	}

	for (int i = 0; i < segments.size(); i += 2) {
		RETURN_IF_BAD_INDEX(segments[i], positions.size());
		RETURN_IF_BAD_INDEX(segments[i + 1], positions.size());
		edges.insert(Edge(segments[i], segments[i + 1]));
	}
	bounds = in_data_arg["bounds"];
}

Dictionary PolygonPathFinder::_get_data() const {
	const int count = MAX(0, points.size() - 2);
	Vector<Vector2> positions;
	Vector<real_t> penalties;
	Array connections;

	for (int i = 0; i < count; i++) {
		positions.push_back(points[i].pos);
		penalties.push_back(points[i].penalty);
		Vector<int> others;
		for (const int other : points[i].connections) {
			others.push_back(other);
		}
		connections.push_back(others);
	}

	Vector<int> segments;
	for (const Edge &edge : edges) {
		segments.push_back(edge.points[0]);
		segments.push_back(edge.points[1]);
	}

	Dictionary data;
	data["bounds"] = bounds;
	data["points"] = positions;
	data["penalties"] = penalties;
	data["connections"] = connections;
	data["segments"] = segments;
	return data;
}

bool PolygonPathFinder::is_point_inside(const Vector2 &in_point) const {
	return _is_point_inside(in_point);
}

Vector2 PolygonPathFinder::get_closest_point(const Vector2 &in_point) const {
	const OutlineSpot spot = _find_outline_spot(in_point);
	RETURN_VALUE_IF(Math::is_equal_approx(spot.distance_squared, 1e20f), Vector2());
	return spot.position;
}

Vector<Vector2> PolygonPathFinder::get_intersections(const Vector2 &in_from, const Vector2 &in_to) const {
	Vector<Vector2> crossings;
	for (const Edge &edge : edges) {
		Vector2 crossing;
		if (Geometry2D::segment_intersects_segment(points[edge.points[0]].pos, points[edge.points[1]].pos, in_from, in_to, &crossing)) {
			crossings.push_back(crossing);
		}
	}
	return crossings;
}

Rect2 PolygonPathFinder::get_bounds() const {
	return bounds;
}

void PolygonPathFinder::set_point_penalty(int in_point, float in_penalty) {
	RETURN_IF_BAD_INDEX(in_point, points.size() - 2);
	points.write[in_point].penalty = in_penalty;
}

float PolygonPathFinder::get_point_penalty(int in_point) const {
	RETURN_VALUE_IF_BAD_INDEX(in_point, points.size() - 2, 0);
	return points[in_point].penalty;
}

void PolygonPathFinder::register_members() {
	ClassRegistry::bind_method(D_METHOD("setup", "points", "connections"), &PolygonPathFinder::setup);
	ClassRegistry::bind_method(D_METHOD("find_path", "from", "to"), &PolygonPathFinder::find_path);
	ClassRegistry::bind_method(D_METHOD("get_intersections", "from", "to"), &PolygonPathFinder::get_intersections);
	ClassRegistry::bind_method(D_METHOD("get_closest_point", "point"), &PolygonPathFinder::get_closest_point);
	ClassRegistry::bind_method(D_METHOD("is_point_inside", "point"), &PolygonPathFinder::is_point_inside);
	ClassRegistry::bind_method(D_METHOD("set_point_penalty", "idx", "penalty"), &PolygonPathFinder::set_point_penalty);
	ClassRegistry::bind_method(D_METHOD("get_point_penalty", "idx"), &PolygonPathFinder::get_point_penalty);

	ClassRegistry::bind_method(D_METHOD("get_bounds"), &PolygonPathFinder::get_bounds);
	ClassRegistry::bind_method(D_METHOD("_set_data", "data"), &PolygonPathFinder::_set_data);
	ClassRegistry::bind_method(D_METHOD("_get_data"), &PolygonPathFinder::_get_data);

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "_set_data", "_get_data");
}
