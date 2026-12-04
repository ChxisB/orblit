/**************************************************************************/
/*  character_body_spatial_slide.cpp                                      */

#include "scene/spatial/physics/character_body_spatial.h"

// One move_and_slide() call in grounded mode.
struct CharacterBody3D::GroundedSlide {
	CharacterBody3D &body;
	const bool was_on_floor;
	const bool rising;
	const Vector3 flat_motion; // The requested motion without its vertical part.
	const Vector3 previous_floor_normal;
	Vector3 motion;
	Vector3 total_travel;
	// Off for the first try, so motion on a floor stays stable.
	bool sliding;
	// Constant speed applies once, the first time sliding is on.
	bool can_apply_constant_speed;
	bool pushed_by_ceiling = false;

	void run();
	bool try_move(bool in_first_slide);
	bool follow_slope_down(const PS3DT::MotionResult &in_result);
	bool resolve(PS3DT::MotionResult &r_result);
	void take_ceiling_velocity();
	bool stop_on_slope(const PS3DT::MotionResult &in_result);
	bool meet_wall(PS3DT::MotionResult &r_result, bool in_was_on_wall);
	real_t angle_into_wall(const Vector3 &in_flat_motion) const;
	void cancel_climb(PS3DT::MotionResult &r_result);
	void follow_wall(const PS3DT::MotionResult &in_result, bool in_was_on_wall);
	bool stop_at_steep_angle();
	bool slides_on_hit() const;
	void slide_along(const PS3DT::MotionResult &in_result, bool in_hit_ceiling);
	void stay_on_course(const PS3DT::MotionResult &in_result, bool in_hit_ceiling);
	void keep_constant_speed();
};

void CharacterBody3D::_move_and_slide_grounded(double in_delta, bool in_was_on_floor) {
	const Vector3 motion = velocity * in_delta;
	const bool slides_at_once = !floor_stop_on_slope;
	GroundedSlide slide = {
		*this,
		in_was_on_floor,
		velocity.dot(up_direction) > 0,
		motion.slide(up_direction),
		floor_normal,
		motion,
		Vector3(),
		slides_at_once,
		slides_at_once,
	};

	platform_rid = RID();
	platform_object_id = ObjectID();
	platform_velocity = Vector3();
	platform_angular_velocity = Vector3();
	platform_ceiling_velocity = Vector3();
	floor_normal = Vector3();
	wall_normal = Vector3();
	ceiling_normal = Vector3();

	slide.run();
	_snap_on_floor(in_was_on_floor, slide.rising);

	// Stop gravity from building up while standing.
	if (collision_state.floor && !slide.rising) {
		velocity = velocity.slide(up_direction);
	}
}

void CharacterBody3D::GroundedSlide::run() {
	for (int i = 0; i < body.max_slides; ++i) {
		if (!try_move(i == 0) || motion.is_zero_approx()) {
			return;
		}
		can_apply_constant_speed = !can_apply_constant_speed && !sliding;
		sliding = true;
	}
}

// Returns false when there is nothing left to do.
bool CharacterBody3D::GroundedSlide::try_move(bool in_first_slide) {
	PS3DT::MotionParameters parameters(body.get_global_transform(), motion, body.margin);
	parameters.max_collisions = 6; // Two walls can give 4, the floor 2 more.
	parameters.recovery_as_collision = true; // Also report collisions generated only from recovery.

	PS3DT::MotionResult result;
	const bool collided = body.move_and_collide(parameters, result, false, !sliding);
	body.last_motion = result.travel;
	if (collided) {
		return resolve(result);
	}
	return in_first_slide && follow_slope_down(result);
}

// Walking down a slope leaves the body in the air, so nothing collides. Aim
// along the slope to keep the speed, if a snap would still find the floor.
bool CharacterBody3D::GroundedSlide::follow_slope_down(const PS3DT::MotionResult &in_result) {
	if (!body.floor_constant_speed || !body._on_floor_if_snapped(was_on_floor, rising)) {
		return false;
	}
	can_apply_constant_speed = false;
	sliding = true;
	Transform3D transform = body.get_global_transform();
	transform.origin = transform.origin - in_result.travel;
	body.set_global_transform(transform);

	// The line where the motion plane meets the floor keeps the direction.
	Vector3 along_slope = body.up_direction.cross(motion).cross(previous_floor_normal);
	along_slope.normalize();
	motion = along_slope * (flat_motion.length());
	return true;
}

bool CharacterBody3D::GroundedSlide::resolve(PS3DT::MotionResult &r_result) {
	body.motion_results.push_back(r_result);
	const bool was_on_wall = body.collision_state.wall;
	CollisionState found;
	body._set_collision_direction(r_result, found);
	take_ceiling_velocity();

	if (stop_on_slope(r_result)) {
		return false;
	}
	if (r_result.remainder.is_zero_approx()) {
		motion = Vector3();
		return false;
	}

	bool redirected = false;
	if (found.wall && (flat_motion.dot(body.wall_normal) <= 0)) {
		redirected = body.floor_block_on_wall && meet_wall(r_result, was_on_wall);
		redirected = stop_at_steep_angle() || redirected;
	}
	if (!redirected) {
		if (slides_on_hit()) {
			slide_along(r_result, found.ceiling);
		} else {
			stay_on_course(r_result, found.ceiling);
		}
	}

	total_travel += r_result.travel;
	keep_constant_speed();
	return true;
}

// A platform above that moves down pushes the body down at least as fast.
void CharacterBody3D::GroundedSlide::take_ceiling_velocity() {
	const Vector3 up = body.up_direction;
	const Vector3 ceiling_velocity = body.platform_ceiling_velocity;
	if (!body.collision_state.ceiling || ceiling_velocity == Vector3() || !(ceiling_velocity.dot(up) < 0)) {
		return;
	}
	// A body that slides on ceilings only takes it from a flat one, or when
	// it moves down anyway.
	if (body.slide_on_ceiling && !(motion.dot(up) < 0) && !((body.ceiling_normal + up).length() < 0.01f)) {
		return;
	}
	pushed_by_ceiling = true;
	const Vector3 pushed = up * up.dot(ceiling_velocity);
	const Vector3 vertical = up * up.dot(body.velocity);
	if (vertical.dot(up) > 0 || pushed.length_squared() > vertical.length_squared()) {
		body.velocity = pushed + body.velocity.slide(up);
	}
}

bool CharacterBody3D::GroundedSlide::stop_on_slope(const PS3DT::MotionResult &in_result) {
	const bool falling_straight = (body.velocity.normalized() + body.up_direction).length() < 0.01f;
	if (!body.collision_state.floor || !body.floor_stop_on_slope || !falling_straight) {
		return false;
	}
	Transform3D transform = body.get_global_transform();
	if (in_result.travel.length() <= body.margin + CMP_EPSILON) {
		transform.origin -= in_result.travel;
	}
	body.set_global_transform(transform);
	body.velocity = Vector3();
	body.last_motion = Vector3();
	motion = Vector3();
	return true;
}

real_t CharacterBody3D::GroundedSlide::angle_into_wall(const Vector3 &in_flat_motion) const {
	const Vector3 flat_normal = body.wall_normal.slide(body.up_direction).normalized();
	return Math::abs(Math::acos(-flat_normal.dot(in_flat_motion.normalized())));
}

// Stops a wall from being climbed. Returns true if it took over the motion.
bool CharacterBody3D::GroundedSlide::meet_wall(PS3DT::MotionResult &r_result, bool in_was_on_wall) {
	// Test the current motion, not the requested one, or the body cannot
	// stand on slopes. Over 90 degrees it runs along the wall.
	if (!(angle_into_wall(motion.slide(body.up_direction)) < .5 * Math::PI)) {
		return false;
	}
	if (was_on_floor && !rising) {
		cancel_climb(r_result);
	} else {
		motion = r_result.remainder;
	}
	follow_wall(r_result, in_was_on_wall);
	return true;
}

void CharacterBody3D::GroundedSlide::cancel_climb(PS3DT::MotionResult &r_result) {
	Transform3D transform = body.get_global_transform();
	const real_t travelled = r_result.travel.length();
	const real_t cancel_limit = MIN(0.1f, body.margin * 20.0f);
	if (travelled <= body.margin + CMP_EPSILON) {
		transform.origin -= r_result.travel;
		r_result.travel = Vector3(); // Constant speed must not count it.
	} else if (travelled < cancel_limit) {
		// Undoing a long move would keep the body from ever reaching a wall.
		transform.origin -= r_result.travel.slide(body.up_direction);
		motion = motion.slide(body.up_direction);
		r_result.travel = Vector3();
	} else {
		r_result.travel = r_result.travel.slide(body.up_direction);
		motion = r_result.remainder;
	}
	body.set_global_transform(transform);
	// Rounding would otherwise let the body creep up the wall.
	body._snap_on_floor(true, false);
}

void CharacterBody3D::GroundedSlide::follow_wall(const PS3DT::MotionResult &in_result, bool in_was_on_wall) {
	const Vector3 up = body.up_direction;
	const Vector3 forward = body.wall_normal.slide(up).normalized();
	motion = motion.slide(forward);

	if (rising) {
		// The wall's slope scales the horizontal part. The vertical part stays.
		const Vector3 along_wall = body.velocity.slide(in_result.collisions[0].normal);
		body.velocity = up * up.dot(body.velocity) + along_wall.slide(up);
	} else {
		body.velocity = body.velocity.slide(forward);
	}

	// Moving diagonally into a leaning wall would slow the body down, so
	// follow the corner between the wall and the floor it was on.
	if (was_on_floor && !rising && (motion.dot(up) > 0.0)) {
		const Vector3 corner = previous_floor_normal.cross(body.wall_normal);
		if (corner != Vector3()) {
			motion = corner * motion.dot(corner);
		}
	}

	// A second wall stops the body, or it would jitter in the corner.
	bool stop = in_was_on_wall && !rising;
	// Unless it can still slide down. This avoids jitter under leaning walls.
	if (!body.collision_state.floor && motion.dot(up) < 0) {
		const Vector3 down_wall = motion.slide(body.wall_normal);
		if (down_wall.dot(up) < 0) {
			stop = false;
			motion = down_wall;
		}
	}
	if (stop) {
		motion = Vector3();
		body.velocity = Vector3();
	}
}

// Below wall_min_slide_angle the body stops instead of sliding sideways.
bool CharacterBody3D::GroundedSlide::stop_at_steep_angle() {
	if (!was_on_floor || !(body.wall_min_slide_angle > 0.0)) {
		return false;
	}
	if (!(angle_into_wall(flat_motion) < body.wall_min_slide_angle)) {
		return false;
	}
	const Vector3 up = body.up_direction;
	motion = up * motion.dot(up);
	body.velocity = up * body.velocity.dot(up);
	return true;
}

bool CharacterBody3D::GroundedSlide::slides_on_hit() const {
	const bool floor_allows = sliding || !body.collision_state.floor;
	const bool ceiling_allows = !body.collision_state.ceiling || body.slide_on_ceiling || !rising;
	return floor_allows && ceiling_allows && !pushed_by_ceiling;
}

void CharacterBody3D::GroundedSlide::slide_along(const PS3DT::MotionResult &in_result, bool in_hit_ceiling) {
	const Vector3 up = body.up_direction;
	const Vector3 normal = in_result.collisions[0].normal;
	Vector3 slid = in_result.remainder.slide(normal);
	if (body.collision_state.floor && !body.collision_state.wall && !flat_motion.is_zero_approx()) {
		// Keep the direction across the floor, with the speed the plain slide
		// gives. So slopes change speed unless constant speed is on.
		const real_t length = slid.length();
		slid = up.cross(in_result.remainder).cross(body.floor_normal);
		slid.normalize();
		slid *= length;
	}
	motion = slid.dot(body.velocity) > 0.0 ? slid : Vector3();

	if (!body.slide_on_ceiling || !in_hit_ceiling) {
		return;
	}
	if (rising) {
		body.velocity = body.velocity.slide(normal);
	} else {
		body.velocity = up * up.dot(body.velocity); // No speed up down a slope.
	}
}

void CharacterBody3D::GroundedSlide::stay_on_course(const PS3DT::MotionResult &in_result, bool in_hit_ceiling) {
	motion = in_result.remainder;
	if (in_hit_ceiling && !body.slide_on_ceiling && rising) {
		body.velocity = body.velocity.slide(body.up_direction);
		motion = motion.slide(body.up_direction);
	}
}

void CharacterBody3D::GroundedSlide::keep_constant_speed() {
	if (!was_on_floor || !body.floor_constant_speed || !can_apply_constant_speed) {
		return;
	}
	if (!body.collision_state.floor || motion.is_zero_approx()) {
		return;
	}
	const Vector3 flat_travel = total_travel.slide(body.up_direction);
	motion = motion.normalized() * MAX(0, (flat_motion.length() - flat_travel.length()));
}

void CharacterBody3D::_move_and_slide_floating(double in_delta) {
	Vector3 motion = velocity * in_delta;

	platform_rid = RID();
	platform_object_id = ObjectID();
	floor_normal = Vector3();
	platform_velocity = Vector3();
	platform_angular_velocity = Vector3();

	for (int i = 0; i < max_slides; ++i) {
		PS3DT::MotionParameters parameters(get_global_transform(), motion, margin);
		parameters.recovery_as_collision = true; // Also report collisions generated only from recovery.

		PS3DT::MotionResult result;
		const bool collided = move_and_collide(parameters, result, false, false);
		last_motion = result.travel;
		if (!collided || !_floating_slide(result, i == 0, motion) || motion.is_zero_approx()) {
			return;
		}
	}
}

// Turns a hit into the next motion. Returns false when none is left.
bool CharacterBody3D::_floating_slide(const PS3DT::MotionResult &in_result, bool in_first_slide, Vector3 &r_motion) {
	motion_results.push_back(in_result);
	CollisionState found;
	_set_collision_direction(in_result, found);

	if (in_result.remainder.is_zero_approx()) {
		return false;
	}
	if (wall_min_slide_angle != 0 && Math::acos(wall_normal.dot(-velocity.normalized())) < wall_min_slide_angle + FLOOR_ANGLE_THRESHOLD) {
		// Too head on to slide.
		r_motion = Vector3();
		if (in_result.travel.length() < margin + CMP_EPSILON) {
			Transform3D transform = get_global_transform();
			transform.origin -= in_result.travel;
			set_global_transform(transform);
		}
	} else if (in_first_slide) {
		const Vector3 along_wall = in_result.remainder.slide(wall_normal).normalized();
		r_motion = along_wall * (r_motion.length() - in_result.travel.length());
	} else {
		r_motion = in_result.remainder.slide(wall_normal);
	}
	return r_motion.dot(velocity) > 0.0;
}
