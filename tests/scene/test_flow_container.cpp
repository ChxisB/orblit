/**************************************************************************/
/*  test_flow_container.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_flow_container)

#include "scene/ui/flow_container.h"
#include "tests/scene/container_rig.h"
#include "tests/scene/mock_control.h"

namespace TestFlowContainer {

using container_rig::is_at;

// A line is a row in a horizontal flow and a column in a vertical one. The
// expected numbers differ between the two, so each scenario has one table
// row per orientation.
FlowContainer *make_flow(bool p_vertical) {
	FlowContainer *flow = p_vertical ? static_cast<FlowContainer *>(heap_new(VFlowContainer)) : heap_new(HFlowContainer);
	flow->add_theme_constant_override("h_separation", 0);
	flow->add_theme_constant_override("v_separation", 0);
	return flow;
}

void expand_along_flow(Control *p_child, bool p_vertical) {
	p_vertical ? p_child->set_v_size_flags(Control::SIZE_EXPAND_FILL) : p_child->set_h_size_flags(Control::SIZE_EXPAND_FILL);
}

struct DefaultSpec {
	bool vertical;
	Point2 positions[3];
};

const DefaultSpec DEFAULTS[] = {
	{ false, { Point2(0, 0), Point2(20, 0), Point2(40, 0) } },
	{ true, { Point2(0, 0), Point2(0, 10), Point2(0, 20) } },
};

TEST_CASE("[Stage][FlowContainer] defaults") {
	for (const DefaultSpec &spec : DEFAULTS) {
		CAPTURE(spec.vertical);
		ContainerRig<FlowContainer> rig(make_flow(spec.vertical), Size2(100, 100));
		for (int i = 0; i < 3; i++) {
			rig.add(Size2(20, 10));
		}
		rig.settle();

		CHECK_MESSAGE(rig->get_alignment() == FlowContainer::ALIGNMENT_BEGIN, "Lines are packed at the start by default.");
		CHECK_MESSAGE(rig->get_last_wrap_alignment() == FlowContainer::LAST_WRAP_ALIGNMENT_INHERIT, "The last line follows the alignment by default.");
		CHECK_MESSAGE(rig->is_vertical() == spec.vertical, "The flow has the orientation it was made with.");
		CHECK_MESSAGE(!rig->is_reverse_fill(), "Reverse fill is off by default.");
		CHECK_MESSAGE(rig->get_line_count() == 1, "Everything stays on one line while it fits.");
		CHECK_MESSAGE(rig->get_line_max_child_count() == 3, "The first line holds all three children.");
		rig.check_positions(spec.positions, "Children follow each other along the line.");
	}
}

struct WrapSpec {
	bool vertical;
	Size2 child_minimum;
	Size2 flow_size;
	Point2 positions[3];
	Point2 last_line_centered;
	Point2 last_line_at_end;
};

// The flow is sized so that exactly two children fit on the first line.
const WrapSpec WRAPS[] = {
	{ false, Size2(20, 10), Size2(50, 100), { Point2(0, 0), Point2(20, 0), Point2(0, 10) }, Point2(10, 10), Point2(20, 10) },
	{ true, Size2(20, 20), Size2(100, 50), { Point2(0, 0), Point2(0, 20), Point2(20, 0) }, Point2(20, 10), Point2(20, 20) },
};

TEST_CASE("[Stage][FlowContainer] wraps onto a second line") {
	for (const WrapSpec &spec : WRAPS) {
		CAPTURE(spec.vertical);
		ContainerRig<FlowContainer> rig(make_flow(spec.vertical), spec.flow_size);
		Control *third = nullptr;
		for (int i = 0; i < 3; i++) {
			third = rig.add(spec.child_minimum);
		}
		rig.settle();

		CHECK_MESSAGE(rig->get_line_count() == 2, "Children that no longer fit start a second line.");
		CHECK_MESSAGE(rig->get_line_max_child_count() == 2, "The line maximum is the child count of the first line.");
		rig.check_positions(spec.positions, "Two children fill the first line and the third starts the next.");

		rig->set_last_wrap_alignment(FlowContainer::LAST_WRAP_ALIGNMENT_CENTER);
		rig.settle();
		CHECK_MESSAGE(is_at(third, spec.last_line_centered), "The last line is centered against the line before it.");

		rig->set_last_wrap_alignment(FlowContainer::LAST_WRAP_ALIGNMENT_END);
		rig.settle();
		CHECK_MESSAGE(is_at(third, spec.last_line_at_end), "The last line is pushed to the end of the line before it.");
	}
}

struct AlignmentSpec {
	bool vertical;
	Size2 child_minimum;
	Point2 centered[2];
	Point2 at_end[2];
	Point2 right_to_left[2];
};

// Two children in a 100 by 100 flow. The right to left column is the result
// with alignment begin.
const AlignmentSpec ALIGNMENTS[] = {
	{ false, Size2(20, 10), { Point2(30, 0), Point2(50, 0) }, { Point2(60, 0), Point2(80, 0) }, { Point2(80, 0), Point2(60, 0) } },
	{ true, Size2(20, 20), { Point2(0, 30), Point2(0, 50) }, { Point2(0, 60), Point2(0, 80) }, { Point2(80, 0), Point2(80, 20) } },
};

TEST_CASE("[Stage][FlowContainer] alignment and right to left") {
	for (const AlignmentSpec &spec : ALIGNMENTS) {
		CAPTURE(spec.vertical);
		ContainerRig<FlowContainer> rig(make_flow(spec.vertical), Size2(100, 100));
		rig.add(spec.child_minimum);
		rig.add(spec.child_minimum);

		rig->set_alignment(FlowContainer::ALIGNMENT_CENTER);
		rig.settle();
		rig.check_positions(spec.centered, "Alignment center packs the line in the middle.");

		rig->set_alignment(FlowContainer::ALIGNMENT_END);
		rig.settle();
		rig.check_positions(spec.at_end, "Alignment end packs the line at the end.");

		rig->set_alignment(FlowContainer::ALIGNMENT_BEGIN);
		rig->set_layout_direction(Control::LAYOUT_DIRECTION_RTL);
		rig.settle();
		rig.check_positions(spec.right_to_left, "A right to left layout mirrors the horizontal placement.");
	}
}

struct ExpandSpec {
	bool vertical;
	Size2 child_minimum;
	Size2 even_sizes[2];
	Point2 second_at_even;
	Size2 weighted_sizes[2];
	Point2 second_at_weighted;
};

const ExpandSpec EXPANDS[] = {
	{ false, Size2(20, 10), { Size2(50, 10), Size2(50, 10) }, Point2(50, 0), { Size2(35, 10), Size2(65, 10) }, Point2(35, 0) },
	{ true, Size2(20, 20), { Size2(20, 50), Size2(20, 50) }, Point2(0, 50), { Size2(20, 35), Size2(20, 65) }, Point2(0, 35) },
};

TEST_CASE("[Stage][FlowContainer] expanding children follow the stretch ratio") {
	for (const ExpandSpec &spec : EXPANDS) {
		CAPTURE(spec.vertical);
		ContainerRig<FlowContainer> rig(make_flow(spec.vertical), Size2(100, 100));
		Control *first = rig.add(spec.child_minimum);
		Control *second = rig.add(spec.child_minimum);
		expand_along_flow(first, spec.vertical);
		expand_along_flow(second, spec.vertical);
		rig.settle();

		rig.check_sizes(spec.even_sizes, "Equal stretch ratios split the room evenly.");
		CHECK_MESSAGE(is_at(second, spec.second_at_even), "The second child follows the first one.");

		second->set_stretch_ratio(3.0f);
		rig.settle();
		rig.check_sizes(spec.weighted_sizes, "A higher stretch ratio takes a larger share.");
		CHECK_MESSAGE(is_at(second, spec.second_at_weighted), "The second child starts where the first one now ends.");
	}
}

struct DesiredSpec {
	bool vertical;
	Size2 desired[2];
	Size2 flow_size;
	Point2 positions[2];
};

// The flow may grow to 100 by 100. The desired sizes do not fit side by
// side along the flow, so the second child starts a new line.
const DesiredSpec DESIREDS[] = {
	{ false, { Size2(60, 20), Size2(40, 30) }, Size2(60, 50), { Point2(0, 0), Point2(0, 20) } },
	{ true, { Size2(20, 60), Size2(30, 40) }, Size2(50, 60), { Point2(0, 0), Point2(20, 0) } },
};

TEST_CASE("[Stage][FlowContainer] children wrap by desired size") {
	for (const DesiredSpec &spec : DESIREDS) {
		CAPTURE(spec.vertical);
		ContainerRig<FlowContainer> rig(make_flow(spec.vertical), Size2(100, 100));
		rig.add<MockControl>()->set_desired_size(spec.desired[0]);
		rig.add<MockControl>()->set_desired_size(spec.desired[1]);
		rig->set_size(Size2());
		rig->set_custom_maximum_size(Size2(100, 100));
		// Without this a child's desired size is capped by the flow's maximum.
		rig->set_propagate_maximum_size(false);
		rig.settle();

		CHECK_MESSAGE(rig->get_size().is_equal_approx(spec.flow_size), "The flow grows to fit the desired sizes, up to its maximum.");
		CHECK_MESSAGE(rig->get_line_count() == 2, "Desired sizes that do not fit side by side start a second line.");
		rig.check_positions(spec.positions, "The children sit on consecutive lines.");
		rig.check_sizes(spec.desired, "Each child keeps its desired size on its own line.");
	}
}

struct ReverseFillSpec {
	bool vertical;
	Size2 child_minimum;
	Size2 flow_size;
	Point2 filled[3];
	Point2 reversed[3];
	Point2 reversed_right_to_left[3];
};

// Reverse fill starts lines from the bottom of a horizontal flow and from
// the right of a vertical one.
const ReverseFillSpec REVERSE_FILLS[] = {
	{ false, Size2(20, 10), Size2(50, 100), { Point2(0, 0), Point2(20, 0), Point2(0, 10) }, { Point2(0, 90), Point2(20, 90), Point2(0, 80) }, { Point2(30, 90), Point2(10, 90), Point2(30, 80) } },
	{ true, Size2(20, 20), Size2(100, 30), { Point2(0, 0), Point2(20, 0), Point2(40, 0) }, { Point2(80, 0), Point2(60, 0), Point2(40, 0) }, { Point2(0, 0), Point2(20, 0), Point2(40, 0) } },
};

TEST_CASE("[Stage][FlowContainer] reverse fill") {
	for (const ReverseFillSpec &spec : REVERSE_FILLS) {
		CAPTURE(spec.vertical);
		ContainerRig<FlowContainer> rig(make_flow(spec.vertical), spec.flow_size);
		for (int i = 0; i < 3; i++) {
			rig.add(spec.child_minimum);
		}
		rig.settle();
		rig.check_positions(spec.filled, "Lines fill from the start by default.");

		rig->set_reverse_fill(true);
		rig.settle();
		rig.check_positions(spec.reversed, "Reverse fill starts the first line at the far edge.");

		rig->set_layout_direction(Control::LAYOUT_DIRECTION_RTL);
		rig.settle();
		rig.check_positions(spec.reversed_right_to_left, "A right to left layout mirrors reverse fill horizontally.");
	}
}

} // namespace TestFlowContainer
