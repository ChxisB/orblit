/**************************************************************************/
/*  test_height_map_shape_limits.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_height_map_shape_limits)

#ifndef PHYSICS_SPATIAL_DISABLED

#include "modules/modules_enabled.gen.h" // For the physics_spatial module.

#ifdef MODULE_PHYSICS_SPATIAL_ENABLED

#include "core/io/image.h"
#include "tests/test_tools.h"

#include "modules/physics/physics_spatial/shape_spatial.h"

namespace TestHeightMapShapeLimits {

Dictionary make_map(int in_width, int in_depth, const Variant &in_heights) {
	Dictionary map;
	map["width"] = in_width;
	map["depth"] = in_depth;
	map["heights"] = in_heights;
	return map;
}

TEST_CASE("[Stage][HeightMapShape3D] A strip one point wide has nothing to hit") {
	Vector<real_t> heights;
	heights.resize(6);
	heights.fill(0.0);

	for (int width : { 1, 6 }) {
		OrblitHeightMapShape3D shape;
		shape.set_data(make_map(width, 6 / width, heights));

		Vector3 point;
		Vector3 normal;
		int face_index = -1;
		CHECK_FALSE(shape.intersect_segment(Vector3(-3, 1, -3), Vector3(3, -1, 3), point, normal, face_index, false));
	}
}

TEST_CASE("[Stage][HeightMapShape3D] A size that does not fit an int is refused") {
	OrblitHeightMapShape3D shape;
	ErrorDetector detector;
	MUTE_ERROR_PRINTING;
	shape.set_data(make_map(65536, 65536, Vector<real_t>()));
	UNMUTE_ERROR_PRINTING;

	CHECK(detector.has_error);
	CHECK(shape.get_width() == 0);
}

TEST_CASE("[Stage][HeightMapShape3D] A float image gives its pixels as heights") {
	const float pixels[4] = { 1.5, 2.0, 0.25, 4.0 };
	Ref<Image> image = Image::create_empty(2, 2, false, Image::FORMAT_RF);
	for (int i = 0; i < 4; i++) {
		image->set_pixel(i % 2, i / 2, Color(pixels[i], 0, 0));
	}

	OrblitHeightMapShape3D shape;
	shape.set_data(make_map(2, 2, image));

	const Vector<real_t> heights = shape.get_heights();
	REQUIRE(heights.size() == 4);
	for (int i = 0; i < 4; i++) {
		CHECK(heights[i] == pixels[i]);
	}
}

} // namespace TestHeightMapShapeLimits

#endif // MODULE_PHYSICS_SPATIAL_ENABLED

#endif // PHYSICS_SPATIAL_DISABLED
