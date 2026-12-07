/**************************************************************************/
/*  controller_double.h                                                   */

#pragma once

#include "../body_controller.h"

namespace TestBodyController {

// Records what the controller saw, so a test reads the input of the last tick.
class TestController final : public BodyController3D {
	ORBLIT_CLASS(TestController, BodyController3D);

public:
	mutable ControlInput last_input;
	int views_applied = 0;
	// The hardest landing seen after a move, since the controller clears it on the next tick.
	float landing_seen = 0.0f;

protected:
	Vector3 get_wish_direction(const ControlInput &in_input) const override {
		last_input = in_input;
		return Vector3(in_input.get_move().x, 0, in_input.get_move().y);
	}

	void apply_view() override { views_applied++; }

	void after_move(const ControlInput &, float) override { landing_seen = MAX(landing_seen, get_landing_speed()); }
};

} // namespace TestBodyController
