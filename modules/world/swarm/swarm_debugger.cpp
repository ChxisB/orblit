/**************************************************************************/
/*  swarm_debugger.cpp                                                    */

#include "swarm_debugger.h"

#include "swarm_schedule.h"
#include "swarm_world.h"

#include "core/debugger/engine_debugger.h"
#include "scene/stage/stage.h"

namespace {

String components_of(const SwarmWorld &in_world, const ComponentSet &in_set_arg) {
	String names;
	for (uint32_t i = 0; i < in_set_arg.size(); i++) {
		names += i > 0 ? String(", ") : String();
		names += String(in_world.get_component_info(in_set_arg.get(i)).name);
	}
	return names;
}

Array make_tables(const SwarmWorld &in_world) {
	Array tables;
	for (uint32_t i = 0; i < in_world.get_archetype_count(); i++) {
		const Archetype &archetype = in_world.get_archetype(i);
		if (archetype.get_count() == 0) {
			continue;
		}
		Array table;
		table.push_back(components_of(in_world, archetype.get_set()));
		table.push_back(archetype.get_count());
		tables.push_back(table);
	}
	return tables;
}

Array make_systems(const SwarmSchedule &in_schedule) {
	Array systems;
	for (uint32_t i = 0; i < in_schedule.get_system_count(); i++) {
		Array system;
		system.push_back(String(in_schedule.get_system_name(i)));
		system.push_back(int(in_schedule.get_system_phase(i)));
		system.push_back(in_schedule.is_system_parallel(i));
		system.push_back(int64_t(in_schedule.get_system_usec(i)));
		systems.push_back(system);
	}
	return systems;
}

Error capture(void *, const String &in_message, const Array &, bool &out_captured) {
	out_captured = in_message == "snapshot";
	if (!out_captured) {
		return ERR_SKIP;
	}
	Stage *stage = Stage::get_singleton();
	const bool has_world = stage != nullptr && stage->has_swarm();
	EngineDebugger::get_singleton()->send_message("swarm:snapshot", has_world ? SwarmDebugger::make_snapshot(*stage->get_swarm_schedule().ptr()) : Array());
	return OK;
}

} // namespace

Array SwarmDebugger::make_snapshot(const SwarmSchedule &in_schedule) {
	const SwarmWorld &world = *in_schedule.get_world().ptr();
	Array snapshot;
	snapshot.push_back(world.get_mote_count());
	snapshot.push_back(in_schedule.is_parallel_enabled());
	snapshot.push_back(make_tables(world));
	snapshot.push_back(make_systems(in_schedule));
	return snapshot;
}

void SwarmDebugger::initialize() {
	EngineDebugger::register_message_capture("swarm", EngineDebugger::Capture(nullptr, &capture));
}

void SwarmDebugger::deinitialize() {
	EngineDebugger::unregister_message_capture("swarm");
}
