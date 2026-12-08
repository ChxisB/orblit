/**************************************************************************/
/*  swarm_motion_system.cpp                                               */

#include "swarm_motion_system.h"

#include "swarm_schedule.h"

#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/object/class_registry.h"

namespace {

// The origin of a Transform3D follows the three rows of its basis.
static_assert(sizeof(Transform3D) == 4 * sizeof(Vector3), "A Transform3D must pack as four Vector3.");
constexpr uint32_t ORIGIN_OFFSET = 3 * sizeof(Vector3);

template <class T>
void add_scaled(const SwarmSpan &in_span, const SwarmSource &in_to, const SwarmSource &in_from, real_t in_scale) {
	uint8_t *to = in_span.columns[in_to.column] + in_to.field_offset;
	const uint8_t *from = in_span.columns[in_from.column] + in_from.field_offset;
	for (uint32_t i = 0; i < in_span.count; i++, to += in_to.component_size, from += in_from.component_size) {
		*reinterpret_cast<T *>(to) += *reinterpret_cast<const T *>(from) * in_scale;
	}
}

} // namespace

void SwarmMotionSystem::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_position_source", "source"), &SwarmMotionSystem::set_position_source);
	ClassRegistry::bind_method(D_METHOD("get_position_source"), &SwarmMotionSystem::get_position_source);
	ClassRegistry::bind_method(D_METHOD("set_velocity_source", "source"), &SwarmMotionSystem::set_velocity_source);
	ClassRegistry::bind_method(D_METHOD("get_velocity_source"), &SwarmMotionSystem::get_velocity_source);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "position_source"), "set_position_source", "get_position_source");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "velocity_source"), "set_velocity_source", "get_velocity_source");
}

String SwarmMotionSystem::_read_sources(const SwarmWorld &in_world) {
	const uint32_t vectors = SwarmSource::type_bit(FIELD_VECTOR2) | SwarmSource::type_bit(FIELD_VECTOR3);
	String problem = SwarmSource::find(in_world, position_source, vectors | SwarmSource::type_bit(FIELD_TRANSFORM3D), position);
	if (problem.is_empty()) {
		problem = SwarmSource::find(in_world, velocity_source, vectors, velocity);
	}
	if (!problem.is_empty()) {
		return problem;
	}
	if ((position.type == FIELD_VECTOR2) != (velocity.type == FIELD_VECTOR2)) {
		return "A Vector2 position needs a Vector2 velocity. A Vector3 or Transform3D position needs a Vector3 velocity.";
	}
	if (position.type == FIELD_TRANSFORM3D) {
		position.field_offset += ORIGIN_OFFSET;
	}
	return String();
}

bool SwarmMotionSystem::describe(const SwarmWorld &in_world, SwarmSystemDesc &out_desc_arg) const {
	Ref<SwarmMotionSystem> bound;
	bound.instantiate();
	bound->position_source = position_source;
	bound->velocity_source = velocity_source;
	const String problem = bound->_read_sources(in_world);
	RETURN_VALUE_IF_MSG(!problem.is_empty(), false, vformat("The system \"%s\" was not added. %s", out_desc_arg.name, problem));
	bound->position.bind(out_desc_arg.terms);
	bound->velocity.bind(out_desc_arg.terms);
	out_desc_arg.parallel = true;
	out_desc_arg.writes.push_back(bound->position.component);
	out_desc_arg.system = bound;
	return true;
}

void SwarmMotionSystem::run(const SwarmSpan &in_span, double in_delta_arg, CommandBuffer &) {
	// Native code can hand a schedule the system as it is, with no sources found and no columns to trust.
	if (position.component == INVALID_COMPONENT) {
		return;
	}
	if (velocity.type == FIELD_VECTOR2) {
		add_scaled<Vector2>(in_span, position, velocity, real_t(in_delta_arg));
	} else {
		add_scaled<Vector3>(in_span, position, velocity, real_t(in_delta_arg));
	}
}
