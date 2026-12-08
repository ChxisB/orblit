/**************************************************************************/
/*  test_swarm_parallel.h                                                 */

#pragma once

#include "swarm_error_counter.h"
#include "test_swarm_schedule.h"

#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

#include <atomic>

namespace TestSwarmParallel {

using TestSwarmSchedule::make_parts;
using TestSwarmSchedule::make_system;
using TestSwarmSchedule::Parts;
using TestSwarmSupport::ErrorCounter;

// Enough rows for several jobs in one table.
constexpr uint32_t MANY = SwarmSchedule::JOB_ROWS * 3 + 17;

static bool add_parallel(SwarmSchedule &in_schedule, const StringName &in_name_arg, const LocalVector<ComponentId> &in_with, const LocalVector<ComponentId> &in_writes, const Ref<SwarmSystem> &in_system, const LocalVector<StringName> &in_after = {}) {
	SwarmSystemDesc desc;
	desc.name = in_name_arg;
	desc.parallel = true;
	for (const ComponentId id : in_with) {
		desc.terms.with.push_back(id);
	}
	for (const ComponentId id : in_writes) {
		desc.writes.push_back(id);
	}
	for (const StringName &name : in_after) {
		desc.after.push_back(name);
	}
	desc.system = in_system;
	return in_schedule.add_system(desc);
}

static Ref<SwarmSystem> idle() {
	return make_system([](const SwarmSpan &, double, CommandBuffer &) {});
}

TEST_CASE("[SwarmParallel] A slice of a span starts at its row in every column") {
	const Parts parts = make_parts();
	for (int i = 0; i < 5; i++) {
		const MoteId mote = TestSwarmSchedule::make_mote(parts, { parts.position, parts.velocity });
		*parts.world->get_component<Vector3>(mote, parts.position) = Vector3(i, 0, 0);
		*parts.world->get_component<Vector3>(mote, parts.velocity) = Vector3(0, i, 0);
	}
	SwarmQueryTerms terms;
	terms.with.push_back(parts.position);
	terms.with.push_back(parts.velocity);
	SwarmQuery query(parts.world, terms);
	query.refresh();
	const SwarmSpan whole = query.get_span(0);
	const SwarmSpan part = query.slice(whole, 2, 3);

	CHECK(part.count == 3);
	CHECK(part.motes == whole.motes + 2);
	CHECK(reinterpret_cast<const Vector3 *>(part.columns[0])[0] == Vector3(2, 0, 0));
	CHECK(reinterpret_cast<const Vector3 *>(part.columns[1])[2] == Vector3(0, 4, 0));
}

TEST_CASE("[SwarmParallel] A system that writes a component it does not query is refused") {
	const Parts parts = make_parts();
	const Ref<SwarmSchedule> schedule = TestSwarmSchedule::make_schedule(parts.world);
	ErrorCounter errors;
	CHECK_FALSE(add_parallel(*schedule.ptr(), "a", { parts.position }, { parts.velocity }, idle()));
	CHECK(errors.count == 1);
	CHECK(schedule->get_system_count() == 0);
}

TEST_CASE("[SwarmParallel] A system that lists writes without being parallel is refused") {
	const Parts parts = make_parts();
	const Ref<SwarmSchedule> schedule = TestSwarmSchedule::make_schedule(parts.world);
	SwarmSystemDesc desc;
	desc.name = "a";
	desc.terms.with.push_back(parts.position);
	desc.writes.push_back(parts.position);
	desc.system = idle();
	ErrorCounter errors;
	CHECK_FALSE(schedule->add_system(desc));
	CHECK(errors.count == 1);
}

TEST_CASE("[SwarmParallel] Systems that conflict, wait or are not parallel do not share a batch") {
	const Parts parts = make_parts();
	const Ref<SwarmSchedule> schedule = TestSwarmSchedule::make_schedule(parts.world);
	SwarmSchedule &s = *schedule.ptr();
	const ComponentId p = parts.position;
	const ComponentId v = parts.velocity;

	SUBCASE("Two readers share a batch") {
		CHECK(add_parallel(s, "a", { p }, {}, idle()));
		CHECK(add_parallel(s, "b", { p }, {}, idle()));
		CHECK(s.get_batch_count(PHASE_UPDATE) == 1);
	}
	SUBCASE("A writer and a reader of one component do not") {
		CHECK(add_parallel(s, "a", { p }, { p }, idle()));
		CHECK(add_parallel(s, "b", { p }, {}, idle()));
		CHECK(s.get_batch_count(PHASE_UPDATE) == 2);
	}
	SUBCASE("Two writers of one component do not") {
		CHECK(add_parallel(s, "a", { p, v }, { p }, idle()));
		CHECK(add_parallel(s, "b", { p }, { p }, idle()));
		CHECK(s.get_batch_count(PHASE_UPDATE) == 2);
	}
	SUBCASE("Two writers of different components do") {
		CHECK(add_parallel(s, "a", { p }, { p }, idle()));
		CHECK(add_parallel(s, "b", { v }, { v }, idle()));
		CHECK(s.get_batch_count(PHASE_UPDATE) == 1);
	}
	SUBCASE("A system that waits on another starts a batch") {
		CHECK(add_parallel(s, "a", { p }, {}, idle()));
		CHECK(add_parallel(s, "b", { p }, {}, idle(), { "a" }));
		CHECK(s.get_batch_count(PHASE_UPDATE) == 2);
	}
	SUBCASE("A system that is not parallel runs alone") {
		CHECK(add_parallel(s, "a", { p }, {}, idle()));
		CHECK(TestSwarmSchedule::add(s, parts, "n", PHASE_UPDATE, idle()));
		CHECK(add_parallel(s, "b", { p }, {}, idle()));
		CHECK(s.get_batch_count(PHASE_UPDATE) == 3);
	}
	SUBCASE("Phases batch apart") {
		CHECK(add_parallel(s, "a", { p }, {}, idle()));
		SwarmSystemDesc desc;
		desc.name = "b";
		desc.phase = PHASE_PHYSICS;
		desc.parallel = true;
		desc.terms.with.push_back(p);
		desc.system = idle();
		CHECK(s.add_system(desc));
		CHECK(s.get_batch_count(PHASE_UPDATE) == 1);
		CHECK(s.get_batch_count(PHASE_PHYSICS) == 1);
	}
}

TEST_CASE("[SwarmParallel] Systems that write one component never run at the same time") {
	const Parts parts = make_parts();
	for (uint32_t i = 0; i < MANY; i++) {
		(void)TestSwarmSchedule::make_mote(parts, { parts.position });
	}
	const Ref<SwarmSchedule> schedule = TestSwarmSchedule::make_schedule(parts.world);
	std::atomic<int> in_a{ 0 };
	std::atomic<int> in_b{ 0 };
	std::atomic<bool> overlapped{ false };
	std::atomic<uint32_t> rows_a{ 0 };
	std::atomic<uint32_t> rows_b{ 0 };
	const auto watch = [&](std::atomic<int> &in_mine, std::atomic<int> &in_other, std::atomic<uint32_t> &in_rows) {
		return make_system([&](const SwarmSpan &in_span, double, CommandBuffer &) {
			in_mine++;
			if (in_other.load() > 0) {
				overlapped = true;
			}
			OS::get_singleton()->delay_usec(200);
			if (in_other.load() > 0) {
				overlapped = true;
			}
			in_rows += in_span.count;
			in_mine--;
		});
	};
	CHECK(add_parallel(*schedule.ptr(), "a", { parts.position }, { parts.position }, watch(in_a, in_b, rows_a)));
	CHECK(add_parallel(*schedule.ptr(), "b", { parts.position }, { parts.position }, watch(in_b, in_a, rows_b)));
	CHECK(schedule->get_batch_count(PHASE_UPDATE) == 2);

	schedule->run_phase(PHASE_UPDATE, 0.1);
	CHECK_FALSE(overlapped.load());
	CHECK(rows_a.load() == MANY);
	CHECK(rows_b.load() == MANY);
}

// The motes of every table that has a position, in the order the world keeps them, with where they are.
static Vector<String> snapshot(const Parts &in_parts) {
	Vector<String> lines;
	SwarmQueryTerms terms;
	terms.with.push_back(in_parts.position);
	SwarmQuery query(in_parts.world, terms);
	query.each([&](const SwarmSpan &in_span) {
		const Vector3 *positions = reinterpret_cast<const Vector3 *>(in_span.columns[0]);
		for (uint32_t i = 0; i < in_span.count; i++) {
			lines.push_back(vformat("%d %s", int64_t(in_span.motes[i].get_bits()), String(positions[i])));
		}
	});
	return lines;
}

// Two tables of many motes. A mover writes positions from velocities. A spawner makes a mote for every tenth
// row and destroys every seventh, so the command buffers of all the jobs have something to merge.
static Vector<String> run_frames(bool in_threads) {
	const Parts parts = make_parts();
	const ComponentId marked = parts.world->register_schema("Marked", {});
	for (uint32_t i = 0; i < MANY; i++) {
		const bool is_marked = i % 2 == 0;
		const MoteId mote = is_marked ? TestSwarmSchedule::make_mote(parts, { parts.position, parts.velocity, marked }) : TestSwarmSchedule::make_mote(parts, { parts.position, parts.velocity });
		*parts.world->get_component<Vector3>(mote, parts.position) = Vector3(i, 0, 0);
		*parts.world->get_component<Vector3>(mote, parts.velocity) = Vector3(1, i % 5, 0.5);
	}
	const Ref<SwarmSchedule> schedule = TestSwarmSchedule::make_schedule(parts.world);
	schedule->set_parallel_enabled(in_threads);
	const ComponentId position = parts.position;
	CHECK(add_parallel(*schedule.ptr(), "move", { parts.position, parts.velocity }, { parts.position }, make_system([](const SwarmSpan &in_span, double in_delta_arg, CommandBuffer &) {
		Vector3 *positions = reinterpret_cast<Vector3 *>(in_span.columns[0]);
		const Vector3 *velocities = reinterpret_cast<const Vector3 *>(in_span.columns[1]);
		for (uint32_t i = 0; i < in_span.count; i++) {
			positions[i] += velocities[i] * real_t(in_delta_arg);
		}
	})));
	CHECK(add_parallel(*schedule.ptr(), "spawn", { parts.velocity }, {}, make_system([position](const SwarmSpan &in_span, double, CommandBuffer &in_commands) {
		LocalVector<ComponentId> ids;
		ids.push_back(position);
		const ComponentSet set(ids);
		for (uint32_t i = 0; i < in_span.count; i++) {
			if (in_span.motes[i].get_bits() % 10 == 0) {
				in_commands.create(set);
				in_commands.init(position, Vector3(-1, real_t(in_span.motes[i].get_bits()), 0));
			}
			if (in_span.motes[i].get_bits() % 7 == 0) {
				in_commands.destroy(in_span.motes[i]);
			}
		}
	}),
			{ "move" }));
	for (int frame = 0; frame < 3; frame++) {
		schedule->run_phase(PHASE_UPDATE, 0.25);
	}
	return snapshot(parts);
}

TEST_CASE("[SwarmParallel] A run on many threads ends in the world a run on one thread ends in") {
	const int threads = WorkerThreadPool::get_singleton() ? WorkerThreadPool::get_singleton()->get_thread_count() : 0;
	MESSAGE("worker threads: ", threads);
	const Vector<String> one = run_frames(false);
	const Vector<String> many = run_frames(true);
	CHECK(one.size() > MANY);
	REQUIRE(one.size() == many.size());
	for (int i = 0; i < one.size(); i++) {
		REQUIRE_MESSAGE(one[i] == many[i], "line ", i);
	}
}

TEST_CASE("[SwarmParallel] A system that is not parallel still sees the commands of the system before it") {
	const Parts parts = make_parts();
	(void)TestSwarmSchedule::make_mote(parts, { parts.position });
	const Ref<SwarmSchedule> schedule = TestSwarmSchedule::make_schedule(parts.world);
	const ComponentId position = parts.position;
	const Ref<SwarmSystem> spawn = make_system([position](const SwarmSpan &, double, CommandBuffer &in_commands) {
		LocalVector<ComponentId> ids;
		ids.push_back(position);
		in_commands.create(ComponentSet(ids));
	});
	uint32_t seen = 0;
	const Ref<SwarmSystem> count = make_system([&seen](const SwarmSpan &in_span, double, CommandBuffer &) { seen += in_span.count; });
	CHECK(TestSwarmSchedule::add(*schedule.ptr(), parts, "spawn", PHASE_UPDATE, spawn));
	CHECK(TestSwarmSchedule::add(*schedule.ptr(), parts, "count", PHASE_UPDATE, count));
	schedule->run_phase(PHASE_UPDATE, 0.1);
	CHECK(seen == 2);
}

// Timings print and nothing is asserted. Run with --test --test-case="*SwarmBench*" --no-skip.
static double bench_move(uint32_t in_count, bool in_threads) {
	const Parts parts = make_parts();
	const ComponentSet set(LocalVector<ComponentId>({ parts.position, parts.velocity }));
	for (uint32_t i = 0; i < in_count; i++) {
		*parts.world->get_component<Vector3>(parts.world->create_mote(set), parts.velocity) = Vector3(1, 1, 1);
	}
	const Ref<SwarmSchedule> schedule = TestSwarmSchedule::make_schedule(parts.world);
	schedule->set_parallel_enabled(in_threads);
	CHECK(add_parallel(*schedule.ptr(), "move", { parts.position, parts.velocity }, { parts.position }, make_system([](const SwarmSpan &in_span, double in_delta_arg, CommandBuffer &) {
		Vector3 *positions = reinterpret_cast<Vector3 *>(in_span.columns[0]);
		const Vector3 *velocities = reinterpret_cast<const Vector3 *>(in_span.columns[1]);
		for (uint32_t i = 0; i < in_span.count; i++) {
			positions[i] += velocities[i] * real_t(in_delta_arg);
		}
	})));
	constexpr int PASSES = 10;
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	for (int pass = 0; pass < PASSES; pass++) {
		schedule->run_phase(PHASE_UPDATE, 0.016);
	}
	return (OS::get_singleton()->get_ticks_usec() - start) * 1000.0 / (double(in_count) * PASSES);
}

TEST_CASE("[SwarmBench] Parallel pass at 1000000 motes" * doctest::skip(true)) {
	const double one = bench_move(1000000, false);
	const double many = bench_move(1000000, true);
	print_line(vformat("SwarmBench 1000000 motes: one thread %.2f ns a mote, %d threads %.2f ns a mote", one, WorkerThreadPool::get_singleton()->get_thread_count(), many));
}

} // namespace TestSwarmParallel
