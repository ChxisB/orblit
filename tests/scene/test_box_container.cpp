/**************************************************************************/
/*  test_box_container.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_box_container)

#include "scene/ui/box_container.h"
#include "tests/scene/container_rig.h"
#include "tests/scene/mock_control.h"

namespace TestBoxContainer {

using container_rig::has_size;
using container_rig::is_at;

// Both box orientations behave alike with the roles of x and y swapped. A
// test states every distance along the box and across it, and the axis turns
// the pair into a point for the orientation under test.
struct Axis {
	bool vertical;
	const char *name;

	Vector2 at(real_t p_along, real_t p_across) const {
		return vertical ? Vector2(p_across, p_along) : Vector2(p_along, p_across);
	}

	BoxContainer *make_box() const {
		return vertical ? static_cast<BoxContainer *>(heap_new(VBoxContainer)) : heap_new(HBoxContainer);
	}

	void set_flags_along(Control *p_child, int p_flags) const {
		vertical ? p_child->set_v_size_flags(p_flags) : p_child->set_h_size_flags(p_flags);
	}

	void set_flags_across(Control *p_child, int p_flags) const {
		vertical ? p_child->set_h_size_flags(p_flags) : p_child->set_v_size_flags(p_flags);
	}
};

const Axis AXES[] = { { false, "horizontal" }, { true, "vertical" } };

// Size flags to give the lone child, and how far from the start it ends up.
struct FlagStep {
	int flags;
	real_t offset;
	const char *what;
};

struct AlignmentStep {
	BoxContainer::AlignmentMode mode;
	real_t offset;
	const char *what;
};

const FlagStep FLAGS_ALONG[] = {
	{ Control::SIZE_FILL, 0, "A filling child sits at the start of the box." },
	{ Control::SIZE_SHRINK_BEGIN, 0, "A child that does not expand gets no spare room, so shrink begin sits at the start." },
	{ Control::SIZE_SHRINK_CENTER, 0, "A child that does not expand gets no spare room, so shrink center sits at the start." },
	{ Control::SIZE_SHRINK_END, 0, "A child that does not expand gets no spare room, so shrink end sits at the start." },
	{ Control::SIZE_EXPAND | Control::SIZE_SHRINK_BEGIN, 0, "An expanding child with shrink begin sits at the start." },
	{ Control::SIZE_EXPAND | Control::SIZE_SHRINK_CENTER, 40, "An expanding child with shrink center sits in the middle of its share." },
	{ Control::SIZE_EXPAND | Control::SIZE_SHRINK_END, 80, "An expanding child with shrink end sits at the end of its share." },
};

const FlagStep FLAGS_ACROSS[] = {
	{ Control::SIZE_FILL, 0, "A filling child sits at the near edge across the box." },
	{ Control::SIZE_SHRINK_BEGIN, 0, "Shrink begin sits at the near edge across the box." },
	{ Control::SIZE_SHRINK_CENTER, 50, "Shrink center sits in the middle across the box." },
	{ Control::SIZE_SHRINK_END, 100, "Shrink end sits at the far edge across the box." },
};

const AlignmentStep ALIGNMENTS[] = {
	{ BoxContainer::ALIGNMENT_BEGIN, 0, "Alignment begin packs the child at the start." },
	{ BoxContainer::ALIGNMENT_CENTER, 50, "Alignment center packs the child in the middle." },
	{ BoxContainer::ALIGNMENT_END, 100, "Alignment end packs the child at the end." },
};

TEST_CASE("[Stage][BoxContainer] defaults") {
	for (const Axis &axis : AXES) {
		CAPTURE(axis.name);
		ContainerRig<BoxContainer> rig(axis.make_box(), Size2(100, 100));
		Control *child = rig.add();
		rig.settle();

		CHECK_MESSAGE(rig->get_alignment() == BoxContainer::ALIGNMENT_BEGIN, "A box packs its children at the start by default.");
		CHECK_MESSAGE(rig->is_vertical() == axis.vertical, "The box has the orientation it was made with.");
		CHECK_MESSAGE(is_at(child, Point2(0, 0)), "The first child sits at the start.");
		CHECK_MESSAGE(child->get_h_size_flags() == Control::SIZE_FILL, "Children fill horizontally by default.");
		CHECK_MESSAGE(child->get_v_size_flags() == Control::SIZE_FILL, "Children fill vertically by default.");
		CHECK_MESSAGE(has_size(child, axis.at(0, 100)), "A child takes its minimum size along the box and the full size across it.");
	}
}

TEST_CASE("[Stage][BoxContainer] size flags along the box") {
	for (const Axis &axis : AXES) {
		CAPTURE(axis.name);
		ContainerRig<BoxContainer> rig(axis.make_box(), Size2(100, 100));
		Control *child = rig.add(Size2(20, 20));

		for (const FlagStep &step : FLAGS_ALONG) {
			axis.set_flags_along(child, step.flags);
			rig.settle();
			CHECK_MESSAGE(is_at(child, axis.at(step.offset, 0)), step.what);
		}
	}
}

TEST_CASE("[Stage][BoxContainer] size flags across the box") {
	for (const Axis &axis : AXES) {
		CAPTURE(axis.name);
		ContainerRig<BoxContainer> rig(axis.make_box(), Size2(100, 100));
		Control *child = rig.add();

		for (const FlagStep &step : FLAGS_ACROSS) {
			axis.set_flags_across(child, step.flags);
			rig.settle();
			CHECK_MESSAGE(is_at(child, axis.at(0, step.offset)), step.what);
		}
	}
}

TEST_CASE("[Stage][BoxContainer] alignment") {
	for (const Axis &axis : AXES) {
		CAPTURE(axis.name);
		ContainerRig<BoxContainer> rig(axis.make_box(), Size2(100, 100));
		Control *child = rig.add();

		for (const AlignmentStep &step : ALIGNMENTS) {
			rig->set_alignment(step.mode);
			rig.settle();
			CHECK_MESSAGE(is_at(child, axis.at(step.offset, 0)), step.what);
		}
	}
}

TEST_CASE("[Stage][BoxContainer] alignment mirrors in a right to left layout") {
	const AlignmentStep mirrored[] = {
		{ BoxContainer::ALIGNMENT_BEGIN, 100, "Alignment begin packs the child at the right edge." },
		{ BoxContainer::ALIGNMENT_CENTER, 50, "Alignment center still packs the child in the middle." },
		{ BoxContainer::ALIGNMENT_END, 0, "Alignment end packs the child at the left edge." },
	};
	ContainerRig<HBoxContainer> rig(heap_new(HBoxContainer), Size2(100, 100));
	Control *child = rig.add();
	rig->set_layout_direction(Control::LAYOUT_DIRECTION_RTL);

	for (const AlignmentStep &step : mirrored) {
		rig->set_alignment(step.mode);
		rig.settle();
		CHECK_MESSAGE(is_at(child, Point2(step.offset, 0)), step.what);
	}
}

TEST_CASE("[Stage][BoxContainer] children are separated and spaced apart") {
	for (const Axis &axis : AXES) {
		CAPTURE(axis.name);

		ContainerRig<BoxContainer> separated(axis.make_box(), Size2(100, 100));
		separated.add();
		Control *after_gap = separated.add();
		separated->add_theme_constant_override("separation", 10);
		separated.settle();
		CHECK_MESSAGE(is_at(after_gap, axis.at(10, 0)), "Children are separated by the separation value.");

		ContainerRig<BoxContainer> spaced(axis.make_box(), Size2(100, 100));
		spaced.add();
		spaced->add_spacer();
		Control *after_spacer = spaced.add();
		spaced->add_theme_constant_override("separation", 0);
		spaced.settle();
		CHECK_MESSAGE(is_at(after_spacer, axis.at(100, 0)), "A spacer pushes the children apart.");
	}
}

TEST_CASE("[Stage][BoxContainer] expanding children share the spare room") {
	for (const Axis &axis : AXES) {
		CAPTURE(axis.name);
		ContainerRig<BoxContainer> rig(axis.make_box(), Size2(100, 100));
		Control *first = rig.add();
		Control *second = rig.add();
		rig->add_theme_constant_override("separation", 0);
		axis.set_flags_along(first, Control::SIZE_EXPAND_FILL);

		// The second child follows the first, so its offset is the first child's length.
		const auto check_split = [&](real_t p_first, real_t p_second, const char *p_what) {
			rig.settle();
			CHECK_MESSAGE(has_size(first, axis.at(p_first, 100)), p_what);
			CHECK_MESSAGE(has_size(second, axis.at(p_second, 100)), p_what);
			CHECK_MESSAGE(is_at(first, axis.at(0, 0)), p_what);
			CHECK_MESSAGE(is_at(second, axis.at(p_first, 0)), p_what);
		};

		check_split(100, 0, "One expanding child takes all the room and the other keeps its minimum.");

		second->set_custom_minimum_size(axis.at(20, 0));
		check_split(80, 20, "The expanding child gives up room for the minimum size of the other.");

		axis.set_flags_along(second, Control::SIZE_EXPAND_FILL);
		check_split(50, 50, "Two expanding children share the room equally.");

		second->set_stretch_ratio(3);
		check_split(25, 75, "Room is shared in proportion to the stretch ratios.");
	}
}

struct DesiredSizeStep {
	real_t first_desired;
	real_t second_desired;
	real_t box_length;
	real_t first_length;
	real_t second_length;
	const char *relation;
};

// The box may grow to 100 along its axis. The relation names how the two
// desired sizes compare with that limit.
const DesiredSizeStep DESIRED_SIZES[] = {
	{ 50, 50, 100, 50, 50, "a + b = c, equal sizes" },
	{ 200, 200, 100, 50, 50, "a + b > c, equal sizes" },
	{ 10, 10, 20, 10, 10, "a + b < c, equal sizes" },
	{ 75, 25, 100, 75, 25, "a + b = c, different sizes" },
	{ 300, 100, 100, 75, 25, "a + b > c, different sizes" },
	{ 40, 20, 60, 40, 20, "a + b < c, different sizes" },
};

TEST_CASE("[Stage][BoxContainer] children share the room by desired size") {
	for (const Axis &axis : AXES) {
		CAPTURE(axis.name);
		ContainerRig<BoxContainer> rig(axis.make_box(), Size2(100, 100));
		MockControl *first = rig.add<MockControl>();
		MockControl *second = rig.add<MockControl>();
		rig->set_custom_maximum_size(Size2(100, 100));
		// Without this a child's desired size is capped by the box's maximum, which hides the over-limit cases.
		rig->set_propagate_maximum_size(false);
		rig->add_theme_constant_override("separation", 0);

		for (const DesiredSizeStep &step : DESIRED_SIZES) {
			CAPTURE(step.relation);
			first->set_desired_size(axis.at(step.first_desired, 0));
			second->set_desired_size(axis.at(step.second_desired, 0));
			rig->set_size(Size2());
			rig.settle();

			CHECK_MESSAGE(rig->get_size().is_equal_approx(axis.at(step.box_length, 0)), "The box grows to fit its children, up to its maximum size.");
			CHECK_MESSAGE((has_size(first, axis.at(step.first_length, 0)) && has_size(second, axis.at(step.second_length, 0))), "Each child takes its desired size, scaled down together when they do not fit.");
		}
	}
}

TEST_CASE("[Stage][BoxContainer] desired size wins over expanding") {
	for (const Axis &axis : AXES) {
		CAPTURE(axis.name);
		ContainerRig<BoxContainer> rig(axis.make_box(), Size2(100, 100));
		MockControl *first = rig.add<MockControl>();
		MockControl *second = rig.add<MockControl>();
		Control *expanding = rig.add();
		first->set_desired_size(axis.at(50, 0));
		second->set_desired_size(axis.at(50, 0));
		axis.set_flags_along(expanding, Control::SIZE_EXPAND_FILL);
		rig->set_size(Size2());
		rig->set_custom_maximum_size(Size2(100, 100));
		rig->set_propagate_maximum_size(false);
		rig->add_theme_constant_override("separation", 0);
		rig.settle();

		CHECK_MESSAGE(rig->get_size().is_equal_approx(axis.at(100, 0)), "Desired sizes take priority over expanding children.");
		CHECK_MESSAGE((has_size(first, axis.at(50, 0)) && has_size(second, axis.at(50, 0)) && has_size(expanding, Size2(0, 0))), "An expanding child takes no room from children with desired sizes.");
	}
}

TEST_CASE("[Stage][BoxContainer] sorts again when a child becomes top level") {
	ContainerRig<HBoxContainer> rig(heap_new(HBoxContainer), Size2(100, 100));
	Control *first = rig.add(Size2(20, 20));
	Control *second = rig.add(Size2(20, 20));
	rig.settle();
	REQUIRE(second->get_position().x > 0);

	// The container skips a top level child, so the second child takes its place.
	first->set_as_top_level(true);
	rig.settle();
	CHECK(second->get_position().x == 0);

	first->set_as_top_level(false);
	rig.settle();
	CHECK(second->get_position().x > 0);
}

TEST_CASE("[Stage][BoxContainer] gap spaces the children") {
	ContainerRig<HBoxContainer> rig(heap_new(HBoxContainer), Size2(200, 100));
	rig.add(Size2(20, 20));
	Control *second = rig.add(Size2(20, 20));
	rig.settle();

	SUBCASE("Default uses the theme separation") {
		CHECK(rig->get_gap() == -1);
		const int separation = rig->get_theme_constant("separation");
		CHECK(second->get_position().x == doctest::Approx(20 + separation));
	}

	SUBCASE("A gap replaces the theme separation") {
		rig->set_gap(30);
		rig.settle();
		CHECK(second->get_position().x == doctest::Approx(50));
		CHECK(rig->get_combined_minimum_size().width == doctest::Approx(70));
	}

	SUBCASE("A gap of zero packs the children") {
		rig->set_gap(0);
		rig.settle();
		CHECK(second->get_position().x == doctest::Approx(20));
	}

	SUBCASE("A negative gap goes back to the theme") {
		rig->set_gap(30);
		rig->set_gap(-5);
		CHECK(rig->get_gap() == -1);
	}
}

TEST_CASE("[Stage][BoxContainer] gap works in a VBoxContainer") {
	ContainerRig<VBoxContainer> rig(heap_new(VBoxContainer), Size2(100, 200));
	rig->set_gap(12);
	rig.add(Size2(20, 20));
	Control *second = rig.add(Size2(20, 20));
	rig.settle();

	CHECK(second->get_position().y == doctest::Approx(32));
	CHECK(rig->get_combined_minimum_size().height == doctest::Approx(52));
}

} // namespace TestBoxContainer
