/**************************************************************************/
/*  swarm_system.cpp                                                      */

#include "swarm_system.h"

#include "swarm_bulk.h"

#include "core/object/class_registry.h" // IWYU pragma: keep. `ORBLIT_VIRTUAL_BIND` macro.

void SwarmSystem::register_members() {
	ORBLIT_VIRTUAL_BIND(_run, "columns", "delta");
}

void SwarmSystem::run(const SwarmSpan &in_span, double in_delta_arg, CommandBuffer &) {
	if (!ORBLIT_VIRTUAL_IS_OVERRIDDEN(_run)) {
		return;
	}
	Dictionary columns = SwarmBulk::pack(in_span);
	if (ORBLIT_VIRTUAL_CALL(_run, columns, in_delta_arg)) {
		SwarmBulk::unpack(in_span, columns);
	}
}

bool SwarmSystem::describe(const SwarmWorld &, SwarmSystemDesc &) const {
	return true;
}
