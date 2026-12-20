/**************************************************************************/
/*  test_projection.cpp                                                   */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_projection)

#include "core/math/aabb.h"
#include "core/math/plane.h"
#include "core/math/projection.h"
#include "core/math/rect2.h"
#include "core/math/transform_spatial.h"

namespace TestProjection {

void expect_columns_equal(const Projection &in_actual, const Projection &in_expected, const String &in_label) {
	for (int column = 0; column < 4; column++) {
		CHECK_MESSAGE(in_actual[column] == in_expected[column], vformat("%s, column %d: got %s, expected %s.", in_label, column, String(in_actual[column]), String(in_expected[column])));
	}
}

void expect_columns_approx(const Projection &in_actual, const Projection &in_expected, const String &in_label) {
	for (int column = 0; column < 4; column++) {
		CHECK_MESSAGE(in_actual[column].is_equal_approx(in_expected[column]), vformat("%s, column %d: got %s, expected %s.", in_label, column, String(in_actual[column]), String(in_expected[column])));
	}
}

void expect_plane(const Plane &in_actual, const Plane &in_expected, const String &in_label) {
	CHECK_MESSAGE(in_actual.is_equal_approx(in_expected), vformat("%s: got %s, expected %s.", in_label, String(in_actual), String(in_expected)));
}

void expect_half_extents(const Projection &in_projection, const Vector2 &in_near, const Vector2 &in_far, const String &in_label) {
	const Vector2 viewport = in_projection.get_viewport_half_extents();
	const Vector2 far_plane = in_projection.get_far_plane_half_extents();
	CHECK_MESSAGE(viewport.is_equal_approx(in_near), vformat("%s, near plane: got %s, expected %s.", in_label, String(viewport), String(in_near)));
	CHECK_MESSAGE(far_plane.is_equal_approx(in_far), vformat("%s, far plane: got %s, expected %s.", in_label, String(far_plane), String(in_far)));
}

struct Extracted {
	double z_near;
	double z_far;
	double aspect;
};

void expect_extracted(const Projection &in_projection, const Extracted &in_expected, const String &in_label) {
	CHECK_MESSAGE(in_projection.get_z_near() == doctest::Approx(in_expected.z_near), vformat("%s: z near is %s, expected %s.", in_label, in_projection.get_z_near(), in_expected.z_near));
	CHECK_MESSAGE(in_projection.get_z_far() == doctest::Approx(in_expected.z_far), vformat("%s: z far is %s, expected %s.", in_label, in_projection.get_z_far(), in_expected.z_far));
	CHECK_MESSAGE(in_projection.get_aspect() == doctest::Approx(in_expected.aspect), vformat("%s: aspect is %s, expected %s.", in_label, in_projection.get_aspect(), in_expected.aspect));
}

void expect_fov(const Projection &in_projection, double in_expected, const String &in_label) {
	CHECK_MESSAGE(in_projection.get_fov() == doctest::Approx(in_expected), vformat("%s: fov is %s, expected %s.", in_label, in_projection.get_fov(), in_expected));
}

constexpr real_t kSqrt3 = 1.7320508;

constexpr Projection kIdentity(Vector4(1, 0, 0, 0), Vector4(0, 1, 0, 0), Vector4(0, 0, 1, 0), Vector4(0, 0, 0, 1));

// A matrix with a determinant of -12, so it can be inverted.
constexpr Projection kSample(Vector4(1, 5, 9, 13), Vector4(2, 6, 11, 15), Vector4(4, 7, 11, 15), Vector4(4, 8, 12, 16));

// Entry `row` of column `column` holds 10 * column + row, so a misplaced entry shows in its value.
constexpr Projection kNumbered(Vector4(0, 1, 2, 3), Vector4(10, 11, 12, 13), Vector4(20, 21, 22, 23), Vector4(30, 31, 32, 33));

struct View {
	real_t fov_degrees;
	real_t aspect;
	real_t z_near;
	real_t z_far;
	bool flip_fov;
	// Half the width and half the height of the view volume one unit in front of the eye.
	Vector2 half_extents_at_unit_depth;
};

constexpr View kViews[] = {
	{ 90, 1, 1, 40, false, Vector2(1, 1) },
	{ 120, kSqrt3, 0.8, 10, true, Vector2(kSqrt3, 1) },
	{ 60, 1.2, 0.5, 15, false, Vector2(kSqrt3 / 3 * 1.2, kSqrt3 / 3) },
};

Projection make_view_projection(const View &in_view) {
	return Projection::create_perspective(in_view.fov_degrees, in_view.aspect, in_view.z_near, in_view.z_far, in_view.flip_fov);
}

// The order get_endpoints writes the corners of one plane: left top, left bottom, right top, right bottom.
constexpr int kCornerSigns[4][2] = { { -1, 1 }, { -1, -1 }, { 1, 1 }, { 1, -1 } };

TEST_CASE("[Projection] Construction") {
	expect_columns_approx(Projection(), kIdentity, "default constructor");

	const Projection from_columns(Vector4(1, 2, 3, 4), Vector4(5, 6, 7, 8), Vector4(9, 10, 11, 12), Vector4(13, 14, 15, 16));
	for (int column = 0; column < 4; column++) {
		const Vector4 expected(4 * column + 1, 4 * column + 2, 4 * column + 3, 4 * column + 4);
		CHECK_MESSAGE(from_columns[column].is_equal_approx(expected), vformat("Column %d: got %s, expected %s.", column, String(from_columns[column]), String(expected)));
	}

	const Transform3D transform(Basis(Vector3(1, 0, 0), Vector3(0, 2, 0), Vector3(0, 0, 3)), Vector3(4, 5, 6));
	const Projection expected_from_transform(Vector4(1, 0, 0, 0), Vector4(0, 2, 0, 0), Vector4(0, 0, 3, 0), Vector4(4, 5, 6, 1));
	expect_columns_approx(Projection(transform), expected_from_transform, "from a transform");
}

TEST_CASE("[Projection] set_zero and set_identity") {
	Projection zeroed = kSample;
	zeroed.set_zero();
	expect_columns_equal(zeroed, Projection(Vector4(), Vector4(), Vector4(), Vector4()), "set_zero");

	Projection reset = kSample;
	reset.set_identity();
	expect_columns_equal(reset, kIdentity, "set_identity");
}

TEST_CASE("[Projection] determinant()") {
	CHECK(kSample.determinant() == -12);
}

TEST_CASE("[Projection] Inverse and invert of an arbitrary matrix") {
	// The inverse of kSample, written in twelfths because the determinant is -12.
	const Vector4 in_twelfths[4] = {
		Vector4(-4, 0, 12, -8),
		Vector4(8, -12, -12, 16),
		Vector4(-20, 24, -12, 5),
		Vector4(12, -12, 12, -9),
	};
	Projection expected;
	for (int column = 0; column < 4; column++) {
		expected[column] = in_twelfths[column] / 12;
	}

	expect_columns_approx(kSample.inverse(), expected, "inverse");

	Projection inverted = kSample;
	inverted.invert();
	expect_columns_approx(inverted, expected, "invert");
}

TEST_CASE("[Projection] A camera matrix times its inverse is the identity") {
	struct Case {
		const char *name;
		Projection projection;
	};
	const Case cases[] = {
		{ "orthogonal", Projection::create_orthogonal(-125.0f, 125.0f, -125.0f, 125.0f, 0.01f, 25.0f) },
		{ "perspective", Projection::create_perspective(90.0f, 1.77777f, 0.05f, 4000.0f) },
	};

	for (const Case &test_case : cases) {
		expect_columns_approx(test_case.projection.inverse() * test_case.projection, kIdentity, test_case.name);
	}
}

TEST_CASE("[Projection] Matrix product") {
	const Projection expected(
			Vector4(22, 44, 69, 93),
			Vector4(132, 304, 499, 683),
			Vector4(242, 564, 929, 1273),
			Vector4(352, 824, 1359, 1863));

	expect_columns_approx(kSample * kNumbered, expected, "kSample * kNumbered");
}

TEST_CASE("[Projection] Transforming vectors and planes") {
	const Vector4 vec4(1, 2, 3, 4);
	const Vector4 moved = kSample.xform(vec4);
	const Vector4 moved_back = kSample.xform_inv(vec4);
	CHECK_MESSAGE(moved.is_equal_approx(Vector4(33, 70, 112, 152)), vformat("xform: got %s.", String(moved)));
	CHECK_MESSAGE(moved_back.is_equal_approx(Vector4(90, 107, 111, 120)), vformat("xform_inv: got %s.", String(moved_back)));

	const Vector3 vec3(1, 2, 3);
	const Vector3 divided = kSample.xform(vec3);
	CHECK_MESSAGE(divided.is_equal_approx(Vector3(21, 46, 76) / 104), vformat("xform of a point divides by w: got %s.", String(divided)));

	expect_plane(kSample.xform4(Plane(1, 2, 3, 4)), Plane(33, 70, 112, 152), "xform4");
}

TEST_CASE("[Projection] Column access") {
	for (int column = 0; column < 4; column++) {
		for (int row = 0; row < 4; row++) {
			CHECK_MESSAGE(kNumbered[column][row] == real_t(10 * column + row), vformat("Column %d, row %d holds %s.", column, row, kNumbered[column][row]));
		}
	}
}

TEST_CASE("[Projection] flip_y() and flipped_y()") {
	// Flipping y negates the second column and leaves the rest.
	const Projection expected(kNumbered[0], -kNumbered[1], kNumbered[2], kNumbered[3]);

	const Projection flipped = kNumbered.flipped_y();
	expect_columns_equal(flipped, expected, "flipped_y");

	Projection in_place = kNumbered;
	in_place.flip_y();
	expect_columns_equal(in_place, flipped, "flip_y");
}

TEST_CASE("[Projection] Jitter offset") {
	// The offset moves the translation column in x and y.
	const Projection expected(kNumbered[0], kNumbered[1], kNumbered[2], kNumbered[3] + Vector4(1, 2, 0, 0));

	const Projection offset = kNumbered.jitter_offseted(Vector2(1, 2));
	expect_columns_equal(offset, expected, "jitter_offseted");

	Projection in_place = kNumbered;
	in_place.add_jitter_offset(Vector2(1, 2));
	expect_columns_equal(in_place, offset, "add_jitter_offset");
}

TEST_CASE("[Projection] Adjusting the near plane") {
	const Projection persp = Projection::create_perspective(90, 0.5, 1, 50, false);
	const Projection adjusted = persp.perspective_znear_adjusted(2);

	// Only the depth terms change.
	CHECK_MESSAGE(adjusted[0] == persp[0], "The x column is untouched.");
	CHECK_MESSAGE(adjusted[1] == persp[1], "The y column is untouched.");
	const Vector4 expected_z_column(persp[2][0], persp[2][1], -1.083333, persp[2][3]);
	const Vector4 expected_w_column(persp[3][0], persp[3][1], -4.166666, persp[3][3]);
	CHECK_MESSAGE(adjusted[2].is_equal_approx(expected_z_column), vformat("z column: got %s, expected %s.", String(adjusted[2]), String(expected_z_column)));
	CHECK_MESSAGE(adjusted[3].is_equal_approx(expected_w_column), vformat("w column: got %s, expected %s.", String(adjusted[3]), String(expected_w_column)));

	Projection in_place = persp;
	in_place.adjust_perspective_znear(2);
	expect_columns_equal(in_place, adjusted, "adjust_perspective_znear");
}

TEST_CASE("[Projection] Light bias") {
	// Halves clip space and shifts it by a half, which maps -1..1 to 0..1.
	const Projection expected(Vector4(0.5, 0, 0, 0), Vector4(0, 0.5, 0, 0), Vector4(0, 0, 0.5, 0), Vector4(0.5, 0.5, 0.5, 1));

	Projection bias;
	bias.set_light_bias();
	expect_columns_equal(bias, expected, "set_light_bias");
}

TEST_CASE("[Projection] Depth correction") {
	const Projection flipped_reversed_remapped(Vector4(1, 0, 0, 0), Vector4(0, -1, 0, 0), Vector4(0, 0, -0.5, 0), Vector4(0, 0, 0.5, 1));
	expect_columns_equal(Projection::create_depth_correction(true), flipped_reversed_remapped, "create_depth_correction");

	struct Row {
		bool flip_y;
		bool reverse_z;
		bool remap_z;
		Projection expected;
	};
	const Row rows[] = {
		{ true, true, true, flipped_reversed_remapped },
		{ false, true, true, Projection(Vector4(1, 0, 0, 0), Vector4(0, 1, 0, 0), Vector4(0, 0, -0.5, 0), Vector4(0, 0, 0.5, 1)) },
		{ false, false, true, Projection(Vector4(1, 0, 0, 0), Vector4(0, 1, 0, 0), Vector4(0, 0, 0.5, 0), Vector4(0, 0, 0.5, 1)) },
		{ false, false, false, kIdentity },
		{ true, true, false, Projection(Vector4(1, 0, 0, 0), Vector4(0, -1, 0, 0), Vector4(0, 0, -1, 0), Vector4(0, 0, 0, 1)) },
	};

	for (const Row &row : rows) {
		Projection correction;
		correction.set_depth_correction(row.flip_y, row.reverse_z, row.remap_z);
		expect_columns_equal(correction, row.expected, vformat("set_depth_correction(%s, %s, %s)", row.flip_y, row.reverse_z, row.remap_z));
	}
}

TEST_CASE("[Projection] Light atlas rect") {
	// Scales by the size of the rect and moves by its position.
	const Rect2 rect(1, 2, 30, 40);
	const Projection expected(Vector4(30, 0, 0, 0), Vector4(0, 40, 0, 0), Vector4(0, 0, 1, 0), Vector4(1, 2, 0, 1));

	const Projection created = Projection::create_light_atlas_rect(rect);
	expect_columns_equal(created, expected, "create_light_atlas_rect");

	Projection assigned;
	assigned.set_light_atlas_rect(rect);
	expect_columns_equal(assigned, created, "set_light_atlas_rect");
}

TEST_CASE("[Projection] make_scale()") {
	Projection scale;
	scale.make_scale(Vector3(2, 3, 4));
	expect_columns_equal(scale, Projection(Vector4(2, 0, 0, 0), Vector4(0, 3, 0, 0), Vector4(0, 0, 4, 0), Vector4(0, 0, 0, 1)), "make_scale");
}

TEST_CASE("[Projection] Scale and translate to fit a box") {
	// The box starts at the origin and maps onto -1..1, so each scale is 2 over the box size and each shift is -1.
	const AABB box(Vector3(), Vector3(0.1, 0.2, 0.4));
	const Projection expected(Vector4(20, 0, 0, 0), Vector4(0, 10, 0, 0), Vector4(0, 0, 5, 0), Vector4(-1, -1, -1, 1));

	const Projection created = Projection::create_fit_aabb(box);
	expect_columns_equal(created, expected, "create_fit_aabb");

	Projection assigned;
	assigned.scale_translate_to_fit(box);
	expect_columns_equal(assigned, created, "scale_translate_to_fit");
}

TEST_CASE("[Projection] Perspective matrix") {
	const Projection expected(Vector4(2, 0, 0, 0), Vector4(0, 1, 0, 0), Vector4(0, 0, -2, -1), Vector4(0, 0, -15, 0));

	const Projection created = Projection::create_perspective(90, 0.5, 5, 15, false);
	expect_columns_approx(created, expected, "create_perspective");

	Projection assigned;
	assigned.set_perspective(90, 0.5, 5, 15, false);
	expect_columns_equal(assigned, created, "set_perspective");
}

TEST_CASE("[Projection] Frustum matrix") {
	const Projection expected(Vector4(2, 0, 0, 0), Vector4(0, 5, 0, 0), Vector4(7, 11, -2, -1), Vector4(0, 0, -15, 0));

	const Projection created = Projection::create_frustum(15, 20, 10, 12, 5, 15);
	expect_columns_approx(created, expected, "create_frustum");

	Projection assigned;
	assigned.set_frustum(15, 20, 10, 12, 5, 15);
	expect_columns_equal(assigned, created, "set_frustum");
}

TEST_CASE("[Projection] Orthogonal matrix") {
	const Projection expected(Vector4(0.4, 0, 0, 0), Vector4(0, 1, 0, 0), Vector4(0, 0, -0.2, 0), Vector4(-7, -11, -2, 1));

	const Projection created = Projection::create_orthogonal(15, 20, 10, 12, 5, 15);
	expect_columns_approx(created, expected, "create_orthogonal");

	Projection assigned;
	assigned.set_orthogonal(15, 20, 10, 12, 5, 15);
	expect_columns_equal(assigned, created, "set_orthogonal");
}

TEST_CASE("[Projection] get_fovy()") {
	CHECK(Projection::get_fovy(90, 0.5) == doctest::Approx(53.1301));
}

TEST_CASE("[Projection] Reading back a perspective matrix") {
	// The reported angle is the one given when the fov is flipped, and get_fovy of it otherwise.
	Projection persp = Projection::create_perspective(90, 0.5, 1, 50, true);
	expect_extracted(persp, { 1, 50, 0.5 }, "create_perspective");
	expect_fov(persp, 90, "create_perspective");

	persp.set_perspective(38, 1.3, 0.2, 8, false);
	expect_extracted(persp, { 0.2, 8, 1.3 }, "set_perspective, not flipped");
	expect_fov(persp, Projection::get_fovy(38, 1.3), "set_perspective, not flipped");

	persp.set_perspective(47, 2.5, 0.9, 14, true);
	expect_extracted(persp, { 0.9, 14, 2.5 }, "set_perspective, flipped");
	expect_fov(persp, 47, "set_perspective, flipped");
}

TEST_CASE("[Projection] Reading back a frustum matrix") {
	Projection frustum = Projection::create_frustum_aspect(1.0, 4.0 / 3.0, Vector2(0.5, -0.25), 0.5, 50, true);
	expect_extracted(frustum, { 0.5, 50, 4.0 / 3.0 }, "create_frustum_aspect");
	expect_fov(frustum, Math::rad_to_deg(Math::atan(2.0)), "create_frustum_aspect");

	frustum.set_frustum(2.0, 1.5, Vector2(-0.5, 2), 2, 12, false);
	expect_extracted(frustum, { 2, 12, 1.5 }, "set_frustum");
	expect_fov(frustum, Math::rad_to_deg(Math::atan(1.0) + Math::atan(0.5)), "set_frustum");
}

TEST_CASE("[Projection] Reading back an orthogonal matrix") {
	// The aspect is the width of the box over its height.
	Projection ortho = Projection::create_orthogonal(-2, 3, -0.5, 1.5, 1.2, 15);
	expect_extracted(ortho, { 1.2, 15, 2.5 }, "create_orthogonal");

	ortho.set_orthogonal(-7, 2, 2.5, 5.5, 0.5, 6);
	expect_extracted(ortho, { 0.5, 6, 3 }, "set_orthogonal");
}

TEST_CASE("[Projection] is_orthogonal()") {
	CHECK_MESSAGE(!Projection::create_perspective(90, 0.5, 1, 50, false).is_orthogonal(), "A perspective matrix is not orthogonal.");
	CHECK_MESSAGE(Projection::create_orthogonal(15, 20, 10, 12, 5, 15).is_orthogonal(), "An orthogonal matrix is orthogonal.");
}

TEST_CASE("[Projection] Frustum planes") {
	struct Row {
		Projection::Planes side;
		const char *name;
		Plane expected;
	};
	const Row rows[] = {
		{ Projection::PLANE_NEAR, "near", Plane(0, 0, 1, -1) },
		{ Projection::PLANE_FAR, "far", Plane(0, 0, -1, 40) },
		{ Projection::PLANE_LEFT, "left", Plane(-0.707107, 0, 0.707107, 0) },
		{ Projection::PLANE_TOP, "top", Plane(0, 0.707107, 0.707107, 0) },
		{ Projection::PLANE_RIGHT, "right", Plane(0.707107, 0, 0.707107, 0) },
		{ Projection::PLANE_BOTTOM, "bottom", Plane(0, -0.707107, 0.707107, 0) },
	};

	const Projection persp = Projection::create_perspective(90, 1, 1, 40, false);
	const Vector<Plane> planes = persp.get_projection_planes(Transform3D());

	for (const Row &row : rows) {
		const Plane from_all = planes[row.side].normalized();
		expect_plane(from_all, row.expected, vformat("get_projection_planes, %s", row.name));
		expect_plane(persp.get_projection_plane(row.side).normalized(), from_all, vformat("get_projection_plane, %s", row.name));
	}
}

TEST_CASE("[Projection] Perspective half extents") {
	for (const View &view : kViews) {
		const Vector2 half = view.half_extents_at_unit_depth;
		expect_half_extents(make_view_projection(view), half * view.z_near, half * view.z_far, vformat("fov %s", view.fov_degrees));
	}
}

TEST_CASE("[Projection] Orthogonal half extents") {
	// An orthogonal view is as wide at the far plane as at the near plane.
	Projection ortho = Projection::create_orthogonal(-3, 3, -1.5, 1.5, 1.2, 15);
	expect_half_extents(ortho, Vector2(3, 1.5), Vector2(3, 1.5), "create_orthogonal");

	ortho.set_orthogonal(-7, 7, -2.5, 2.5, 0.5, 6);
	expect_half_extents(ortho, Vector2(7, 2.5), Vector2(7, 2.5), "set_orthogonal");
}

TEST_CASE("[Projection] Endpoints") {
	for (const View &view : kViews) {
		const Vector2 half = view.half_extents_at_unit_depth;
		Vector3 endpoints[8];
		CHECK_MESSAGE(make_view_projection(view).get_endpoints(Transform3D(), endpoints), vformat("fov %s: get_endpoints succeeds.", view.fov_degrees));

		for (int corner = 0; corner < 8; corner++) {
			const real_t depth = corner < 4 ? view.z_far : view.z_near;
			const int *sign = kCornerSigns[corner % 4];
			const Vector3 expected = Vector3(sign[0] * half.x, sign[1] * half.y, -1) * depth;
			CHECK_MESSAGE(endpoints[corner].is_equal_approx(expected), vformat("fov %s, corner %d: got %s, expected %s.", view.fov_degrees, corner, String(endpoints[corner]), String(expected)));
		}
	}
}

TEST_CASE("[Projection] LOD multiplier and pixels per meter") {
	struct Scene {
		const char *name;
		Projection projection;
		real_t lod_multiplier;
		int pixel_width;
		int pixels_per_meter;
	};
	const Scene scenes[] = {
		{ "narrow perspective", Projection::create_perspective(60, 1, 1, 40, false), 2 * kSqrt3 / 3, 1024, int(1536.0f / kSqrt3) },
		{ "wide perspective", Projection::create_perspective(120, 1.5, 0.5, 20, false), 3 * kSqrt3, 1200, int(800.0f / kSqrt3) },
		{ "orthogonal", Projection::create_orthogonal(15, 20, 10, 12, 5, 15), 5, 500, 100 },
		{ "off-center orthogonal", Projection::create_orthogonal(-5, 15, -8, 10, 1.5, 10), 20, 640, 32 },
		{ "frustum", Projection::create_frustum_aspect(1.0, 4.0 / 3.0, Vector2(0.5, -0.25), 0.5, 50, false), real_t(8.0 / 3.0), 2048, 1536 },
		{ "flipped frustum", Projection::create_frustum_aspect(2.0, 1.2, Vector2(-0.1, 0.8), 1, 10, true), 2, 800, 400 },
	};

	for (const Scene &scene : scenes) {
		const real_t lod = scene.projection.get_lod_multiplier();
		const int per_meter = scene.projection.get_pixels_per_meter(scene.pixel_width);
		CHECK_MESSAGE(lod == doctest::Approx(scene.lod_multiplier), vformat("%s: lod multiplier is %s, expected %s.", scene.name, lod, scene.lod_multiplier));
		CHECK_MESSAGE(per_meter == scene.pixels_per_meter, vformat("%s: %d pixels per meter, expected %d.", scene.name, per_meter, scene.pixels_per_meter));
	}
}

} // namespace TestProjection
