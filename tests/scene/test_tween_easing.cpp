/**************************************************************************/
/*  test_tween_easing.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_tween_easing)

#include "scene/animation/tween.h"

namespace TestTweenEasing {

TEST_CASE("[Tween] Every easing starts and ends on its end points") {
	for (int trans = 0; trans < Tween::TRANS_MAX; trans++) {
		for (int ease = 0; ease < Tween::EASE_MAX; ease++) {
			CAPTURE(trans);
			CAPTURE(ease);
			const Tween::TransitionType transition = Tween::TransitionType(trans);
			const Tween::EaseType way = Tween::EaseType(ease);
			// The exponential curve misses by a thousandth of the change.
			CHECK(Math::abs(Tween::run_equation(transition, way, 0, 5, 10, 2) - 5) < 0.02);
			CHECK(Math::abs(Tween::run_equation(transition, way, 2, 5, 10, 2) - 15) < 0.02);
		}
	}
}

} // namespace TestTweenEasing
