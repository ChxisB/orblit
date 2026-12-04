/**************************************************************************/
/*  test_glyph_outline.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_glyph_outline)

#ifndef SPATIAL_DISABLED

#include "scene/resources/spatial/glyph_outline.h"
#include "systems/text/text_system.h"

namespace TestGlyphOutline {

constexpr real_t ON = TextSystem::CONTOUR_CURVE_TAG_ON;
constexpr real_t CONIC = TextSystem::CONTOUR_CURVE_TAG_OFF_CONIC;
constexpr real_t CUBIC = TextSystem::CONTOUR_CURVE_TAG_OFF_CUBIC;

// One contour of points ends at the last point given. A second one is added by passing
// the end index of each contour.
Dictionary make_contours(const Vector<Vector3> &in_points, const Vector<int> &in_ends, bool in_counter_clockwise = true) {
	PackedVector3Array points;
	for (const Vector3 &point : in_points) {
		points.push_back(point);
	}
	PackedInt32Array ends;
	for (const int end : in_ends) {
		ends.push_back(end);
	}
	Dictionary contours;
	contours["points"] = points;
	contours["contours"] = ends;
	contours["orientation"] = in_counter_clockwise;
	return contours;
}

Vector<Vector3> square(real_t in_size, real_t in_offset = 0.0) {
	Vector<Vector3> points;
	points.push_back(Vector3(in_offset, in_offset, ON));
	points.push_back(Vector3(in_offset + in_size, in_offset, ON));
	points.push_back(Vector3(in_offset + in_size, in_offset + in_size, ON));
	points.push_back(Vector3(in_offset, in_offset + in_size, ON));
	return points;
}

TEST_CASE("[GlyphOutline] A square is two triangles around one loop") {
	const GlyphOutline outline = build_glyph_outline(make_contours(square(10), { 3 }), 0.5, 1.0);

	CHECK(outline.triangles.size() == 6);
	REQUIRE(outline.loops.size() == 1);
	CHECK(outline.loops[0].points.size() == 4);
	CHECK(outline.loops[0].counter_clockwise);
	CHECK(outline.loops[0].perimeter == doctest::Approx(40.0));
	CHECK(outline.min_corner == Vector2(0, 0));
	CHECK(outline.max_corner == Vector2(10, 10));
	for (const OutlinePoint &point : outline.loops[0].points) {
		CHECK(point.is_corner);
	}
}

TEST_CASE("[GlyphOutline] The pixel size scales points and bounds") {
	const GlyphOutline outline = build_glyph_outline(make_contours(square(10), { 3 }), 0.5, 0.1);

	CHECK(outline.max_corner.x == doctest::Approx(1.0));
	CHECK(outline.loops[0].perimeter == doctest::Approx(4.0));
}

TEST_CASE("[GlyphOutline] A font that winds clockwise gets its loops turned round") {
	// Such a font draws its outer loops clockwise, and the outline turns them round.
	Vector<Vector3> clockwise_square = square(10);
	clockwise_square.reverse();
	const GlyphOutline outline = build_glyph_outline(make_contours(clockwise_square, { 3 }, false), 0.5, 1.0);

	REQUIRE(outline.loops.size() == 1);
	CHECK(outline.loops[0].counter_clockwise);
	CHECK(outline.loops[0].points[0].position == Vector2(0, 0));
	CHECK(outline.loops[0].points[1].position == Vector2(10, 0));
	CHECK(outline.triangles.size() == 6);
}

TEST_CASE("[GlyphOutline] A hole is its own clockwise loop and is cut out of the faces") {
	Vector<Vector3> points = square(10);
	// The hole winds the opposite way to the outer loop.
	points.push_back(Vector3(3, 3, ON));
	points.push_back(Vector3(3, 7, ON));
	points.push_back(Vector3(7, 7, ON));
	points.push_back(Vector3(7, 3, ON));
	const GlyphOutline outline = build_glyph_outline(make_contours(points, { 3, 7 }), 0.5, 1.0);

	REQUIRE(outline.loops.size() == 2);
	CHECK(outline.loops[0].counter_clockwise);
	CHECK_FALSE(outline.loops[1].counter_clockwise);
	// Eight vertices with one hole make eight triangles.
	CHECK(outline.triangles.size() == 24);
	CHECK(outline.min_corner == Vector2(0, 0));
	CHECK(outline.max_corner == Vector2(10, 10));
}

TEST_CASE("[GlyphOutline] A conic curve is sampled between its two anchors") {
	Vector<Vector3> points;
	points.push_back(Vector3(0, 0, ON));
	points.push_back(Vector3(5, -5, CONIC));
	points.push_back(Vector3(10, 0, ON));
	points.push_back(Vector3(10, 10, ON));
	points.push_back(Vector3(0, 10, ON));
	// The curve is 10 long, so a step of 5 puts exactly one sample in the middle.
	const GlyphOutline outline = build_glyph_outline(make_contours(points, { 4 }), 5.0, 1.0);

	REQUIRE(outline.loops.size() == 1);
	REQUIRE(outline.loops[0].points.size() == 5);
	CHECK(outline.loops[0].points[1].position.x == doctest::Approx(5.0));
	CHECK(outline.loops[0].points[1].position.y == doctest::Approx(-2.5));
	CHECK_FALSE(outline.loops[0].points[1].is_corner);
	CHECK(outline.min_corner.y == doctest::Approx(-2.5));
}

TEST_CASE("[GlyphOutline] A cubic curve is sampled between its two anchors") {
	Vector<Vector3> points;
	points.push_back(Vector3(0, 0, ON));
	points.push_back(Vector3(3, -5, CUBIC));
	points.push_back(Vector3(7, -5, CUBIC));
	points.push_back(Vector3(10, 0, ON));
	points.push_back(Vector3(10, 10, ON));
	points.push_back(Vector3(0, 10, ON));
	const GlyphOutline outline = build_glyph_outline(make_contours(points, { 5 }), 5.0, 1.0);

	REQUIRE(outline.loops.size() == 1);
	REQUIRE(outline.loops[0].points.size() == 5);
	CHECK(outline.loops[0].points[1].position.x == doctest::Approx(5.0));
	CHECK(outline.loops[0].points[1].position.y == doctest::Approx(-3.75));
}

TEST_CASE("[GlyphOutline] A cubic curve can wrap around the end of a later contour") {
	Vector<Vector3> points = square(10);
	// The second contour starts and ends inside the curve, so it wraps around its own ends.
	points.push_back(Vector3(103, -5, CUBIC));
	points.push_back(Vector3(107, -5, CUBIC));
	points.push_back(Vector3(110, 0, ON));
	points.push_back(Vector3(110, 10, ON));
	points.push_back(Vector3(100, 10, ON));
	points.push_back(Vector3(100, 0, ON));
	const GlyphOutline outline = build_glyph_outline(make_contours(points, { 3, 9 }), 5.0, 1.0);

	REQUIRE(outline.loops.size() == 2);
	// Four anchors and one sample on the curve.
	CHECK(outline.loops[1].points.size() == 5);
}

TEST_CASE("[GlyphOutline] Bad input gives an empty outline and not a partial one") {
	MUTE_ERROR_PRINTING;

	Vector<Vector3> conic_next_to_cubic;
	conic_next_to_cubic.push_back(Vector3(0, 0, ON));
	conic_next_to_cubic.push_back(Vector3(5, -5, CONIC));
	conic_next_to_cubic.push_back(Vector3(10, 0, CUBIC));
	conic_next_to_cubic.push_back(Vector3(10, 10, ON));
	CHECK(build_glyph_outline(make_contours(conic_next_to_cubic, { 3 }), 0.5, 1.0).loops.is_empty());

	Vector<Vector3> unknown_tag = square(10);
	unknown_tag.write[2].z = 7;
	GlyphOutline outline = build_glyph_outline(make_contours(unknown_tag, { 3 }), 0.5, 1.0);
	CHECK(outline.loops.is_empty());
	CHECK(outline.triangles.is_empty());

	Vector<Vector3> lone_cubic = square(10);
	lone_cubic.write[1].z = CUBIC;
	CHECK(build_glyph_outline(make_contours(lone_cubic, { 3 }), 0.5, 1.0).loops.is_empty());

	CHECK(build_glyph_outline(make_contours(square(10), { 9 }), 0.5, 1.0).loops.is_empty());

	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[GlyphOutline] Glyphs without full contours give an empty outline") {
	Vector<Vector3> two_points;
	two_points.push_back(Vector3(0, 0, ON));
	two_points.push_back(Vector3(1, 1, ON));
	CHECK(build_glyph_outline(make_contours(two_points, { 1 }), 0.5, 1.0).loops.is_empty());
	CHECK(build_glyph_outline(make_contours(square(10), {}), 0.5, 1.0).loops.is_empty());
	CHECK(build_glyph_outline(Dictionary(), 0.5, 1.0).loops.is_empty());
}

TEST_CASE("[GlyphOutline] Keys of one glyph in one font are equal and hash alike") {
	const GlyphOutlineKey a{ 7, 42 };
	const GlyphOutlineKey b{ 7, 42 };
	const GlyphOutlineKey other_glyph{ 7, 43 };
	const GlyphOutlineKey other_font{ 8, 42 };

	CHECK(a == b);
	CHECK(GlyphOutlineKeyHasher::hash(a) == GlyphOutlineKeyHasher::hash(b));
	CHECK_FALSE(a == other_glyph);
	CHECK_FALSE(a == other_font);
	CHECK(GlyphOutlineKeyHasher::hash(a) != GlyphOutlineKeyHasher::hash(other_glyph));
}

TEST_CASE("[GlyphOutline] A layout counts what the mesh arrays will hold") {
	const GlyphOutline outline = build_glyph_outline(make_contours(square(10), { 3 }), 0.5, 1.0);

	TextLayout flat(false);
	flat.add_outline(outline, Vector2(3, 2), Vector2(1, 1));
	CHECK(flat.glyphs.size() == 1);
	CHECK(flat.vertex_count == 6);
	CHECK(flat.index_count == 6);

	// Front and back faces double the triangles, and each of the four edges adds a quad.
	TextLayout solid(true);
	solid.add_outline(outline, Vector2(3, 2), Vector2(1, 1));
	CHECK(solid.vertex_count == 12 + 16);
	CHECK(solid.index_count == 12 + 24);
}

TEST_CASE("[GlyphOutline] Outlines widen the bounds with the pen and the glyph's own shift") {
	const GlyphOutline outline = build_glyph_outline(make_contours(square(10), { 3 }), 0.5, 1.0);

	TextLayout layout(false);
	layout.add_outline(outline, Vector2(3, 2), Vector2(1, 1));

	CHECK(layout.min_corner.x == doctest::Approx(4.0));
	CHECK(layout.max_corner.x == doctest::Approx(14.0));
	// The vertical bounds are upside down, as the text's own y axis points down.
	CHECK(layout.min_corner.y == doctest::Approx(-1.0));
	CHECK(layout.max_corner.y == doctest::Approx(9.0));
}

TEST_CASE("[GlyphOutline] A box for a missing glyph is four vertices and leaves the bounds alone") {
	TextLayout layout(true);
	layout.add_box(Size2(5, 8), Vector2(1, 1));

	CHECK(layout.glyphs.size() == 1);
	CHECK(layout.glyphs[0].outline == nullptr);
	CHECK(layout.vertex_count == 4);
	CHECK(layout.index_count == 6);
	CHECK(layout.min_corner.x == Math::INF);
	CHECK(layout.max_corner.x == -Math::INF);
}

} // namespace TestGlyphOutline

#endif // SPATIAL_DISABLED
