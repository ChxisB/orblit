/**************************************************************************/
/*  area_pair_planar.cpp                                                      */

#include "area_pair_planar.h"

#include "collision_solver_planar.h"

// Whether the area changes gravity or damping for the bodies inside it.
static bool overrides_space(const OrblitArea2D *in_area) {
	const auto is_set = [in_area](PS2DE::AreaParameter in_mode) {
		return (int)in_area->get_param(in_mode) != PS2DE::AREA_SPACE_OVERRIDE_DISABLED;
	};
	return is_set(PS2DE::AREA_PARAM_GRAVITY_OVERRIDE_MODE) || is_set(PS2DE::AREA_PARAM_LINEAR_DAMP_OVERRIDE_MODE) || is_set(PS2DE::AREA_PARAM_ANGULAR_DAMP_OVERRIDE_MODE);
}

bool OrblitAreaPair2D::setup(real_t in_step_arg) {
	const bool overlapping = area->collides_with(body) && OrblitCollisionSolver2D::solve(body->get_shape(body_shape), body->get_transform() * body->get_shape_transform(body_shape), Vector2(), area->get_shape(area_shape), area->get_transform() * area->get_shape_transform(area_shape), Vector2(), nullptr, nullptr);

	// Only a change since the last step has anything to apply.
	has_space_override = overlapping != colliding && overrides_space(area);
	process_collision = overlapping != colliding && (has_space_override || area->has_monitor_callback());
	colliding = overlapping;

	return process_collision;
}

bool OrblitAreaPair2D::pre_solve(real_t in_step_arg) {
	if (!process_collision) {
		return false;
	}

	if (has_space_override) {
		body_has_attached_area = colliding;
		if (colliding) {
			body->add_area(area);
		} else {
			body->remove_area(area);
		}
	}

	if (area->has_monitor_callback()) {
		if (colliding) {
			area->add_body_to_query(body, body_shape, area_shape);
		} else {
			area->remove_body_from_query(body, body_shape, area_shape);
		}
	}

	return false; // An area takes no part in solving.
}

void OrblitAreaPair2D::solve(real_t in_step_arg) {}

OrblitAreaPair2D::OrblitAreaPair2D(OrblitBody2D *in_body, int in_body_shape, OrblitArea2D *in_area, int in_area_shape) :
		body(in_body),
		area(in_area),
		body_shape(in_body_shape),
		area_shape(in_area_shape) {
	body->add_constraint(this, 0);
	area->add_constraint(this);
	// A kinematic body has to be active for the pair to be processed.
	if (body->get_mode() == PS2DE::BODY_MODE_KINEMATIC) {
		body->set_active(true);
	}
}

OrblitAreaPair2D::~OrblitAreaPair2D() {
	if (colliding) {
		if (body_has_attached_area) {
			body->remove_area(area);
		}
		if (area->has_monitor_callback()) {
			area->remove_body_from_query(body, body_shape, area_shape);
		}
	}
	body->remove_constraint(this, 0);
	area->remove_constraint(this);
}

bool OrblitArea2Pair2D::setup(real_t in_step_arg) {
	bool seen_by_a = area_a->collides_with(area_b);
	bool seen_by_b = area_b->collides_with(area_a);
	if ((seen_by_a || seen_by_b) && !OrblitCollisionSolver2D::solve(area_a->get_shape(shape_a), area_a->get_transform() * area_a->get_shape_transform(shape_a), Vector2(), area_b->get_shape(shape_b), area_b->get_transform() * area_b->get_shape_transform(shape_b), Vector2(), nullptr, nullptr)) {
		seen_by_a = false;
		seen_by_b = false;
	}

	// Each side reports the other only when that changes and someone listens.
	process_collision_a = seen_by_a != colliding_a && area_a->has_area_monitor_callback() && area_b_monitorable;
	process_collision_b = seen_by_b != colliding_b && area_b->has_area_monitor_callback() && area_a_monitorable;
	colliding_a = seen_by_a;
	colliding_b = seen_by_b;

	return process_collision_a || process_collision_b;
}

bool OrblitArea2Pair2D::pre_solve(real_t in_step_arg) {
	if (process_collision_a) {
		if (colliding_a) {
			area_a->add_area_to_query(area_b, shape_b, shape_a);
		} else {
			area_a->remove_area_from_query(area_b, shape_b, shape_a);
		}
	}

	if (process_collision_b) {
		if (colliding_b) {
			area_b->add_area_to_query(area_a, shape_a, shape_b);
		} else {
			area_b->remove_area_from_query(area_a, shape_a, shape_b);
		}
	}

	return false; // An area takes no part in solving.
}

void OrblitArea2Pair2D::solve(real_t in_step_arg) {}

OrblitArea2Pair2D::OrblitArea2Pair2D(OrblitArea2D *in_area_a, int in_shape_a, OrblitArea2D *in_area_b, int in_shape_b) :
		area_a(in_area_a),
		area_b(in_area_b),
		shape_a(in_shape_a),
		shape_b(in_shape_b),
		area_a_monitorable(in_area_a->is_monitorable()),
		area_b_monitorable(in_area_b->is_monitorable()) {
	area_a->add_constraint(this);
	area_b->add_constraint(this);
}

OrblitArea2Pair2D::~OrblitArea2Pair2D() {
	if (colliding_a && area_a->has_area_monitor_callback() && area_b_monitorable) {
		area_a->remove_area_from_query(area_b, shape_b, shape_a);
	}
	if (colliding_b && area_b->has_area_monitor_callback() && area_a_monitorable) {
		area_b->remove_area_from_query(area_a, shape_a, shape_b);
	}

	area_a->remove_constraint(this);
	area_b->remove_constraint(this);
}
