/**************************************************************************/
/*  world_falloff_pass.cpp                                                */

#include "world_falloff_pass.h"

#include "core/object/class_registry.h"

void WorldFalloffPass::run(WorldGrid &in_grid, int) const {
	const Vector3i world = in_grid.get_world_size();
	// Sorted here so the result does not depend on the order the two were set in.
	const float inner = MIN(start, end);
	const float outer = MAX(start, end);
	float *values = in_grid.get_values_ptrw();
	in_grid.for_each_cell([&](int in_index, const Vector3i &in_position) {
		const float x = (in_position.x + 0.5f) / world.x * 2.0f - 1.0f;
		const float y = (in_position.y + 0.5f) / world.y * 2.0f - 1.0f;
		const float distance = shape == SHAPE_CIRCLE ? Math::sqrt(x * x + y * y) : MAX(Math::abs(x), Math::abs(y));
		values[in_index] *= 1.0f - Math::smoothstep(inner, outer, distance);
	});
}

void WorldFalloffPass::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_shape", "shape"), &WorldFalloffPass::set_shape);
	ClassRegistry::bind_method(D_METHOD("get_shape"), &WorldFalloffPass::get_shape);
	ClassRegistry::bind_method(D_METHOD("set_start", "start"), &WorldFalloffPass::set_start);
	ClassRegistry::bind_method(D_METHOD("get_start"), &WorldFalloffPass::get_start);
	ClassRegistry::bind_method(D_METHOD("set_end", "end"), &WorldFalloffPass::set_end);
	ClassRegistry::bind_method(D_METHOD("get_end"), &WorldFalloffPass::get_end);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "shape", PROPERTY_HINT_ENUM, "Square,Circle"), "set_shape", "get_shape");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "start", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_start", "get_start");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "end", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_end", "get_end");

	BIND_ENUM_VALUE(SHAPE_SQUARE);
	BIND_ENUM_VALUE(SHAPE_CIRCLE);
}
