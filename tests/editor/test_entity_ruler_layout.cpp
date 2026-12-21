/**************************************************************************/
/*  test_entity_ruler_layout.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_ruler_layout)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/entity_spatial_ruler_layout.h"

namespace TestEntityRulerLayout {

using namespace EntityRulerLayout;

TEST_CASE("[Editor] Tiny lengths of the ruler count as zero") {
	const Vector3 delta = get_component_delta(Vector3(1, 1, 1), Vector3(-2, 1.0005, 1));
	CHECK(delta.is_equal_approx(Vector3(3, 0, 0)));
	CHECK(count_active_axes(delta) == 1);
	CHECK(count_active_axes(Vector3()) == 0);
}

TEST_CASE("[Editor] A flat ruler turns at a corner on the first axis") {
	const Vector3 start(0, 0, 0);
	const Vector3 end(2, 3, 0);
	const Elbow elbow = get_elbow(get_component_delta(start, end), start, end);
	CHECK(elbow.corner.is_equal_approx(Vector3(2, 0, 0)));
	CHECK(elbow.first == Axis::X);
	CHECK(elbow.second == Axis::Y);
}

TEST_CASE("[Editor] A ruler in the YZ plane goes along Z first") {
	const Vector3 start(1, 1, 1);
	const Vector3 end(1, 4, 5);
	const Elbow elbow = get_elbow(get_component_delta(start, end), start, end);
	CHECK(elbow.corner.is_equal_approx(Vector3(1, 1, 5)));
	CHECK(elbow.first == Axis::Z);
	CHECK(elbow.second == Axis::Y);
}

TEST_CASE("[Editor] A ruler along one axis has no real elbow") {
	const Vector3 start(0, 0, 0);
	const Vector3 end(0, 0, 4);
	const Elbow elbow = get_elbow(get_component_delta(start, end), start, end);
	CHECK(elbow.corner.is_equal_approx(end));
	CHECK(elbow.first == Axis::X);
	CHECK(elbow.second == Axis::X);
}

TEST_CASE("[Editor] A ruler in 3D keeps the elbow of the XY plane and adds a Z label above the middle") {
	const Vector3 start(0, 0, 0);
	const Vector3 end(2, 4, 6);
	const Vector3 delta = get_component_delta(start, end);
	const Elbow elbow = get_elbow(delta, start, end);
	CHECK(elbow.corner.is_equal_approx(Vector3(2, 0, 0)));

	const LabelPlan plan = get_label_plan(delta, start, end);
	CHECK(plan.slots[0].visible);
	CHECK(plan.slots[0].axis == Axis::X);
	CHECK(plan.slots[0].anchor.is_equal_approx(Vector3(1, 0, 0)));
	CHECK(plan.slots[1].axis == Axis::Y);
	CHECK(plan.slots[1].anchor.is_equal_approx(Vector3(2, 2, 3)));
	CHECK(plan.slots[2].visible);
	CHECK(plan.slots[2].axis == Axis::Z);
	CHECK(plan.slots[2].anchor.is_equal_approx(Vector3(1, 2, 2.5)));
}

TEST_CASE("[Editor] A ruler along one axis shows one label at its middle") {
	const Vector3 start(0, 0, 0);
	const Vector3 end(0, 6, 0);
	const LabelPlan plan = get_label_plan(get_component_delta(start, end), start, end);
	CHECK(plan.slots[0].visible);
	CHECK(plan.slots[0].axis == Axis::Y);
	CHECK(plan.slots[0].anchor.is_equal_approx(Vector3(0, 3, 0)));
	CHECK_FALSE(plan.slots[1].visible);
	CHECK_FALSE(plan.slots[2].visible);
}

TEST_CASE("[Editor] A ruler of no length shows no label") {
	const LabelPlan plan = get_label_plan(Vector3(), Vector3(), Vector3());
	CHECK_FALSE(plan.slots[0].visible);
	CHECK_FALSE(plan.slots[1].visible);
	CHECK_FALSE(plan.slots[2].visible);
}

} // namespace TestEntityRulerLayout

#endif // TOOLS_ENABLED
