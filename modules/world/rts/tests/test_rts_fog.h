/**************************************************************************/
/*  test_rts_fog.h                                                        */

#pragma once

#include "../rts_fog_grid.h"

#include "tests/test_macros.h"

namespace TestRtsFog {

static int count_visible(const RtsFogGrid &in_grid, int in_team) {
	int total = 0;
	for (int y = 0; y < in_grid.get_height(); y++) {
		for (int x = 0; x < in_grid.get_width(); x++) {
			total += in_grid.is_visible(in_team, x, y) ? 1 : 0;
		}
	}
	return total;
}

TEST_CASE("[RtsFog] A reveal marks a disc of cells") {
	RtsFogGrid grid(20, 20);
	grid.reveal(0, Vector2i(10, 10), 3.0f);
	CHECK(grid.is_visible(0, 10, 10));
	CHECK(grid.is_visible(0, 13, 10));
	CHECK(grid.is_visible(0, 10, 7));
	CHECK(grid.is_visible(0, 12, 12));
	CHECK_FALSE(grid.is_visible(0, 13, 13));
	CHECK_FALSE(grid.is_visible(0, 14, 10));
	CHECK(grid.is_explored(0, 10, 10));
}

TEST_CASE("[RtsFog] A radius of zero marks the cell itself") {
	RtsFogGrid grid(5, 5);
	grid.reveal(0, Vector2i(2, 3), 0.0f);
	CHECK_EQ(count_visible(grid, 0), 1);
	CHECK(grid.is_visible(0, 2, 3));
	grid.clear_visible();
	grid.reveal(0, Vector2i(2, 3), -4.0f);
	CHECK_EQ(count_visible(grid, 0), 1);
	grid.clear_visible();
	grid.reveal(0, Vector2i(2, 3), float(Math::NaN));
	CHECK_EQ(count_visible(grid, 0), 1);
}

TEST_CASE("[RtsFog] A disc at the edge is clipped and one off the map marks nothing") {
	RtsFogGrid grid(10, 10);
	grid.reveal(0, Vector2i(0, 0), 2.0f);
	CHECK(grid.is_visible(0, 0, 0));
	CHECK(grid.is_visible(0, 2, 0));
	CHECK_EQ(count_visible(grid, 0), 6);
	grid.reveal(0, Vector2i(-20, -20), 3.0f);
	grid.reveal(0, Vector2i(90, 90), 3.0f);
	CHECK_EQ(count_visible(grid, 0), 6);
}

TEST_CASE("[RtsFog] A new frame clears what is visible and keeps what was explored") {
	RtsFogGrid grid(10, 10);
	grid.reveal(0, Vector2i(5, 5), 2.0f);
	grid.clear_visible();
	CHECK_EQ(count_visible(grid, 0), 0);
	CHECK(grid.is_explored(0, 5, 5));
	CHECK(grid.is_explored(0, 6, 5));
	CHECK_FALSE(grid.is_explored(0, 9, 9));
}

TEST_CASE("[RtsFog] Teams do not see each other's cells") {
	RtsFogGrid grid(10, 10);
	grid.reveal(0, Vector2i(2, 2), 1.0f);
	grid.reveal(7, Vector2i(8, 8), 1.0f);
	CHECK(grid.is_visible(0, 2, 2));
	CHECK_FALSE(grid.is_visible(1, 2, 2));
	CHECK_FALSE(grid.is_visible(7, 2, 2));
	CHECK(grid.is_visible(7, 8, 8));
	CHECK_FALSE(grid.is_explored(0, 8, 8));
}

TEST_CASE("[RtsFog] A team that does not exist and a cell off the grid see nothing") {
	RtsFogGrid grid(4, 4);
	grid.reveal(-1, Vector2i(1, 1), 1.0f);
	grid.reveal(RtsFogGrid::MAX_TEAMS, Vector2i(1, 1), 1.0f);
	CHECK_EQ(count_visible(grid, 0), 0);
	grid.reveal(0, Vector2i(1, 1), 1.0f);
	CHECK_FALSE(grid.is_visible(0, -1, 1));
	CHECK_FALSE(grid.is_visible(0, 1, 4));
	CHECK_FALSE(grid.is_visible(-1, 1, 1));
}

TEST_CASE("[RtsFog] The image has the grid size and one channel for each state") {
	RtsFogGrid grid(6, 4);
	grid.reveal(0, Vector2i(1, 1), 0.0f);
	grid.clear_visible();
	grid.reveal(0, Vector2i(4, 2), 0.0f);
	const Ref<Image> image = grid.get_image(0);
	REQUIRE(image.is_valid());
	CHECK_EQ(image->get_width(), 6);
	CHECK_EQ(image->get_height(), 4);
	CHECK(image->get_format() == Image::FORMAT_RG8);
	const Color now = image->get_pixel(4, 2);
	CHECK(now.r > 0.99f);
	CHECK(now.g > 0.99f);
	const Color once = image->get_pixel(1, 1);
	CHECK(once.r < 0.01f);
	CHECK(once.g > 0.99f);
	const Color never = image->get_pixel(0, 0);
	CHECK(never.r < 0.01f);
	CHECK(never.g < 0.01f);
}

TEST_CASE("[RtsFog] A side is held between one cell and the limit") {
	CHECK_EQ(RtsFogGrid(0, -5).get_width(), 1);
	CHECK_EQ(RtsFogGrid(0, -5).get_height(), 1);
	CHECK_EQ(RtsFogGrid(100000, 3).get_width(), RtsFogGrid::MAX_SIDE);
}

} // namespace TestRtsFog
