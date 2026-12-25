/**************************************************************************/
/*  world_wind.cpp                                                        */
/**************************************************************************/

#include "world_wind.h"

#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector4.h"
#include "systems/rendering/rendering_system.h"

namespace WorldWind {

static constexpr const char *WIND_VALUE = "orblit_wind";
static constexpr const char *GUST_VALUE = "orblit_wind_gust";

static State state;

void register_shader_values() {
	RS *rendering = RS::get_singleton();
	rendering->global_shader_parameter_add(WIND_VALUE, RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC4, Vector4());
	rendering->global_shader_parameter_add(GUST_VALUE, RenderingSystemEnums::GLOBAL_VAR_TYPE_VEC2, Vector2(State().gust_size, 0));
}

bool is_shader_value(const StringName &in_name) {
	return in_name == StringName(WIND_VALUE) || in_name == StringName(GUST_VALUE);
}

const State &get_state() {
	return state;
}

void set_state(const State &in_state) {
	state = in_state;
	RS *rendering = RS::get_singleton();
	rendering->global_shader_parameter_set(WIND_VALUE, Vector4(state.velocity.x, state.velocity.y, state.velocity.z, state.gustiness));
	rendering->global_shader_parameter_set(GUST_VALUE, Vector2(state.gust_size, state.gust_offset));
}

Vector3 velocity_at(const Vector3 &in_point) {
	const Vector2 flat(state.velocity.x, state.velocity.z);
	const real_t speed = flat.length();
	if (speed <= 0) {
		return state.velocity;
	}
	const Vector2 along = flat / speed;
	const Vector2 point(in_point.x, in_point.z);
	const real_t k = Math::TAU / state.gust_size;
	const real_t s = k * (point.dot(along) - state.gust_offset);
	const real_t t = k / real_t(1.7) * point.dot(Vector2(-along.y, along.x));
	const real_t gust = real_t(0.65) * Math::sin(s + real_t(1.5) * Math::sin(t)) + real_t(0.35) * Math::sin(3 * s - 2 * t);
	return state.velocity * (1 + state.gustiness * gust);
}

} // namespace WorldWind
