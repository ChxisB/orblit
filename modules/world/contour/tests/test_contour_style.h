/**************************************************************************/
/*  test_contour_style.h                                                  */

#pragma once

#include "../contour_edge_style.h"
#include "../contour_style.h"

#include "core/math/math_funcs.h"
#include "scene/resources/image_texture.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestContourStyle {

static Ref<ImageTexture> make_texture() {
	return ImageTexture::create_from_image(Image::create_empty(16, 8, false, Image::FORMAT_RGBA8));
}

static Array emitted(int in_count) {
	Array entries;
	for (int i = 0; i < in_count; i++) {
		entries.push_back(Array());
	}
	return entries;
}

TEST_CASE("[Contour][Style] An edge style starts as a floor with nothing set") {
	Ref<ContourEdgeStyle> edge;
	edge.instantiate();

	CHECK(edge->get_from_degrees() == -45.0f);
	CHECK(edge->get_to_degrees() == 45.0f);
	CHECK(edge->get_body_textures().is_empty());
	CHECK(edge->get_outer_corner().is_null());
	CHECK(edge->get_inner_corner().is_null());
	CHECK(edge->get_cap_start().is_null());
	CHECK(edge->get_cap_end().is_null());
	CHECK(edge->get_offset() == 0.0f);
	CHECK(edge->get_z_offset() == 0.0f);
}

TEST_CASE("[Contour][Style] An edge style keeps what it is given and says so") {
	Ref<ContourEdgeStyle> edge;
	edge.instantiate();
	SIGNAL_WATCH(edge.ptr(), "changed");

	edge->set_from_degrees(10.0f);
	edge->set_to_degrees(80.0f);
	edge->set_offset(0.25f);
	edge->set_z_offset(2.0f);
	CHECK(edge->get_from_degrees() == 10.0f);
	CHECK(edge->get_to_degrees() == 80.0f);
	CHECK(edge->get_offset() == 0.25f);
	CHECK(edge->get_z_offset() == 2.0f);
	SIGNAL_CHECK("changed", emitted(4));

	TypedArray<Texture2D> bodies;
	bodies.push_back(make_texture());
	edge->set_body_textures(bodies);
	edge->set_outer_corner(make_texture());
	edge->set_inner_corner(make_texture());
	edge->set_cap_start(make_texture());
	edge->set_cap_end(make_texture());
	CHECK(edge->get_body_textures().size() == 1);
	CHECK(edge->get_outer_corner().is_valid());
	CHECK(edge->get_inner_corner().is_valid());
	CHECK(edge->get_cap_start().is_valid());
	CHECK(edge->get_cap_end().is_valid());
	SIGNAL_CHECK("changed", emitted(5));
	SIGNAL_UNWATCH(edge.ptr(), "changed");
}

TEST_CASE("[Contour][Style] An edge style refuses a value that is not finite") {
	Ref<ContourEdgeStyle> edge;
	edge.instantiate();
	SIGNAL_WATCH(edge.ptr(), "changed");

	MUTE_ERROR_PRINTING;
	edge->set_from_degrees(Math::NaN);
	edge->set_to_degrees(Math::INF);
	edge->set_offset(Math::NaN);
	edge->set_z_offset(-Math::INF);
	UNMUTE_ERROR_PRINTING;

	CHECK(edge->get_from_degrees() == -45.0f);
	CHECK(edge->get_to_degrees() == 45.0f);
	CHECK(edge->get_offset() == 0.0f);
	CHECK(edge->get_z_offset() == 0.0f);
	SIGNAL_CHECK_FALSE("changed");
	SIGNAL_UNWATCH(edge.ptr(), "changed");
}

TEST_CASE("[Contour][Style] A style answers with the edge styles that are set") {
	Ref<ContourEdgeStyle> first;
	first.instantiate();
	Ref<ContourEdgeStyle> second;
	second.instantiate();
	Ref<ContourStyle> style;
	style.instantiate();

	TypedArray<ContourEdgeStyle> edges;
	edges.push_back(first);
	edges.push_back(Ref<ContourEdgeStyle>());
	edges.push_back(second);
	style->set_edges(edges);

	const Vector<Ref<ContourEdgeStyle>> active = style->get_active_edges();
	REQUIRE(active.size() == 2);
	CHECK(active[0] == first);
	CHECK(active[1] == second);
	CHECK(style->get_edges().size() == 3);
}

TEST_CASE("[Contour][Style] A style holds the corner angle between 1 and 180") {
	Ref<ContourStyle> style;
	style.instantiate();
	SIGNAL_WATCH(style.ptr(), "changed");

	CHECK(style->get_corner_degrees() == 40.0f);
	style->set_corner_degrees(60.0f);
	CHECK(style->get_corner_degrees() == 60.0f);
	style->set_corner_degrees(0.0f);
	CHECK(style->get_corner_degrees() == 1.0f);
	style->set_corner_degrees(400.0f);
	CHECK(style->get_corner_degrees() == 180.0f);
	SIGNAL_CHECK("changed", emitted(3));

	MUTE_ERROR_PRINTING;
	style->set_corner_degrees(Math::NaN);
	UNMUTE_ERROR_PRINTING;
	CHECK(style->get_corner_degrees() == 180.0f);
	SIGNAL_CHECK_FALSE("changed");
	SIGNAL_UNWATCH(style.ptr(), "changed");
}

TEST_CASE("[Contour][Style] A style emits changed when an edge style inside it changes") {
	Ref<ContourEdgeStyle> edge;
	edge.instantiate();
	Ref<ContourStyle> style;
	style.instantiate();
	TypedArray<ContourEdgeStyle> edges;
	edges.push_back(edge);
	style->set_edges(edges);

	SIGNAL_WATCH(style.ptr(), "changed");
	edge->set_offset(0.5f);
	SIGNAL_CHECK("changed", emitted(1));
	SIGNAL_UNWATCH(style.ptr(), "changed");
}

TEST_CASE("[Contour][Style] A style keeps a fill texture and says so") {
	Ref<ContourStyle> style;
	style.instantiate();
	SIGNAL_WATCH(style.ptr(), "changed");

	CHECK(style->get_fill_texture().is_null());
	const Ref<ImageTexture> fill = make_texture();
	style->set_fill_texture(fill);
	CHECK(style->get_fill_texture() == fill);
	SIGNAL_CHECK("changed", emitted(1));
	SIGNAL_UNWATCH(style.ptr(), "changed");
}

} // namespace TestContourStyle
