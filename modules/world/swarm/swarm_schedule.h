/**************************************************************************/
/*  swarm_schedule.h                                                      */

#pragma once

#include "swarm_system.h"

#include "core/containers/hash_map.h"
#include "core/object/ref_counted.h"
#include "core/string/string_name.h"

// The four points in a frame where systems run. The stage runs the first three from its process step and
// `PHASE_PHYSICS` from its physics step.
enum SwarmPhase : uint8_t {
	PHASE_PRE_UPDATE,
	PHASE_UPDATE,
	PHASE_POST_UPDATE,
	PHASE_PHYSICS,
	PHASE_COUNT,
};

// Reads the time in microseconds. The schedule never reads a clock itself, so a test can pass a fake one.
using SwarmClock = uint64_t (*)();

struct SwarmSystemDesc {
	StringName name;
	SwarmPhase phase = PHASE_UPDATE;
	SwarmQueryTerms terms;
	// Systems of the same phase that must have run before this one. A name may be added to the schedule
	// after the system that waits on it.
	LocalVector<StringName> after;
	Ref<SwarmSystem> system;
};

// Runs systems over a world. Inside a phase the order is the order they were added, moved only as far as
// `after` needs, so two runs agree. A system changes the world's shape through a command buffer, and the
// buffer is applied after each system, so no system sees a table change under its loop.
class SwarmSchedule final : public RefCounted {
	ORBLIT_CLASS(SwarmSchedule, RefCounted);

	struct Entry {
		StringName name;
		SwarmPhase phase;
		LocalVector<StringName> after;
		SwarmQuery query;
		Ref<SwarmSystem> system;
		uint64_t usec = 0;
	};

	Ref<SwarmWorld> world;
	SwarmClock time_source;
	LocalVector<Entry> entries;
	HashMap<StringName, uint32_t> by_name;
	// Entry indices for each phase, in the order they run.
	LocalVector<uint32_t> order[PHASE_COUNT];
	CommandBuffer commands;
	bool names_checked = true;

	// What stops the systems from running in some order, or an empty string. Fills `out_order` when it passes.
	[[nodiscard]] String _sort(LocalVector<uint32_t> (&out_order)[PHASE_COUNT]) const;
	[[nodiscard]] String _find_late_dependency() const;
	[[nodiscard]] bool _is_ready(const Entry &in_entry, const LocalVector<bool> &in_done) const;
	[[nodiscard]] int64_t _find_ready(int in_phase, const LocalVector<bool> &in_done) const;
	void _warn_unknown_dependencies();

protected:
	static void register_members();

public:
	explicit SwarmSchedule(const Ref<SwarmWorld> &in_world, SwarmClock in_clock = nullptr);

	// Refused, with the reason printed, when the name is empty or taken, the query has a problem, a system
	// waits on itself or on a later phase, or the systems would wait on each other in a loop.
	bool add_system(const SwarmSystemDesc &in_desc_arg);
	// The script form: a name, the system, and `in_options`, which may hold "phase" (a PHASE_ constant),
	// "with", "without", "optional" and "after" (each an Array or PackedStringArray of names).
	bool script_add_system(const StringName &in_name_arg, const Ref<SwarmSystem> &in_system, const Dictionary &in_options);
	[[nodiscard]] const Ref<SwarmWorld> &get_world() const { return world; }
	[[nodiscard]] uint32_t get_system_count() const { return entries.size(); }
	[[nodiscard]] const StringName &get_system_name(uint32_t in_index) const { return entries[in_index].name; }
	// How long the system took in the last phase it ran, or 0 when the schedule has no clock.
	[[nodiscard]] uint64_t get_system_usec(uint32_t in_index) const { return entries[in_index].usec; }

	void run_phase(SwarmPhase in_phase, double in_delta_arg);
};
