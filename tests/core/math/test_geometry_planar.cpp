/**************************************************************************/
/*  test_geometry_planar.cpp                                              */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_geometry_planar)

#include "core/math/geometry_planar.h"

namespace TestGeometry2D {

using Outline = Vector<Point2>;
using OutlineList = Vector<Vector<Point2>>;

// A concave quadrilateral shared by the polygon operation tests. A function, so no container exists at static initialization.
Outline make_quad() {
	return { Point2(225, 180), Point2(160, 230), Point2(20, 212), Point2(50, 115) };
}

Outline joined(const Outline &in_first, const Outline &in_second) {
	Outline result = in_first;
	result.append_array(in_second);
	return result;
}

void expect_points(const Vector<Point2> &in_actual, const Vector<Point2> &in_expected, const String &in_label) {
	REQUIRE_MESSAGE(in_actual.size() == in_expected.size(), vformat("%s: got %d points, expected %d.", in_label, in_actual.size(), in_expected.size()));
	for (int i = 0; i < in_expected.size(); i++) {
		CHECK_MESSAGE(in_actual[i].is_equal_approx(in_expected[i]), vformat("%s: point %d is %s, expected %s.", in_label, i, String(in_actual[i]), String(in_expected[i])));
	}
}

void expect_outlines(const OutlineList &in_actual, const OutlineList &in_expected, const String &in_label) {
	REQUIRE_MESSAGE(in_actual.size() == in_expected.size(), vformat("%s: got %d outlines, expected %d.", in_label, in_actual.size(), in_expected.size()));
	for (int i = 0; i < in_expected.size(); i++) {
		expect_points(in_actual[i], in_expected[i], vformat("%s, outline %d", in_label, i));
	}
}

// Clipper returns outer outlines counter clockwise and holes clockwise.
void expect_orientation(const Outline &in_outline, bool in_clockwise, const char *in_label) {
	CHECK_MESSAGE(Geometry2D::is_polygon_clockwise(in_outline) == in_clockwise, vformat("%s should be %s.", in_label, in_clockwise ? "clockwise" : "counter clockwise"));
}

TEST_CASE("[Geometry2D] Point in circle") {
	struct Row {
		Vector2 point;
		Vector2 center;
		real_t radius;
		bool inside;
	};

	const Row rows[] = {
		{ Vector2(0, 0), Vector2(0, 0), 1.0, true },
		{ Vector2(0, 0), Vector2(11.99, 0), 12, true },
		{ Vector2(-11.99, 0), Vector2(0, 0), 12, true },
		{ Vector2(0, 0), Vector2(12.01, 0), 12, false },
		{ Vector2(-12.01, 0), Vector2(0, 0), 12, false },
		{ Vector2(7, -42), Vector2(4, -40), 3.7, true },
		{ Vector2(7, -42), Vector2(4, -40), 3.5, false },
		// A point on the rim counts as inside.
		{ Vector2(1.0, 0.0), Vector2(0, 0), 1.0, true },
		{ Vector2(0.0, -1.0), Vector2(0, 0), 1.0, true },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(Geometry2D::is_point_in_circle(row.point, row.center, row.radius) == row.inside, vformat("Point %s, center %s, radius %s.", String(row.point), String(row.center), rtos(row.radius)));
	}
}

TEST_CASE("[Geometry2D] Point in triangle") {
	struct Row {
		Vector2 point;
		Vector2 a, b, c;
		bool inside;
	};

	const Row rows[] = {
		{ Vector2(0, 0), Vector2(-1, 1), Vector2(0, -1), Vector2(1, 1), true },
		{ Vector2(-1.01, 1.0), Vector2(-1, 1), Vector2(0, -1), Vector2(1, 1), false },
		{ Vector2(3, 2.5), Vector2(1, 4), Vector2(3, 2), Vector2(5, 4), true },
		{ Vector2(-3, -2.5), Vector2(-1, -4), Vector2(-3, -2), Vector2(-5, -4), true },
		{ Vector2(0, 0), Vector2(1, 4), Vector2(3, 2), Vector2(5, 4), false },
		// A point on an edge counts as outside here, while circles and polygons count it as inside.
		{ Vector2(1, 1), Vector2(-1, 1), Vector2(0, -1), Vector2(1, 1), false },
		{ Vector2(0, 1), Vector2(-1, 1), Vector2(0, -1), Vector2(1, 1), false },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(Geometry2D::is_point_in_triangle(row.point, row.a, row.b, row.c) == row.inside, vformat("Point %s in triangle %s, %s, %s.", String(row.point), String(row.a), String(row.b), String(row.c)));
	}
}

TEST_CASE("[Geometry2D] Point in polygon") {
	CHECK_MESSAGE(!Geometry2D::is_point_in_polygon(Vector2(0, 0), Outline()), "No point is inside an empty polygon.");

	const Outline polygon = { Vector2(-88, 120), Vector2(-74, -38), Vector2(135, -145), Vector2(425, 70), Vector2(68, 112), Vector2(-120, 370), Vector2(-323, -145) };

	const Vector2 outside[] = { Vector2(-350, 0), Vector2(-110, 60), Vector2(412, 96), Vector2(83, 130), Vector2(-320, -153) };
	for (const Vector2 &point : outside) {
		CHECK_MESSAGE(!Geometry2D::is_point_in_polygon(point, polygon), vformat("%s lies outside.", String(point)));
	}

	const Vector2 inside[] = { Vector2(0, 0), Vector2(-230, 0), Vector2(130, -110), Vector2(370, 55), Vector2(-160, 190) };
	for (const Vector2 &point : inside) {
		CHECK_MESSAGE(Geometry2D::is_point_in_polygon(point, polygon), vformat("%s lies inside.", String(point)));
	}

	// Corners and edge midpoints sit on the boundary, which counts as inside.
	for (int i = 0; i < polygon.size(); i++) {
		const Vector2 corner = polygon[i];
		const Vector2 edge_middle = (corner + polygon[(i + 1) % polygon.size()]) * 0.5;
		CHECK_MESSAGE(Geometry2D::is_point_in_polygon(corner, polygon), vformat("Corner %s.", String(corner)));
		CHECK_MESSAGE(Geometry2D::is_point_in_polygon(edge_middle, polygon), vformat("Edge middle %s.", String(edge_middle)));
	}
}

TEST_CASE("[Geometry2D] Point in polygon on the boundary") {
	// Every side of a square holds its edge points, whatever the square's size.
	for (int half = 1; half < 200; half++) {
		const Outline square = { Vector2(-half, -half), Vector2(half, -half), Vector2(half, half), Vector2(-half, half) };
		const Vector2 on_boundary[] = { Vector2(-half, 0), Vector2(half, 0), Vector2(0, -half), Vector2(0, half), Vector2(-half, -half) };
		for (const Vector2 &point : on_boundary) {
			CHECK_MESSAGE(Geometry2D::is_point_in_polygon(point, square), vformat("%s on a square of half size %d.", String(point), half));
		}
		CHECK(!Geometry2D::is_point_in_polygon(Vector2(-half - 1, 0), square));
		CHECK(!Geometry2D::is_point_in_polygon(Vector2(0, half + 1), square));
	}

	// A point level with an edge, but past its end, is outside.
	const Outline notch = { Vector2(0, 0), Vector2(4, 0), Vector2(4, 4), Vector2(2, 4), Vector2(2, 2), Vector2(0, 2) };
	CHECK(!Geometry2D::is_point_in_polygon(Vector2(-1, 2), notch));
	CHECK(!Geometry2D::is_point_in_polygon(Vector2(1, 3), notch));
	CHECK(Geometry2D::is_point_in_polygon(Vector2(3, 3), notch));
	CHECK(Geometry2D::is_point_in_polygon(Vector2(1, 2), notch));
}

TEST_CASE("[Geometry2D] Polygon winding") {
	CHECK_MESSAGE(!Geometry2D::is_polygon_clockwise(Outline()), "An empty polygon is not clockwise.");

	Outline polygon = { Vector2(5, -5), Vector2(-1, -5), Vector2(-5, -1), Vector2(-1, 3), Vector2(1, 5) };
	expect_orientation(polygon, true, "The polygon");

	polygon.reverse();
	expect_orientation(polygon, false, "The reversed polygon");
}

TEST_CASE("[Geometry2D] Line intersection") {
	struct Row {
		Vector2 from_a, direction_a, from_b, direction_b;
		bool hit;
		Vector2 point;
	};

	const Row rows[] = {
		{ Vector2(2, 0), Vector2(0, 1), Vector2(0, 2), Vector2(1, 0), true, Vector2(2, 2) },
		{ Vector2(-1, 1), Vector2(1, -1), Vector2(4, 1), Vector2(-1, -1), true, Vector2(1.5, -1.5) },
		{ Vector2(-1, 0), Vector2(-1, -1), Vector2(1, 0), Vector2(1, -1), true, Vector2(0, 1) },
		// Parallel lines never meet.
		{ Vector2(-1, 1), Vector2(1, -1), Vector2(0, 1), Vector2(1, -1), false, Vector2() },
	};
	for (const Row &row : rows) {
		Vector2 point;
		const bool hit = Geometry2D::line_intersects_line(row.from_a, row.direction_a, row.from_b, row.direction_b, point);
		CHECK_MESSAGE(hit == row.hit, vformat("Lines from %s and %s.", String(row.from_a), String(row.from_b)));
		if (row.hit) {
			CHECK_MESSAGE(point.is_equal_approx(row.point), vformat("Lines from %s and %s meet at %s, expected %s.", String(row.from_a), String(row.from_b), String(point), String(row.point)));
		}
	}
}

TEST_CASE("[Geometry2D] Segment intersection") {
	struct Row {
		const char *label;
		Vector2 from_a, to_a, from_b, to_b;
		bool hit;
		Vector2 point;
	};

	const Row rows[] = {
		{ "crossing", Vector2(-1, 1), Vector2(1, -1), Vector2(1, 1), Vector2(-1, -1), true, Vector2(0, 0) },
		{ "second segment stops short", Vector2(-1, 1), Vector2(1, -1), Vector2(1, 1), Vector2(0.1, 0.1), false, Vector2() },
		{ "second segment starts short", Vector2(-1, 1), Vector2(1, -1), Vector2(0.1, 0.1), Vector2(1, 1), false, Vector2() },
		{ "parallel", Vector2(-1, 1), Vector2(1, -1), Vector2(0, 1), Vector2(2, -1), false, Vector2() },
		{ "collinear without overlap", Vector2(1, 2), Vector2(3, 2), Vector2(0, 2), Vector2(-2, 2), false, Vector2() },
		{ "touching at the start points", Vector2(0, 0), Vector2(0, 1), Vector2(0, 0), Vector2(1, 0), true, Vector2(0, 0) },
		{ "touching at an end and a start", Vector2(0, 1), Vector2(0, 0), Vector2(0, 0), Vector2(1, 0), true, Vector2(0, 0) },
	};
	for (const Row &row : rows) {
		Vector2 point;
		const bool hit = Geometry2D::segment_intersects_segment(row.from_a, row.to_a, row.from_b, row.to_b, &point);
		CHECK_MESSAGE(hit == row.hit, vformat("Segments %s.", row.label));
		if (row.hit) {
			CHECK_MESSAGE(point.is_equal_approx(row.point), vformat("Segments %s meet at %s, expected %s.", row.label, String(point), String(row.point)));
		}
	}
}

TEST_CASE("[Geometry2D] Segment intersection with circle") {
	// The result is how far along the segment the circle is entered. A miss gives -1.
	struct Row {
		const char *label;
		Vector2 from, to;
		real_t radius;
		real_t fraction;
	};

	const Row rows[] = {
		{ "inside to outside", Vector2(0, 0), Vector2(4, 0), 1.0, 0.25 },
		{ "outside to inside", Vector2(4, 0), Vector2(0, 0), 1.0, 0.75 },
		{ "through the circle left to right", Vector2(-2, 0), Vector2(2, 0), 1.0, 0.25 },
		{ "through the circle right to left", Vector2(2, 0), Vector2(-2, 0), 1.0, 0.25 },
		{ "inside to the rim", Vector2(0, 0), Vector2(1, 0), 1.0, 1.0 },
		{ "rim to inside", Vector2(1, 0), Vector2(0, 0), 1.0, 0.0 },
		{ "rim to outside", Vector2(1, 0), Vector2(2, 0), 1.0, 0.0 },
		{ "outside to the rim", Vector2(2, 0), Vector2(1, 0), 1.0, 1.0 },
		{ "completely inside", Vector2(-1, 0), Vector2(1, 0), 2.0, -1.0 },
		{ "completely inside, reversed", Vector2(1, 0), Vector2(-1, 0), 2.0, -1.0 },
		{ "completely outside", Vector2(2, 0), Vector2(3, 0), 1.0, -1.0 },
		{ "completely outside, reversed", Vector2(3, 0), Vector2(2, 0), 1.0, -1.0 },
	};
	for (const Row &row : rows) {
		const real_t fraction = Geometry2D::segment_intersects_circle(row.from, row.to, Vector2(0, 0), row.radius);
		CHECK_MESSAGE(fraction == doctest::Approx(row.fraction), vformat("Segment %s gave %s.", row.label, rtos(fraction)));
	}
}

TEST_CASE("[Geometry2D] Segment intersection with polygon") {
	const Outline polygon = { Point2(-2, 2), Point2(3, 4), Point2(1, 1), Point2(2, -2), Point2(-1, -1) };

	struct Row {
		const char *label;
		Vector2 from, to;
		bool hit;
	};

	const Row rows[] = {
		{ "inside to outside", Vector2(0, 2), Vector2(2, 2), true },
		{ "outside to inside", Vector2(2, 2), Vector2(0, 2), true },
		{ "through the polygon", Vector2(2, 4), Vector2(3, 3), true },
		{ "through the polygon, reversed", Vector2(3, 3), Vector2(2, 4), true },
		{ "inside to the outline", Vector2(0, 0), Vector2(1, 1), true },
		{ "outline to inside", Vector2(1, 1), Vector2(0, 0), true },
		{ "outline to outside", Vector2(-2, 2), Vector2(-2, -1), true },
		{ "outside to the outline", Vector2(-2, 1), Vector2(-2, 2), true },
		{ "completely inside", Vector2(-1, 2), Vector2(1, -1), false },
		{ "completely inside, reversed", Vector2(1, -1), Vector2(-1, 2), false },
		{ "completely outside", Vector2(2, 2), Vector2(2, -1), false },
		{ "completely outside, reversed", Vector2(2, -1), Vector2(2, 2), false },
	};
	for (const Row &row : rows) {
		CHECK_MESSAGE(Geometry2D::is_segment_intersecting_polygon(row.from, row.to, polygon) == row.hit, vformat("Segment %s.", row.label));
	}
}

TEST_CASE("[Geometry2D] Closest point to a segment") {
	struct Row {
		const char *label;
		Vector2 point, from, to, closest;
	};

	const Row rows[] = {
		{ "past the end", Vector2(4.1, 4.1), Vector2(-4, -4), Vector2(4, 4), Vector2(4, 4) },
		{ "before the start", Vector2(-4.1, -4.1), Vector2(-4, -4), Vector2(4, 4), Vector2(-4, -4) },
		{ "beside the middle", Vector2(-1, 1), Vector2(-4, -4), Vector2(4, 4), Vector2(0, 0) },
		{ "segment is a single point", Vector2(-3, 4), Vector2(1, -2), Vector2(1, -2), Vector2(1, -2) },
	};
	for (const Row &row : rows) {
		const Vector2 closest = Geometry2D::get_closest_point_to_segment(row.point, row.from, row.to);
		CHECK_MESSAGE(closest.is_equal_approx(row.closest), vformat("%s: got %s, expected %s.", row.label, String(closest), String(row.closest)));
	}
}

TEST_CASE("[Geometry2D] Closest point to an uncapped segment") {
	// The uncapped version treats the segment as an endless line.
	struct Row {
		Vector2 point, closest;
	};

	const Row rows[] = {
		{ Vector2(-1, 1), Vector2(0, 0) },
		{ Vector2(-4, -6), Vector2(-5, -5) },
		{ Vector2(4, 6), Vector2(5, 5) },
	};
	for (const Row &row : rows) {
		const Vector2 closest = Geometry2D::get_closest_point_to_segment_uncapped(row.point, Vector2(-4, -4), Vector2(4, 4));
		CHECK_MESSAGE(closest.is_equal_approx(row.closest), vformat("From %s: got %s, expected %s.", String(row.point), String(closest), String(row.closest)));
	}
}

TEST_CASE("[Geometry2D] Closest points between segments") {
	struct Row {
		const char *label;
		Vector2 from_a, to_a, from_b, to_b;
		Vector2 closest_on_a, closest_on_b;
	};

	const Row rows[] = {
		{ "both segments are a point", Vector2(0, 0), Vector2(0, 0), Vector2(0, 0), Vector2(0, 0), Vector2(0, 0), Vector2(0, 0) },
		{ "closest spot on the second line is past its end", Vector2(50, -25), Vector2(50, -10), Vector2(-50, 10), Vector2(-40, 10), Vector2(50, -10), Vector2(-40, 10) },
		{ "parallel", Vector2(2, 1), Vector2(4, 3), Vector2(2, 3), Vector2(4, 5), Vector2(3, 2), Vector2(2, 3) },
		{ "closest spot on the second line is within it", Vector2(2, 4), Vector2(2, 3), Vector2(1, 1), Vector2(4, 4), Vector2(2, 3), Vector2(2.5, 2.5) },
		{ "closest spot on the second line is before its start", Vector2(-20, -20), Vector2(-10, -40), Vector2(10, 25), Vector2(25, 40), Vector2(-20, -20), Vector2(10, 25) },
		{ "second segment is a point", Vector2(1, 2), Vector2(2, 1), Vector2(3, 3), Vector2(3, 3), Vector2(1.5, 1.5), Vector2(3, 3) },
		{ "first segment is a point", Vector2(1, 1), Vector2(1, 1), Vector2(2, 2), Vector2(4, 4), Vector2(1, 1), Vector2(2, 2) },
		{ "segments continue each other", Vector2(2, 2), Vector2(3, 3), Vector2(4, 4), Vector2(4, 5), Vector2(3, 3), Vector2(4, 4) },
		{ "ordinary skew segments", Vector2(0, 1), Vector2(-2, -1), Vector2(0, 0), Vector2(2, -2), Vector2(-0.5, 0.5), Vector2(0, 0) },
		{ "crossing", Vector2(-1, 1), Vector2(1, -1), Vector2(1, 1), Vector2(-1, -1), Vector2(0, 0), Vector2(0, 0) },
	};
	for (const Row &row : rows) {
		Vector2 on_a, on_b;
		Geometry2D::get_closest_points_between_segments(row.from_a, row.to_a, row.from_b, row.to_b, on_a, on_b);
		CHECK_MESSAGE(on_a.is_equal_approx(row.closest_on_a), vformat("%s: first point %s, expected %s.", row.label, String(on_a), String(row.closest_on_a)));
		CHECK_MESSAGE(on_b.is_equal_approx(row.closest_on_b), vformat("%s: second point %s, expected %s.", row.label, String(on_b), String(row.closest_on_b)));
	}
}

TEST_CASE("[Geometry2D] Make atlas") {
	Vector<Point2i> positions;
	Size2i atlas_size;

	// One rectangle gives an atlas of exactly its size.
	Vector<Size2i> sizes = { Size2i(2, 2) };
	Geometry2D::make_atlas(sizes, positions, atlas_size);
	CHECK(atlas_size == Size2i(2, 2));
	CHECK(positions.size() == sizes.size());

	// Every rectangle gets a position, whatever its size.
	sizes = { Size2i(1, 2), Size2i(3, 4), Size2i(5, 6), Size2i(7, 8) };
	positions.clear();
	Geometry2D::make_atlas(sizes, positions, atlas_size);
	CHECK(positions.size() == sizes.size());
}

// True when every packed rect is inside the atlas and no two share a cell.
static bool is_packed_cleanly(const Vector<Vector2i> &in_sizes, const Vector<Vector3i> &in_spots, const Size2i &in_atlas) {
	Vector<uint8_t> taken;
	taken.resize_initialized(in_atlas.width * in_atlas.height);
	for (int i = 0; i < in_sizes.size(); i++) {
		if (in_spots[i].z == 0) {
			continue;
		}
		if (in_spots[i].x + in_sizes[i].width > in_atlas.width || in_spots[i].y + in_sizes[i].height > in_atlas.height) {
			return false;
		}
		for (int y = in_spots[i].y; y < in_spots[i].y + in_sizes[i].height; y++) {
			for (int x = in_spots[i].x; x < in_spots[i].x + in_sizes[i].width; x++) {
				if (taken[y * in_atlas.width + x]) {
					return false;
				}
				taken.write[y * in_atlas.width + x] = 1;
			}
		}
	}
	return true;
}

static int count_packed(const Vector<Vector3i> &in_spots) {
	int count = 0;
	for (const Vector3i &spot : in_spots) {
		count += spot.z;
	}
	return count;
}

TEST_CASE("[Geometry2D] Partial pack rects") {
	const Size2i atlas(100, 100);

	// Four quarters fill the atlas exactly, and a fifth has nowhere to go.
	Vector<Vector2i> sizes = { Vector2i(50, 50), Vector2i(50, 50), Vector2i(50, 50), Vector2i(50, 50), Vector2i(1, 1) };
	Vector<Vector3i> spots = Geometry2D::partial_pack_rects(sizes, atlas);
	CHECK(count_packed(spots) == 4);
	CHECK(spots[4].z == 0);
	CHECK(is_packed_cleanly(sizes, spots, atlas));

	// A rect too big for the atlas is left out and the others still go in.
	sizes = { Vector2i(101, 1), Vector2i(1, 101), Vector2i(10, 10) };
	spots = Geometry2D::partial_pack_rects(sizes, atlas);
	CHECK(spots[0].z == 0);
	CHECK(spots[1].z == 0);
	CHECK(spots[2] == Vector3i(0, 0, 1));

	// Mixed sizes, more than fit.
	sizes.clear();
	for (int i = 0; i < 300; i++) {
		sizes.push_back(Vector2i(1 + (i * 37) % 29, 1 + (i * 17) % 23));
	}
	spots = Geometry2D::partial_pack_rects(sizes, atlas);
	CHECK(is_packed_cleanly(sizes, spots, atlas));
	int covered = 0;
	for (int i = 0; i < sizes.size(); i++) {
		covered += spots[i].z * sizes[i].width * sizes[i].height;
	}
	// Most of the atlas is used before pieces are turned away.
	CHECK(covered > atlas.width * atlas.height * 8 / 10);
	CHECK(count_packed(spots) < sizes.size());
}

TEST_CASE("[Geometry2D] Polygon intersection") {
	const Outline subject = { Point2(30, 60), Point2(70, 5), Point2(200, 40), Point2(80, 200) };

	CHECK_MESSAGE(Geometry2D::intersect_polygons(Outline(), Outline()).is_empty(), "Two empty polygons share nothing.");
	CHECK_MESSAGE(Geometry2D::intersect_polygons(subject, Outline()).is_empty(), "An empty polygon shares nothing.");

	const Outline overlapping = { Point2(200, 300), Point2(90, 200), Point2(50, 100), Point2(200, 90) };
	expect_outlines(Geometry2D::intersect_polygons(subject, overlapping),
			{ { Point2(86.52174, 191.30436), Point2(50, 100), Point2(160.52632, 92.63157) } }, "overlapping polygons");

	const Outline inside = { Point2(80, 100), Point2(50, 50), Point2(150, 50) };
	expect_outlines(Geometry2D::intersect_polygons(subject, inside), { inside }, "polygon inside the other");

	const Outline apart = { Point2(150, 150), Point2(250, 100), Point2(300, 200) };
	CHECK_MESSAGE(Geometry2D::intersect_polygons(subject, apart).is_empty(), "Polygons that do not touch share nothing.");

	// An overlap that is pinched in the middle splits into two polygons.
	const Outline comb = { Point2(70, 5), Point2(140, 7), Point2(100, 52), Point2(170, 50), Point2(60, 125) };
	const Outline blade = { Point2(70, 105), Point2(115, 55), Point2(90, 15), Point2(160, 50) };
	expect_outlines(Geometry2D::intersect_polygons(comb, blade),
			{ { Point2(70, 105), Point2(115, 55), Point2(112.894737, 51.63158), Point2(159.509537, 50.299728) },
					{ Point2(119.692307, 29.846149), Point2(107.706421, 43.33028), Point2(90, 15) } },
			"pinched overlap");
}

TEST_CASE("[Geometry2D] Merging polygons") {
	const Outline quad = make_quad();
	CHECK_MESSAGE(Geometry2D::merge_polygons(Outline(), Outline()).is_empty(), "The union of nothing is nothing.");
	expect_outlines(Geometry2D::merge_polygons(quad, Outline()), { quad }, "union with an empty polygon");

	const Outline triangle = { Point2(180, 190), Point2(60, 140), Point2(160, 80) };
	const Outline merged_outline = { Point2(174.791077, 161.350967), Point2(225, 180), Point2(160, 230), Point2(20, 212), Point2(50, 115), Point2(81.911758, 126.852943), Point2(160, 80) };
	expect_outlines(Geometry2D::merge_polygons(quad, triangle), { merged_outline }, "overlapping polygons");

	// This shape leaves a gap between the two polygons, which becomes a hole.
	const Outline with_gap = { Point2(180, 190), Point2(140, 125), Point2(60, 140), Point2(160, 80) };
	const OutlineList merged = Geometry2D::merge_polygons(quad, with_gap);
	expect_outlines(merged, { merged_outline, { Point2(98.083069, 132.859421), Point2(158.689453, 155.370377), Point2(140, 125) } }, "polygons that enclose a gap");
	REQUIRE(merged.size() == 2);
	expect_orientation(merged[0], false, "The outline");
	expect_orientation(merged[1], true, "The hole");
}

TEST_CASE("[Geometry2D] Clipping polygons") {
	const Outline quad = make_quad();
	CHECK_MESSAGE(Geometry2D::clip_polygons(Outline(), Outline()).is_empty(), "Clipping nothing leaves nothing.");

	const Outline cutter = { Point2(250, 170), Point2(175, 270), Point2(120, 260), Point2(25, 80) };
	expect_outlines(Geometry2D::clip_polygons(quad, cutter), { { Point2(100.102173, 222.298843), Point2(20, 212), Point2(47.588089, 122.798492) } }, "cutter over one corner");

	const Outline covering = { Point2(250, 170), Point2(175, 270), Point2(10, 210), Point2(55, 80) };
	CHECK_MESSAGE(Geometry2D::clip_polygons(quad, covering).is_empty(), "A cutter that covers the polygon removes all of it.");

	// A cutter inside the polygon leaves a hole.
	const Outline punch = { Point2(150, 200), Point2(65, 190), Point2(80, 140) };
	const OutlineList clipped = Geometry2D::clip_polygons(quad, punch);
	expect_outlines(clipped, { quad, { punch[1], punch[0], punch[2] } }, "cutter inside the polygon");
	REQUIRE(clipped.size() == 2);
	expect_orientation(clipped[0], false, "The outline");
	expect_orientation(clipped[1], true, "The hole");
}

TEST_CASE("[Geometry2D] Excluding polygons") {
	const Outline quad = make_quad();
	CHECK_MESSAGE(Geometry2D::exclude_polygons(Outline(), Outline()).is_empty(), "Excluding nothing leaves nothing.");
	expect_outlines(Geometry2D::exclude_polygons(quad, Outline()), { quad }, "exclusion of an empty polygon");

	const Outline inner = { Point2(140, 160), Point2(150, 220), Point2(40, 200), Point2(60, 140) };
	const OutlineList excluded = Geometry2D::exclude_polygons(quad, inner);
	expect_outlines(excluded, { quad, { Point2(40, 200), Point2(150, 220), Point2(140, 160), Point2(60, 140) } }, "exclusion of an inner polygon");
	REQUIRE(excluded.size() == 2);
	expect_orientation(excluded[0], false, "The outline");
	expect_orientation(excluded[1], true, "The hole");
}

TEST_CASE("[Geometry2D] Intersecting a polyline with a polygon") {
	const Outline quad = make_quad();
	const Outline line = { Vector2(100, 90), Vector2(120, 250) };

	CHECK_MESSAGE(Geometry2D::intersect_polyline_with_polygon(Outline(), Outline()).is_empty(), "Nothing intersects nothing.");
	CHECK_MESSAGE(Geometry2D::intersect_polyline_with_polygon(line, Outline()).is_empty(), "An empty polygon keeps no part of the line.");

	expect_outlines(Geometry2D::intersect_polyline_with_polygon(line, quad),
			{ { Vector2(105.711609, 135.692886), Vector2(116.805809, 224.446457) } }, "line crossing the polygon once");

	// This line enters the polygon twice, so two pieces of it remain.
	const Outline zigzag = { Vector2(100, 90), Vector2(190, 255), Vector2(135, 260), Vector2(57, 200), Vector2(50, 170), Vector2(15, 155) };
	expect_outlines(Geometry2D::intersect_polyline_with_polygon(zigzag, quad),
			{ { Vector2(129.804565, 144.641693), Vector2(171.527084, 221.132996) },
					{ Vector2(83.15609, 220.120087), Vector2(57, 200), Vector2(50, 170), Vector2(34.980492, 163.563065) } },
			"line crossing the polygon twice");
}

TEST_CASE("[Geometry2D] Clipping a polyline with a polygon") {
	const Outline quad = make_quad();
	const Outline line = { Vector2(70, 140), Vector2(160, 320) };

	CHECK_MESSAGE(Geometry2D::clip_polyline_with_polygon(Outline(), Outline()).is_empty(), "Clipping nothing leaves nothing.");
	expect_outlines(Geometry2D::clip_polyline_with_polygon(line, Outline()), { line }, "empty polygon");

	expect_outlines(Geometry2D::clip_polyline_with_polygon(line, quad),
			{ { Vector2(111.908401, 223.816803), Vector2(160, 320) } }, "line leaving the polygon");

	// This line passes through the polygon, so one piece remains on each side.
	const Outline zigzag = { Vector2(55, 70), Vector2(50, 190), Vector2(120, 165), Vector2(122, 250), Vector2(160, 320) };
	expect_outlines(Geometry2D::clip_polyline_with_polygon(zigzag, quad),
			{ { Vector2(121.412682, 225.038757), Vector2(122, 250), Vector2(160, 320) },
					{ Vector2(55, 70), Vector2(53.07737, 116.143021) } },
			"line passing through the polygon");
}

TEST_CASE("[Geometry2D] Convex hull") {
	// The hull starts at the leftmost point and ends by repeating it.
	const Outline cloud = { Point2(-4, -8), Point2(-10, -4), Point2(8, 2), Point2(-6, 10), Point2(-12, 4), Point2(10, -8), Point2(4, 8) };
	const Outline cloud_hull = { Point2(-12, 4), Point2(-10, -4), Point2(-4, -8), Point2(10, -8), Point2(8, 2), Point2(4, 8), Point2(-6, 10), Point2(-12, 4) };

	CHECK_MESSAGE(Geometry2D::convex_hull(Outline()).is_empty(), "No points have no hull.");
	expect_points(Geometry2D::convex_hull({ Point2(4, -3) }), { Point2(4, -3) }, "single point");
	expect_points(Geometry2D::convex_hull(cloud), cloud_hull, "every point on the hull");

	const Outline inside = { Point2(-4, -8), Point2(0, 0), Point2(0, 8), Point2(-10, -3), Point2(9, -4), Point2(6, 4) };
	expect_points(Geometry2D::convex_hull(joined(cloud, inside)), cloud_hull, "extra points inside");

	const Outline on_border = { Point2(9, -3), Point2(-2, -8) };
	expect_points(Geometry2D::convex_hull(joined(cloud, on_border)), cloud_hull, "extra points on the border");

	const Outline beyond = { Point2(-11, -1), Point2(7, 6) };
	const Outline grown_hull = { Point2(-12, 4), Point2(-11, -1), Point2(-10, -4), Point2(-4, -8), Point2(10, -8), Point2(8, 2), Point2(7, 6), Point2(4, 8), Point2(-6, 10), Point2(-12, 4) };
	expect_points(Geometry2D::convex_hull(joined(cloud, beyond)), grown_hull, "extra points beyond the border");
}

TEST_CASE("[Geometry2D] Bresenham line") {
	struct Row {
		const char *label;
		Point2i from, to;
		Vector<Vector2i> pixels;
	};

	const Row rows[] = {
		{ "single point", Point2i(0, 0), Point2i(0, 0), { Vector2i(0, 0) } },
		{ "along the x axis", Point2i(1, 2), Point2i(5, 2), { Vector2i(1, 2), Vector2i(2, 2), Vector2i(3, 2), Vector2i(4, 2), Vector2i(5, 2) } },
		{ "45 degrees", Point2i(0, 0), Point2i(4, 4), { Vector2i(0, 0), Vector2i(1, 1), Vector2i(2, 2), Vector2i(3, 3), Vector2i(4, 4) } },
		{ "rising one unit", Point2i(0, 0), Point2i(4, 1), { Vector2i(0, 0), Vector2i(1, 0), Vector2i(2, 0), Vector2i(3, 1), Vector2i(4, 1) } },
		{ "rising two units", Point2i(0, 0), Point2i(4, 2), { Vector2i(0, 0), Vector2i(1, 0), Vector2i(2, 1), Vector2i(3, 1), Vector2i(4, 2) } },
		{ "long slope", Point2i(0, 0), Point2i(11, 5), { Vector2i(0, 0), Vector2i(1, 0), Vector2i(2, 1), Vector2i(3, 1), Vector2i(4, 2), Vector2i(5, 2), Vector2i(6, 3), Vector2i(7, 3), Vector2i(8, 4), Vector2i(9, 4), Vector2i(10, 5), Vector2i(11, 5) } },
	};
	for (const Row &row : rows) {
		const Vector<Vector2i> line = Geometry2D::bresenham_line(row.from, row.to);
		REQUIRE_MESSAGE(line.size() == row.pixels.size(), vformat("Line %s has %d pixels, expected %d.", row.label, line.size(), row.pixels.size()));
		for (int i = 0; i < row.pixels.size(); i++) {
			CHECK_MESSAGE(line[i] == row.pixels[i], vformat("Line %s, pixel %d is %s, expected %s.", row.label, i, String(line[i]), String(row.pixels[i])));
		}
	}
}

} // namespace TestGeometry2D
