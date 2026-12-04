/**************************************************************************/
/*  test_astar.cpp                                                        */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_astar)

#include "core/math/a_star.h"
#include "core/math/random_pcg.h"

namespace TestAStar {

// Three points form a triangle and a fourth hangs off one corner on a spur:
// the links are A-B, A-C, B-C and Spur-A. The hop from A straight to C costs ten
// times as much as any other hop, so the best route from A to C detours through B.
// Hop costs are far above the distance heuristic, so the heuristic cannot change a route.
class PricedTriangle final : public AStar3D {
public:
	static constexpr int64_t A = 0;
	static constexpr int64_t B = 1;
	static constexpr int64_t C = 2;
	static constexpr int64_t Spur = 3;

	PricedTriangle() {
		add_point(A, Vector3(0, 0, 0));
		add_point(B, Vector3(1, 0, 0));
		add_point(C, Vector3(0, 1, 0));
		add_point(Spur, Vector3(0, 0, 1));
		connect_points(A, B);
		connect_points(A, C);
		connect_points(B, C);
		connect_points(Spur, A);
	}

	real_t _compute_cost(int64_t in_from_id, int64_t in_to_id) override {
		return (in_from_id == A && in_to_id == C) ? 1000 : 100;
	}
};

// Adds points 1 to 4 on a small grid. Tests that only look at links use these.
void add_numbered_points(AStar3D &in_graph) {
	in_graph.add_point(1, Vector3(0, 0, 0));
	in_graph.add_point(2, Vector3(0, 1, 0));
	in_graph.add_point(3, Vector3(1, 1, 0));
	in_graph.add_point(4, Vector3(2, 0, 0));
}

// Adds points 0 to 4 at one spot. The random tests only look at links, never at positions.
void add_points_at_origin(AStar3D &in_graph) {
	for (int64_t id = 0; id < 5; id++) {
		in_graph.add_point(id, Vector3(0, 0, 0));
	}
}

struct RandomEdit {
	int64_t from;
	int64_t to;
	bool connect;
};

// Draws a one way link edit between points 0 to 4. `to` is only drawn from 0 to 3
// and a clash with `from` becomes point 4, so a point never links to itself.
RandomEdit draw_random_edit(RandomPCG &in_random) {
	RandomEdit edit;
	edit.from = in_random.rand() % 5;
	edit.to = in_random.rand() % 4;
	if (edit.from == edit.to) {
		edit.to = 4;
	}
	edit.connect = in_random.rand() % 2 == 1;
	return edit;
}

TEST_CASE("[AStar3D] Routes detour around the expensive hop") {
	struct Route {
		int64_t from;
		int64_t to;
		Vector<int64_t> expected;
	};
	const Route routes[] = {
		{ PricedTriangle::A, PricedTriangle::C, { PricedTriangle::A, PricedTriangle::B, PricedTriangle::C } },
		{ PricedTriangle::Spur, PricedTriangle::C, { PricedTriangle::Spur, PricedTriangle::A, PricedTriangle::B, PricedTriangle::C } },
	};

	PricedTriangle graph;
	for (const Route &route : routes) {
		CHECK_EQ(graph.get_id_path(route.from, route.to), route.expected);
	}
}

TEST_CASE("[AStar3D] A link can run one way or both ways") {
	AStar3D graph;
	add_numbered_points(graph);
	graph.connect_points(1, 2, true);
	graph.connect_points(1, 3, true);
	graph.connect_points(1, 4, false);

	struct Query {
		int64_t from;
		int64_t to;
		bool either_direction;
		bool expected;
	};
	const Query queries[] = {
		{ 2, 1, true, true },
		{ 2, 1, false, true },
		// Only the link from 1 to 4 exists, so 4 to 1 counts only when either direction is allowed.
		{ 4, 1, true, true },
		{ 1, 4, false, true },
		{ 4, 1, false, false },
	};
	for (const Query &query : queries) {
		const bool connected = graph.are_points_connected(query.from, query.to, query.either_direction);
		CHECK_MESSAGE(connected == query.expected, vformat("Points %d and %d, either direction allowed: %s.", query.from, query.to, query.either_direction));
	}
}

TEST_CASE("[AStar3D] Making and breaking links changes what each point reaches") {
	AStar3D graph;
	add_numbered_points(graph);
	graph.connect_points(1, 2, true);
	graph.connect_points(1, 3, true);
	graph.connect_points(1, 4, false);

	// Each step names the edit and how many links leave points 1 to 4 afterwards.
	struct Step {
		bool connect;
		int64_t from;
		int64_t to;
		bool both_ways;
		int links_out[4];
	};
	const Step steps[] = {
		{ false, 1, 2, true, { 2, 0, 1, 0 } },
		// The link ran from 1 to 4, so removing 4 to 1 one way finds nothing to remove.
		{ false, 4, 1, false, { 2, 0, 1, 0 } },
		{ false, 4, 1, true, { 1, 0, 1, 0 } },
		{ true, 2, 3, false, { 1, 1, 1, 0 } },
		{ true, 2, 3, true, { 1, 1, 2, 0 } },
		{ false, 2, 3, false, { 1, 0, 2, 0 } },
		{ true, 4, 3, true, { 1, 0, 3, 1 } },
		{ false, 3, 4, false, { 1, 0, 2, 1 } },
	};

	CHECK(graph.get_point_connections(1).size() == 3);
	CHECK(graph.get_point_connections(2).size() == 1);
	CHECK(graph.get_point_connections(3).size() == 1);
	CHECK(graph.get_point_connections(4).size() == 0);

	int step_number = 0;
	for (const Step &step : steps) {
		step_number++;
		if (step.connect) {
			graph.connect_points(step.from, step.to, step.both_ways);
		} else {
			graph.disconnect_points(step.from, step.to, step.both_ways);
		}
		for (int point = 0; point < 4; point++) {
			const int links = graph.get_point_connections(point + 1).size();
			CHECK_MESSAGE(links == step.links_out[point], vformat("After step %d point %d has %d links, expected %d.", step_number, point + 1, links, step.links_out[point]));
		}
	}

	graph.remove_point(3);
	CHECK(graph.get_point_connections(1).size() == 0);
	CHECK(graph.get_point_connections(2).size() == 0);
	CHECK(graph.get_point_connections(4).size() == 0);
}

TEST_CASE("[AStar3D] Closest position on the links") {
	AStar3D graph;
	graph.add_point(0, Vector3(0, -1, 0));
	graph.add_point(1, Vector3(0, 0, 0));
	graph.add_point(2, Vector3(0, 1, 0));
	graph.add_point(3, Vector3(2, 1, 0));
	graph.add_point(4, Vector3(2, 0, 0));

	graph.connect_points(2, 3);
	CHECK(graph.get_closest_position_in_segment(Vector3(0.5, 0.5, 0)) == Vector3(0.5, 1, 0));

	// A link stays a segment until both of its directions are gone. Linking 1 and 4 both
	// ways and then removing 1 to 4 leaves the segment, while the same for 3 and 4 removes it.
	graph.connect_points(3, 4);
	graph.connect_points(0, 3);
	graph.connect_points(1, 4);
	graph.disconnect_points(1, 4, false);
	graph.disconnect_points(4, 3, false);
	graph.disconnect_points(3, 4, false);

	struct Probe {
		Vector3 point;
		Vector3 closest;
	};
	const Probe probes[] = {
		{ Vector3(2, 0.5, 0), Vector3(1.75, 0.75, 0) },
		{ Vector3(-1, 0.2, 0), Vector3(0, 0, 0) },
		{ Vector3(3, 2, 0), Vector3(2, 1, 0) },
	};
	for (const Probe &probe : probes) {
		const Vector3 closest = graph.get_closest_position_in_segment(probe.point);
		CHECK_MESSAGE(closest == probe.closest, vformat("Closest to %s is %s, expected %s.", String(probe.point), String(closest), String(probe.closest)));
	}
}

TEST_CASE("[AStar3D] A one way link reads back as the last edit made to it") {
	AStar3D graph;
	add_points_at_origin(graph);

	RandomPCG random;
	random.seed(0);
	for (int i = 0; i < 20000; i++) {
		const RandomEdit edit = draw_random_edit(random);
		if (edit.connect) {
			graph.connect_points(edit.from, edit.to, false);
			CHECK(graph.are_points_connected(edit.from, edit.to, false));
		} else {
			graph.disconnect_points(edit.from, edit.to, false);
			CHECK_FALSE(graph.are_points_connected(edit.from, edit.to, false));
		}
	}
}

TEST_CASE("[AStar3D] Removing a point removes every link to it") {
	AStar3D graph;
	RandomPCG random;
	random.seed(0);

	for (int round = 0; round < 20000; round++) {
		graph.clear();
		add_points_at_origin(graph);
		for (int edit_number = 0; edit_number < 10; edit_number++) {
			const RandomEdit edit = draw_random_edit(random);
			if (edit.connect) {
				graph.connect_points(edit.from, edit.to, false);
			} else {
				graph.disconnect_points(edit.from, edit.to, false);
			}
		}

		graph.remove_point(0);
		// The set of segments is private. Asking about either direction reads it, so a
		// link left behind for the removed point would show up here.
		for (int64_t other = 1; other < 5; other++) {
			CHECK_FALSE(graph.are_points_connected(0, other, true));
		}
	}
}

TEST_CASE("[AStar3D] A disabled start point has no path") {
	AStar3D graph;
	const Vector3 start_position(0, 0, 0);
	const Vector3 end_position(0, 1, 0);
	graph.add_point(1, start_position);
	graph.add_point(2, end_position);
	graph.connect_points(1, 2);

	const Vector<int64_t> only_start{ 1 };
	const Vector<int64_t> start_then_end{ 1, 2 };
	CHECK_EQ(graph.get_id_path(1, 1), only_start);
	CHECK_EQ(graph.get_id_path(1, 2), start_then_end);
	CHECK_EQ(graph.get_point_path(1, 1), Vector<Vector3>{ start_position });
	CHECK_EQ(graph.get_point_path(1, 2), Vector<Vector3>{ start_position, end_position });

	graph.set_point_disabled(1, true);

	CHECK(graph.get_id_path(1, 1).is_empty());
	CHECK(graph.get_id_path(1, 2).is_empty());
	CHECK(graph.get_point_path(1, 1).is_empty());
	CHECK(graph.get_point_path(1, 2).is_empty());
}

} // namespace TestAStar
