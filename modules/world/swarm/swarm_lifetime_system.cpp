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

bool SwarmLifetimeSystem::describe(const SwarmWorld &in_world, SwarmSystemDesc &out_desc_arg) const {
	Ref<SwarmLifetimeSystem> bound;
	bound.instantiate();
	bound->remaining_source = remaining_source;
	const String problem = SwarmSource::find(in_world, remaining_source, SwarmSource::type_bit(FIELD_FLOAT), bound->remaining);
	RETURN_VALUE_IF_MSG(!problem.is_empty(), false, vformat("The system \"%s\" was not added. %s", out_desc_arg.name, problem));
	bound->remaining.bind(out_desc_arg.terms);
	out_desc_arg.parallel = true;
	out_desc_arg.writes.push_back(bound->remaining.component);
	out_desc_arg.system = bound;
	return true;
}

void SwarmLifetimeSystem::run(const SwarmSpan &in_span, double in_delta_arg, CommandBuffer &in_commands) {
	// Native code can hand a schedule the system as it is, with no source found and no column to trust.
	if (remaining.component == INVALID_COMPONENT) {
		return;
	}
	uint8_t *value = in_span.columns[remaining.column] + remaining.field_offset;
	for (uint32_t i = 0; i < in_span.count; i++, value += remaining.component_size) {
		float &left = *reinterpret_cast<float *>(value);
		left -= float(in_delta_arg);
		if (left <= 0) {
			in_commands.destroy(in_span.motes[i]);
		}
	}
}
