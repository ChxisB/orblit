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
void add_scaled(const SwarmSpan &p_span, const SwarmSource &p_to, const SwarmSource &p_from, real_t p_scale) {
	uint8_t *to = p_span.columns[p_to.column] + p_to.field_offset;
	const uint8_t *from = p_span.columns[p_from.column] + p_from.field_offset;
	for (uint32_t i = 0; i < p_span.count; i++, to += p_to.component_size, from += p_from.component_size) {
		*reinterpret_cast<T *>(to) += *reinterpret_cast<const T *>(from) * p_scale;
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

String SwarmMotionSystem::_read_sources(const SwarmWorld &p_world) {
	const uint32_t vectors = SwarmSource::type_bit(FIELD_VECTOR2) | SwarmSource::type_bit(FIELD_VECTOR3);
	String problem = SwarmSource::find(p_world, position_source, vectors | SwarmSource::type_bit(FIELD_TRANSFORM3D), position);
	if (problem.is_empty()) {
		problem = SwarmSource::find(p_world, velocity_source, vectors, velocity);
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

bool SwarmMotionSystem::describe(const SwarmWorld &p_world, SwarmSystemDesc &r_desc) const {
	Ref<SwarmMotionSystem> bound;
	bound.instantiate();
	bound->position_source = position_source;
	bound->velocity_source = velocity_source;
	const String problem = bound->_read_sources(p_world);
	ERR_FAIL_COND_V_MSG(!problem.is_empty(), false, vformat("The system \"%s\" was not added. %s", r_desc.name, problem));
	bound->position.bind(r_desc.terms);
	bound->velocity.bind(r_desc.terms);
	r_desc.parallel = true;
	r_desc.writes.push_back(bound->position.component);
	r_desc.system = bound;
	return true;
}

void SwarmMotionSystem::run(const SwarmSpan &p_span, double p_delta, CommandBuffer &) {
	// Native code can hand a schedule the system as it is, with no sources found and no columns to trust.
	if (position.component == INVALID_COMPONENT) {
		return;
	}
	if (velocity.type == FIELD_VECTOR2) {
		add_scaled<Vector2>(p_span, position, velocity, real_t(p_delta));
	} else {
		add_scaled<Vector3>(p_span, position, velocity, real_t(p_delta));
	}
}
