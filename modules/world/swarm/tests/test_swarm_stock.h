/**************************************************************************/
/*  test_swarm_stock.h                                                    */

#pragma once

#include "../swarm_lifetime_system.h"
#include "../swarm_motion_system.h"
#include "../swarm_source.h"
#include "swarm_error_counter.h"
#include "test_swarm_schedule.h"

#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "scene/spatial/entity_spatial.h"
#include "tests/test_macros.h"

namespace TestSwarmStock {

using TestSwarmSchedule::make_mote;
using TestSwarmSchedule::make_parts;
using TestSwarmSchedule::make_schedule;
using TestSwarmSchedule::Parts;
using TestSwarmSupport::ErrorCounter;

// Enough rows for several jobs in one table.
constexpr uint32_t MANY = SwarmSchedule::JOB_ROWS * 3 + 17;

static Ref<SwarmMotionSystem> make_motion(const String &in_position, const String &in_velocity) {
	Ref<SwarmMotionSystem> system;
	system.instantiate();
	system->set_position_source(in_position);
	system->set_velocity_source(in_velocity);
	return system;
}

static Ref<SwarmLifetimeSystem> make_lifetime(const String &in_remaining) {
	Ref<SwarmLifetimeSystem> system;
	system.instantiate();
	system->set_remaining_source(in_remaining);
	return system;
}

static int64_t bits(MoteId in_mote) {
	return int64_t(in_mote.get_bits());
}

TEST_CASE("[SwarmStock] A motion system moves the motes a script asked for, and is parallel") {
	const Parts parts = make_parts();
	const ComponentId frozen = parts.world->register_schema("Frozen", {});
	const MoteId moving = make_mote(parts, { parts.position, parts.velocity });
	const MoteId held = make_mote(parts, { parts.position, parts.velocity, frozen });
	const MoteId still = make_mote(parts, { parts.position });
	*parts.world->get_component<Vector3>(moving, parts.velocity) = Vector3(1, 2, 4);
	*parts.world->get_component<Vector3>(held, parts.velocity) = Vector3(1, 2, 4);

	const Ref<SwarmSchedule> schedule = make_schedule(parts.world);
	Dictionary options;
	options["without"] = PackedStringArray({ "Frozen" });
	CHECK(schedule->script_add_system("move", make_motion("Position.value", "Velocity.value"), options));
	REQUIRE(schedule->get_system_count() == 1);
	CHECK(schedule->is_system_parallel(0));

	schedule->run_phase(PHASE_UPDATE, 0.5);
	schedule->run_phase(PHASE_UPDATE, 0.5);
	CHECK(*parts.world->get_component<Vector3>(moving, parts.position) == Vector3(1, 2, 4));
	CHECK(*parts.world->get_component<Vector3>(held, parts.position) == Vector3());
	CHECK(*parts.world->get_component<Vector3>(still, parts.position) == Vector3());
}

TEST_CASE("[SwarmStock] A motion system moves a Vector2 inside a wider component and the origin of a Transform3D") {
	Ref<SwarmWorld> world;
	world.instantiate();
	(void)world->register_schema("Body", { { "mass", FIELD_FLOAT }, { "position", FIELD_VECTOR2 }, { "velocity", FIELD_VECTOR2 } });
	(void)world->register_schema("Place", { { "at", FIELD_TRANSFORM3D } });
	(void)world->register_schema("Drift", { { "by", FIELD_VECTOR3 } });
	const int64_t flat = world->script_create_mote(PackedStringArray({ "Body" }));
	const int64_t solid = world->script_create_mote(PackedStringArray({ "Place", "Drift" }));
	const Transform3D turned(Basis(Vector3(0, 1, 0), 0.5), Vector3(1, 1, 1));
	CHECK(world->script_set_value(flat, "Body", "mass", 3.0));
	CHECK(world->script_set_value(flat, "Body", "velocity", Vector2(2, -4)));
	CHECK(world->script_set_value(solid, "Place", "at", turned));
	CHECK(world->script_set_value(solid, "Drift", "by", Vector3(0, 8, 0)));

	const Ref<SwarmSchedule> schedule = make_schedule(world);
	CHECK(schedule->script_add_system("flat", make_motion("Body.position", "Body.velocity"), Dictionary()));
	CHECK(schedule->script_add_system("solid", make_motion("Place.at", "Drift.by"), Dictionary()));
	schedule->run_phase(PHASE_UPDATE, 0.25);

	CHECK(Vector2(world->script_get_value(flat, "Body", "position")) == Vector2(0.5, -1));
	CHECK(Vector2(world->script_get_value(flat, "Body", "velocity")) == Vector2(2, -4));
	CHECK(float(world->script_get_value(flat, "Body", "mass")) == 3.0f);
	const Transform3D moved = world->script_get_value(solid, "Place", "at");
	CHECK(moved.basis == turned.basis);
	CHECK(moved.origin == Vector3(1, 3, 1));
}

TEST_CASE("[SwarmStock] A stock system with a source it cannot use is refused") {
	const Parts parts = make_parts();
	(void)parts.world->register_schema("Flat", { { "value", FIELD_VECTOR2 } });
	(void)parts.world->register_schema("Life", { { "left", FIELD_FLOAT } });
	const Ref<SwarmSchedule> schedule = make_schedule(parts.world);
	const Ref<SwarmSystem> refused[] = {
		make_motion("", "Velocity.value"),
		make_motion("Position", "Velocity.value"),
		make_motion("Missing.value", "Velocity.value"),
		make_motion("Position.missing", "Velocity.value"),
		make_motion("Life.left", "Velocity.value"),
		make_motion("Position.value", "Life.left"),
		make_motion("Position.value", "Flat.value"),
		make_motion("Flat.value", "Velocity.value"),
		make_lifetime(""),
		make_lifetime("Missing.left"),
		make_lifetime("Position.value"),
	};
	MUTE_ERROR_PRINTING;
	for (const Ref<SwarmSystem> &system : refused) {
		ErrorCounter errors;
		const bool added = schedule->script_add_system("refused", system, Dictionary());
		CHECK_FALSE(added);
		CHECK(errors.count == 1);
	}
	UNMUTE_ERROR_PRINTING;
	CHECK(schedule->get_system_count() == 0);

	SwarmSource source;
	const uint32_t placed = SwarmSource::type_bit(FIELD_VECTOR2) | SwarmSource::type_bit(FIELD_VECTOR3) | SwarmSource::type_bit(FIELD_TRANSFORM3D);
	CHECK(SwarmSource::find(*parts.world.ptr(), "Life.left", placed, source) == "The field \"Life.left\" has the type float. It must be Vector2, Vector3 or Transform3D.");
	CHECK(SwarmSource::find(*parts.world.ptr(), "Position.value", SwarmSource::type_bit(FIELD_FLOAT), source) == "The field \"Position.value\" has the type Vector3. It must be float.");
}

TEST_CASE("[SwarmStock] A schedule runs a copy, so one system added twice keeps both sets of sources") {
	const Parts parts = make_parts();
	(void)parts.world->register_schema("Body", { { "mass", FIELD_FLOAT }, { "position", FIELD_VECTOR2 }, { "velocity", FIELD_VECTOR2 } });
	const MoteId solid = make_mote(parts, { parts.position, parts.velocity });
	*parts.world->get_component<Vector3>(solid, parts.velocity) = Vector3(4, 0, 0);
	const int64_t flat = parts.world->script_create_mote(PackedStringArray({ "Body" }));
	CHECK(parts.world->script_set_value(flat, "Body", "velocity", Vector2(0, 8)));

	const Ref<SwarmSchedule> schedule = make_schedule(parts.world);
	const Ref<SwarmMotionSystem> system = make_motion("Position.value", "Velocity.value");
	CHECK(schedule->script_add_system("solid", system, Dictionary()));
	system->set_position_source("Body.position");
	system->set_velocity_source("Body.velocity");
	CHECK(schedule->script_add_system("flat", system, Dictionary()));
	schedule->run_phase(PHASE_UPDATE, 0.5);

	CHECK(*parts.world->get_component<Vector3>(solid, parts.position) == Vector3(2, 0, 0));
	CHECK(Vector2(parts.world->script_get_value(flat, "Body", "position")) == Vector2(0, 4));
}

TEST_CASE("[SwarmStock] A stock system added from native code finds its own columns") {
	const Parts parts = make_parts();
	const MoteId mote = make_mote(parts, { parts.position, parts.velocity });
	*parts.world->get_component<Vector3>(mote, parts.velocity) = Vector3(1, 2, 3);
	const Ref<SwarmSchedule> schedule = make_schedule(parts.world);
	// The helper names only Position in `with`, so Velocity comes from the system.
	CHECK(TestSwarmSchedule::add(*schedule.ptr(), parts, "move", PHASE_UPDATE, make_motion("Position.value", "Velocity.value")));
	CHECK(schedule->is_system_parallel(0));
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(TestSwarmSchedule::add(*schedule.ptr(), parts, "end", PHASE_UPDATE, make_lifetime("Position.value")));
	UNMUTE_ERROR_PRINTING;
	schedule->run_phase(PHASE_UPDATE, 1.0);
	CHECK(*parts.world->get_component<Vector3>(mote, parts.position) == Vector3(1, 2, 3));
}

TEST_CASE("[SwarmStock] A lifetime system counts down and destroys a mote at zero") {
	Ref<SwarmWorld> world;
	world.instantiate();
	(void)world->register_schema("Life", { { "tint", FIELD_COLOR }, { "left", FIELD_FLOAT } });
	const int64_t brief = world->script_create_mote(PackedStringArray({ "Life" }));
	const int64_t lasting = world->script_create_mote(PackedStringArray({ "Life" }));
	CHECK(world->script_set_value(brief, "Life", "left", 0.5));
	CHECK(world->script_set_value(lasting, "Life", "left", 2.0));

	const Ref<SwarmSchedule> schedule = make_schedule(world);
	CHECK(schedule->script_add_system("end", make_lifetime("Life.left"), Dictionary()));
	CHECK(schedule->is_system_parallel(0));
	schedule->run_phase(PHASE_UPDATE, 0.25);
	CHECK(world->script_is_alive(brief));
	schedule->run_phase(PHASE_UPDATE, 0.25);
	CHECK_FALSE(world->script_is_alive(brief));
	CHECK(world->script_is_alive(lasting));
	CHECK(float(world->script_get_value(lasting, "Life", "left")) == 1.5f);
	CHECK(Color(world->script_get_value(lasting, "Life", "tint")) == Color());
}

// The motes left after three frames, as "id position remaining" lines in table order.
static Vector<String> run_stock_frames(bool in_threads) {
	const Parts parts = make_parts();
	const ComponentId life = parts.world->register_schema("Life", { { "left", FIELD_FLOAT } });
	for (uint32_t i = 0; i < MANY; i++) {
		const MoteId mote = make_mote(parts, { parts.position, parts.velocity, life });
		*parts.world->get_component<Vector3>(mote, parts.velocity) = Vector3(1, i % 5, 0.5);
		*parts.world->get_component<float>(mote, life) = 0.25f * float(1 + i % 6);
	}
	const Ref<SwarmSchedule> schedule = make_schedule(parts.world);
	schedule->set_parallel_enabled(in_threads);
	CHECK(schedule->script_add_system("move", make_motion("Position.value", "Velocity.value"), Dictionary()));
	CHECK(schedule->script_add_system("end", make_lifetime("Life.left"), Dictionary()));
	// The two write different components, so they start together.
	CHECK(schedule->get_batch_count(PHASE_UPDATE) == 1);
	for (int frame = 0; frame < 3; frame++) {
		schedule->run_phase(PHASE_UPDATE, 0.25);
	}
	Vector<String> lines;
	SwarmQueryTerms terms;
	terms.with.push_back(parts.position);
	terms.with.push_back(life);
	SwarmQuery(parts.world, terms).each([&lines](const SwarmSpan &in_span) {
		for (uint32_t i = 0; i < in_span.count; i++) {
			lines.push_back(vformat("%d %s %f", bits(in_span.motes[i]), reinterpret_cast<const Vector3 *>(in_span.columns[0])[i], reinterpret_cast<const float *>(in_span.columns[1])[i]));
		}
	});
	return lines;
}

TEST_CASE("[SwarmStock] Stock systems on many threads end in the world one thread ends in") {
	const Vector<String> one = run_stock_frames(false);
	const Vector<String> many = run_stock_frames(true);
	// Half the motes start with three frames or less to live.
	CHECK(one.size() > 0);
	CHECK(one.size() < int(MANY));
	REQUIRE(one.size() == many.size());
	for (int i = 0; i < one.size(); i++) {
		REQUIRE_MESSAGE(one[i] == many[i], "line ", i);
	}
}

// Timings print and nothing is asserted. Run with --test --test-case="*SwarmBench*" --no-skip.
static double bench_stock_motion(uint32_t in_count, bool in_threads) {
	const Parts parts = make_parts();
	const ComponentSet set(LocalVector<ComponentId>({ parts.position, parts.velocity }));
	for (uint32_t i = 0; i < in_count; i++) {
		*parts.world->get_component<Vector3>(parts.world->create_mote(set), parts.velocity) = Vector3(1, 1, 1);
	}
	const Ref<SwarmSchedule> schedule = make_schedule(parts.world);
	schedule->set_parallel_enabled(in_threads);
	CHECK(schedule->script_add_system("move", make_motion("Position.value", "Velocity.value"), Dictionary()));
	constexpr int PASSES = 10;
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	for (int pass = 0; pass < PASSES; pass++) {
		schedule->run_phase(PHASE_UPDATE, 0.016);
	}
	return (OS::get_singleton()->get_ticks_usec() - start) * 1000.0 / (double(in_count) * PASSES);
}

// The same move on nodes that are in no tree, which is the least a node costs: nothing is told it moved.
static double bench_node_motion(uint32_t in_count) {
	LocalVector<Entity3D *> nodes;
	for (uint32_t i = 0; i < in_count; i++) {
		nodes.push_back(heap_new(Entity3D));
	}
	const Vector3 step = Vector3(1, 1, 1) * real_t(0.016);
	constexpr int PASSES = 10;
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	for (int pass = 0; pass < PASSES; pass++) {
		for (Entity3D *node : nodes) {
			node->set_position(node->get_position() + step);
		}
	}
	const double ns = (OS::get_singleton()->get_ticks_usec() - start) * 1000.0 / (double(in_count) * PASSES);
	for (Entity3D *node : nodes) {
		heap_delete(node);
	}
	return ns;
}

TEST_CASE("[SwarmBench] Stock motion at 1000000 motes, and the same move on 100000 nodes" * doctest::skip(true)) {
	const double one = bench_stock_motion(1000000, false);
	const double many = bench_stock_motion(1000000, true);
	print_line(vformat("SwarmBench stock motion 1000000 motes: one thread %.2f ns a mote, %d threads %.2f ns a mote", one, WorkerThreadPool::get_singleton()->get_thread_count(), many));
	print_line(vformat("SwarmBench 100000 nodes outside a tree: %.2f ns a node", bench_node_motion(100000)));
}

} // namespace TestSwarmStock
