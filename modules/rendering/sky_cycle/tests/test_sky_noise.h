/**************************************************************************/
/*  test_sky_noise.h                                                      */

#pragma once

#include "../sky_noise.h"

#include "tests/test_macros.h"

namespace TestSkyNoise {

constexpr int SIZE = 64;

// The mean absolute difference between two lines of pixels, in the range 0 to 1.
// A column is a line with a fixed x, and a row is a line with a fixed y.
static real_t line_difference(const Ref<Image> &p_image, int p_channel, bool p_columns, int p_first, int p_second) {
	real_t total = 0.0;
	for (int i = 0; i < SIZE; i++) {
		const Color a = p_columns ? p_image->get_pixel(p_first, i) : p_image->get_pixel(i, p_first);
		const Color b = p_columns ? p_image->get_pixel(p_second, i) : p_image->get_pixel(i, p_second);
		total += Math::abs(a[p_channel] - b[p_channel]);
	}
	return total / SIZE;
}

// The mean over every pair of neighboring lines, not counting the seam.
static real_t neighbour_difference(const Ref<Image> &p_image, int p_channel, bool p_columns) {
	real_t total = 0.0;
	for (int i = 0; i < SIZE - 1; i++) {
		total += line_difference(p_image, p_channel, p_columns, i, i + 1);
	}
	return total / (SIZE - 1);
}

TEST_CASE("[Sky][SkyNoise] The noise tiles, so the seam is no harder than any other edge") {
	const Ref<Image> image = SkyNoise::bake(SIZE, 7);
	REQUIRE(image.is_valid());
	CHECK(image->get_width() == SIZE);
	CHECK(image->get_height() == SIZE);
	CHECK(image->get_format() == Image::FORMAT_RG8);
	CHECK(image->has_mipmaps());

	for (int channel = 0; channel < 2; channel++) {
		for (const bool columns : { true, false }) {
			const real_t seam = line_difference(image, channel, columns, SIZE - 1, 0);
			const real_t neighbors = neighbour_difference(image, channel, columns);
			// One level in 8 bits is the least a quantised edge can differ by.
			CHECK(seam <= neighbors * 1.5 + 1.0 / 255.0);
			// A seam with no correlation would be many times the neighbors.
			CHECK(neighbors < 0.1);
		}
	}
}

TEST_CASE("[Sky][SkyNoise] A seed gives the same noise twice and two seeds differ") {
	const Ref<Image> first = SkyNoise::bake(SIZE, 11);
	const Ref<Image> again = SkyNoise::bake(SIZE, 11);
	const Ref<Image> other = SkyNoise::bake(SIZE, 12);
	REQUIRE(first.is_valid());
	REQUIRE(again.is_valid());
	REQUIRE(other.is_valid());
	CHECK(first->get_data() == again->get_data());
	CHECK(first->get_data() != other->get_data());
}

TEST_CASE("[Sky][SkyNoise] Both channels sit around the middle of the range and differ from each other") {
	const Ref<Image> image = SkyNoise::bake(SIZE, 3);
	REQUIRE(image.is_valid());
	real_t mean[2] = { 0.0, 0.0 };
	real_t lowest = 1.0;
	real_t highest = 0.0;
	real_t channel_gap = 0.0;
	for (int y = 0; y < SIZE; y++) {
		for (int x = 0; x < SIZE; x++) {
			const Color pixel = image->get_pixel(x, y);
			mean[0] += pixel.r;
			mean[1] += pixel.g;
			lowest = MIN(lowest, MIN(pixel.r, pixel.g));
			highest = MAX(highest, MAX(pixel.r, pixel.g));
			channel_gap += Math::abs(pixel.r - pixel.g);
		}
	}
	const real_t count = SIZE * SIZE;
	for (int channel = 0; channel < 2; channel++) {
		CHECK(mean[channel] / count > 0.4);
		CHECK(mean[channel] / count < 0.6);
	}
	// A cloud field needs both clear patches and thick ones.
	CHECK(lowest < 0.35);
	CHECK(highest > 0.65);
	CHECK(channel_gap / count > 0.05);
}

TEST_CASE("[Sky][SkyNoise] A size that is not a power of two is refused") {
	ERR_PRINT_OFF;
	CHECK(SkyNoise::bake(0, 1).is_null());
	CHECK(SkyNoise::bake(-4, 1).is_null());
	CHECK(SkyNoise::bake(100, 1).is_null());
	CHECK(SkyNoise::bake(SkyNoise::MAX_SIZE * 2, 1).is_null());
	ERR_PRINT_ON;
	CHECK(SkyNoise::bake(1, 1).is_valid());
	CHECK(SkyNoise::bake(SkyNoise::MAX_SIZE, 1).is_valid());
}

} // namespace TestSkyNoise
