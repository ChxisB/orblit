/**************************************************************************/
/*  test_swarm_debugger.h                                                 */

#pragma once

#include "../swarm_debugger.h"
#include "test_swarm_parallel.h"

#ifdef TOOLS_ENABLED
#include "../editor/swarm_debugger_panel.h"

#include "scene/ui/tree.h"
#endif

#include "tests/test_macros.h"

namespace TestSwarmDebugger {

using TestSwarmSchedule::make_mote;
using TestSwarmSchedule::make_parts;
using TestSwarmSchedule::Parts;

static Ref<SwarmSchedule> make_scene(const Parts &in_parts) {
	(void)make_mote(in_parts, { in_parts.position });
	(void)make_mote(in_parts, { in_parts.position });
	for (int i = 0; i < 3; i++) {
		(void)make_mote(in_parts, { in_parts.position, in_parts.velocity });
	}
	const MoteId gone = make_mote(in_parts, { in_parts.velocity });
	in_parts.world->destroy_mote(gone);
	const Ref<SwarmSchedule> schedule = TestSwarmSchedule::make_schedule(in_parts.world);
	CHECK(TestSwarmParallel::add_parallel(*schedule.ptr(), "move", { in_parts.position, in_parts.velocity }, { in_parts.position }, TestSwarmParallel::idle()));
	CHECK(TestSwarmSchedule::add(*schedule.ptr(), in_parts, "report", PHASE_POST_UPDATE, TestSwarmParallel::idle()));
	return schedule;
}

TEST_CASE("[SwarmDebugger] A snapshot lists the motes, the tables that are not empty and the systems") {
	const Parts parts = make_parts();
	const Ref<SwarmSchedule> schedule = make_scene(parts);
	const Array snapshot = SwarmDebugger::make_snapshot(*schedule.ptr());
	REQUIRE(snapshot.size() == 4);
	CHECK(int(snapshot[0]) == 5);
	CHECK(bool(snapshot[1]));

	const Array tables = snapshot[2];
	REQUIRE(tables.size() == 2);
	CHECK(Array(tables[0]) == Array({ "Position", 2 }));
	CHECK(Array(tables[1]) == Array({ "Position, Velocity", 3 }));

	const Array systems = snapshot[3];
	REQUIRE(systems.size() == 2);
	CHECK(Array(systems[0]) == Array({ "move", int(PHASE_UPDATE), true, 0 }));
	CHECK(Array(systems[1]) == Array({ "report", int(PHASE_POST_UPDATE), false, 0 }));
}

TEST_CASE("[SwarmDebugger] A snapshot says when parallel systems are off") {
	const Parts parts = make_parts();
	const Ref<SwarmSchedule> schedule = make_scene(parts);
	schedule->set_parallel_enabled(false);
	CHECK_FALSE(bool(SwarmDebugger::make_snapshot(*schedule.ptr())[1]));
}

#ifdef TOOLS_ENABLED
static Tree *find_tree(SwarmDebuggerPanel *in_panel, int in_index) {
	const TypedArray<Entity> trees = in_panel->find_children("*", "Tree", true, false);
	return Object::cast_to<Tree>(trees[in_index]);
}

TEST_CASE("[Stage] The Swarm tab shows a snapshot and says when there is none") {
	SwarmDebuggerPanel *panel = heap_new(SwarmDebuggerPanel(Callable()));
	Tree *tables = find_tree(panel, 0);
	Tree *systems = find_tree(panel, 1);
	REQUIRE(tables != nullptr);
	REQUIRE(systems != nullptr);
	CHECK(tables->get_root()->get_child_count() == 0);

	const Parts parts = make_parts();
	const Ref<SwarmSchedule> schedule = make_scene(parts);
	panel->set_snapshot(SwarmDebugger::make_snapshot(*schedule.ptr()));
	REQUIRE(tables->get_root()->get_child_count() == 2);
	CHECK(tables->get_root()->get_child(1)->get_text(0) == "Position, Velocity");
	CHECK(tables->get_root()->get_child(1)->get_text(1) == "3");
	REQUIRE(systems->get_root()->get_child_count() == 2);
	CHECK(systems->get_root()->get_child(0)->get_text(0) == "move");
	CHECK(systems->get_root()->get_child(0)->get_text(2) == "Parallel");
	CHECK(systems->get_root()->get_child(1)->get_text(2) == "Alone");

	panel->set_snapshot(Array());
	CHECK(tables->get_root()->get_child_count() == 0);
	CHECK(systems->get_root()->get_child_count() == 0);
	heap_delete(panel);
}
#endif

} // namespace TestSwarmDebugger
