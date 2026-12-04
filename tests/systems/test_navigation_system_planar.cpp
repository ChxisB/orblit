/**************************************************************************/
/*  test_navigation_system_planar.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_navigation_system_planar)

#include "modules/modules_enabled.gen.h" // For navigation 2D.

#ifdef MODULE_NAVIGATION_PLANAR_ENABLED

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "scene/planar/polygon_planar.h"
#include "scene/resources/planar/navigation_mesh_source_geometry_data_planar.h"
#include "scene/resources/planar/navigation_polygon.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/navigation_planar/navigation_path_query_parameters_planar.h"
#include "systems/navigation_planar/navigation_path_query_result_planar.h"
#include "systems/navigation_planar/navigation_system_planar.h"
#include "tests/signal_watcher.h"

namespace TestNavigationSystem2D {

// TODO: Find a more generic way to create `Callable` mocks.
class CallableMock : public Object {
	ORBLIT_CLASS(CallableMock, Object);

public:
	void function1(Variant arg0) {
		function1_calls++;
		function1_latest_arg0 = arg0;
	}

	unsigned function1_calls{ 0 };
	Variant function1_latest_arg0;
};

struct GreaterThan {
	bool operator()(int in_a_arg, int in_b_arg) const { return in_a_arg > in_b_arg; }
};

struct CompareArrayValues {
	const int *array;

	CompareArrayValues(const int *in_array) :
			array(in_array) {}

	bool operator()(uint32_t in_index_a, uint32_t in_index_b) const {
		return array[in_index_a] < array[in_index_b];
	}
};

struct RegisterHeapIndexes {
	uint32_t *indexes;

	RegisterHeapIndexes(uint32_t *in_indexes) :
			indexes(in_indexes) {}

	void operator()(uint32_t in_vector_index, uint32_t in_heap_index) {
		indexes[in_vector_index] = in_heap_index;
	}
};

TEST_SUITE("[Navigation2D]") {
	TEST_CASE("[NavigationSystem2D] Server should be empty when initialized") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();
		CHECK_EQ(navigation_system->get_maps().size(), 0);

		SUBCASE("'ProcessInfo' should report all counters empty as well") {
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_ACTIVE_MAPS), 0);
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_REGION_COUNT), 0);
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_AGENT_COUNT), 0);
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_LINK_COUNT), 0);
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_POLYGON_COUNT), 0);
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_EDGE_COUNT), 0);
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_EDGE_MERGE_COUNT), 0);
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_EDGE_CONNECTION_COUNT), 0);
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_EDGE_FREE_COUNT), 0);
		}
	}

	TEST_CASE("[NavigationSystem2D] Server should manage agent properly") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		RID agent = navigation_system->agent_create();
		CHECK(agent.is_valid());

		SUBCASE("'ProcessInfo' should not report dangling agent") {
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_AGENT_COUNT), 0);
		}

		SUBCASE("Setters/getters should work") {
			bool initial_avoidance_enabled = navigation_system->agent_get_avoidance_enabled(agent);
			navigation_system->agent_set_avoidance_enabled(agent, !initial_avoidance_enabled);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.

			CHECK_EQ(navigation_system->agent_get_avoidance_enabled(agent), !initial_avoidance_enabled);
			// TODO: Add remaining setters/getters once the missing getters are added.
		}

		SUBCASE("'ProcessInfo' should report agent with active map") {
			RID map = navigation_system->map_create();
			CHECK(map.is_valid());
			navigation_system->map_set_active(map, true);
			navigation_system->agent_set_map(agent, map);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_AGENT_COUNT), 1);
			navigation_system->agent_set_map(agent, RID());
			navigation_system->free_rid(map);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_AGENT_COUNT), 0);
		}

		navigation_system->free_rid(agent);
	}

	TEST_CASE("[NavigationSystem2D] Server should manage map properly") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		RID map;
		CHECK_FALSE(map.is_valid());

		SUBCASE("Queries against invalid map should return empty or invalid values") {
			MUTE_ERROR_PRINTING;
			CHECK_EQ(navigation_system->map_get_closest_point(map, Vector2(7, 7)), Vector2());
			CHECK_FALSE(navigation_system->map_get_closest_point_owner(map, Vector2(7, 7)).is_valid());
			CHECK_EQ(navigation_system->map_get_path(map, Vector2(7, 7), Vector2(8, 8), true).size(), 0);
			CHECK_EQ(navigation_system->map_get_path(map, Vector2(7, 7), Vector2(8, 8), false).size(), 0);

			Ref<NavigationPathQueryParameters2D> query_parameters;
			query_parameters.instantiate();
			query_parameters->set_map(map);
			query_parameters->set_start_position(Vector2(7, 7));
			query_parameters->set_target_position(Vector2(8, 8));
			Ref<NavigationPathQueryResult2D> query_result;
			query_result.instantiate();
			navigation_system->query_path(query_parameters, query_result);
			CHECK_EQ(query_result->get_path().size(), 0);
			CHECK_EQ(query_result->get_path_types().size(), 0);
			CHECK_EQ(query_result->get_path_rids().size(), 0);
			CHECK_EQ(query_result->get_path_owner_ids().size(), 0);
			UNMUTE_ERROR_PRINTING;
		}

		map = navigation_system->map_create();
		CHECK(map.is_valid());
		CHECK_EQ(navigation_system->get_maps().size(), 1);

		SUBCASE("'ProcessInfo' should not report inactive map") {
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_ACTIVE_MAPS), 0);
		}

		SUBCASE("Setters/getters should work") {
			navigation_system->map_set_cell_size(map, 0.55);
			navigation_system->map_set_edge_connection_margin(map, 0.66);
			navigation_system->map_set_link_connection_radius(map, 0.77);
			bool initial_use_edge_connections = navigation_system->map_get_use_edge_connections(map);
			navigation_system->map_set_use_edge_connections(map, !initial_use_edge_connections);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.

			CHECK_EQ(navigation_system->map_get_cell_size(map), doctest::Approx(0.55));
			CHECK_EQ(navigation_system->map_get_edge_connection_margin(map), doctest::Approx(0.66));
			CHECK_EQ(navigation_system->map_get_link_connection_radius(map), doctest::Approx(0.77));
			CHECK_EQ(navigation_system->map_get_use_edge_connections(map), !initial_use_edge_connections);
		}

		SUBCASE("'ProcessInfo' should report map iff active") {
			navigation_system->map_set_active(map, true);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK(navigation_system->map_is_active(map));
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_ACTIVE_MAPS), 1);
			navigation_system->map_set_active(map, false);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_ACTIVE_MAPS), 0);
		}

		SUBCASE("Number of agents should be reported properly") {
			RID agent = navigation_system->agent_create();
			CHECK(agent.is_valid());
			navigation_system->agent_set_map(agent, map);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->map_get_agents(map).size(), 1);
			navigation_system->free_rid(agent);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->map_get_agents(map).size(), 0);
		}

		SUBCASE("Number of links should be reported properly") {
			RID link = navigation_system->link_create();
			CHECK(link.is_valid());
			navigation_system->link_set_map(link, map);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->map_get_links(map).size(), 1);
			navigation_system->free_rid(link);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->map_get_links(map).size(), 0);
		}

		SUBCASE("Number of obstacles should be reported properly") {
			RID obstacle = navigation_system->obstacle_create();
			CHECK(obstacle.is_valid());
			navigation_system->obstacle_set_map(obstacle, map);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->map_get_obstacles(map).size(), 1);
			navigation_system->free_rid(obstacle);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->map_get_obstacles(map).size(), 0);
		}

		SUBCASE("Number of regions should be reported properly") {
			RID region = navigation_system->region_create();
			CHECK(region.is_valid());
			navigation_system->region_set_map(region, map);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->map_get_regions(map).size(), 1);
			navigation_system->free_rid(region);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->map_get_regions(map).size(), 0);
		}

		SUBCASE("Queries against empty map should return empty or invalid values") {
			navigation_system->map_set_active(map, true);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.

			MUTE_ERROR_PRINTING;
			CHECK_EQ(navigation_system->map_get_closest_point(map, Vector2(7, 7)), Vector2());
			CHECK_FALSE(navigation_system->map_get_closest_point_owner(map, Vector2(7, 7)).is_valid());
			CHECK_EQ(navigation_system->map_get_path(map, Vector2(7, 7), Vector2(8, 8), true).size(), 0);
			CHECK_EQ(navigation_system->map_get_path(map, Vector2(7, 7), Vector2(8, 8), false).size(), 0);

			Ref<NavigationPathQueryParameters2D> query_parameters;
			query_parameters.instantiate();
			query_parameters->set_map(map);
			query_parameters->set_start_position(Vector2(7, 7));
			query_parameters->set_target_position(Vector2(8, 8));
			Ref<NavigationPathQueryResult2D> query_result;
			query_result.instantiate();
			navigation_system->query_path(query_parameters, query_result);
			CHECK_EQ(query_result->get_path().size(), 0);
			CHECK_EQ(query_result->get_path_types().size(), 0);
			CHECK_EQ(query_result->get_path_rids().size(), 0);
			CHECK_EQ(query_result->get_path_owner_ids().size(), 0);
			UNMUTE_ERROR_PRINTING;

			navigation_system->map_set_active(map, false);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
		}

		navigation_system->free_rid(map);
		navigation_system->physics_process(0.0); // Give server some cycles to actually remove map.
		CHECK_EQ(navigation_system->get_maps().size(), 0);
	}

	TEST_CASE("[NavigationSystem2D] Server should manage link properly") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		RID link = navigation_system->link_create();
		CHECK(link.is_valid());

		SUBCASE("'ProcessInfo' should not report dangling link") {
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_LINK_COUNT), 0);
		}

		SUBCASE("Setters/getters should work") {
			bool initial_bidirectional = navigation_system->link_is_bidirectional(link);
			navigation_system->link_set_bidirectional(link, !initial_bidirectional);
			navigation_system->link_set_end_position(link, Vector2(7, 7));
			navigation_system->link_set_enter_cost(link, 0.55);
			navigation_system->link_set_navigation_layers(link, 6);
			navigation_system->link_set_owner_id(link, ObjectID((int64_t)7));
			navigation_system->link_set_start_position(link, Vector2(8, 8));
			navigation_system->link_set_travel_cost(link, 0.66);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.

			CHECK_EQ(navigation_system->link_is_bidirectional(link), !initial_bidirectional);
			CHECK_EQ(navigation_system->link_get_end_position(link), Vector2(7, 7));
			CHECK_EQ(navigation_system->link_get_enter_cost(link), doctest::Approx(0.55));
			CHECK_EQ(navigation_system->link_get_navigation_layers(link), 6);
			CHECK_EQ(navigation_system->link_get_owner_id(link), ObjectID((int64_t)7));
			CHECK_EQ(navigation_system->link_get_start_position(link), Vector2(8, 8));
			CHECK_EQ(navigation_system->link_get_travel_cost(link), doctest::Approx(0.66));
		}

		SUBCASE("'ProcessInfo' should report link with active map") {
			RID map = navigation_system->map_create();
			CHECK(map.is_valid());
			navigation_system->map_set_active(map, true);
			navigation_system->link_set_map(link, map);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_LINK_COUNT), 1);
			navigation_system->link_set_map(link, RID());
			navigation_system->free_rid(map);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_LINK_COUNT), 0);
		}

		navigation_system->free_rid(link);
	}

	TEST_CASE("[NavigationSystem2D] Server should manage obstacles properly") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		RID obstacle = navigation_system->obstacle_create();
		CHECK(obstacle.is_valid());

		// TODO: Add tests for setters/getters once getters are added.

		navigation_system->free_rid(obstacle);
	}

	TEST_CASE("[NavigationSystem2D] Server should manage regions properly") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		RID region = navigation_system->region_create();
		CHECK(region.is_valid());

		SUBCASE("'ProcessInfo' should not report dangling region") {
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_REGION_COUNT), 0);
		}

		SUBCASE("Setters/getters should work") {
			bool initial_use_edge_connections = navigation_system->region_get_use_edge_connections(region);
			navigation_system->region_set_enter_cost(region, 0.55);
			navigation_system->region_set_navigation_layers(region, 5);
			navigation_system->region_set_owner_id(region, ObjectID((int64_t)7));
			navigation_system->region_set_travel_cost(region, 0.66);
			navigation_system->region_set_use_edge_connections(region, !initial_use_edge_connections);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.

			CHECK_EQ(navigation_system->region_get_enter_cost(region), doctest::Approx(0.55));
			CHECK_EQ(navigation_system->region_get_navigation_layers(region), 5);
			CHECK_EQ(navigation_system->region_get_owner_id(region), ObjectID((int64_t)7));
			CHECK_EQ(navigation_system->region_get_travel_cost(region), doctest::Approx(0.66));
			CHECK_EQ(navigation_system->region_get_use_edge_connections(region), !initial_use_edge_connections);
		}

		SUBCASE("'ProcessInfo' should report region with active map") {
			RID map = navigation_system->map_create();
			CHECK(map.is_valid());
			navigation_system->map_set_active(map, true);
			navigation_system->region_set_map(region, map);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_REGION_COUNT), 1);
			navigation_system->region_set_map(region, RID());
			navigation_system->free_rid(map);
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			CHECK_EQ(navigation_system->get_process_info(NavigationSystem2D::INFO_REGION_COUNT), 0);
		}

		SUBCASE("Queries against empty region should return empty or invalid values") {
			MUTE_ERROR_PRINTING;
			CHECK_EQ(navigation_system->region_get_connections_count(region), 0);
			CHECK_EQ(navigation_system->region_get_connection_pathway_end(region, 55), Vector2());
			CHECK_EQ(navigation_system->region_get_connection_pathway_start(region, 55), Vector2());
			UNMUTE_ERROR_PRINTING;
		}

		navigation_system->free_rid(region);
	}

	// This test case does not check precise values on purpose - to not be too sensitivte.
	TEST_CASE("[NavigationSystem2D] Server should move agent properly") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		RID map = navigation_system->map_create();
		RID agent = navigation_system->agent_create();

		navigation_system->map_set_active(map, true);
		navigation_system->agent_set_map(agent, map);
		navigation_system->agent_set_avoidance_enabled(agent, true);
		navigation_system->agent_set_velocity(agent, Vector2(1, 1));
		CallableMock agent_avoidance_callback_mock;
		navigation_system->agent_set_avoidance_callback(agent, member_callable(&agent_avoidance_callback_mock, &CallableMock::function1));
		CHECK_EQ(agent_avoidance_callback_mock.function1_calls, 0);
		navigation_system->physics_process(0.0); // Give server some cycles to commit.
		CHECK_EQ(agent_avoidance_callback_mock.function1_calls, 1);
		CHECK_NE(agent_avoidance_callback_mock.function1_latest_arg0, Vector2(0, 0));

		navigation_system->free_rid(agent);
		navigation_system->free_rid(map);
	}

	// This test case does not check precise values on purpose - to not be too sensitivte.
	TEST_CASE("[NavigationSystem2D] Server should make agents avoid each other when avoidance enabled") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		RID map = navigation_system->map_create();
		RID agent_1 = navigation_system->agent_create();
		RID agent_2 = navigation_system->agent_create();

		navigation_system->map_set_active(map, true);

		navigation_system->agent_set_map(agent_1, map);
		navigation_system->agent_set_avoidance_enabled(agent_1, true);
		navigation_system->agent_set_position(agent_1, Vector2(0, 0));
		navigation_system->agent_set_radius(agent_1, 1);
		navigation_system->agent_set_velocity(agent_1, Vector2(1, 0));
		CallableMock agent_1_avoidance_callback_mock;
		navigation_system->agent_set_avoidance_callback(agent_1, member_callable(&agent_1_avoidance_callback_mock, &CallableMock::function1));

		navigation_system->agent_set_map(agent_2, map);
		navigation_system->agent_set_avoidance_enabled(agent_2, true);
		navigation_system->agent_set_position(agent_2, Vector2(2.5, 0.5));
		navigation_system->agent_set_radius(agent_2, 1);
		navigation_system->agent_set_velocity(agent_2, Vector2(-1, 0));
		CallableMock agent_2_avoidance_callback_mock;
		navigation_system->agent_set_avoidance_callback(agent_2, member_callable(&agent_2_avoidance_callback_mock, &CallableMock::function1));

		CHECK_EQ(agent_1_avoidance_callback_mock.function1_calls, 0);
		CHECK_EQ(agent_2_avoidance_callback_mock.function1_calls, 0);
		navigation_system->physics_process(0.0); // Give server some cycles to commit.
		CHECK_EQ(agent_1_avoidance_callback_mock.function1_calls, 1);
		CHECK_EQ(agent_2_avoidance_callback_mock.function1_calls, 1);
		Vector2 agent_1_safe_velocity = agent_1_avoidance_callback_mock.function1_latest_arg0;
		Vector2 agent_2_safe_velocity = agent_2_avoidance_callback_mock.function1_latest_arg0;
		CHECK_MESSAGE(agent_1_safe_velocity.x > 0, "agent 1 should move a bit along desired velocity (+X)");
		CHECK_MESSAGE(agent_2_safe_velocity.x < 0, "agent 2 should move a bit along desired velocity (-X)");
		CHECK_MESSAGE(agent_1_safe_velocity.y < 0, "agent 1 should move a bit to the side so that it avoids agent 2");
		CHECK_MESSAGE(agent_2_safe_velocity.y > 0, "agent 2 should move a bit to the side so that it avoids agent 1");

		navigation_system->free_rid(agent_2);
		navigation_system->free_rid(agent_1);
		navigation_system->free_rid(map);
	}

	TEST_CASE("[NavigationSystem2D] Server should make agents avoid dynamic obstacles when avoidance enabled") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		RID map = navigation_system->map_create();
		RID agent_1 = navigation_system->agent_create();
		RID obstacle_1 = navigation_system->obstacle_create();

		navigation_system->map_set_active(map, true);

		navigation_system->agent_set_map(agent_1, map);
		navigation_system->agent_set_avoidance_enabled(agent_1, true);
		navigation_system->agent_set_position(agent_1, Vector2(0, 0));
		navigation_system->agent_set_radius(agent_1, 1);
		navigation_system->agent_set_velocity(agent_1, Vector2(1, 0));
		CallableMock agent_1_avoidance_callback_mock;
		navigation_system->agent_set_avoidance_callback(agent_1, member_callable(&agent_1_avoidance_callback_mock, &CallableMock::function1));

		navigation_system->obstacle_set_map(obstacle_1, map);
		navigation_system->obstacle_set_avoidance_enabled(obstacle_1, true);
		navigation_system->obstacle_set_position(obstacle_1, Vector2(2.5, 0.5));
		navigation_system->obstacle_set_radius(obstacle_1, 1);

		CHECK_EQ(agent_1_avoidance_callback_mock.function1_calls, 0);
		navigation_system->physics_process(0.0); // Give server some cycles to commit.
		CHECK_EQ(agent_1_avoidance_callback_mock.function1_calls, 1);
		Vector2 agent_1_safe_velocity = agent_1_avoidance_callback_mock.function1_latest_arg0;
		CHECK_MESSAGE(agent_1_safe_velocity.x > 0, "Agent 1 should move a bit along desired velocity (+X).");
		CHECK_MESSAGE(agent_1_safe_velocity.y < 0, "Agent 1 should move a bit to the side so that it avoids obstacle.");

		navigation_system->free_rid(obstacle_1);
		navigation_system->free_rid(agent_1);
		navigation_system->free_rid(map);
		navigation_system->physics_process(0.0); // Give server some cycles to commit.
	}

	TEST_CASE("[NavigationSystem2D] Server should make agents avoid static obstacles when avoidance enabled") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		RID map = navigation_system->map_create();
		RID agent_1 = navigation_system->agent_create();
		RID agent_2 = navigation_system->agent_create();
		RID obstacle_1 = navigation_system->obstacle_create();

		navigation_system->map_set_active(map, true);

		navigation_system->agent_set_map(agent_1, map);
		navigation_system->agent_set_avoidance_enabled(agent_1, true);
		navigation_system->agent_set_radius(agent_1, 1.6); // Have hit the obstacle already.
		navigation_system->agent_set_velocity(agent_1, Vector2(1, 0));
		CallableMock agent_1_avoidance_callback_mock;
		navigation_system->agent_set_avoidance_callback(agent_1, member_callable(&agent_1_avoidance_callback_mock, &CallableMock::function1));

		navigation_system->agent_set_map(agent_2, map);
		navigation_system->agent_set_avoidance_enabled(agent_2, true);
		navigation_system->agent_set_radius(agent_2, 1.4); // Haven't hit the obstacle yet.
		navigation_system->agent_set_velocity(agent_2, Vector2(1, 0));
		CallableMock agent_2_avoidance_callback_mock;
		navigation_system->agent_set_avoidance_callback(agent_2, member_callable(&agent_2_avoidance_callback_mock, &CallableMock::function1));

		navigation_system->obstacle_set_map(obstacle_1, map);
		navigation_system->obstacle_set_avoidance_enabled(obstacle_1, true);
		PackedVector2Array obstacle_1_vertices;

		SUBCASE("Static obstacles should work on ground level") {
			navigation_system->agent_set_position(agent_1, Vector2(0, 0));
			navigation_system->agent_set_position(agent_2, Vector2(0, 5));
			obstacle_1_vertices.push_back(Vector2(1.5, 0.5));
			obstacle_1_vertices.push_back(Vector2(1.5, 4.5));
		}

		navigation_system->obstacle_set_vertices(obstacle_1, obstacle_1_vertices);

		CHECK_EQ(agent_1_avoidance_callback_mock.function1_calls, 0);
		CHECK_EQ(agent_2_avoidance_callback_mock.function1_calls, 0);
		navigation_system->physics_process(0.0); // Give server some cycles to commit.
		CHECK_EQ(agent_1_avoidance_callback_mock.function1_calls, 1);
		CHECK_EQ(agent_2_avoidance_callback_mock.function1_calls, 1);
		Vector2 agent_1_safe_velocity = agent_1_avoidance_callback_mock.function1_latest_arg0;
		Vector2 agent_2_safe_velocity = agent_2_avoidance_callback_mock.function1_latest_arg0;
		CHECK_MESSAGE(agent_1_safe_velocity.x > 0, "Agent 1 should move a bit along desired velocity (+X).");
		CHECK_MESSAGE(agent_1_safe_velocity.y < 0, "Agent 1 should move a bit to the side so that it avoids obstacle.");
		CHECK_MESSAGE(agent_2_safe_velocity.x > 0, "Agent 2 should move a bit along desired velocity (+X).");
		CHECK_MESSAGE(agent_2_safe_velocity.y == 0, "Agent 2 should not move to the side.");

		navigation_system->free_rid(obstacle_1);
		navigation_system->free_rid(agent_2);
		navigation_system->free_rid(agent_1);
		navigation_system->free_rid(map);
		navigation_system->physics_process(0.0); // Give server some cycles to commit.
	}

	TEST_CASE("[NavigationSystem2D][Stage] Server should be able to parse geometry") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		// Prepare scene tree with simple mesh to serve as an input geometry.
		Entity2D *node_2d = heap_new(Entity2D);
		Stage::get_singleton()->get_root()->add_child(node_2d);
		Polygon2D *polygon = heap_new(Polygon2D);
		polygon->set_polygon(PackedVector2Array({ Vector2(200.0, 200.0), Vector2(400.0, 200.0), Vector2(400.0, 400.0), Vector2(200.0, 400.0) }));
		node_2d->add_child(polygon);

		// TODO: Use MeshInstance2D as well?

		Ref<NavigationPolygon> navigation_polygon;
		navigation_polygon.instantiate();
		Ref<NavigationMeshSourceGeometryData2D> source_geometry;
		source_geometry.instantiate();
		CHECK_EQ(source_geometry->get_traversable_outlines().size(), 0);
		CHECK_EQ(source_geometry->get_obstruction_outlines().size(), 0);

		navigation_system->parse_source_geometry_data(navigation_polygon, source_geometry, polygon);
		CHECK_EQ(source_geometry->get_traversable_outlines().size(), 0);
		REQUIRE_EQ(source_geometry->get_obstruction_outlines().size(), 1);
		CHECK_EQ(((PackedVector2Array)source_geometry->get_obstruction_outlines()[0]).size(), 4);

		SUBCASE("By default, parsing should remove any data that was parsed before") {
			navigation_system->parse_source_geometry_data(navigation_polygon, source_geometry, polygon);
			CHECK_EQ(source_geometry->get_traversable_outlines().size(), 0);
			REQUIRE_EQ(source_geometry->get_obstruction_outlines().size(), 1);
			CHECK_EQ(((PackedVector2Array)source_geometry->get_obstruction_outlines()[0]).size(), 4);
		}

		SUBCASE("Parsed geometry should be extendible with other geometry") {
			source_geometry->merge(source_geometry); // Merging with itself.
			CHECK_EQ(source_geometry->get_traversable_outlines().size(), 0);
			REQUIRE_EQ(source_geometry->get_obstruction_outlines().size(), 2);
			const PackedVector2Array obstruction_outline_1 = source_geometry->get_obstruction_outlines()[0];
			const PackedVector2Array obstruction_outline_2 = source_geometry->get_obstruction_outlines()[1];
			REQUIRE_EQ(obstruction_outline_1.size(), 4);
			REQUIRE_EQ(obstruction_outline_2.size(), 4);
			CHECK_EQ(obstruction_outline_1[0], obstruction_outline_2[0]);
			CHECK_EQ(obstruction_outline_1[1], obstruction_outline_2[1]);
			CHECK_EQ(obstruction_outline_1[2], obstruction_outline_2[2]);
			CHECK_EQ(obstruction_outline_1[3], obstruction_outline_2[3]);
		}

		heap_delete(polygon);
		heap_delete(node_2d);
	}

	// This test case uses only public APIs on purpose - other test cases use simplified baking.
	TEST_CASE("[NavigationSystem2D][Stage] Server should be able to bake map correctly") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		// Prepare scene tree with simple mesh to serve as an input geometry.
		Entity2D *node_2d = heap_new(Entity2D);
		Stage::get_singleton()->get_root()->add_child(node_2d);
		Polygon2D *polygon = heap_new(Polygon2D);
		polygon->set_polygon(PackedVector2Array({ Vector2(-200.0, -200.0), Vector2(200.0, -200.0), Vector2(200.0, 200.0), Vector2(-200.0, 200.0) }));
		node_2d->add_child(polygon);

		// TODO: Use MeshInstance2D as well?

		// Prepare anything necessary to bake navigation polygon.
		RID map = navigation_system->map_create();
		RID region = navigation_system->region_create();
		Ref<NavigationPolygon> navigation_polygon;
		navigation_polygon.instantiate();
		navigation_polygon->add_outline(PackedVector2Array({ Vector2(-1000.0, -1000.0), Vector2(1000.0, -1000.0), Vector2(1000.0, 1000.0), Vector2(-1000.0, 1000.0) }));
		navigation_system->map_set_active(map, true);
		navigation_system->map_set_use_async_iterations(map, false);
		navigation_system->region_set_use_async_iterations(region, false);
		navigation_system->region_set_map(region, map);
		navigation_system->region_set_navigation_polygon(region, navigation_polygon);
		navigation_system->physics_process(0.0); // Give server some cycles to commit.

		CHECK_EQ(navigation_polygon->get_polygon_count(), 0);
		CHECK_EQ(navigation_polygon->get_vertices().size(), 0);
		CHECK_EQ(navigation_polygon->get_outline_count(), 1);

		Ref<NavigationMeshSourceGeometryData2D> source_geometry;
		source_geometry.instantiate();
		navigation_system->parse_source_geometry_data(navigation_polygon, source_geometry, node_2d);
		navigation_system->bake_from_source_geometry_data(navigation_polygon, source_geometry, Callable());
		// FIXME: The above line should trigger the update (line below) under the hood.
		navigation_system->region_set_navigation_polygon(region, navigation_polygon); // Force update.
		CHECK_EQ(navigation_polygon->get_polygon_count(), 4);
		CHECK_EQ(navigation_polygon->get_vertices().size(), 8);
		CHECK_EQ(navigation_polygon->get_outline_count(), 1);

		SUBCASE("Map should emit signal and take newly baked navigation mesh into account") {
			SIGNAL_WATCH(navigation_system, "map_changed");
			SIGNAL_CHECK_FALSE("map_changed");
			navigation_system->physics_process(0.0); // Give server some cycles to commit.
			SIGNAL_CHECK("map_changed", { { map } });
			SIGNAL_UNWATCH(navigation_system, "map_changed");
			CHECK_NE(navigation_system->map_get_closest_point(map, Vector2(0, 0)), Vector2(0, 0));
		}

		navigation_system->free_rid(region);
		navigation_system->free_rid(map);
		navigation_system->physics_process(0.0); // Give server some cycles to commit.

		heap_delete(polygon);
		heap_delete(node_2d);
	}

	// This test case does not check precise values on purpose - to not be too sensitivte.
	TEST_CASE("[NavigationSystem2D] Server should respond to queries against valid map properly") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();
		Ref<NavigationPolygon> navigation_polygon;
		navigation_polygon.instantiate();
		Ref<NavigationMeshSourceGeometryData2D> source_geometry;
		source_geometry.instantiate();

		navigation_polygon->add_outline(PackedVector2Array({ Vector2(-1000.0, -1000.0), Vector2(1000.0, -1000.0), Vector2(1000.0, 1000.0), Vector2(-1000.0, 1000.0) }));

		// TODO: Other input?
		source_geometry->add_obstruction_outline(PackedVector2Array({ Vector2(-200.0, -200.0), Vector2(200.0, -200.0), Vector2(200.0, 200.0), Vector2(-200.0, 200.0) }));

		navigation_system->bake_from_source_geometry_data(navigation_polygon, source_geometry, Callable());
		CHECK_NE(navigation_polygon->get_polygon_count(), 0);
		CHECK_NE(navigation_polygon->get_vertices().size(), 0);
		CHECK_NE(navigation_polygon->get_outline_count(), 0);

		RID map = navigation_system->map_create();
		RID region = navigation_system->region_create();
		navigation_system->map_set_active(map, true);
		navigation_system->map_set_use_async_iterations(map, false);
		navigation_system->region_set_use_async_iterations(region, false);
		navigation_system->region_set_map(region, map);
		navigation_system->region_set_navigation_polygon(region, navigation_polygon);
		navigation_system->physics_process(0.0); // Give server some cycles to commit.

		SUBCASE("Simple queries should return non-default values") {
			CHECK_NE(navigation_system->map_get_closest_point(map, Vector2(0.0, 0.0)), Vector2(0, 0));
			CHECK(navigation_system->map_get_closest_point_owner(map, Vector2(0.0, 0.0)).is_valid());
			CHECK_NE(navigation_system->map_get_path(map, Vector2(0, 0), Vector2(10, 10), true).size(), 0);
			CHECK_NE(navigation_system->map_get_path(map, Vector2(0, 0), Vector2(10, 10), false).size(), 0);
		}

		SUBCASE("Elaborate query with 'CORRIDORFUNNEL' post-processing should yield non-empty result") {
			Ref<NavigationPathQueryParameters2D> query_parameters;
			query_parameters.instantiate();
			query_parameters->set_map(map);
			query_parameters->set_start_position(Vector2(0, 0));
			query_parameters->set_target_position(Vector2(10, 10));
			query_parameters->set_path_postprocessing(NavigationPathQueryParameters2D::PATH_POSTPROCESSING_CORRIDORFUNNEL);
			Ref<NavigationPathQueryResult2D> query_result;
			query_result.instantiate();
			navigation_system->query_path(query_parameters, query_result);
			CHECK_NE(query_result->get_path().size(), 0);
			CHECK_NE(query_result->get_path_types().size(), 0);
			CHECK_NE(query_result->get_path_rids().size(), 0);
			CHECK_NE(query_result->get_path_owner_ids().size(), 0);
		}

		SUBCASE("Elaborate query with 'EDGECENTERED' post-processing should yield non-empty result") {
			Ref<NavigationPathQueryParameters2D> query_parameters;
			query_parameters.instantiate();
			query_parameters->set_map(map);
			query_parameters->set_start_position(Vector2(10, 10));
			query_parameters->set_target_position(Vector2(0, 0));
			query_parameters->set_path_postprocessing(NavigationPathQueryParameters2D::PATH_POSTPROCESSING_EDGECENTERED);
			Ref<NavigationPathQueryResult2D> query_result;
			query_result.instantiate();
			navigation_system->query_path(query_parameters, query_result);
			CHECK_NE(query_result->get_path().size(), 0);
			CHECK_NE(query_result->get_path_types().size(), 0);
			CHECK_NE(query_result->get_path_rids().size(), 0);
			CHECK_NE(query_result->get_path_owner_ids().size(), 0);
		}

		SUBCASE("Elaborate query with non-matching navigation layer mask should yield empty result") {
			Ref<NavigationPathQueryParameters2D> query_parameters;
			query_parameters.instantiate();
			query_parameters->set_map(map);
			query_parameters->set_start_position(Vector2(10, 10));
			query_parameters->set_target_position(Vector2(0, 0));
			query_parameters->set_navigation_layers(2);
			Ref<NavigationPathQueryResult2D> query_result;
			query_result.instantiate();
			navigation_system->query_path(query_parameters, query_result);
			CHECK_EQ(query_result->get_path().size(), 0);
			CHECK_EQ(query_result->get_path_types().size(), 0);
			CHECK_EQ(query_result->get_path_rids().size(), 0);
			CHECK_EQ(query_result->get_path_owner_ids().size(), 0);
		}

		SUBCASE("Elaborate query without metadata flags should yield path only") {
			Ref<NavigationPathQueryParameters2D> query_parameters;
			query_parameters.instantiate();
			query_parameters->set_map(map);
			query_parameters->set_start_position(Vector2(10, 10));
			query_parameters->set_target_position(Vector2(0, 0));
			query_parameters->set_metadata_flags(0);
			Ref<NavigationPathQueryResult2D> query_result;
			query_result.instantiate();
			navigation_system->query_path(query_parameters, query_result);
			CHECK_NE(query_result->get_path().size(), 0);
			CHECK_EQ(query_result->get_path_types().size(), 0);
			CHECK_EQ(query_result->get_path_rids().size(), 0);
			CHECK_EQ(query_result->get_path_owner_ids().size(), 0);
		}

		navigation_system->free_rid(region);
		navigation_system->free_rid(map);
		navigation_system->physics_process(0.0); // Give server some cycles to commit.
	}

	TEST_CASE("[NavigationSystem2D] Server should publish a map build still running when async iterations are turned off") {
		NavigationSystem2D *navigation_system = NavigationSystem2D::get_singleton();

		// Many separate quads keep the map build busy matching their free edges.
		constexpr int quad_count = 1000;
		Ref<NavigationPolygon> navigation_polygon;
		navigation_polygon.instantiate();
		Vector<Vector2> vertices;
		for (int i = 0; i < quad_count; i++) {
			const real_t x = i * 20.0;
			vertices.append_array({ Vector2(x, 0), Vector2(x + 10, 0), Vector2(x + 10, 10), Vector2(x, 10) });
		}
		navigation_polygon->set_vertices(vertices);
		for (int i = 0; i < quad_count; i++) {
			navigation_polygon->add_polygon({ i * 4, i * 4 + 1, i * 4 + 2, i * 4 + 3 });
		}

		RID map = navigation_system->map_create();
		RID region = navigation_system->region_create();
		navigation_system->map_set_active(map, true);
		navigation_system->map_set_use_async_iterations(map, true);
		navigation_system->region_set_use_async_iterations(region, false);
		navigation_system->region_set_map(region, map);
		navigation_system->region_set_navigation_polygon(region, navigation_polygon);
		navigation_system->physics_process(0.0); // Starts the build on a worker thread.

		navigation_system->map_set_use_async_iterations(map, false);
		for (int tries = 0; tries < 5000 && navigation_system->map_get_iteration_id(map) == 0; tries++) {
			OS::get_singleton()->delay_usec(1000);
			navigation_system->physics_process(0.0);
		}
		CHECK_NE(navigation_system->map_get_iteration_id(map), 0);

		navigation_system->free_rid(region);
		navigation_system->free_rid(map);
		navigation_system->physics_process(0.0); // Give server some cycles to commit.
	}

	TEST_CASE("[NavigationSystem2D] Server should simplify path properly") {
		real_t simplify_epsilon = 0.2;
		Vector<Vector2> source_path;
		source_path.resize(7);
		source_path.write[0] = Vector2(0.0, 0.0);
		source_path.write[1] = Vector2(0.0, 1.0); // This point needs to go.
		source_path.write[2] = Vector2(0.0, 2.0); // This point needs to go.
		source_path.write[3] = Vector2(0.0, 2.0);
		source_path.write[4] = Vector2(2.0, 3.0);
		source_path.write[5] = Vector2(2.5, 4.0); // This point needs to go.
		source_path.write[6] = Vector2(3.0, 5.0);
		Vector<Vector2> simplified_path = NavigationSystem2D::get_singleton()->simplify_path(source_path, simplify_epsilon);
		CHECK_EQ(simplified_path.size(), 4);
	}
}

} // namespace TestNavigationSystem2D

#endif // MODULE_NAVIGATION_PLANAR_ENABLED
