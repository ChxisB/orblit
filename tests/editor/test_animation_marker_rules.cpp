/**************************************************************************/
/*  test_animation_marker_rules.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_animation_marker_rules)

#ifdef TOOLS_ENABLED

#include "editor/animation/animation_marker_rules.h"

namespace TestAnimationMarkerRules {

using namespace AnimationMarkerRules;

MarkerView make_view() {
	MarkerView view;
	view.scroll = 1.0;
	view.scale = 100;
	view.name_limit = 50;
	return view;
}

TEST_CASE("[Editor] A marker sits at its time, shifted by the scroll and the name column") {
	const MarkerView view = make_view();
	CHECK(get_marker_x(1.0, view) == doctest::Approx(50.0));
	CHECK(get_marker_x(2.5, view) == doctest::Approx(200.0));
	CHECK(get_marker_x(0.0, view) == doctest::Approx(-50.0));
}

TEST_CASE("[Editor] A pixel maps back to the time that put a marker there") {
	const MarkerView view = make_view();
	for (const double time : { 0.0, 1.0, 2.5, 7.25 }) {
		CHECK(get_time_at_x(get_marker_x(time, view), view) == doctest::Approx(time));
	}
}

TEST_CASE("[Editor] A click picks the marker whose box holds the pointer") {
	const MarkerView view = make_view();
	const Rect2 box(-10, 0, 20, 20);
	Vector<double> times;
	times.push_back(1.0);
	times.push_back(2.0);

	// Marker 1 is at x = 150.
	CHECK(find_marker_at(times, box, view, Point2(150, 10), HitOrder::FORWARD, true) == 1);
	CHECK(find_marker_at(times, box, view, Point2(300, 10), HitOrder::FORWARD, true) == -1);
	CHECK(find_marker_at(times, box, view, Point2(150, 30), HitOrder::FORWARD, true) == -1);
}

TEST_CASE("[Editor] Overlapping boxes go to the nearest marker, and a tie goes by the order") {
	const MarkerView view = make_view();
	const Rect2 box(-20, 0, 40, 20);
	Vector<double> times;
	times.push_back(1.0);
	times.push_back(1.2);

	// The markers are at x = 50 and x = 70.
	CHECK(find_marker_at(times, box, view, Point2(55, 10), HitOrder::REVERSE, true) == 0);
	CHECK(find_marker_at(times, box, view, Point2(65, 10), HitOrder::FORWARD, true) == 1);
	// Halfway between the two, the order decides.
	CHECK(find_marker_at(times, box, view, Point2(60, 10), HitOrder::FORWARD, true) == 0);
	CHECK(find_marker_at(times, box, view, Point2(60, 10), HitOrder::REVERSE, true) == 1);
}

TEST_CASE("[Editor] Without the distance rule the first hit in the order wins") {
	const MarkerView view = make_view();
	const Rect2 box(-20, 0, 40, 20);
	Vector<double> times;
	times.push_back(1.0);
	times.push_back(1.2);

	CHECK(find_marker_at(times, box, view, Point2(65, 10), HitOrder::FORWARD, false) == 0);
	CHECK(find_marker_at(times, box, view, Point2(65, 10), HitOrder::REVERSE, false) == 1);
}

TEST_CASE("[Editor] A section runs from the earliest to the latest marker") {
	Vector<double> times;
	times.push_back(2.0);
	times.push_back(0.5);
	times.push_back(4.0);
	times.push_back(1.0);

	const SectionEnds ends = get_section_ends(times);
	CHECK(ends.first == 1);
	CHECK(ends.last == 2);

	Vector<double> one;
	one.push_back(1.0);
	CHECK(get_section_ends(one).first == -1);
	CHECK(get_section_ends(Vector<double>()).last == -1);
}

TEST_CASE("[Editor] A drag moves markers only after the pointer has left the pivot") {
	// A tiny move is ignored.
	MoveStep still = get_move_step(2.0f, 2.0f, 0.0f, 0.0f);
	CHECK_FALSE(still.effective);
	CHECK(still.offset == 0);

	MoveStep forward = get_move_step(2.0f, 2.5f, 0.5f, 0.0f);
	CHECK(forward.effective);
	CHECK(forward.offset == doctest::Approx(0.5));

	MoveStep back = get_move_step(2.0f, 1.5f, -0.5f, 0.0f);
	CHECK(back.effective);
	CHECK(back.offset == doctest::Approx(-0.5));

	// Snapping can bring the time back to the pivot while a move already runs.
	MoveStep returning = get_move_step(2.0f, 2.0f, 0.1f, 0.5f);
	CHECK(returning.effective);
	CHECK(returning.offset == 0);

	// A drag that moves against the snapped direction does not count.
	CHECK_FALSE(get_move_step(2.0f, 2.5f, -0.5f, 0.0f).effective);
}

TEST_CASE("[Editor] A new marker takes the first free name") {
	Ref<Animation> animation;
	animation.instantiate();
	CHECK(get_unused_marker_name(*animation.ptr()) == "new_marker");

	animation->add_marker("new_marker", 0.0);
	CHECK(get_unused_marker_name(*animation.ptr()) == "new_marker_2");

	animation->add_marker("new_marker_2", 1.0);
	animation->add_marker("new_marker_4", 2.0);
	CHECK(get_unused_marker_name(*animation.ptr()) == "new_marker_3");
}

} //namespace TestAnimationMarkerRules

#endif
