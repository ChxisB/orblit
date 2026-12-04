/**************************************************************************/
/*  test_line_builder.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_line_builder)

#include "scene/planar/line_builder.h"
#include "scene/resources/gradient.h"

namespace TestLineBuilder {

TEST_CASE("[LineBuilder] The ends use the gradient colors at offsets 0 and 1") {
	// The outer points lie outside the 0 to 1 range, so no point colour sits at either end.
	Ref<Gradient> gradient = heap_new(Gradient);
	Vector<float> offsets;
	offsets.push_back(-1.0f);
	offsets.push_back(0.5f);
	offsets.push_back(2.0f);
	Vector<Color> colors;
	colors.push_back(Color(1, 0, 0));
	colors.push_back(Color(0, 1, 0));
	colors.push_back(Color(0, 0, 1));
	gradient->set_offsets(offsets);
	gradient->set_colors(colors);

	LineBuilder builder;
	builder.points.push_back(Vector2(0, 0));
	builder.points.push_back(Vector2(100, 0));
	builder.gradient = gradient.ptr();
	builder.build();

	REQUIRE(builder.colors.size() == 4);
	const Color start = gradient->get_color_at_offset(0.0f);
	const Color end = gradient->get_color_at_offset(1.0f);
	CHECK(builder.colors[0].is_equal_approx(start));
	CHECK(builder.colors[builder.colors.size() - 1].is_equal_approx(end));
}

TEST_CASE("[LineBuilder] A round end cap starts from the gradient color at offset 1") {
	Ref<Gradient> gradient = heap_new(Gradient);
	Vector<float> offsets;
	offsets.push_back(0.0f);
	offsets.push_back(2.0f);
	Vector<Color> colors;
	colors.push_back(Color(1, 0, 0));
	colors.push_back(Color(0, 0, 1));
	gradient->set_offsets(offsets);
	gradient->set_colors(colors);

	LineBuilder builder;
	builder.points.push_back(Vector2(0, 0));
	builder.points.push_back(Vector2(100, 0));
	builder.gradient = gradient.ptr();
	builder.end_cap_mode = Line2D::LINE_CAP_ROUND;
	builder.build();

	const Color end = gradient->get_color_at_offset(1.0f);
	REQUIRE(builder.colors.size() > 4);
	CHECK(builder.colors[builder.colors.size() - 1].is_equal_approx(end));
}

static LineBuilder make_corner_builder(Line2D::LineJointMode in_joint_mode) {
	LineBuilder builder;
	builder.points.push_back(Vector2(0, 0));
	builder.points.push_back(Vector2(100, 0));
	builder.points.push_back(Vector2(100, 100));
	builder.joint_mode = in_joint_mode;
	builder.build();
	return builder;
}

TEST_CASE("[LineBuilder] A straight line is one quad with one color and no uvs") {
	LineBuilder builder;
	builder.points.push_back(Vector2(0, 0));
	builder.points.push_back(Vector2(100, 0));
	builder.build();

	CHECK(builder.vertices.size() == 4);
	CHECK(builder.indices.size() == 6);
	CHECK(builder.colors.size() == 1);
	CHECK(builder.uvs.is_empty());
}

TEST_CASE("[LineBuilder] A sharp corner joins two quads and a bevel adds one triangle") {
	const LineBuilder sharp = make_corner_builder(Line2D::LINE_JOINT_SHARP);
	CHECK(sharp.vertices.size() == 6);
	CHECK(sharp.indices.size() == 12);

	const LineBuilder bevel = make_corner_builder(Line2D::LINE_JOINT_BEVEL);
	CHECK(bevel.vertices.size() == 7);
	CHECK(bevel.indices.size() == 15);
}

TEST_CASE("[LineBuilder] A round corner adds a fan of triangles") {
	const LineBuilder bevel = make_corner_builder(Line2D::LINE_JOINT_BEVEL);
	const LineBuilder round = make_corner_builder(Line2D::LINE_JOINT_ROUND);
	CHECK(round.vertices.size() > bevel.vertices.size() + 2);
	CHECK(round.indices.size() % 3 == 0);
	for (const int index : round.indices) {
		CHECK(index < round.vertices.size());
	}
}

TEST_CASE("[LineBuilder] A closed square has five quads and an empty first quad") {
	LineBuilder builder;
	builder.points.push_back(Vector2(0, 0));
	builder.points.push_back(Vector2(100, 0));
	builder.points.push_back(Vector2(100, 100));
	builder.points.push_back(Vector2(0, 100));
	builder.closed = true;
	builder.build();

	CHECK(builder.vertices.size() == 10);
	CHECK(builder.indices.size() == 30);
	// No strip exists before the first quad, so both of its triangles repeat a vertex.
	CHECK(builder.indices[0] == builder.indices[2]);
	CHECK(builder.indices[3] == builder.indices[4]);
}

TEST_CASE("[LineBuilder] Fewer than two points clears the output") {
	LineBuilder builder;
	builder.points.push_back(Vector2(5, 5));
	builder.vertices.push_back(Vector2());
	builder.indices.push_back(0);
	builder.build();

	CHECK(builder.vertices.is_empty());
	CHECK(builder.indices.is_empty());
}

TEST_CASE("[LineBuilder] A line without length and a tile texture draws nothing") {
	LineBuilder builder;
	builder.points.push_back(Vector2(5, 5));
	builder.points.push_back(Vector2(5, 5));
	builder.texture_mode = Line2D::LINE_TEXTURE_TILE;
	builder.build();

	CHECK(builder.vertices.is_empty());
	CHECK(builder.indices.is_empty());
}

TEST_CASE("[LineBuilder] A tile aspect of zero is refused") {
	LineBuilder builder;
	builder.points.push_back(Vector2(0, 0));
	builder.points.push_back(Vector2(100, 0));
	builder.tile_aspect = 0.f;

	MUTE_ERROR_PRINTING;
	builder.build();
	UNMUTE_ERROR_PRINTING;

	CHECK(builder.vertices.is_empty());
}

TEST_CASE("[LineBuilder] Tiled uvs advance by length over width times aspect") {
	LineBuilder builder;
	builder.points.push_back(Vector2(0, 0));
	builder.points.push_back(Vector2(100, 0));
	builder.width = 10.f;
	builder.texture_mode = Line2D::LINE_TEXTURE_TILE;
	builder.build();

	REQUIRE(builder.uvs.size() == 4);
	CHECK(builder.uvs[0].is_equal_approx(Vector2(0.f, 0.f)));
	CHECK(builder.uvs[1].is_equal_approx(Vector2(0.f, 1.f)));
	CHECK(builder.uvs[2].is_equal_approx(Vector2(10.f, 0.f)));
	CHECK(builder.uvs[3].is_equal_approx(Vector2(10.f, 1.f)));
}

} // namespace TestLineBuilder
