/**************************************************************************/
/*  test_swarm_schedule.h                                                 */

#pragma once

#include "../command_buffer.h"
#include "../swarm_schedule.h"
#include "swarm_error_counter.h"

#include "core/containers/hash_set.h"
#include "tests/test_macros.h"

namespace TestSwarmSchedule {

using TestSwarmSupport::ErrorCounter;

template <class F>
class FnSystem final : public SwarmSystem {
	F fn;

public:
	explicit FnSystem(F in_fn) :
			fn(std::move(in_fn)) {}
	void run(const SwarmSpan &in_span, double in_delta_arg, CommandBuffer &in_commands) override { fn(in_span, in_delta_arg, in_commands); }
};

template <class F>
static Ref<SwarmSystem> make_system(F in_fn) {
	return Ref<SwarmSystem>(heap_new(FnSystem<F>(std::move(in_fn))));
}

struct Parts {
	Ref<SwarmWorld> world;
	ComponentId position = INVALID_COMPONENT;
	ComponentId velocity = INVALID_COMPONENT;
};

// The components go into `in_world`, or into a new world when it is null.
static Parts make_parts(const Ref<SwarmWorld> &in_world = Ref<SwarmWorld>()) {
	Parts parts;
	parts.world = in_world;
	if (parts.world.is_null()) {
		parts.world.instantiate();
	}
	parts.position = parts.world->register_schema("Position", { { "value", FIELD_VECTOR3 } });
	parts.velocity = parts.world->register_schema("Velocity", { { "value", FIELD_VECTOR3 } });
	return parts;
}

static MoteId make_mote(const Parts &in_parts, const LocalVector<ComponentId> &in_ids) {
	return in_parts.world->create_mote(ComponentSet(in_ids));
}

// The tests name the schedule through a reference, as when it lived on the stack.
static Ref<SwarmSchedule> make_schedule(const Ref<SwarmWorld> &in_world, SwarmClock in_clock = nullptr) {
	return Ref<SwarmSchedule>(heap_new(SwarmSchedule(in_world, in_clock)));
}

static bool add(SwarmSchedule &in_schedule, const Parts &in_parts, const StringName &in_name_arg, SwarmPhase in_phase, const Ref<SwarmSystem> &in_system, const LocalVector<StringName> &in_after = {}) {
	SwarmSystemDesc desc;
	desc.name = in_name_arg;
	desc.phase = in_phase;
	desc.terms.with.push_back(in_parts.position);
	for (const StringName &name : in_after) {
		desc.after.push_back(name);
	}
	desc.system = in_system;
	return in_schedule.add_system(desc);
}

// Adds a system that writes its name to the log each time it runs.
static bool add_logger(SwarmSchedule &in_schedule, const Parts &in_parts, Vector<String> &out_log, const String &in_name_arg, SwarmPhase in_phase = PHASE_UPDATE, const LocalVector<StringName> &in_after = {}) {
	return add(in_schedule, in_parts, in_name_arg, in_phase, make_system([&out_log, in_name_arg](const SwarmSpan &, double, CommandBuffer &) { out_log.push_back(in_name_arg); }), in_after);
}

static String joined(const Vector<String> &in_log) {
	return String(",").join(in_log);
}

TEST_CASE("[SwarmSchedule] Each phase runs its own systems") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	const Ref<SwarmSchedule> schedule_ref = make_schedule(parts.world);
	SwarmSchedule &schedule = *schedule_ref.ptr();
	Vector<String> log;
	CHECK(add_logger(schedule, parts, log, "u", PHASE_UPDATE));
	CHECK(add_logger(schedule, parts, log, "p", PHASE_PHYSICS));
	CHECK(add_logger(schedule, parts, log, "a", PHASE_PRE_UPDATE));
	CHECK(add_logger(schedule, parts, log, "z", PHASE_POST_UPDATE));

	schedule.run_phase(PHASE_PRE_UPDATE, 0.1);
	CHECK(joined(log) == "a");
	schedule.run_phase(PHASE_UPDATE, 0.1);
	schedule.run_phase(PHASE_POST_UPDATE, 0.1);
	schedule.run_phase(PHASE_PHYSICS, 0.1);
	CHECK(joined(log) == "a,u,z,p");
}

TEST_CASE("[SwarmSchedule] Systems run in the order they were added") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	const Ref<SwarmSchedule> schedule_ref = make_schedule(parts.world);
	SwarmSchedule &schedule = *schedule_ref.ptr();
	Vector<String> log;
	for (const char *name : { "c", "a", "b" }) {
		CHECK(add_logger(schedule, parts, log, name));
	}
	schedule.run_phase(PHASE_UPDATE, 0.1);
	schedule.run_phase(PHASE_UPDATE, 0.1);
	CHECK(joined(log) == "c,a,b,c,a,b");
}

TEST_CASE("[SwarmSchedule] A system runs after the one it names, even when that one is added later") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	const Ref<SwarmSchedule> schedule_ref = make_schedule(parts.world);
	SwarmSchedule &schedule = *schedule_ref.ptr();
	Vector<String> log;
	CHECK(add_logger(schedule, parts, log, "b", PHASE_UPDATE, { "a" }));
	CHECK(add_logger(schedule, parts, log, "a"));
	CHECK(add_logger(schedule, parts, log, "c"));
	schedule.run_phase(PHASE_UPDATE, 0.1);
	CHECK(joined(log) == "a,b,c");
}

TEST_CASE("[SwarmSchedule] A system that waits on itself, a loop or a later phase is refused") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	const Ref<SwarmSchedule> schedule_ref = make_schedule(parts.world);
	SwarmSchedule &schedule = *schedule_ref.ptr();
	Vector<String> log;
	MUTE_ERROR_PRINTING;

	CHECK_FALSE(add_logger(schedule, parts, log, "self", PHASE_UPDATE, { "self" }));
	CHECK(add_logger(schedule, parts, log, "a", PHASE_UPDATE, { "b" }));
	CHECK_FALSE(add_logger(schedule, parts, log, "b", PHASE_UPDATE, { "a" }));
	CHECK(schedule.get_system_count() == 1);

	CHECK(add_logger(schedule, parts, log, "late", PHASE_PHYSICS));
	CHECK_FALSE(add_logger(schedule, parts, log, "early", PHASE_UPDATE, { "late" }));
	// Added the other way round, the one that arrives second is the one refused.
	CHECK(add_logger(schedule, parts, log, "first", PHASE_UPDATE, { "second" }));
	CHECK_FALSE(add_logger(schedule, parts, log, "second", PHASE_POST_UPDATE));

	// The schedule still runs what it kept. The names that never arrived print a warning on the first run.
	CHECK(schedule.get_system_count() == 3);
	schedule.run_phase(PHASE_UPDATE, 0.1);
	UNMUTE_ERROR_PRINTING;
	CHECK(joined(log) == "a,first");
}

TEST_CASE("[SwarmSchedule] A system with no name, no body, a taken name or a bad query is refused") {
	const Parts parts = make_parts();
	const Ref<SwarmSchedule> schedule_ref = make_schedule(parts.world);
	SwarmSchedule &schedule = *schedule_ref.ptr();
	Vector<String> log;
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(add_logger(schedule, parts, log, ""));
	CHECK_FALSE(add(schedule, parts, "empty", PHASE_UPDATE, Ref<SwarmSystem>()));
	CHECK(add_logger(schedule, parts, log, "a"));
	CHECK_FALSE(add_logger(schedule, parts, log, "a"));

	SwarmSystemDesc bad;
	bad.name = "bad";
	bad.terms.with.push_back(99);
	bad.system = make_system([](const SwarmSpan &, double, CommandBuffer &) {});
	CHECK_FALSE(schedule.add_system(bad));
	CHECK_FALSE(add_logger(schedule, parts, log, "phase", SwarmPhase(PHASE_COUNT)));
	UNMUTE_ERROR_PRINTING;
	CHECK(schedule.get_system_count() == 1);
}

TEST_CASE("[SwarmSchedule] A system gets the time step") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	const Ref<SwarmSchedule> schedule_ref = make_schedule(parts.world);
	SwarmSchedule &schedule = *schedule_ref.ptr();
	double seen = 0.0;
	CHECK(add(schedule, parts, "a", PHASE_UPDATE, make_system([&seen](const SwarmSpan &, double in_delta_arg, CommandBuffer &) { seen = in_delta_arg; })));
	schedule.run_phase(PHASE_UPDATE, 0.25);
	CHECK(seen == 0.25);
}

TEST_CASE("[SwarmSchedule] A pass sees each mote once when the system moves them to another table") {
	const Parts parts = make_parts();
	LocalVector<MoteId> motes;
	for (int i = 0; i < 50; i++) {
		motes.push_back(make_mote(parts, { parts.position }));
	}
	const Ref<SwarmSchedule> schedule_ref = make_schedule(parts.world);
	SwarmSchedule &schedule = *schedule_ref.ptr();
	const ComponentId velocity = parts.velocity;
	Vector<uint64_t> seen;
	CHECK(add(schedule, parts, "a", PHASE_UPDATE, make_system([&](const SwarmSpan &in_span, double, CommandBuffer &in_commands) {
		for (uint32_t i = 0; i < in_span.count; i++) {
			seen.push_back(in_span.motes[i].get_bits());
			in_commands.add(in_span.motes[i], velocity);
		}
	})));

	schedule.run_phase(PHASE_UPDATE, 0.1);
	CHECK(seen.size() == 50);
	HashSet<uint64_t> unique;
	for (const uint64_t bits : seen) {
		unique.insert(bits);
	}
	CHECK(unique.size() == 50);
	for (const MoteId mote : motes) {
		CHECK(parts.world->has_component(mote, velocity));
	}
}

TEST_CASE("[SwarmSchedule] A destroy inside a pass takes effect after the system has seen every table") {
	const Parts parts = make_parts();
	for (int i = 0; i < 20; i++) {
		make_mote(parts, { parts.position });
	}
	const Ref<SwarmSchedule> schedule_ref = make_schedule(parts.world);
	SwarmSchedule &schedule = *schedule_ref.ptr();
	uint32_t visited = 0;
	uint32_t count_inside = 0;
	CHECK(add(schedule, parts, "a", PHASE_UPDATE, make_system([&](const SwarmSpan &in_span, double, CommandBuffer &in_commands) {
		count_inside = parts.world->get_mote_count();
		for (uint32_t i = 0; i < in_span.count; i++) {
			visited++;
			in_commands.destroy(in_span.motes[i]);
		}
	})));
	schedule.run_phase(PHASE_UPDATE, 0.1);
	CHECK(count_inside == 20);
	CHECK(visited == 20);
	CHECK(parts.world->get_mote_count() == 0);
}

TEST_CASE("[SwarmSchedule] The next system sees what the last one changed") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	const Ref<SwarmSchedule> schedule_ref = make_schedule(parts.world);
	SwarmSchedule &schedule = *schedule_ref.ptr();
	const ComponentSet set(LocalVector<ComponentId>({ parts.position }));
	uint32_t counted = 0;
	CHECK(add(schedule, parts, "spawn", PHASE_UPDATE, make_system([&](const SwarmSpan &in_span, double, CommandBuffer &in_commands) {
		for (uint32_t i = 0; i < in_span.count; i++) {
			in_commands.create(set);
		}
	})));
	CHECK(add(schedule, parts, "count", PHASE_UPDATE, make_system([&](const SwarmSpan &in_span, double, CommandBuffer &) { counted += in_span.count; })));
	schedule.run_phase(PHASE_UPDATE, 0.1);
	CHECK(counted == 2);
}

static uint64_t fake_now = 0;
static uint64_t fake_clock() {
	fake_now += 5;
	return fake_now;
}

TEST_CASE("[SwarmSchedule] The time of each system is recorded from the clock it was given") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	const Ref<SwarmSchedule> timed_ref = make_schedule(parts.world, fake_clock);
	SwarmSchedule &timed = *timed_ref.ptr();
	const Ref<SwarmSchedule> untimed_ref = make_schedule(parts.world);
	SwarmSchedule &untimed = *untimed_ref.ptr();
	const Ref<SwarmSystem> idle = make_system([](const SwarmSpan &, double, CommandBuffer &) {});
	CHECK(add(timed, parts, "a", PHASE_UPDATE, idle));
	CHECK(add(untimed, parts, "a", PHASE_UPDATE, idle));
	timed.run_phase(PHASE_UPDATE, 0.1);
	untimed.run_phase(PHASE_UPDATE, 0.1);
	CHECK(timed.get_system_name(0) == StringName("a"));
	CHECK(timed.get_system_usec(0) == 5);
	CHECK(untimed.get_system_usec(0) == 0);
}

TEST_CASE("[CommandBuffer] A created mote takes the values recorded after it") {
	const Parts parts = make_parts();
	CommandBuffer buffer;
	buffer.create(ComponentSet(LocalVector<ComponentId>({ parts.position, parts.velocity })));
	buffer.init(parts.position, Vector3(1, 2, 3));
	buffer.create(ComponentSet(LocalVector<ComponentId>({ parts.position })));
	buffer.init(parts.position, Vector3(4, 5, 6));
	CHECK(buffer.get_count() == 4);
	CHECK(parts.world->get_mote_count() == 0);

	buffer.apply(*parts.world.ptr());
	CHECK(buffer.is_empty());
	CHECK(parts.world->get_mote_count() == 2);

	SwarmQuery query(parts.world, { { parts.position }, {}, {} });
	Vector<Vector3> found;
	query.each([&](const SwarmSpan &in_span) {
		for (uint32_t i = 0; i < in_span.count; i++) {
			found.push_back(reinterpret_cast<const Vector3 *>(in_span.columns[0])[i]);
		}
	});
	CHECK(found.size() == 2);
	CHECK(found.has(Vector3(1, 2, 3)));
	CHECK(found.has(Vector3(4, 5, 6)));
}

TEST_CASE("[CommandBuffer] Add, remove and set change a live mote") {
	const Parts parts = make_parts();
	const MoteId mote = make_mote(parts, { parts.position });
	CommandBuffer buffer;
	buffer.add(mote, parts.velocity);
	buffer.set(mote, parts.velocity, Vector3(7, 8, 9));
	buffer.remove(mote, parts.position);
	buffer.apply(*parts.world.ptr());

	CHECK_FALSE(parts.world->has_component(mote, parts.position));
	CHECK(*parts.world->get_component<Vector3>(mote, parts.velocity) == Vector3(7, 8, 9));
}

TEST_CASE("[CommandBuffer] A command for a mote destroyed earlier is skipped without an error") {
	const Parts parts = make_parts();
	const MoteId mote = make_mote(parts, { parts.position });
	ErrorCounter errors;
	CommandBuffer buffer;
	buffer.destroy(mote);
	buffer.destroy(mote);
	buffer.add(mote, parts.velocity);
	buffer.set(mote, parts.position, Vector3());
	buffer.apply(*parts.world.ptr());
	CHECK(parts.world->get_mote_count() == 0);
	CHECK(errors.count == 0);
}

TEST_CASE("[CommandBuffer] A value of the wrong size is refused and leaves the old one") {
	const Parts parts = make_parts();
	const MoteId mote = make_mote(parts, { parts.position });
	*parts.world->get_component<Vector3>(mote, parts.position) = Vector3(1, 1, 1);
	CommandBuffer buffer;
	buffer.set(mote, parts.position, 3.0f);
	ErrorCounter errors;
	MUTE_ERROR_PRINTING;
	buffer.apply(*parts.world.ptr());
	UNMUTE_ERROR_PRINTING;
	CHECK(errors.count == 1);
	CHECK(*parts.world->get_component<Vector3>(mote, parts.position) == Vector3(1, 1, 1));
}

TEST_CASE("[SwarmSchedule] A system cannot be added while a system runs") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	const Ref<SwarmSchedule> schedule = make_schedule(parts.world);
	bool added_inside = true;
	ErrorCounter errors;
	CHECK(add(*schedule.ptr(), parts, "outer", PHASE_UPDATE, make_system([&](const SwarmSpan &, double, CommandBuffer &) {
		MUTE_ERROR_PRINTING;
		added_inside = add(*schedule.ptr(), parts, "inner", PHASE_UPDATE, make_system([](const SwarmSpan &, double, CommandBuffer &) {}));
		UNMUTE_ERROR_PRINTING;
	})));
	schedule->run_phase(PHASE_UPDATE, 0.1);
	CHECK_FALSE(added_inside);
	CHECK(errors.count == 1);
	CHECK(schedule->get_system_count() == 1);
	CHECK(add(*schedule.ptr(), parts, "after", PHASE_UPDATE, make_system([](const SwarmSpan &, double, CommandBuffer &) {})));
}

TEST_CASE("[SwarmSchedule] A system asks for changes that apply when it ends") {
	const Parts parts = make_parts();
	const MoteId doomed = make_mote(parts, { parts.position });
	const MoteId changed = make_mote(parts, { parts.position });
	const Ref<SwarmSchedule> schedule = make_schedule(parts.world);
	bool still_alive_inside = false;
	ErrorCounter errors;
	CHECK(add(*schedule.ptr(), parts, "queue", PHASE_UPDATE, make_system([&](const SwarmSpan &in_span, double, CommandBuffer &) {
		if (in_span.motes[0] != doomed) {
			return;
		}
		schedule->queue_destroy_mote(int64_t(doomed.get_bits()));
		schedule->queue_add_component(int64_t(changed.get_bits()), "Velocity");
		still_alive_inside = parts.world->is_alive(doomed);
	})));
	schedule->run_phase(PHASE_UPDATE, 0.1);
	CHECK(still_alive_inside);
	CHECK_FALSE(parts.world->is_alive(doomed));
	CHECK(parts.world->has_component(changed, parts.velocity));
	CHECK(errors.count == 0);
}

TEST_CASE("[SwarmSchedule] A queued change outside a run applies at once, and a bad one prints an error") {
	const Parts parts = make_parts();
	const MoteId mote = make_mote(parts, { parts.position, parts.velocity });
	const Ref<SwarmSchedule> schedule = make_schedule(parts.world);
	schedule->queue_remove_component(int64_t(mote.get_bits()), "Velocity");
	CHECK_FALSE(parts.world->has_component(mote, parts.velocity));
	schedule->queue_destroy_mote(int64_t(mote.get_bits()));
	CHECK(parts.world->get_mote_count() == 0);

	ErrorCounter errors;
	schedule->queue_destroy_mote(int64_t(mote.get_bits()));
	CHECK(errors.count == 0);
	MUTE_ERROR_PRINTING;
	schedule->queue_add_component(int64_t(mote.get_bits()), "Nope");
	UNMUTE_ERROR_PRINTING;
	CHECK(errors.count == 1);
}

} // namespace TestSwarmSchedule
