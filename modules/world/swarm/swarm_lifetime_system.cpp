/**************************************************************************/
/*  swarm_lifetime_system.cpp                                             */

#include "swarm_lifetime_system.h"

#include "swarm_schedule.h"

#include "core/object/class_registry.h"

void SwarmLifetimeSystem::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_remaining_source", "source"), &SwarmLifetimeSystem::set_remaining_source);
	ClassRegistry::bind_method(D_METHOD("get_remaining_source"), &SwarmLifetimeSystem::get_remaining_source);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "remaining_source"), "set_remaining_source", "get_remaining_source");
}

bool SwarmLifetimeSystem::describe(const SwarmWorld &p_world, SwarmSystemDesc &r_desc) const {
	Ref<SwarmLifetimeSystem> bound;
	bound.instantiate();
	bound->remaining_source = remaining_source;
	const String problem = SwarmSource::find(p_world, remaining_source, SwarmSource::type_bit(FIELD_FLOAT), bound->remaining);
	ERR_FAIL_COND_V_MSG(!problem.is_empty(), false, vformat("The system \"%s\" was not added. %s", r_desc.name, problem));
	bound->remaining.bind(r_desc.terms);
	r_desc.parallel = true;
	r_desc.writes.push_back(bound->remaining.component);
	r_desc.system = bound;
	return true;
}

void SwarmLifetimeSystem::run(const SwarmSpan &p_span, double p_delta, CommandBuffer &p_commands) {
	// Native code can hand a schedule the system as it is, with no source found and no column to trust.
	if (remaining.component == INVALID_COMPONENT) {
		return;
	}
	uint8_t *value = p_span.columns[remaining.column] + remaining.field_offset;
	for (uint32_t i = 0; i < p_span.count; i++, value += remaining.component_size) {
		float &left = *reinterpret_cast<float *>(value);
		left -= float(p_delta);
		if (left <= 0) {
			p_commands.destroy(p_span.motes[i]);
		}
	}
}
