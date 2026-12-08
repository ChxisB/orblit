/**************************************************************************/
/*  swarm_debugger.cpp                                                    */

#include "swarm_debugger.h"

#include "swarm_schedule.h"
#include "swarm_world.h"

#include "core/debugger/engine_debugger.h"
#include "scene/stage/stage.h"

namespace {

String components_of(const SwarmWorld &p_world, const ComponentSet &p_set) {
	String names;
	for (uint32_t i = 0; i < p_set.size(); i++) {
		names += i > 0 ? String(", ") : String();
		names += String(p_world.get_component_info(p_set.get(i)).name);
	}
	return names;
}

Array make_tables(const SwarmWorld &p_world) {
	Array tables;
	for (uint32_t i = 0; i < p_world.get_archetype_count(); i++) {
		const Archetype &archetype = p_world.get_archetype(i);
		if (archetype.get_count() == 0) {
			continue;
		}
		Array table;
		table.push_back(components_of(p_world, archetype.get_set()));
		table.push_back(archetype.get_count());
		tables.push_back(table);
	}
	return tables;
}

Array make_systems(const SwarmSchedule &p_schedule) {
	Array systems;
	for (uint32_t i = 0; i < p_schedule.get_system_count(); i++) {
		Array system;
		system.push_back(String(p_schedule.get_system_name(i)));
		system.push_back(int(p_schedule.get_system_phase(i)));
		system.push_back(p_schedule.is_system_parallel(i));
		system.push_back(int64_t(p_schedule.get_system_usec(i)));
		systems.push_back(system);
	}
	return systems;
}

Error capture(void *, const String &p_message, const Array &, bool &r_captured) {
	r_captured = p_message == "snapshot";
	if (!r_captured) {
		return ERR_SKIP;
	}
	Stage *stage = Stage::get_singleton();
	const bool has_world = stage != nullptr && stage->has_swarm();
	EngineDebugger::get_singleton()->send_message("swarm:snapshot", has_world ? SwarmDebugger::make_snapshot(*stage->get_swarm_schedule().ptr()) : Array());
	return OK;
}

} // namespace

Array SwarmDebugger::make_snapshot(const SwarmSchedule &p_schedule) {
	const SwarmWorld &world = *p_schedule.get_world().ptr();
	Array snapshot;
	snapshot.push_back(world.get_mote_count());
	snapshot.push_back(p_schedule.is_parallel_enabled());
	snapshot.push_back(make_tables(world));
	snapshot.push_back(make_systems(p_schedule));
	return snapshot;
}

void SwarmDebugger::initialize() {
	EngineDebugger::register_message_capture("swarm", EngineDebugger::Capture(nullptr, &capture));
}

void SwarmDebugger::deinitialize() {
	EngineDebugger::unregister_message_capture("swarm");
}
