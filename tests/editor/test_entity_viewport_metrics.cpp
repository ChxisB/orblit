/**************************************************************************/
/*  test_entity_viewport_metrics.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_entity_viewport_metrics)

#ifdef TOOLS_ENABLED

#include "editor/scene/spatial/entity_spatial_viewport_metrics.h"

namespace TestEntityViewportMetrics {

using namespace EntityViewportMetrics;

TEST_CASE("[Editor] A new frame history reads as 120 frames per second") {
	double history[4];
	fill_frame_history(history, 4);
	for (const double sample : history) {
		CHECK(sample == doctest::Approx(INITIAL_FRAME_MS));
	}
}

TEST_CASE("[Editor] Frame samples replace the oldest ones in turn") {
	double history[4] = { 4, 4, 4, 4 };
	int index = 0;
	CHECK(push_frame_sample(history, index, 4, 8) == doctest::Approx(5));
	CHECK(index == 1);
	push_frame_sample(history, index, 4, 8);
	push_frame_sample(history, index, 4, 8);
	CHECK(push_frame_sample(history, index, 4, 8) == doctest::Approx(8));
	CHECK(index == 0);
	CHECK(push_frame_sample(history, index, 4, 0) == doctest::Approx(6));
}

TEST_CASE("[Editor] A selection box wraps the bounds with a margin") {
	const Transform3D node(Basis(), Vector3(10, 0, 0));
	const AABB bounds(Vector3(-1, -1, -1), Vector3(2, 2, 2));
	const Transform3D box = fit_box_to_bounds(node, bounds, Vector3(0.5, 0.5, 0.5));

	// The unit box corner at the origin lands on the grown lower corner of the bounds.
	CHECK(box.xform(Vector3()).is_equal_approx(Vector3(10 - 1.25, -1.25, -1.25)));
	CHECK(box.xform(Vector3(1, 1, 1)).is_equal_approx(Vector3(10 + 1.25, 1.25, 1.25)));
}

} // namespace TestEntityViewportMetrics

#endif // TOOLS_ENABLED
