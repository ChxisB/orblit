/**************************************************************************/
/*  test_animation_time_field.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_time_field)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_time_field.h"
#include "editor/widgets/editor_spin_slider.h"

namespace TestAnimationTimeField {

using namespace AnimationTimeField;

TEST_CASE("[Editor] The frame scale is frames per second, or the step when there is none") {
	CHECK(get_frame_scale(0.25f) == doctest::Approx(4.0));
	CHECK(get_frame_scale(0.0f) == 0);
	CHECK(get_frame_scale(-1.0f) == -1.0f);
}

TEST_CASE("[Editor] The field counts seconds, or frames in FPS mode") {
	CHECK(get_seconds(2.5f, false, 0.25f) == doctest::Approx(2.5));
	CHECK(get_seconds(10.0f, true, 0.25f) == doctest::Approx(2.5));
	CHECK(get_seconds(30.0f, true, 1.0f / 30) == doctest::Approx(1.0));
}

TEST_CASE("[Editor] The field shows a time in the unit of its mode") {
	EditorSpinSlider *spinner = heap_new(EditorSpinSlider);

	configure_spinner(*spinner, 1.5f, 10.0, 0.25f, false);
	CHECK(spinner->get_value() == doctest::Approx(1.5));
	CHECK(spinner->get_max() == doctest::Approx(10.0));

	configure_spinner(*spinner, 1.5f, 10.0, 0.25f, true);
	CHECK(spinner->get_value() == doctest::Approx(6.0));
	CHECK(spinner->get_max() == doctest::Approx(40.0));

	heap_delete(spinner);
}

} //namespace TestAnimationTimeField

#endif
