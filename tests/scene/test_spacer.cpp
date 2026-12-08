/**************************************************************************/
/*  test_spacer.cpp                                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_spacer)

#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/spacer.h"

namespace TestSpacer {

TEST_CASE("[Stage][Spacer] Default properties") {
	Spacer *spacer = heap_new(Spacer);

	CHECK(spacer->get_space() == Size2(0, 0));
	CHECK(spacer->get_combined_minimum_size() == Size2(0, 0));
	CHECK(spacer->get_mouse_filter() == Control::MOUSE_FILTER_IGNORE);

	heap_delete(spacer);
}

TEST_CASE("[Stage][Spacer] Space sets the minimum size") {
	Spacer *spacer = heap_new(Spacer);

	SUBCASE("Width and height are independent") {
		spacer->set_space(Size2(40, 10));
		CHECK(spacer->get_space() == Size2(40, 10));
		CHECK(spacer->get_combined_minimum_size() == Size2(40, 10));
	}

	SUBCASE("Negative values clamp to zero") {
		spacer->set_space(Size2(-5, 10));
		CHECK(spacer->get_space() == Size2(0, 10));
	}

	heap_delete(spacer);
}

TEST_CASE("[Stage][Spacer] Pushes its neighbour along a box") {
	VBoxContainer *vbox_container = heap_new(VBoxContainer);
	Stage::get_singleton()->get_root()->add_child(vbox_container);
	vbox_container->set_size(Size2(100, 200));
	vbox_container->set_gap(0);

	Control *before = heap_new(Control);
	Spacer *spacer = heap_new(Spacer);
	Control *after = heap_new(Control);
	before->set_custom_minimum_size(Size2(20, 20));
	after->set_custom_minimum_size(Size2(20, 20));
	spacer->set_space(Size2(0, 30));
	vbox_container->add_child(before);
	vbox_container->add_child(spacer);
	vbox_container->add_child(after);
	Stage::get_singleton()->process(0);

	CHECK(after->get_position().y == doctest::Approx(50));

	spacer->set_space(Size2(0, 60));
	Stage::get_singleton()->process(0);
	CHECK(after->get_position().y == doctest::Approx(80));

	heap_delete(vbox_container);
}

} // namespace TestSpacer
