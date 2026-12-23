/**************************************************************************/
/*  test_animation_timeline_math.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_timeline_math)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_timeline_math.h"

namespace TestAnimationTimelineMath {

using namespace AnimationTimelineMath;

TEST_CASE("[Editor] The zoom scale grows towards the slider maximum") {
	CHECK(get_zoom_scale(10, 10) == doctest::Approx(25600));
	CHECK(get_zoom_scale(9, 10) == doctest::Approx(100));
	CHECK(get_zoom_scale(8, 10) == doctest::Approx(100.0 / 256.0));
	CHECK(get_zoom_scale(9.5, 10) > get_zoom_scale(9, 10));
}

TEST_CASE("[Editor] A fit finds the widest zoom that holds the content") {
	ZoomRange range;
	range.min = 0;
	range.max = 10;
	range.step = 1;

	CHECK(get_fit_zoom_value(10, 1000, range) == doctest::Approx(9));
	// A long animation falls through to the smallest slider value.
	CHECK(get_fit_zoom_value(1e9f, 10, range) == doctest::Approx(0));
	// An empty animation fits at the first try.
	CHECK(get_fit_zoom_value(0, 10, range) == doctest::Approx(10));
}

TEST_CASE("[Editor] Wheel zoom keeps the time under the pointer") {
	ZoomView view;
	view.left = 10;
	view.width_before = 20;
	view.width_after = 10;

	const ZoomAnchor mid = get_pointer_zoom_anchor(view, 0.25);
	CHECK(mid.pivot == doctest::Approx(15));
	CHECK(mid.offset == doctest::Approx(2.5));

	const ZoomAnchor left_of_area = get_pointer_zoom_anchor(view, -0.5);
	CHECK(left_of_area.pivot == doctest::Approx(10));
	CHECK(left_of_area.offset == doctest::Approx(0));
}

TEST_CASE("[Editor] Slider zoom works around the play position") {
	ZoomView zoom_in;
	zoom_in.left = 0;
	zoom_in.width_before = 10;
	zoom_in.width_after = 5;

	SUBCASE("a centered or hidden play position zooms on the center") {
		for (const double playhead : { 5.0, 20.0, -1.0 }) {
			const ZoomAnchor anchor = get_playhead_zoom_anchor(zoom_in, playhead);
			CHECK(anchor.pivot == doctest::Approx(5));
			CHECK(anchor.offset == doctest::Approx(2.5));
		}
	}

	SUBCASE("zooming in with the playhead near the right edge anchors the right edge") {
		const ZoomAnchor anchor = get_playhead_zoom_anchor(zoom_in, 8);
		CHECK(anchor.pivot == doctest::Approx(10));
		CHECK(anchor.offset == doctest::Approx(5));
	}

	SUBCASE("the playhead takes the center once the view closes in on it") {
		const ZoomAnchor right = get_playhead_zoom_anchor(zoom_in, 6);
		CHECK(right.pivot == doctest::Approx(6));
		CHECK(right.offset == doctest::Approx(2.5));
		const ZoomAnchor left = get_playhead_zoom_anchor(zoom_in, 3);
		CHECK(left.pivot == doctest::Approx(3));
		CHECK(left.offset == doctest::Approx(2.5));
	}

	SUBCASE("zooming in with the playhead near the left edge anchors the left edge") {
		const ZoomAnchor anchor = get_playhead_zoom_anchor(zoom_in, 2);
		CHECK(anchor.pivot == doctest::Approx(0));
		CHECK(anchor.offset == doctest::Approx(0));
	}

	SUBCASE("zooming out anchors on the left for a playhead left of the new center") {
		ZoomView zoom_out;
		zoom_out.left = 0;
		zoom_out.width_before = 10;
		zoom_out.width_after = 20;
		const ZoomAnchor anchor = get_playhead_zoom_anchor(zoom_out, 8);
		CHECK(anchor.pivot == doctest::Approx(8));
		CHECK(anchor.offset == doctest::Approx(10));
	}
}

TEST_CASE("[Editor] The scroll range covers keys and markers") {
	Ref<Animation> anim;
	anim.instantiate();
	anim->set_length(5);

	SUBCASE("an animation without keys spans its length") {
		const TimeBounds bounds = get_content_bounds(*anim.ptr());
		CHECK(bounds.min == doctest::Approx(0));
		CHECK(bounds.max == doctest::Approx(5));
	}

	SUBCASE("the first and last key of each track widen the range") {
		const int first = anim->add_track(Animation::TYPE_VALUE);
		anim->track_insert_key(first, -1.0, 1);
		anim->track_insert_key(first, 2.0, 2);
		const int second = anim->add_track(Animation::TYPE_VALUE);
		anim->track_insert_key(second, 3.0, 1);
		anim->track_insert_key(second, 7.0, 2);

		const TimeBounds extent = get_key_extent(*anim.ptr());
		CHECK(extent.min == doctest::Approx(-1));
		CHECK(extent.max == doctest::Approx(7));
	}

	SUBCASE("markers widen the content range but not the key extent") {
		anim->add_marker("early", -2.0);
		anim->add_marker("late", 9.0);

		const TimeBounds content = get_content_bounds(*anim.ptr());
		CHECK(content.min == doctest::Approx(-2));
		CHECK(content.max == doctest::Approx(9));
		const TimeBounds extent = get_key_extent(*anim.ptr());
		CHECK(extent.min == doctest::Approx(0));
		CHECK(extent.max == doctest::Approx(5));
	}
}

TEST_CASE("[Editor] The ruler step leaves room for the widest label") {
	RulerLabelMetrics metrics;
	metrics.period_width = 4;
	metrics.max_digit_width = 8;
	metrics.widest_label = 16;
	metrics.margin = 4;

	SUBCASE("a zoomed-in ruler counts in small steps with two decimals") {
		const RulerStep step = get_ruler_step(1000, metrics);
		CHECK(step.decade == 1);
		CHECK(step.step == 5);
		CHECK(step.decimals == 2);
	}

	SUBCASE("a zoomed-out ruler moves to larger decades and fewer decimals") {
		const RulerStep step = get_ruler_step(100, metrics);
		CHECK(step.decade == 10);
		CHECK(step.step == 50);
		CHECK(step.decimals == 1);
	}

	SUBCASE("far out the labels are whole seconds") {
		const RulerStep step = get_ruler_step(1, metrics);
		CHECK(step.decimals == 0);
		CHECK(step.step * 1 / RULER_UNITS_PER_SECOND > 0);
	}
}

TEST_CASE("[Editor] An animation without a step uses a one second step") {
	CHECK(get_goto_step(0, false) == doctest::Approx(1.0));
	CHECK(get_goto_step(0.1, false) == doctest::Approx(0.1));
}

TEST_CASE("[Editor] A precise move takes a quarter of the step") {
	CHECK(get_goto_step(0.2, true) == doctest::Approx(0.05));
	CHECK(get_goto_step(0, true) == doctest::Approx(0.25));
}

TEST_CASE("[Editor] The next step snaps to the grid and stops at the end") {
	CHECK(get_next_step_position(0.5, 0.25, 10) == doctest::Approx(0.75));
	CHECK(get_next_step_position(0.52, 0.25, 10) == doctest::Approx(0.75));
	CHECK(get_next_step_position(9.9, 0.25, 10) == doctest::Approx(10.0));
}

TEST_CASE("[Editor] The previous step snaps to the grid and stops at zero") {
	CHECK(get_previous_step_position(0.5, 0.25) == doctest::Approx(0.25));
	CHECK(get_previous_step_position(0.1, 0.25) == doctest::Approx(0.0));
}

TEST_CASE("[Editor] The step field shows frames per second in FPS mode") {
	CHECK(get_step_field_value(0.25, false) == doctest::Approx(0.25));
	CHECK(get_step_field_value(0.25, true) == doctest::Approx(4.0));
	CHECK(get_step_field_value(0, true) == 0);
}

TEST_CASE("[Editor] A typed frame rate becomes a step, capped at 1000 frames per second") {
	CHECK(get_step_from_field(30, true) == doctest::Approx(1.0 / 30));
	CHECK(get_step_from_field(5000, true) == doctest::Approx(0.001));
	CHECK(get_step_from_field(0, true) == 0);
	CHECK(get_step_from_field(0.5, false) == doctest::Approx(0.5));
}

TEST_CASE("[Editor] The snap unit follows the step field") {
	SnapUnit none = get_snap_unit(0, false, true);
	CHECK(none.seconds == 0);
	CHECK(none.nearest_fps == 0);

	SnapUnit frames = get_snap_unit(30, true, true);
	CHECK(frames.seconds == doctest::Approx(1.0 / 30));
	CHECK(frames.nearest_fps == 0);

	SnapUnit plain = get_snap_unit(0.3, false, false);
	CHECK(plain.seconds == doctest::Approx(0.3));
	CHECK(plain.nearest_fps == 0);
}

TEST_CASE("[Editor] Seconds mode with FPS compatibility rounds the unit to a whole frame rate") {
	SnapUnit rounded = get_snap_unit(0.04, false, true);
	CHECK(rounded.nearest_fps == 25);
	CHECK(rounded.seconds == doctest::Approx(0.04));

	SnapUnit odd = get_snap_unit(0.03, false, true);
	CHECK(odd.nearest_fps == 33);
	CHECK(odd.seconds == doctest::Approx(1.0 / 33));

	// A step above one second is clamped to a second.
	SnapUnit clamped = get_snap_unit(2.5, false, true);
	CHECK(clamped.nearest_fps == 1);
	CHECK(clamped.seconds == doctest::Approx(1.0));
}

TEST_CASE("[Editor] Snapping a time moves it to the grid") {
	SnapOptions plain;
	CHECK(get_snapped_time(0.37f, 0.25, plain) == doctest::Approx(0.25));
	CHECK(get_snapped_time(0.38f, 0.25, plain) == doctest::Approx(0.5));

	SnapOptions precise;
	precise.precise = true;
	CHECK(get_snapped_time(0.37f, 0.25, precise) == doctest::Approx(0.375));

	// The grid starts at the offset when relative, so times keep their distance from it.
	SnapOptions relative;
	relative.relative = true;
	relative.grid_offset = 0.1;
	CHECK(get_snapped_time(0.37f, 0.25, relative) == doctest::Approx(0.4));
}

} //namespace TestAnimationTimelineMath

#endif
