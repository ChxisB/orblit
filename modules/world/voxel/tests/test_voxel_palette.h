/**************************************************************************/
/*  test_voxel_palette.h                                                  */

#pragma once

#include "test_voxel_flat.h"

namespace TestVoxelPalette {

using TestVoxel::S;
using TestVoxelFlat::BallField;

const Color GRASS(0.2f, 0.7f, 0.2f);
const Color ROCK(0.5f, 0.5f, 0.5f);
const Color SNOW(1.0f, 1.0f, 1.0f);
const Color CLIFF(0.4f, 0.2f, 0.1f);

// Grass up to half of the range, rock to nine tenths, then snow, in hard bands.
static Ref<Gradient> make_bands() {
	Ref<Gradient> gradient;
	gradient.instantiate();
	gradient->set_interpolation_mode(Gradient::GRADIENT_INTERPOLATE_CONSTANT);
	gradient->set_offsets(Vector<float>{ 0.0f, 0.5f, 0.9f });
	gradient->set_colors(Vector<Color>{ GRASS, ROCK, SNOW });
	return gradient;
}

static VoxelPalette::Options bands_options(float in_min, float in_max) {
	VoxelPalette::Options options;
	options.gradient = make_bands();
	options.min_height = in_min;
	options.max_height = in_max;
	options.cliff_color = CLIFF;
	options.cliff_slope = 45.0f;
	return options;
}

static bool same_color(const Color &in_a_arg, const Color &in_b_arg) {
	return in_a_arg.is_equal_approx(in_b_arg);
}

TEST_CASE("[Voxel] A constant gradient gives hard bands over the height range") {
	const VoxelPalette palette(bands_options(0.0f, 100.0f));
	const Vector3 up(0, 1, 0);
	CHECK(same_color(palette.get_color(1.0f, up), GRASS));
	CHECK(same_color(palette.get_color(49.0f, up), GRASS));
	CHECK(same_color(palette.get_color(51.0f, up), ROCK));
	CHECK(same_color(palette.get_color(89.0f, up), ROCK));
	CHECK(same_color(palette.get_color(91.0f, up), SNOW));
}

TEST_CASE("[Voxel] A height outside the range takes the color at the nearer end") {
	const VoxelPalette palette(bands_options(10.0f, 20.0f));
	const Vector3 up(0, 1, 0);
	CHECK(same_color(palette.get_color(-500.0f, up), GRASS));
	CHECK(same_color(palette.get_color(9.0f, up), GRASS));
	CHECK(same_color(palette.get_color(21.0f, up), SNOW));
	CHECK(same_color(palette.get_color(5000.0f, up), SNOW));
}

TEST_CASE("[Voxel] A face past the slope limit takes the cliff color at any height") {
	const VoxelPalette palette(bands_options(0.0f, 100.0f));
	const Vector3 steep = Vector3(1, 0.5f, 0).normalized();
	const Vector3 gentle = Vector3(1, 3.0f, 0).normalized();
	CHECK(same_color(palette.get_color(10.0f, steep), CLIFF));
	CHECK(same_color(palette.get_color(95.0f, steep), CLIFF));
	CHECK(same_color(palette.get_color(10.0f, gentle), GRASS));
	CHECK(same_color(palette.get_color(10.0f, Vector3(0, -1, 0)), CLIFF));
}

TEST_CASE("[Voxel] A palette with no gradient gives white ground and keeps its cliffs") {
	VoxelPalette::Options options = bands_options(0.0f, 100.0f);
	options.gradient = Ref<Gradient>();
	const VoxelPalette palette(options);
	CHECK(same_color(palette.get_color(30.0f, Vector3(0, 1, 0)), Color(1, 1, 1)));
	CHECK(same_color(palette.get_color(30.0f, Vector3(1, 0, 0)), CLIFF));
}

TEST_CASE("[Voxel] A palette makes its settings valid") {
	VoxelPalette::Options options = bands_options(50.0f, 50.0f);
	const Vector3 up(0, 1, 0);
	// An empty range has a span, so no height divides by zero.
	CHECK(same_color(VoxelPalette(options).get_color(49.0f, up), GRASS));
	CHECK(same_color(VoxelPalette(options).get_color(60.0f, up), SNOW));
	options = bands_options(Math::NaN, Math::INF);
	const Color unbounded = VoxelPalette(options).get_color(-1.0f, up);
	CHECK(Math::is_finite(unbounded.r + unbounded.g + unbounded.b + unbounded.a));
	options = bands_options(80.0f, 20.0f);
	CHECK(same_color(VoxelPalette(options).get_color(100.0f, up), SNOW));
	// A slope past a right angle is a right angle, and a slope that is not a number is the default.
	options = bands_options(0.0f, 100.0f);
	options.cliff_slope = 400.0f;
	CHECK(same_color(VoxelPalette(options).get_color(10.0f, Vector3(1, 0.1f, 0).normalized()), GRASS));
	CHECK(same_color(VoxelPalette(options).get_color(10.0f, Vector3(0, -1, 0)), CLIFF));
	options.cliff_slope = Math::NaN;
	CHECK(same_color(VoxelPalette(options).get_color(10.0f, Vector3(1, 0.5f, 0).normalized()), CLIFF));
	CHECK(same_color(VoxelPalette(options).get_color(10.0f, Vector3(1, 3.0f, 0).normalized()), GRASS));
}

TEST_CASE("[Voxel] A smooth mesh has no colors even when it is given a palette") {
	BallField ball;
	const VoxelPalette palette(bands_options(0.0f, 16.0f));
	VoxelMeshStyle style;
	style.palette = &palette;
	const VoxelMesher::Output &mesh = ball.mesh(Vector3i(0, 0, 0), 1.0f, 0.0f, style);
	CHECK_GT(mesh.vertices.size(), 0u);
	CHECK_EQ(mesh.colors.size(), 0u);
}

TEST_CASE("[Voxel] A flat mesh without a palette has no colors") {
	BallField ball;
	const VoxelMesher::Output &mesh = ball.mesh(Vector3i(0, 0, 0), 1.0f, 0.0f, TestVoxelFlat::flat_style());
	CHECK_GT(mesh.vertices.size(), 0u);
	CHECK_EQ(mesh.colors.size(), 0u);
}

TEST_CASE("[Voxel] Each face of a flat ball takes the color of its height or its slope") {
	// The ball sits in the chunk above the first, so every height is shifted by one chunk.
	BallField ball(Vector3(16, 24, 8));
	const Vector3i chunk(0, 1, 0);
	const float voxel = 2.0f;
	const float origin_height = float(S) * voxel;
	// The bands split 13 voxels up the chunk, inside the cap of the ball that is not a cliff.
	const float split = origin_height + 13.0f * voxel;
	const VoxelPalette palette(bands_options(origin_height, origin_height + 2.0f * 13.0f * voxel));
	VoxelMeshStyle style = TestVoxelFlat::jitter_style(0.0f, chunk);
	style.flat = true;
	style.palette = &palette;
	const VoxelMesher::Output &mesh = ball.mesh(chunk, voxel, 0.0f, style);
	REQUIRE_EQ(mesh.colors.size(), mesh.vertices.size());
	REQUIRE_GT(mesh.indices.size(), 0u);
	int cliffs = 0;
	int low = 0;
	int high = 0;
	for (uint32_t i = 0; i < mesh.indices.size(); i += 3) {
		const Color color = mesh.colors[i];
		const bool one_color = same_color(color, mesh.colors[i + 1]) && same_color(color, mesh.colors[i + 2]);
		CHECK_MESSAGE(one_color, "a face has one color");
		const float height = origin_height + (mesh.vertices[i].y + mesh.vertices[i + 1].y + mesh.vertices[i + 2].y) / 3.0f;
		if (mesh.normals[i].y < Math::cos(Math::deg_to_rad(45.0f)) - 1e-4f) {
			CHECK(same_color(color, CLIFF));
			cliffs++;
		} else if (mesh.normals[i].y > Math::cos(Math::deg_to_rad(45.0f)) + 1e-4f) {
			CHECK(same_color(color, height < split ? GRASS : ROCK));
			low += height < split ? 1 : 0;
			high += height < split ? 0 : 1;
		}
	}
	CHECK_GT(cliffs, 0);
	CHECK_GT(low, 0);
	CHECK_GT(high, 0);
}

TEST_CASE("[Voxel] A skirt takes the color of level ground and never the cliff color") {
	BallField ball;
	const VoxelPalette palette(bands_options(0.0f, 16.0f));
	VoxelMeshStyle style = TestVoxelFlat::flat_style();
	style.palette = &palette;
	const VoxelMesher::Output &mesh = ball.mesh(Vector3i(0, 0, 0), 1.0f, 2.0f, style);
	REQUIRE_GT(mesh.indices.size(), mesh.surface_index_count);
	REQUIRE_EQ(mesh.colors.size(), mesh.vertices.size());
	for (uint32_t i = mesh.surface_index_count; i < mesh.indices.size(); i++) {
		CHECK_FALSE(same_color(mesh.colors[i], CLIFF));
	}
}

} // namespace TestVoxelPalette
