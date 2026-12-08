/**************************************************************************/
/*  swarm_schedule.cpp                                                    */

#include "swarm_schedule.h"

#include "core/object/class_registry.h"
#include "core/object/worker_thread_pool.h"

namespace {

const char *const PHASE_NAMES[PHASE_COUNT] = { "pre_update", "update", "post_update", "physics" };

struct ScriptOptions {
	SwarmPhase phase = PHASE_UPDATE;
	PackedStringArray with;
	PackedStringArray without;
	PackedStringArray optional;
	PackedStringArray after;
};

// Reads a list of names given as an Array or a PackedStringArray. False, with the reason printed, for any
// other type or an element that is not text.
bool read_script_names(const Variant &in_value, const String &in_key, PackedStringArray &out_names) {
	if (in_value.get_type() == Variant::PACKED_STRING_ARRAY) {
		out_names = in_value;
		return true;
	}
	RETURN_VALUE_IF_MSG(in_value.get_type() != Variant::ARRAY, false, vformat("The option \"%s\" needs an Array or a PackedStringArray of names.", in_key));
	const Array names = in_value;
	for (int i = 0; i < names.size(); i++) {
		RETURN_VALUE_IF_MSG(names[i].get_type() != Variant::STRING && names[i].get_type() != Variant::STRING_NAME, false, vformat("The option \"%s\" holds something that is not a name.", in_key));
		out_names.push_back(names[i]);
	}
	return true;
}

PackedStringArray *find_names_option(const String &in_key, ScriptOptions &out_options) {
	if (in_key == "with") {
		return &out_options.with;
	}
	if (in_key == "without") {
		return &out_options.without;
	}
	if (in_key == "optional") {
		return &out_options.optional;
	}
	return in_key == "after" ? &out_options.after : nullptr;
}

bool read_script_option(const String &in_key, const Variant &in_value, ScriptOptions &out_options) {
	if (in_key == "phase") {
		RETURN_VALUE_IF_MSG(in_value.get_type() != Variant::INT || int64_t(in_value) < 0 || int64_t(in_value) >= PHASE_COUNT, false, "The option \"phase\" needs one of the PHASE_ constants.");
		out_options.phase = SwarmPhase(int64_t(in_value));
		return true;
	}
	PackedStringArray *names = find_names_option(in_key, out_options);
	RETURN_VALUE_IF_NULL_MSG(names, false, vformat("The option \"%s\" is not one of phase, with, without, optional or after.", in_key));
	return read_script_names(in_value, in_key, *names);
}

} // namespace

void SwarmSchedule::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_system", "name", "system", "options"), &SwarmSchedule::script_add_system, DEFVAL(Dictionary()));
	ClassRegistry::bind_method(D_METHOD("queue_destroy_mote", "mote"), &SwarmSchedule::queue_destroy_mote);
	ClassRegistry::bind_method(D_METHOD("queue_add_component", "mote", "component"), &SwarmSchedule::queue_add_component);
	ClassRegistry::bind_method(D_METHOD("queue_remove_component", "mote", "component"), &SwarmSchedule::queue_remove_component);
	ClassRegistry::bind_method(D_METHOD("get_system_count"), &SwarmSchedule::get_system_count);

	BIND_CONSTANT(PHASE_PRE_UPDATE);
	BIND_CONSTANT(PHASE_UPDATE);
	BIND_CONSTANT(PHASE_POST_UPDATE);
	BIND_CONSTANT(PHASE_PHYSICS);
}

SwarmSchedule::SwarmSchedule(const Ref<SwarmWorld> &in_world, SwarmClock in_clock) :
		world(in_world), time_source(in_clock) {
}

String SwarmSchedule::_find_late_dependency() const {
	for (const Entry &entry : entries) {
		for (const StringName &name : entry.after) {
			const HashMap<StringName, uint32_t>::ConstIterator found = by_name.find(name);
			if (found != by_name.end() && entries[found->value].phase > entry.phase) {
				return vformat("The system \"%s\" runs after \"%s\", which runs in a later phase.", entry.name, name);
			}
		}
	}
	return String();
}

// Dependencies on other phases do not count, because phases already run one after another. A name that is
// not in the schedule does not count either.
bool SwarmSchedule::_is_ready(const Entry &in_entry, const LocalVector<bool> &in_done) const {
	for (const StringName &name : in_entry.after) {
		const HashMap<StringName, uint32_t>::ConstIterator found = by_name.find(name);
		if (found != by_name.end() && entries[found->value].phase == in_entry.phase && !in_done[found->value]) {
			return false;
		}
	}
	return true;
}

// The first system in the order added that has nothing left to wait for, or -1. Taking the first keeps the
// result the same on every run.
int64_t SwarmSchedule::_find_ready(int in_phase, const LocalVector<bool> &in_done) const {
	for (uint32_t i = 0; i < entries.size(); i++) {
		if (!in_done[i] && entries[i].phase == in_phase && _is_ready(entries[i], in_done)) {
			return i;
		}
	}
	return -1;
}

String SwarmSchedule::_sort(LocalVector<uint32_t> (&out_order)[PHASE_COUNT]) const {
	String problem = _find_late_dependency();
	if (!problem.is_empty()) {
		return problem;
	}
	LocalVector<bool> done;
	for (uint32_t i = 0; i < entries.size(); i++) {
		done.push_back(false);
	}
	for (int phase = 0; phase < PHASE_COUNT; phase++) {
		for (int64_t next = _find_ready(phase, done); next >= 0; next = _find_ready(phase, done)) {
			done[next] = true;
			out_order[phase].push_back(uint32_t(next));
		}
	}
	for (uint32_t i = 0; i < entries.size(); i++) {
		if (!done[i]) {
			return vformat("The systems in the %s phase wait on each other, starting with \"%s\".", PHASE_NAMES[entries[i].phase], entries[i].name);
		}
	}
	return String();
}

String SwarmSchedule::_find_access_problem(const SwarmSystemDesc &in_desc_arg) const {
	if (!in_desc_arg.parallel) {
		return in_desc_arg.writes.is_empty() ? String() : vformat("The system \"%s\" lists the components it writes, so it needs to be parallel.", in_desc_arg.name);
	}
	if (in_desc_arg.system->get_script_instance() != nullptr) {
		return vformat("The system \"%s\" has a script, which cannot run on a worker thread.", in_desc_arg.name);
	}
	const ComponentId stray = SwarmAccess::find_stray_write(in_desc_arg.terms, in_desc_arg.writes);
	if (stray != INVALID_COMPONENT) {
		return vformat("The system \"%s\" writes the component \"%s\", which is not one of its columns.", in_desc_arg.name, world->get_component_info(stray).name);
	}
	return String();
}

bool SwarmSchedule::add_system(const SwarmSystemDesc &in_desc_arg) {
	// The running phase holds references into the entries, which adding one would move.
	RETURN_VALUE_IF_MSG(world->is_locked(), false, "A system cannot be added while a system runs.");
	RETURN_VALUE_IF_MSG(in_desc_arg.name.is_empty(), false, "A system needs a name.");
	RETURN_VALUE_IF_MSG(in_desc_arg.system.is_null(), false, vformat("The system \"%s\" has nothing to run.", in_desc_arg.name));
	RETURN_VALUE_IF_BAD_INDEX(in_desc_arg.phase, PHASE_COUNT, false);
	RETURN_VALUE_IF_MSG(by_name.has(in_desc_arg.name), false, vformat("The schedule already has a system named \"%s\".", in_desc_arg.name));
	// A stock system hands back a copy of itself bound to the world's columns, whichever way it was added.
	SwarmSystemDesc desc = in_desc_arg;
	if (!in_desc_arg.system->describe(*world.ptr(), desc)) {
		return false;
	}
	RETURN_VALUE_IF_MSG(desc.system != in_desc_arg.system && in_desc_arg.system->get_script_instance() != nullptr, false, vformat("The system \"%s\" runs a native loop, so its script would never run.", desc.name));
	Entry entry{ desc.name, desc.phase, LocalVector<StringName>(desc.after.span()), SwarmQuery(world, desc.terms), desc.system, desc.parallel, SwarmAccess(desc.terms, desc.writes) };
	RETURN_VALUE_IF_MSG(!entry.query.is_valid(), false, vformat("The system \"%s\" was not added because its query has a problem.", desc.name));
	const String access_problem = _find_access_problem(desc);
	RETURN_VALUE_IF_MSG(!access_problem.is_empty(), false, access_problem);

	const uint32_t index = entries.size();
	entries.push_back(std::move(entry));
	by_name.insert(desc.name, index);
	LocalVector<uint32_t> next[PHASE_COUNT];
	const String problem = _sort(next);
	if (!problem.is_empty()) {
		by_name.erase(desc.name);
		entries.remove_at(index);
		RETURN_VALUE_AFTER_ERROR_MSG(false, problem);
	}
	for (int phase = 0; phase < PHASE_COUNT; phase++) {
		order[phase] = std::move(next[phase]);
	}
	_make_batches();
	names_checked = false;
	return true;
}

bool SwarmSchedule::script_add_system(const StringName &in_name_arg, const Ref<SwarmSystem> &in_system, const Dictionary &in_options) {
	ScriptOptions options;
	const Array keys = in_options.keys();
	for (int i = 0; i < keys.size(); i++) {
		if (!read_script_option(keys[i], in_options[keys[i]], options)) {
			return false;
		}
	}
	SwarmSystemDesc desc;
	desc.name = in_name_arg;
	desc.system = in_system;
	desc.phase = options.phase;
	for (const String &name : options.after) {
		desc.after.push_back(name);
	}
	if (!world->find_components(options.with, desc.terms.with) || !world->find_components(options.without, desc.terms.without) || !world->find_components(options.optional, desc.terms.optional)) {
		return false;
	}
	return add_system(desc);
}

void SwarmSchedule::_apply_queued_if_idle() {
	if (!world->is_locked()) {
		commands.apply(*world.ptr());
	}
}

ComponentId SwarmSchedule::_find_queued_component(const StringName &in_component) const {
	const ComponentId id = world->find_component(in_component);
	RETURN_VALUE_IF_MSG(id == INVALID_COMPONENT, INVALID_COMPONENT, vformat("The component \"%s\" does not exist.", in_component));
	return id;
}

void SwarmSchedule::queue_destroy_mote(int64_t in_mote) {
	commands.destroy(MoteId::from_bits(uint64_t(in_mote)));
	_apply_queued_if_idle();
}

void SwarmSchedule::queue_add_component(int64_t in_mote, const StringName &in_component) {
	const ComponentId id = _find_queued_component(in_component);
	if (id != INVALID_COMPONENT) {
		commands.add(MoteId::from_bits(uint64_t(in_mote)), id);
		_apply_queued_if_idle();
	}
}

void SwarmSchedule::queue_remove_component(int64_t in_mote, const StringName &in_component) {
	const ComponentId id = _find_queued_component(in_component);
	if (id != INVALID_COMPONENT) {
		commands.remove(MoteId::from_bits(uint64_t(in_mote)), id);
		_apply_queued_if_idle();
	}
}

// A name that is not in the schedule by the first run is most likely a typo, and the order it was meant to
// give is lost without it.
void SwarmSchedule::_warn_unknown_dependencies() {
	if (names_checked) {
		return;
	}
	names_checked = true;
	for (const Entry &entry : entries) {
		for (const StringName &name : entry.after) {
			if (!by_name.has(name)) {
				PRINT_WARNING(vformat("The system \"%s\" runs after \"%s\", which is not in the schedule.", entry.name, name));
			}
		}
	}
}

bool SwarmSchedule::_waits_on(const Entry &in_entry, const Entry &in_other) const {
	for (const StringName &name : in_entry.after) {
		if (name == in_other.name) {
			return true;
		}
	}
	return false;
}

// A system joins the batch when everything in the batch is parallel, none of it conflicts with the system and
// the system waits on none of it.
bool SwarmSchedule::_can_join(const Batch &in_batch, int in_phase, const Entry &in_entry) const {
	if (!in_entry.parallel) {
		return false;
	}
	for (uint32_t i = in_batch.first; i < in_batch.first + in_batch.count; i++) {
		const Entry &member = entries[order[in_phase][i]];
		if (!member.parallel || member.access.conflicts_with(in_entry.access) || _waits_on(in_entry, member)) {
			return false;
		}
	}
	return true;
}

// Batches are runs of neighbors in `order`, so the order of the systems stays as sorted.
void SwarmSchedule::_make_batches() {
	for (int phase = 0; phase < PHASE_COUNT; phase++) {
		batches[phase].clear();
		for (uint32_t i = 0; i < order[phase].size(); i++) {
			if (!batches[phase].is_empty() && _can_join(batches[phase][batches[phase].size() - 1], phase, entries[order[phase][i]])) {
				batches[phase][batches[phase].size() - 1].count++;
			} else {
				batches[phase].push_back({ i, 1 });
			}
		}
	}
}

void SwarmSchedule::_run_alone(Entry &in_entry, double in_delta_arg) {
	{
		const SwarmLock lock(*world.ptr());
		in_entry.query.each([&](const SwarmSpan &in_span) { in_entry.system->run(in_span, in_delta_arg, commands); });
	}
	commands.apply(*world.ptr());
}

void SwarmSchedule::_add_jobs(Entry &in_entry) {
	in_entry.query.refresh();
	for (uint32_t match = 0; match < in_entry.query.get_match_count(); match++) {
		const SwarmSpan span = in_entry.query.get_span(match);
		for (uint32_t first = 0; first < span.count; first += JOB_ROWS) {
			jobs.push_back({ &in_entry, in_entry.query.slice(span, first, MIN(JOB_ROWS, span.count - first)) });
		}
	}
}

// Each job records into a buffer of its own, so the threads share nothing but the columns they were given.
void SwarmSchedule::_run_job(uint32_t in_index, double in_delta_arg) {
	const Job &job = jobs[in_index];
	job.entry->system->run(job.span, in_delta_arg, job_commands[in_index]);
}

void SwarmSchedule::_run_jobs(double in_delta_arg) {
#ifdef THREADS_ENABLED
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	if (parallel_enabled && jobs.size() > 1 && pool != nullptr && pool->get_thread_count() > 1) {
		const WorkerThreadPool::GroupID group = pool->add_template_group_task(this, &SwarmSchedule::_run_job, in_delta_arg, int(jobs.size()), -1, false, "SwarmSchedule");
		pool->wait_for_group_task_completion(group);
		return;
	}
#endif
	for (uint32_t i = 0; i < jobs.size(); i++) {
		_run_job(i, in_delta_arg);
	}
}

void SwarmSchedule::_run_batch(int in_phase, const Batch &in_batch, double in_delta_arg) {
	jobs.clear();
	for (uint32_t i = in_batch.first; i < in_batch.first + in_batch.count; i++) {
		_add_jobs(entries[order[in_phase][i]]);
	}
	if (job_commands.size() < jobs.size()) {
		job_commands.resize(jobs.size());
	}
	{
		const SwarmLock lock(*world.ptr());
		_run_jobs(in_delta_arg);
	}
	for (uint32_t i = 0; i < jobs.size(); i++) {
		job_commands[i].apply(*world.ptr());
	}
}

void SwarmSchedule::run_phase(SwarmPhase in_phase, double in_delta_arg) {
	RETURN_IF_BAD_INDEX(in_phase, PHASE_COUNT);
	_warn_unknown_dependencies();
	for (const Batch &batch : batches[in_phase]) {
		const uint64_t start = time_source ? time_source() : 0;
		Entry &first = entries[order[in_phase][batch.first]];
		if (first.parallel) {
			_run_batch(in_phase, batch, in_delta_arg);
		} else {
			_run_alone(first, in_delta_arg);
		}
		const uint64_t usec = time_source ? time_source() - start : 0;
		for (uint32_t i = batch.first; i < batch.first + batch.count; i++) {
			entries[order[in_phase][i]].usec = usec;
		}
	}
}
