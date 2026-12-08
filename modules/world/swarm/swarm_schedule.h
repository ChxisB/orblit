/**************************************************************************/
/*  swarm_schedule.h                                                      */

#pragma once

#include "swarm_access.h"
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
	// A parallel system runs on many threads, each on a slice of a table, and may write only the columns in
	// `writes`. It overrides `run` and treats each row alone, because a slice is a part of a table and two
	// slices run at once. A system that is not parallel runs alone on the thread that runs the phase.
	bool parallel = false;
	LocalVector<ComponentId> writes;
	Ref<SwarmSystem> system;
};

// Runs systems over a world. Inside a phase the order is the order they were added, moved only as far as
// `after` needs, so two runs agree. A system changes the world's shape through a command buffer, and the
// buffer is applied after each system, so no system sees a table change under its loop.
//
// Parallel systems that touch no column in common, and do not wait on each other, form a batch. A batch
// starts together, and the command buffers of its jobs are applied afterwards in the order of the systems,
// then the tables, then the rows. So a batch gives the same world whether it ran on one thread or many, and
// whether the project setting allows threads or not.
class SwarmSchedule final : public RefCounted {
	ORBLIT_CLASS(SwarmSchedule, RefCounted);

public:
	// The project setting that lets parallel systems use the worker threads. Turn it off to pin one thread.
	static constexpr const char *PARALLEL_SETTING = "swarm/threading/parallel_systems";
	// The most rows one job covers. A table with more is split, so one large table still uses every thread.
	static constexpr uint32_t JOB_ROWS = 4096;

private:
	struct Entry {
		StringName name;
		SwarmPhase phase;
		LocalVector<StringName> after;
		SwarmQuery query;
		Ref<SwarmSystem> system;
		bool parallel = false;
		SwarmAccess access;
		uint64_t usec = 0;
	};

	// The systems `order[phase][first]` to `order[phase][first + count - 1]`.
	struct Batch {
		uint32_t first;
		uint32_t count;
	};

	// One slice of one table for one system.
	struct Job {
		Entry *entry;
		SwarmSpan span;
	};

	Ref<SwarmWorld> world;
	SwarmClock time_source;
	LocalVector<Entry> entries;
	HashMap<StringName, uint32_t> by_name;
	// Entry indices for each phase, in the order they run.
	LocalVector<uint32_t> order[PHASE_COUNT];
	LocalVector<Batch> batches[PHASE_COUNT];
	CommandBuffer commands;
	// Kept between batches so a frame does not allocate.
	LocalVector<Job> jobs;
	LocalVector<CommandBuffer> job_commands;
	bool names_checked = true;
	bool parallel_enabled = true;

	// What stops the systems from running in some order, or an empty string. Fills `out_order` when it passes.
	[[nodiscard]] String _sort(LocalVector<uint32_t> (&out_order)[PHASE_COUNT]) const;
	[[nodiscard]] String _find_late_dependency() const;
	[[nodiscard]] bool _is_ready(const Entry &in_entry, const LocalVector<bool> &in_done) const;
	[[nodiscard]] int64_t _find_ready(int in_phase, const LocalVector<bool> &in_done) const;
	void _warn_unknown_dependencies();
	[[nodiscard]] String _find_access_problem(const SwarmSystemDesc &in_desc_arg) const;
	[[nodiscard]] bool _waits_on(const Entry &in_entry, const Entry &in_other) const;
	[[nodiscard]] bool _can_join(const Batch &in_batch, int in_phase, const Entry &in_entry) const;
	void _make_batches();
	void _run_alone(Entry &in_entry, double in_delta_arg);
	void _run_batch(int in_phase, const Batch &in_batch, double in_delta_arg);
	void _add_jobs(Entry &in_entry);
	void _run_jobs(double in_delta_arg);
	void _run_job(uint32_t in_index, double in_delta_arg);
	[[nodiscard]] ComponentId _find_queued_component(const StringName &in_component) const;
	void _apply_queued_if_idle();

protected:
	static void register_members();

public:
	explicit SwarmSchedule(const Ref<SwarmWorld> &in_world, SwarmClock in_clock = nullptr);

	// The system's `describe` runs first, so a stock system finds its own columns. Refused, with the reason
	// printed, while a system runs, when the name is empty or taken, `describe` says no, a script sits on a
	// system that runs a copy, the query has a problem, a system waits on itself or on a later phase, the
	// systems would wait on each other in a loop, a system writes a component that is not a column of its
	// query, or a system with a script is parallel.
	bool add_system(const SwarmSystemDesc &in_desc_arg);
	// The script form: a name, the system, and `in_options`, which may hold "phase" (a PHASE_ constant),
	// "with", "without", "optional" and "after" (each an Array or PackedStringArray of names). A system
	// added this way is parallel only when it is a native one that asks to be through `describe`.
	bool script_add_system(const StringName &in_name_arg, const Ref<SwarmSystem> &in_system, const Dictionary &in_options);
	// The changes a script system may ask for while it runs. The world is locked then, so each one is recorded
	// and applied when the system ends. When no system runs, there is nothing to wait for and it applies at
	// once. A mote that is already gone is skipped without a message.
	void queue_destroy_mote(int64_t in_mote);
	void queue_add_component(int64_t in_mote, const StringName &in_component);
	void queue_remove_component(int64_t in_mote, const StringName &in_component);
	[[nodiscard]] const Ref<SwarmWorld> &get_world() const { return world; }
	[[nodiscard]] uint32_t get_system_count() const { return entries.size(); }
	[[nodiscard]] const StringName &get_system_name(uint32_t in_index) const { return entries[in_index].name; }
	// How long the system took in the last phase it ran, or 0 when the schedule has no clock. A system in a
	// batch reports the time of the whole batch, because its jobs run among the others.
	[[nodiscard]] uint64_t get_system_usec(uint32_t in_index) const { return entries[in_index].usec; }
	[[nodiscard]] SwarmPhase get_system_phase(uint32_t in_index) const { return entries[in_index].phase; }
	[[nodiscard]] bool is_system_parallel(uint32_t in_index) const { return entries[in_index].parallel; }
	// How many batches the systems of a phase make. A system that is not parallel is a batch of its own.
	[[nodiscard]] uint32_t get_batch_count(SwarmPhase in_phase) const { return batches[in_phase].size(); }

	// Whether parallel systems may use the worker threads. Off, they run their jobs one after another on the
	// calling thread and give the same result.
	void set_parallel_enabled(bool in_enabled) { parallel_enabled = in_enabled; }
	[[nodiscard]] bool is_parallel_enabled() const { return parallel_enabled; }

	void run_phase(SwarmPhase in_phase, double in_delta_arg);
};
