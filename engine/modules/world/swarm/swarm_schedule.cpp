/**************************************************************************/
/*  swarm_schedule.cpp                                                    */

#include "swarm_schedule.h"

namespace {

const char *const PHASE_NAMES[PHASE_COUNT] = { "pre_update", "update", "post_update", "physics" };

} // namespace

SwarmSchedule::SwarmSchedule(const Ref<SwarmWorld> &p_world, SwarmClock p_clock) :
		world(p_world), time_source(p_clock) {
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
bool SwarmSchedule::_is_ready(const Entry &p_entry, const LocalVector<bool> &p_done) const {
	for (const StringName &name : p_entry.after) {
		const HashMap<StringName, uint32_t>::ConstIterator found = by_name.find(name);
		if (found != by_name.end() && entries[found->value].phase == p_entry.phase && !p_done[found->value]) {
			return false;
		}
	}
	return true;
}

// The first system in the order added that has nothing left to wait for, or -1. Taking the first keeps the
// result the same on every run.
int64_t SwarmSchedule::_find_ready(int p_phase, const LocalVector<bool> &p_done) const {
	for (uint32_t i = 0; i < entries.size(); i++) {
		if (!p_done[i] && entries[i].phase == p_phase && _is_ready(entries[i], p_done)) {
			return i;
		}
	}
	return -1;
}

String SwarmSchedule::_sort(LocalVector<uint32_t> (&r_order)[PHASE_COUNT]) const {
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
			r_order[phase].push_back(uint32_t(next));
		}
	}
	for (uint32_t i = 0; i < entries.size(); i++) {
		if (!done[i]) {
			return vformat("The systems in the %s phase wait on each other, starting with \"%s\".", PHASE_NAMES[entries[i].phase], entries[i].name);
		}
	}
	return String();
}

bool SwarmSchedule::add_system(const SwarmSystemDesc &p_desc) {
	ERR_FAIL_COND_V_MSG(p_desc.name.is_empty(), false, "A system needs a name.");
	ERR_FAIL_COND_V_MSG(p_desc.system.is_null(), false, vformat("The system \"%s\" has nothing to run.", p_desc.name));
	ERR_FAIL_INDEX_V(p_desc.phase, PHASE_COUNT, false);
	ERR_FAIL_COND_V_MSG(by_name.has(p_desc.name), false, vformat("The schedule already has a system named \"%s\".", p_desc.name));
	Entry entry{ p_desc.name, p_desc.phase, LocalVector<StringName>(p_desc.after.span()), SwarmQuery(world, p_desc.terms), p_desc.system };
	ERR_FAIL_COND_V_MSG(!entry.query.is_valid(), false, vformat("The system \"%s\" was not added because its query has a problem.", p_desc.name));

	const uint32_t index = entries.size();
	entries.push_back(std::move(entry));
	by_name.insert(p_desc.name, index);
	LocalVector<uint32_t> next[PHASE_COUNT];
	const String problem = _sort(next);
	if (!problem.is_empty()) {
		by_name.erase(p_desc.name);
		entries.remove_at(index);
		ERR_FAIL_V_MSG(false, problem);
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
				WARN_PRINT(vformat("The system \"%s\" runs after \"%s\", which is not in the schedule.", entry.name, name));
			}
		}
	}
}

void SwarmSchedule::run_phase(SwarmPhase p_phase, double p_delta) {
	ERR_FAIL_INDEX(p_phase, PHASE_COUNT);
	_warn_unknown_dependencies();
	for (const uint32_t index : order[p_phase]) {
		Entry &entry = entries[index];
		const uint64_t start = time_source ? time_source() : 0;
		{
			const SwarmLock lock(*world.ptr());
			entry.query.each([&](const SwarmSpan &p_span) { entry.system->run(p_span, p_delta, commands); });
		}
		commands.apply(*world.ptr());
		entry.usec = time_source ? time_source() - start : 0;
	}
}
