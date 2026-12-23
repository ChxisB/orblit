/**************************************************************************/
/*  test_trail.cpp                                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_trail)

#ifndef SPATIAL_DISABLED

#include "core/object/class_registry.h"
#include "scene/resources/gradient.h"
#include "scene/spatial/trail_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/rendering/rendering_system.h"
#include "tests/test_tools.h"

namespace TestTrail {

static void step_frame(double in_delta) {
	Stage::get_singleton()->process(in_delta);
	RS::get_singleton()->emit_signal("frame_pre_draw");
}

static Trail3D *add_trail() {
	Trail3D *trail = Object::cast_to<Trail3D>(ClassRegistry::instantiate("Trail3D"));
	Stage::get_singleton()->get_root()->add_child(trail);
	return trail;
}

static int count_queued_draws(const Object *in_trail) {
	List<Object::Connection> connections;
	RS::get_singleton()->get_signal_connection_list("frame_pre_draw", &connections);
	int count = 0;
	for (const Object::Connection &connection : connections) {
		count += connection.callable.get_object() == in_trail;
	}
	return count;
}

TEST_CASE("[Stage][Trail3D] A length trail with a queued redraw enters the stage without an error") {
	Trail3D *trail = Object::cast_to<Trail3D>(ClassRegistry::instantiate("Trail3D"));
	REQUIRE(trail != nullptr);
	trail->set_limit_mode(Trail3D::LIMIT_MODE_MAX_LENGTH);
	trail->set_width(2.0);

	ErrorDetector errors;
	Stage::get_singleton()->get_root()->add_child(trail);
	CHECK_FALSE(errors.has_error);
	heap_delete(trail);
}

TEST_CASE("[Stage][Trail3D] A lifetime trail set before it enters the stage connects once") {
	Trail3D *trail = Object::cast_to<Trail3D>(ClassRegistry::instantiate("Trail3D"));
	REQUIRE(trail != nullptr);
	trail->set_limit_mode(Trail3D::LIMIT_MODE_MAX_LENGTH);
	trail->set_limit_mode(Trail3D::LIMIT_MODE_LIFETIME);

	ErrorDetector errors;
	Stage::get_singleton()->get_root()->add_child(trail);
	CHECK_FALSE(errors.has_error);
	heap_delete(trail);
}

TEST_CASE("[Trail3D] Choosing a default material mode does not copy a material") {
	Trail3D *trail = Object::cast_to<Trail3D>(ClassRegistry::instantiate("Trail3D"));
	REQUIRE(trail != nullptr);
	trail->set_material_mode(Trail3D::MATERIAL_MODE_ADD);
	CHECK(trail->get_material().is_null());
	trail->set_material_mode(Trail3D::MATERIAL_MODE_MIX);
	CHECK(trail->get_material().is_null());
	heap_delete(trail);
}

TEST_CASE("[Stage][Trail3D] A scaled trail stays where the node has been") {
	Trail3D *trail = add_trail();
	REQUIRE(trail != nullptr);
	trail->set_limit_mode(Trail3D::LIMIT_MODE_MAX_LENGTH);
	trail->set_scale(Vector3(2, 2, 2));
	step_frame(0.1);
	trail->set_position(Vector3(1, 0, 0));
	step_frame(0.1);

	// One unit behind the node is half a unit in its own space, plus the width on both sides.
	CHECK(trail->get_custom_aabb().size.x == doctest::Approx(0.5 + 2 * trail->get_width()));

	ErrorDetector errors;
	trail->set_scale(Vector3(0, 0, 0));
	trail->set_position(Vector3(2, 0, 0));
	step_frame(0.1);
	CHECK_FALSE(errors.has_error);
	heap_delete(trail);
}

TEST_CASE("[Stage][Trail3D] A new gradient redraws a length trail that is standing still") {
	Trail3D *trail = add_trail();
	REQUIRE(trail != nullptr);
	trail->set_limit_mode(Trail3D::LIMIT_MODE_MAX_LENGTH);
	step_frame(0.1);
	REQUIRE(count_queued_draws(trail) == 0);

	Ref<Gradient> gradient;
	gradient.instantiate();
	trail->set_color_gradient(gradient);
	CHECK(count_queued_draws(trail) == 1);
	heap_delete(trail);
}

TEST_CASE("[Stage][Trail3D] A trail cut short while the game is frozen keeps a finite length") {
	Trail3D *trail = add_trail();
	REQUIRE(trail != nullptr);
	const double steps[] = { 0.1, 0.1, 0, 0.1 };
	for (int i = 0; i < 4; i++) {
		trail->set_position(Vector3(i, 0, 0));
		step_frame(steps[i]);
	}
	// The section fixed on the third frame had no time behind it, and is now the tail.
	trail->set_lifetime(0.05);
	trail->set_position(Vector3(4, 0, 0));
	step_frame(0);
	CHECK(Math::is_finite(trail->get_current_length()));
	heap_delete(trail);
}

} // namespace TestTrail

#endif // SPATIAL_DISABLED
