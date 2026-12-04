/**************************************************************************/
/*  test_grid_container.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_grid_container)

#include "scene/ui/grid_container.h"
#include "tests/scene/container_rig.h"
#include "tests/scene/mock_control.h"

namespace TestGridContainer {

using container_rig::has_size;
using container_rig::is_at;

// Most scenarios want cells that touch, so separations start at zero.
GridContainer *make_grid(int p_columns) {
	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(p_columns);
	grid->add_theme_constant_override("h_separation", 0);
	grid->add_theme_constant_override("v_separation", 0);
	return grid;
}

TEST_CASE("[Stage][GridContainer] defaults") {
	GridContainer *grid = heap_new(GridContainer);
	grid->add_theme_constant_override("h_separation", 0);
	grid->add_theme_constant_override("v_separation", 0);
	ContainerRig<GridContainer> rig(grid, Size2(200, 200));
	Control *child = rig.add(Size2(20, 10));
	rig.settle();

	CHECK_MESSAGE(rig->get_columns() == 1, "A grid has one column by default.");
	CHECK_MESSAGE(is_at(child, Point2(0, 0)), "A lone child starts in the top left corner.");
	CHECK_MESSAGE(has_size(child, Size2(20, 10)), "A child that does not expand keeps its minimum size.");
}

TEST_CASE("[Stage][GridContainer] children fill rows in order") {
	ContainerRig<GridContainer> rig(make_grid(2), Size2(200, 200));
	for (int i = 0; i < 4; i++) {
		rig.add(Size2(10, 10));
	}
	rig.settle();

	const Point2 cells[] = { Point2(0, 0), Point2(10, 0), Point2(0, 10), Point2(10, 10) };
	CHECK_MESSAGE(rig->get_columns() == 2, "The grid uses the column count it was given.");
	rig.check_positions(cells, "Children fill a row from left to right, then start the next row.");
}

TEST_CASE("[Stage][GridContainer] separation and minimum size") {
	ContainerRig<GridContainer> rig(make_grid(2), Size2());
	rig->add_theme_constant_override("h_separation", 5);
	rig->add_theme_constant_override("v_separation", 7);
	rig.add(Size2(10, 20));
	rig.add(Size2(30, 10));
	rig.add(Size2(15, 40));
	rig.settle();

	CHECK_MESSAGE(rig->get_h_separation() == 5, "The horizontal separation override is reported.");
	// Columns are 15 and 30 wide, rows are 20 and 40 high, plus one gap each.
	CHECK_MESSAGE(rig->get_minimum_size().is_equal_approx(Size2(50, 67)), "The minimum size is the widest and tallest cells plus the separations.");

	rig->set_size(Size2(50, 67));
	rig.settle();
	const Point2 positions[] = { Point2(0, 0), Point2(20, 0), Point2(0, 27) };
	const Size2 sizes[] = { Size2(15, 20), Size2(30, 20), Size2(15, 40) };
	rig.check_positions(positions, "A cell starts after the column widths and row heights before it, plus separations.");
	rig.check_sizes(sizes, "A child fills its cell.");
}

TEST_CASE("[Stage][GridContainer] expanding children widen their row and column") {
	ContainerRig<GridContainer> rig(make_grid(2), Size2(100, 100));
	Control *expanding = rig.add(Size2(20, 20));
	rig.add(Size2(20, 20));
	rig.add(Size2(20, 20));
	expanding->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	expanding->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	rig.settle();

	const Size2 sizes[] = { Size2(80, 80), Size2(20, 80), Size2(80, 20) };
	const Point2 positions[] = { Point2(0, 0), Point2(80, 0), Point2(0, 80) };
	rig.check_sizes(sizes, "A cell takes the room of the expanding column and row it shares.");
	rig.check_positions(positions, "Cells start after the expanded column width and row height.");
}

struct DesiredSizeStep {
	int corner_flags;
	real_t top_left_desired;
	real_t bottom_right_desired;
	real_t grid_length;
	// The top left cell is big by big and the bottom right cell is small by small.
	real_t big;
	real_t small;
	const char *relation;
};

// The grid may grow to 100 by 100. Only the first step lets the two other
// corners expand. The relation names how the two desired sizes compare with
// that limit.
const DesiredSizeStep DESIRED_SIZES[] = {
	{ Control::SIZE_EXPAND_FILL, 50, 50, 100, 50, 50, "a + b = c, equal sizes" },
	{ Control::SIZE_FILL, 200, 200, 100, 50, 50, "a + b > c, equal sizes" },
	{ Control::SIZE_FILL, 10, 10, 20, 10, 10, "a + b < c, equal sizes" },
	{ Control::SIZE_FILL, 75, 25, 100, 75, 25, "a + b = c, different sizes" },
	{ Control::SIZE_FILL, 300, 100, 100, 75, 25, "a + b > c, different sizes" },
	{ Control::SIZE_FILL, 40, 20, 60, 40, 20, "a + b < c, different sizes" },
};

TEST_CASE("[Stage][GridContainer] cells share the room by desired size") {
	ContainerRig<GridContainer> rig(make_grid(2), Size2(100, 100));
	MockControl *top_left = rig.add<MockControl>();
	Control *top_right = rig.add();
	Control *bottom_left = rig.add();
	MockControl *bottom_right = rig.add<MockControl>();
	rig->set_custom_maximum_size(Size2(100, 100));
	// Without this a child's desired size is capped by the grid's maximum, which hides the over-limit cases.
	rig->set_propagate_maximum_size(false);

	for (const DesiredSizeStep &step : DESIRED_SIZES) {
		CAPTURE(step.relation);
		for (Control *corner : { top_right, bottom_left }) {
			corner->set_h_size_flags(step.corner_flags);
			corner->set_v_size_flags(step.corner_flags);
		}
		top_left->set_desired_size(Size2(step.top_left_desired, step.top_left_desired));
		bottom_right->set_desired_size(Size2(step.bottom_right_desired, step.bottom_right_desired));
		rig->set_size(Size2());
		rig.settle();

		const Size2 cells[] = { Size2(step.big, step.big), Size2(step.small, step.big), Size2(step.big, step.small), Size2(step.small, step.small) };
		CHECK_MESSAGE(rig->get_size().is_equal_approx(Size2(step.grid_length, step.grid_length)), "The grid grows to fit the desired sizes, up to its maximum size.");
		CHECK_MESSAGE((has_size(top_left, cells[0]) && has_size(top_right, cells[1]) && has_size(bottom_left, cells[2]) && has_size(bottom_right, cells[3])), "Each row and column takes the larger desired size of its cells, scaled down together when they do not fit.");
	}
}

TEST_CASE("[Stage][GridContainer] right to left mirrors the columns") {
	ContainerRig<GridContainer> rig(make_grid(2), Size2(40, 20));
	rig.add(Size2(20, 20));
	rig.add(Size2(20, 20));
	rig->set_layout_direction(Control::LAYOUT_DIRECTION_RTL);
	rig.settle();

	const Point2 positions[] = { Point2(20, 0), Point2(0, 0) };
	rig.check_positions(positions, "The first column is on the right in a right to left layout.");
}

} // namespace TestGridContainer
