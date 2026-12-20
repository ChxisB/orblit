/**************************************************************************/
/*  test_contour_mesh.h                                                   */

#pragma once

#include "../contour_mesh.h"
#include "../contour_points.h"

#include "core/math/math_funcs.h"
#include "scene/resources/image_texture.h"
#include "tests/test_macros.h"

namespace TestContourMesh {

static Ref<ImageTexture> make_texture(int in_width_arg = 16) {
	return ImageTexture::create_from_image(Image::create_empty(in_width_arg, 8, false, Image::FORMAT_RGBA8));
}

static Ref<ContourEdgeStyle> make_edge(float in_from, float in_to, const Ref<Texture2D> &in_body) {
	Ref<ContourEdgeStyle> edge;
	edge.instantiate();
	edge->set_from_degrees(in_from);
	edge->set_to_degrees(in_to);
	TypedArray<Texture2D> bodies;
	bodies.push_back(in_body);
	edge->set_body_textures(bodies);
	return edge;
}

static Ref<ContourStyle> make_style(const Vector<Ref<ContourEdgeStyle>> &in_edges) {
	Ref<ContourStyle> style;
	style.instantiate();
	TypedArray<ContourEdgeStyle> edges;
	for (const Ref<ContourEdgeStyle> &edge : in_edges) {
		edges.push_back(edge);
	}
	style->set_edges(edges);
	return style;
}

// Floor, right wall, ceiling and left wall share one body texture.
static Ref<ContourStyle> make_walls(const Ref<Texture2D> &in_body) {
	Vector<Ref<ContourEdgeStyle>> edges;
	edges.push_back(make_edge(-45.0f, 45.0f, in_body));
	edges.push_back(make_edge(45.0f, 135.0f, in_body));
	edges.push_back(make_edge(135.0f, -135.0f, in_body));
	edges.push_back(make_edge(-135.0f, -45.0f, in_body));
	return make_style(edges);
}

static Ref<ContourStyle> make_floor(const Ref<ContourEdgeStyle> &in_edge) {
	Vector<Ref<ContourEdgeStyle>> edges;
	edges.push_back(in_edge);
	return make_style(edges);
}

static ContourMesh::Outline make_outline(std::initializer_list<Vector2> in_vertices, bool in_closed = false) {
	ContourMesh::Outline outline;
	for (const Vector2 &vertex : in_vertices) {
		outline.vertices.push_back(vertex);
		outline.widths.push_back(1.0f);
		outline.texture_indices.push_back(0);
		outline.flips.push_back(0);
	}
	outline.closed = in_closed;
	return outline;
}

static int count_vertex(const ContourMesh::Surface &in_surface, const Vector2 &in_vertex) {
	int count = 0;
	for (const Vector2 &vertex : in_surface.vertices) {
		count += vertex.is_equal_approx(in_vertex) ? 1 : 0;
	}
	return count;
}

static float get_max_x(const ContourMesh::Surface &in_surface) {
	float result = -Math::INF;
	for (const Vector2 &vertex : in_surface.vertices) {
		result = MAX(result, vertex.x);
	}
	return result;
}

static float get_min_x(const ContourMesh::Surface &in_surface) {
	float result = Math::INF;
	for (const Vector2 &vertex : in_surface.vertices) {
		result = MIN(result, vertex.x);
	}
	return result;
}

TEST_CASE("[Contour][Mesh] A floor is a strip as thick as its texture is tall") {
	const Ref<ContourStyle> style = make_floor(make_edge(-45.0f, 45.0f, make_texture()));
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(make_outline({ Vector2(0, 0), Vector2(32, 0) }), **style);

	REQUIRE(surfaces.size() == 1);
	const ContourMesh::Surface &surface = surfaces[0];
	REQUIRE(surface.vertices.size() == 4);
	CHECK(surface.vertices[0].is_equal_approx(Vector2(0, -4)));
	CHECK(surface.vertices[1].is_equal_approx(Vector2(0, 4)));
	CHECK(surface.vertices[2].is_equal_approx(Vector2(32, -4)));
	CHECK(surface.vertices[3].is_equal_approx(Vector2(32, 4)));
	// 32 units of a 16 unit texture is two tiles. The top of the texture is outside.
	CHECK(surface.uvs[0].is_equal_approx(Vector2(0, 0)));
	CHECK(surface.uvs[1].is_equal_approx(Vector2(0, 1)));
	CHECK(surface.uvs[2].is_equal_approx(Vector2(2, 0)));
	CHECK(surface.uvs[3].is_equal_approx(Vector2(2, 1)));
	CHECK(surface.indices.size() == 6);
	CHECK(surface.z_offset == 0.0f);
}

TEST_CASE("[Contour][Mesh] Nothing is drawn without a style, a texture or an edge that matches") {
	Ref<ContourStyle> empty;
	empty.instantiate();
	const ContourMesh::Outline floor = make_outline({ Vector2(0, 0), Vector2(32, 0) });
	CHECK(ContourMesh::build(floor, **empty).is_empty());

	Ref<ContourEdgeStyle> bare;
	bare.instantiate();
	CHECK(ContourMesh::build(floor, **make_floor(bare)).is_empty());

	// A ceiling does not match a floor style.
	const Ref<ContourStyle> style = make_floor(make_edge(-45.0f, 45.0f, make_texture()));
	CHECK(ContourMesh::build(make_outline({ Vector2(32, 0), Vector2(0, 0) }), **style).is_empty());
	CHECK(ContourMesh::build(ContourMesh::Outline(), **style).is_empty());
}

TEST_CASE("[Contour][Mesh] An outline with attributes of the wrong size draws nothing") {
	const Ref<ContourStyle> style = make_floor(make_edge(-45.0f, 45.0f, make_texture()));
	ContourMesh::Outline outline = make_outline({ Vector2(0, 0), Vector2(32, 0) });
	outline.widths.push_back(1.0f);

	MUTE_ERROR_PRINTING;
	CHECK(ContourMesh::build(outline, **style).is_empty());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Contour][Mesh] Caps take their length off the body and make their own surfaces") {
	const Ref<ContourEdgeStyle> edge = make_edge(-45.0f, 45.0f, make_texture());
	const Ref<ImageTexture> start = make_texture(4);
	const Ref<ImageTexture> end = make_texture(6);
	edge->set_cap_start(start);
	edge->set_cap_end(end);
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(make_outline({ Vector2(0, 0), Vector2(32, 0) }), **make_floor(edge));

	REQUIRE(surfaces.size() == 3);
	CHECK(get_min_x(surfaces[0]) == doctest::Approx(4.0f));
	CHECK(get_max_x(surfaces[0]) == doctest::Approx(26.0f));
	CHECK(surfaces[1].texture == Ref<Texture2D>(start));
	CHECK(get_min_x(surfaces[1]) == doctest::Approx(0.0f));
	CHECK(get_max_x(surfaces[1]) == doctest::Approx(4.0f));
	CHECK(surfaces[1].uvs[0].x == doctest::Approx(0.0f));
	CHECK(surfaces[1].uvs[2].x == doctest::Approx(1.0f));
	CHECK(surfaces[2].texture == Ref<Texture2D>(end));
	CHECK(get_min_x(surfaces[2]) == doctest::Approx(26.0f));
	CHECK(get_max_x(surfaces[2]) == doctest::Approx(32.0f));
}

TEST_CASE("[Contour][Mesh] A run too short for its caps scales them down") {
	const Ref<ContourEdgeStyle> edge = make_edge(-45.0f, 45.0f, make_texture());
	edge->set_cap_start(make_texture(4));
	edge->set_cap_end(make_texture(6));
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(make_outline({ Vector2(0, 0), Vector2(6, 0) }), **make_floor(edge));

	// The caps are 10 long and the run is 6, so each takes 0.6 of its length.
	REQUIRE(surfaces.size() == 2);
	CHECK(get_max_x(surfaces[0]) == doctest::Approx(2.4f));
	CHECK(get_min_x(surfaces[1]) == doctest::Approx(2.4f));
}

TEST_CASE("[Contour][Mesh] A bend inside one run shares its cross-section") {
	const Ref<ContourStyle> style = make_floor(make_edge(-45.0f, 45.0f, make_texture()));
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(make_outline({ Vector2(0, 0), Vector2(16, 0), Vector2(32, 8) }), **style);

	REQUIRE(surfaces.size() == 1);
	const ContourMesh::Surface &surface = surfaces[0];
	// Three cross-sections, two vertices each, joined by four triangles.
	REQUIRE(surface.vertices.size() == 6);
	CHECK(surface.indices.size() == 12);
	const Vector2 top = surface.vertices[2];
	const Vector2 bottom = surface.vertices[3];
	CHECK(((top + bottom) * 0.5f).is_equal_approx(Vector2(16, 0)));
	CHECK(top.distance_to(bottom) == doctest::Approx(8.0f));
	// The cross-section is square to the average of the two normals.
	CHECK((top - bottom).dot(Vector2(0.894f, 0.447f) + Vector2(1, 0)) == doctest::Approx(0.0f).epsilon(0.05));
}

TEST_CASE("[Contour][Mesh] A square meets at its outer corners with no gap") {
	const ContourMesh::Outline square = make_outline({ Vector2(0, 0), Vector2(32, 0), Vector2(32, 32), Vector2(0, 32), Vector2(0, 0) }, true);
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(square, **make_walls(make_texture()));

	// One texture and one draw order give one surface. Each of four runs is a
	// body of four vertices and a corner of four.
	REQUIRE(surfaces.size() == 1);
	CHECK(surfaces[0].vertices.size() == 32);
	CHECK(surfaces[0].indices.size() == 48);
	// The floor ends on the cross-section the corner starts on.
	CHECK(count_vertex(surfaces[0], Vector2(32, -4)) == 2);
	CHECK(count_vertex(surfaces[0], Vector2(32, 4)) == 1);
	// The right wall starts on the cross-section the corner ends on.
	CHECK(count_vertex(surfaces[0], Vector2(36, 0)) == 2);
	CHECK(count_vertex(surfaces[0], Vector2(28, 0)) == 1);
}

static float get_area(const ContourMesh::Surface &in_surface) {
	float area = 0.0f;
	for (int i = 0; i + 2 < in_surface.indices.size(); i += 3) {
		const Vector2 a = in_surface.vertices[in_surface.indices[i]];
		const Vector2 b = in_surface.vertices[in_surface.indices[i + 1]];
		const Vector2 c = in_surface.vertices[in_surface.indices[i + 2]];
		area += Math::abs((b - a).cross(c - a)) * 0.5f;
	}
	return area;
}

static Vector2 get_uv(const ContourMesh::Surface &in_surface, const Vector2 &in_vertex) {
	for (int i = 0; i < in_surface.vertices.size(); i++) {
		if (in_surface.vertices[i].is_equal_approx(in_vertex)) {
			return in_surface.uvs[i];
		}
	}
	return Vector2(-1, -1);
}

TEST_CASE("[Contour][Mesh] An outer corner fills the square outside the bend") {
	const Ref<ImageTexture> corner = make_texture(8);
	Vector<Ref<ContourEdgeStyle>> edges;
	edges.push_back(make_edge(-45.0f, 45.0f, make_texture()));
	edges.push_back(make_edge(45.0f, 135.0f, make_texture()));
	edges.push_back(make_edge(135.0f, -135.0f, make_texture()));
	edges.push_back(make_edge(-135.0f, -45.0f, make_texture()));
	for (const Ref<ContourEdgeStyle> &edge : edges) {
		edge->set_outer_corner(corner);
	}
	const ContourMesh::Outline square = make_outline({ Vector2(0, 0), Vector2(32, 0), Vector2(32, 32), Vector2(0, 32), Vector2(0, 0) }, true);
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(square, **make_style(edges));

	const ContourMesh::Surface *found = nullptr;
	for (const ContourMesh::Surface &surface : surfaces) {
		found = surface.texture == Ref<Texture2D>(corner) ? &surface : found;
	}
	REQUIRE(found != nullptr);
	// Four squares of 4 by 4, none of them overlapping a body.
	CHECK(found->vertices.size() == 16);
	CHECK(get_area(*found) == doctest::Approx(64.0f));
	// The first corner has its outer point at the top right of the tile.
	CHECK(get_uv(*found, Vector2(32, -4)).is_equal_approx(Vector2(0, 0)));
	CHECK(get_uv(*found, Vector2(36, -4)).is_equal_approx(Vector2(1, 0)));
	CHECK(get_uv(*found, Vector2(36, 0)).is_equal_approx(Vector2(1, 1)));
	CHECK(get_uv(*found, Vector2(32, 0)).is_equal_approx(Vector2(0, 1)));
}

TEST_CASE("[Contour][Mesh] A sharp bend keeps the outer corner near the bend") {
	const Ref<ContourEdgeStyle> floor = make_edge(-45.0f, 45.0f, make_texture());
	const Ref<ImageTexture> corner = make_texture(8);
	floor->set_outer_corner(corner);
	Vector<Ref<ContourEdgeStyle>> edges;
	edges.push_back(floor);
	edges.push_back(make_edge(135.0f, -135.0f, make_texture()));
	const ContourMesh::Outline outline = make_outline({ Vector2(0, 0), Vector2(32, 0), Vector2(0, 2) });
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(outline, **make_style(edges));

	const ContourMesh::Surface *found = nullptr;
	for (const ContourMesh::Surface &surface : surfaces) {
		found = surface.texture == Ref<Texture2D>(corner) ? &surface : found;
	}
	REQUIRE(found != nullptr);
	// A strip is 8 thick, so its height is 4. The corner reaches 2 heights.
	for (const Vector2 &vertex : found->vertices) {
		CHECK(vertex.distance_to(Vector2(32, 0)) <= 8.0f + 0.01f);
	}
}

TEST_CASE("[Contour][Mesh] The corner texture is used for a corner when there is one") {
	const Ref<ContourEdgeStyle> floor = make_edge(-45.0f, 45.0f, make_texture());
	const Ref<ImageTexture> corner = make_texture(8);
	floor->set_outer_corner(corner);
	Vector<Ref<ContourEdgeStyle>> edges;
	edges.push_back(floor);
	edges.push_back(make_edge(45.0f, 135.0f, make_texture()));
	const ContourMesh::Outline outline = make_outline({ Vector2(0, 0), Vector2(32, 0), Vector2(32, 32) });
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(outline, **make_style(edges));

	bool found = false;
	for (const ContourMesh::Surface &surface : surfaces) {
		found = found || surface.texture == Ref<Texture2D>(corner);
	}
	CHECK(found);
}

TEST_CASE("[Contour][Mesh] An L shape meets in one point at its inner corner") {
	const ContourMesh::Outline shape = make_outline({ Vector2(0, 0), Vector2(64, 0), Vector2(64, 32), Vector2(32, 32), Vector2(32, 64), Vector2(0, 64), Vector2(0, 0) }, true);
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(shape, **make_walls(make_texture()));

	REQUIRE(surfaces.size() == 1);
	// Both bodies stop 4 short of the bend, where their outer edges cross.
	CHECK(count_vertex(surfaces[0], Vector2(36, 36)) == 4);
	CHECK(count_vertex(surfaces[0], Vector2(36, 28)) == 2);
	CHECK(count_vertex(surfaces[0], Vector2(28, 36)) == 2);
}

TEST_CASE("[Contour][Mesh] Strips of unequal height still meet at the top of an inner corner") {
	const Ref<ImageTexture> short_body = make_texture();
	const Ref<ImageTexture> tall_body = ImageTexture::create_from_image(Image::create_empty(16, 16, false, Image::FORMAT_RGBA8));
	Vector<Ref<ContourEdgeStyle>> edges;
	edges.push_back(make_edge(-45.0f, 45.0f, short_body));
	edges.push_back(make_edge(45.0f, 135.0f, tall_body));
	edges.push_back(make_edge(135.0f, -135.0f, short_body));
	edges.push_back(make_edge(-135.0f, -45.0f, tall_body));
	const ContourMesh::Outline shape = make_outline({ Vector2(0, 0), Vector2(64, 0), Vector2(64, 32), Vector2(32, 32), Vector2(32, 64), Vector2(0, 64), Vector2(0, 0) }, true);
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(shape, **make_style(edges));

	// The short strip is 4 above the bend and the tall one is 8 beside it. Each
	// body stops where the other one's outer edge crosses it.
	int at_crossing = 0;
	for (const ContourMesh::Surface &surface : surfaces) {
		at_crossing += count_vertex(surface, Vector2(40, 36));
	}
	CHECK(at_crossing == 4);
}

TEST_CASE("[Contour][Mesh] The width of a point scales the thickness and the tile") {
	const Ref<ContourStyle> style = make_floor(make_edge(-45.0f, 45.0f, make_texture()));
	ContourMesh::Outline outline = make_outline({ Vector2(0, 0), Vector2(32, 0) });
	outline.widths.write[0] = 2.0f;
	outline.widths.write[1] = 2.0f;
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(outline, **style);

	REQUIRE(surfaces.size() == 1);
	CHECK(surfaces[0].vertices[0].is_equal_approx(Vector2(0, -8)));
	CHECK(surfaces[0].vertices[1].is_equal_approx(Vector2(0, 8)));
	CHECK(surfaces[0].uvs[2].x == doctest::Approx(1.0f));
}

TEST_CASE("[Contour][Mesh] A strip of no width draws nothing") {
	const Ref<ContourStyle> style = make_floor(make_edge(-45.0f, 45.0f, make_texture()));
	ContourMesh::Outline outline = make_outline({ Vector2(0, 0), Vector2(32, 0) });
	outline.widths.write[0] = 0.0f;
	outline.widths.write[1] = 0.0f;

	CHECK(ContourMesh::build(outline, **style).is_empty());
}

TEST_CASE("[Contour][Mesh] A flip turns the texture over") {
	const Ref<ContourStyle> style = make_floor(make_edge(-45.0f, 45.0f, make_texture()));
	ContourMesh::Outline outline = make_outline({ Vector2(0, 0), Vector2(32, 0) });
	outline.flips.write[0] = 1;
	outline.flips.write[1] = 1;
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(outline, **style);

	REQUIRE(surfaces.size() == 1);
	CHECK(surfaces[0].uvs[0].y == 1.0f);
	CHECK(surfaces[0].uvs[1].y == 0.0f);
}

TEST_CASE("[Contour][Mesh] The offset moves the strip along the outward normal") {
	const Ref<ContourEdgeStyle> edge = make_edge(-45.0f, 45.0f, make_texture());
	edge->set_offset(0.5f);
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(make_outline({ Vector2(0, 0), Vector2(32, 0) }), **make_floor(edge));

	REQUIRE(surfaces.size() == 1);
	CHECK(surfaces[0].vertices[0].is_equal_approx(Vector2(0, -8)));
	CHECK(surfaces[0].vertices[1].is_equal_approx(Vector2(0, 0)));
}

TEST_CASE("[Contour][Mesh] The texture index picks a body texture and splits the strip") {
	const Ref<ImageTexture> first = make_texture();
	const Ref<ImageTexture> second = make_texture();
	const Ref<ContourEdgeStyle> edge = make_edge(-45.0f, 45.0f, first);
	TypedArray<Texture2D> bodies;
	bodies.push_back(first);
	bodies.push_back(second);
	edge->set_body_textures(bodies);
	ContourMesh::Outline outline = make_outline({ Vector2(0, 0), Vector2(32, 0), Vector2(64, 0) });
	outline.texture_indices.write[1] = 1;
	outline.texture_indices.write[2] = 1;
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(outline, **make_floor(edge));

	REQUIRE(surfaces.size() == 2);
	CHECK(surfaces[0].texture == Ref<Texture2D>(first));
	CHECK(get_max_x(surfaces[0]) == doctest::Approx(32.0f));
	CHECK(surfaces[1].texture == Ref<Texture2D>(second));
	CHECK(get_min_x(surfaces[1]) == doctest::Approx(32.0f));
	// Each piece fits its own whole tiles.
	CHECK(surfaces[1].uvs[0].x == doctest::Approx(0.0f));
	CHECK(surfaces[1].uvs[2].x == doctest::Approx(2.0f));
}

TEST_CASE("[Contour][Mesh] A texture index past the end wraps round the textures") {
	const Ref<ImageTexture> first = make_texture();
	const Ref<ImageTexture> second = make_texture();
	const Ref<ContourEdgeStyle> edge = make_edge(-45.0f, 45.0f, first);
	TypedArray<Texture2D> bodies;
	bodies.push_back(first);
	bodies.push_back(second);
	edge->set_body_textures(bodies);
	ContourMesh::Outline outline = make_outline({ Vector2(0, 0), Vector2(32, 0) });
	outline.texture_indices.write[0] = 3;
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(outline, **make_floor(edge));

	REQUIRE(surfaces.size() == 1);
	CHECK(surfaces[0].texture == Ref<Texture2D>(second));
}

TEST_CASE("[Contour][Mesh] A loop closes on whole tiles") {
	const Ref<ContourEdgeStyle> edge = make_edge(-180.0f, 180.0f, make_texture());
	ContourMesh::Outline outline;
	for (int i = 0; i < 72; i++) {
		const float angle = Math::deg_to_rad(i * 5.0f);
		outline.vertices.push_back(Vector2(Math::sin(angle), -Math::cos(angle)) * 100.0f);
	}
	outline.vertices.push_back(outline.vertices[0]);
	outline.closed = true;
	outline.widths.resize(73);
	outline.widths.fill(1.0f);
	outline.texture_indices.resize(73);
	outline.texture_indices.fill(0);
	outline.flips.resize(73);
	outline.flips.fill(0);
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(outline, **make_floor(edge));

	REQUIRE(surfaces.size() == 1);
	const ContourMesh::Surface &surface = surfaces[0];
	// 72 pieces of wall have 73 cross-sections. The last is the first again.
	REQUIRE(surface.vertices.size() == 146);
	CHECK(surface.vertices[0].is_equal_approx(surface.vertices[144]));
	CHECK(surface.vertices[1].is_equal_approx(surface.vertices[145]));
	const float tiles = surface.uvs[144].x;
	CHECK(tiles == doctest::Approx(Math::round(tiles)));
	CHECK(tiles >= 1.0f);
	CHECK(surface.uvs[0].x == 0.0f);
}

TEST_CASE("[Contour][Mesh] The draw order splits surfaces that share a texture") {
	const Ref<ImageTexture> texture = make_texture();
	const Ref<ContourEdgeStyle> floor = make_edge(-45.0f, 45.0f, texture);
	floor->set_z_offset(3.0f);
	Vector<Ref<ContourEdgeStyle>> edges;
	edges.push_back(floor);
	edges.push_back(make_edge(45.0f, 135.0f, texture));
	const ContourMesh::Outline outline = make_outline({ Vector2(0, 0), Vector2(32, 0), Vector2(32, 32) });
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(outline, **make_style(edges));

	REQUIRE(surfaces.size() == 2);
	CHECK(surfaces[0].z_offset == 0.0f);
	CHECK(surfaces[1].z_offset == 3.0f);
	CHECK(surfaces[0].texture == surfaces[1].texture);
}

static ContourMesh::Outline make_square() {
	return make_outline({ Vector2(0, 0), Vector2(32, 0), Vector2(32, 32), Vector2(0, 32) }, true);
}

TEST_CASE("[Contour][Mesh] A closed outline fills with its texture, mapped by position") {
	const Ref<ImageTexture> fill = make_texture();
	Ref<ContourStyle> style;
	style.instantiate();
	style->set_fill_texture(fill);
	const Vector<ContourMesh::Surface> surfaces = ContourMesh::build(make_square(), **style);

	REQUIRE(surfaces.size() == 1);
	const ContourMesh::Surface &surface = surfaces[0];
	CHECK(surface.texture == fill);
	CHECK(surface.z_offset == 0.0f);
	REQUIRE(surface.vertices.size() == 4);
	CHECK(surface.indices.size() == 6);
	for (int i = 0; i < 4; i++) {
		// The texture is 16 by 8, so a position of 32 is two tiles across and four down.
		CHECK(surface.uvs[i].is_equal_approx(surface.vertices[i] / Vector2(16, 8)));
	}
}

TEST_CASE("[Contour][Mesh] A fill needs a closed outline of three vertices") {
	Ref<ContourStyle> style;
	style.instantiate();
	style->set_fill_texture(make_texture());

	CHECK(ContourMesh::build(make_outline({ Vector2(0, 0), Vector2(32, 0), Vector2(32, 32) }), **style).is_empty());
	CHECK(ContourMesh::build(make_outline({ Vector2(0, 0), Vector2(32, 0) }, true), **style).is_empty());
	CHECK(ContourMesh::build(make_outline({ Vector2(0, 0), Vector2(32, 0), Vector2(32, 32) }, true), **style).size() == 1);
}

TEST_CASE("[Contour][Mesh] Surfaces come out in draw order with the fill under an edge of equal depth") {
	const Ref<ImageTexture> fill = make_texture();
	const Ref<ImageTexture> body = make_texture();
	const Ref<ContourStyle> style = make_walls(body);
	style->set_fill_texture(fill);

	Vector<ContourMesh::Surface> surfaces = ContourMesh::build(make_square(), **style);
	REQUIRE(surfaces.size() == 2);
	CHECK(surfaces[0].texture == fill);
	CHECK(surfaces[1].texture == body);

	const Ref<ContourEdgeStyle> under = style->get_active_edges()[0];
	under->set_z_offset(-1.0f);
	surfaces = ContourMesh::build(make_square(), **style);
	REQUIRE(surfaces.size() == 3);
	CHECK(surfaces[0].z_offset == -1.0f);
	CHECK(surfaces[1].texture == fill);
	CHECK(surfaces[2].z_offset == 0.0f);
}

static Ref<ContourPoints> make_points(std::initializer_list<Vector2> in_positions, bool in_closed = false) {
	Ref<ContourPoints> points;
	points.instantiate();
	for (const Vector2 &position : in_positions) {
		points->add_point(position);
	}
	if (in_closed) {
		points->set_closed(true);
	}
	return points;
}

TEST_CASE("[Contour][Mesh] Straight points make an outline of those points") {
	const ContourMesh::Outline open = ContourMesh::make_outline(**make_points({ Vector2(0, 0), Vector2(32, 0), Vector2(32, 32) }));
	CHECK_FALSE(open.closed);
	REQUIRE(open.vertices.size() == 3);
	CHECK(open.vertices[2] == Vector2(32, 32));
	CHECK(open.widths.size() == 3);
	CHECK(open.texture_indices.size() == 3);
	CHECK(open.flips.size() == 3);

	const ContourMesh::Outline closed = ContourMesh::make_outline(**make_points({ Vector2(0, 0), Vector2(32, 0), Vector2(32, 32) }, true));
	CHECK(closed.closed);
	REQUIRE(closed.vertices.size() == 4);
	CHECK(closed.vertices[3] == closed.vertices[0]);
	CHECK(closed.widths.size() == 4);
}

TEST_CASE("[Contour][Mesh] Fewer than two points make an empty outline") {
	CHECK(ContourMesh::make_outline(**make_points({})).vertices.is_empty());
	CHECK(ContourMesh::make_outline(**make_points({ Vector2(1, 1) })).vertices.is_empty());
}

TEST_CASE("[Contour][Mesh] The outline has the vertices of the curve") {
	const Ref<ContourPoints> points = make_points({ Vector2(0, 0), Vector2(40, 0), Vector2(40, 40) }, true);
	points->set_out_handle(0, Vector2(10, -20));
	points->set_in_handle(1, Vector2(-10, -20));
	const PackedVector2Array curve = points->get_outline();
	const ContourMesh::Outline outline = ContourMesh::make_outline(**points);

	REQUIRE(outline.vertices.size() == curve.size());
	REQUIRE(curve.size() > 4);
	for (int i = 0; i < curve.size(); i++) {
		CHECK(outline.vertices[i].is_equal_approx(curve[i]));
	}
}

TEST_CASE("[Contour][Mesh] A segment blends its width, and keeps the index and flip of its start") {
	const Ref<ContourPoints> points = make_points({ Vector2(0, 0), Vector2(40, 0), Vector2(80, 0) });
	points->set_out_handle(0, Vector2(10, 20));
	points->set_in_handle(1, Vector2(-10, 20));
	points->set_width(1, 3.0f);
	points->set_texture_index(0, 2);
	points->set_flip(0, true);
	points->set_texture_index(1, 5);
	const ContourMesh::Outline outline = ContourMesh::make_outline(**points);

	const int count = outline.vertices.size();
	REQUIRE(count > 3);
	// The curved segment has count - 2 vertices, then the middle point, then the end point.
	const int middle = count - 2;
	CHECK(outline.widths[0] == 1.0f);
	CHECK(outline.widths[middle] == 3.0f);
	for (int i = 1; i < middle; i++) {
		CHECK(outline.widths[i] > outline.widths[i - 1]);
		CHECK(outline.widths[i] < 3.0f);
	}
	for (int i = 0; i < middle; i++) {
		CHECK(outline.texture_indices[i] == 2);
		CHECK(outline.flips[i] == 1);
	}
	CHECK(outline.texture_indices[middle] == 5);
	CHECK(outline.flips[middle] == 0);
}

} // namespace TestContourMesh
