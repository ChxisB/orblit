/**************************************************************************/
/*  swarm_schedule.cpp                                                    */

#include "swarm_schedule.h"

namespace {

const char *const PHASE_NAMES[PHASE_COUNT] = { "pre_update", "update", "post_update", "physics" };

} // namespace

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

bool SwarmSchedule::add_system(const SwarmSystemDesc &in_desc_arg) {
	RETURN_VALUE_IF_MSG(in_desc_arg.name.is_empty(), false, "A system needs a name.");
	RETURN_VALUE_IF_MSG(in_desc_arg.system.is_null(), false, vformat("The system \"%s\" has nothing to run.", in_desc_arg.name));
	RETURN_VALUE_IF_BAD_INDEX(in_desc_arg.phase, PHASE_COUNT, false);
	RETURN_VALUE_IF_MSG(by_name.has(in_desc_arg.name), false, vformat("The schedule already has a system named \"%s\".", in_desc_arg.name));
	Entry entry{ in_desc_arg.name, in_desc_arg.phase, LocalVector<StringName>(in_desc_arg.after.span()), SwarmQuery(world, in_desc_arg.terms), in_desc_arg.system };
	RETURN_VALUE_IF_MSG(!entry.query.is_valid(), false, vformat("The system \"%s\" was not added because its query has a problem.", in_desc_arg.name));

	const uint32_t index = entries.size();
	entries.push_back(std::move(entry));
	by_name.insert(in_desc_arg.name, index);
	LocalVector<uint32_t> next[PHASE_COUNT];
	const String problem = _sort(next);
	if (!problem.is_empty()) {
		by_name.erase(in_desc_arg.name);
		entries.remove_at(index);
		RETURN_VALUE_AFTER_ERROR_MSG(false, problem);
	}
	for (int phase = 0; phase < PHASE_COUNT; phase++) {
		order[phase] = std::move(next[phase]);
	}
	names_checked = false;
	return true;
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

void SwarmSchedule::run_phase(SwarmPhase in_phase, double in_delta_arg) {
	RETURN_IF_BAD_INDEX(in_phase, PHASE_COUNT);
	_warn_unknown_dependencies();
	for (const uint32_t index : order[in_phase]) {
		Entry &entry = entries[index];
		const uint64_t start = time_source ? time_source() : 0;
		{
			const SwarmLock lock(*world.ptr());
			entry.query.each([&](const SwarmSpan &in_span) { entry.system->run(in_span, in_delta_arg, commands); });
		}
		commands.apply(*world.ptr());
		entry.usec = time_source ? time_source() - start : 0;
	}
}
