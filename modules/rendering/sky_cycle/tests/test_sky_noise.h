/**************************************************************************/
/*  test_sky_noise.h                                                      */

#pragma once

#include "../sky_noise.h"

#include "core/os/os.h"
#include "tests/test_macros.h"

namespace TestSkyNoise {

constexpr int SIZE = 64;

// The mean absolute difference between two lines of pixels, in the range 0 to 1.
// A column is a line with a fixed x, and a row is a line with a fixed y.
static real_t line_difference(const Ref<Image> &in_image_arg, int in_channel, bool in_columns, int in_first, int in_second) {
	real_t total = 0.0;
	for (int i = 0; i < SIZE; i++) {
		const Color a = in_columns ? in_image_arg->get_pixel(in_first, i) : in_image_arg->get_pixel(i, in_first);
		const Color b = in_columns ? in_image_arg->get_pixel(in_second, i) : in_image_arg->get_pixel(i, in_second);
		total += Math::abs(a[in_channel] - b[in_channel]);
	}
	return total / SIZE;
}

// The mean over every pair of neighboring lines, not counting the seam.
static real_t neighbour_difference(const Ref<Image> &in_image_arg, int in_channel, bool in_columns) {
	real_t total = 0.0;
	for (int i = 0; i < SIZE - 1; i++) {
		total += line_difference(in_image_arg, in_channel, in_columns, i, i + 1);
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
	MUTE_ERROR_PRINTING;
	CHECK(SkyNoise::bake(0, 1).is_null());
	CHECK(SkyNoise::bake(-4, 1).is_null());
	CHECK(SkyNoise::bake(100, 1).is_null());
	CHECK(SkyNoise::bake(SkyNoise::MAX_SIZE * 2, 1).is_null());
	UNMUTE_ERROR_PRINTING;
	CHECK(SkyNoise::bake(1, 1).is_valid());
	CHECK(SkyNoise::bake(SkyNoise::MAX_SIZE, 1).is_valid());
}

// The slices of the top mipmap level, as one byte for each voxel of one channel.
static Vector<uint8_t> volume_channel(const Vector<Ref<Image>> &in_slices, int in_size, int in_channel) {
	Vector<uint8_t> values;
	for (int z = 0; z < in_size; z++) {
		const Vector<uint8_t> bytes = in_slices[z]->get_data();
		for (int i = 0; i < in_size * in_size; i++) {
			values.push_back(bytes[i * 2 + in_channel]);
		}
	}
	return values;
}

// The mean difference between each voxel and its neighbor along `in_axis`, for
// the pairs that start on `in_plane`. The last plane pairs with the first.
static real_t plane_difference(const Vector<uint8_t> &in_values, int in_axis, int in_plane) {
	const int stride = in_axis == 0 ? 1 : (in_axis == 1 ? SIZE : SIZE * SIZE);
	real_t total = 0.0;
	for (int i = 0; i < in_values.size(); i++) {
		if (i / stride % SIZE == in_plane) {
			const int next = in_plane == SIZE - 1 ? i - stride * (SIZE - 1) : i + stride;
			total += Math::abs(int(in_values[i]) - int(in_values[next])) / 255.0;
		}
	}
	return total / (SIZE * SIZE);
}

TEST_CASE("[Sky][SkyNoise] The volume tiles along every axis") {
	const Vector<Ref<Image>> slices = SkyNoise::bake_volume(SIZE, 7);
	REQUIRE(slices.size() > SIZE);
	for (int channel = 0; channel < 2; channel++) {
		const Vector<uint8_t> values = volume_channel(slices, SIZE, channel);
		for (int axis = 0; axis < 3; axis++) {
			real_t inner = 0.0;
			for (int plane = 0; plane < SIZE - 1; plane++) {
				inner += plane_difference(values, axis, plane) / (SIZE - 1);
			}
			CHECK(plane_difference(values, axis, SIZE - 1) <= inner * 1.5 + 1.0 / 255.0);
			CHECK(inner < 0.15);
		}
	}
}

TEST_CASE("[Sky][SkyNoise] The volume is the same on every bake and carries its mipmaps") {
	const Vector<Ref<Image>> first = SkyNoise::bake_volume(32, 11);
	const Vector<Ref<Image>> again = SkyNoise::bake_volume(32, 11);
	const Vector<Ref<Image>> other = SkyNoise::bake_volume(32, 12);
	// 32 slices, then 16, 8, 4, 2 and 1.
	REQUIRE(first.size() == 63);
	REQUIRE(again.size() == first.size());
	for (int i = 0; i < first.size(); i++) {
		CHECK(first[i]->get_data() == again[i]->get_data());
	}
	CHECK(first[0]->get_data() != other[0]->get_data());
	CHECK(first[0]->get_width() == 32);
	CHECK(first[0]->get_format() == Image::FORMAT_RG8);
	CHECK(first[62]->get_width() == 1);
}

TEST_CASE("[Sky][SkyNoise] A volume size that is not a power of two is refused") {
	MUTE_ERROR_PRINTING;
	CHECK(SkyNoise::bake_volume(0, 1).is_empty());
	CHECK(SkyNoise::bake_volume(48, 1).is_empty());
	CHECK(SkyNoise::bake_volume(SkyNoise::MAX_VOLUME_SIZE * 2, 1).is_empty());
	UNMUTE_ERROR_PRINTING;
	CHECK(SkyNoise::bake_volume(1, 1).size() == 1);
}

// Prints the cost of the two bakes a sky makes, and asserts nothing about time.
TEST_CASE("[Sky][SkyNoise][Timing] The cloud volumes a sky bakes") {
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	const Vector<Ref<Image>> shape = SkyNoise::bake_volume(64, 2024);
	const uint64_t middle = OS::get_singleton()->get_ticks_usec();
	const Vector<Ref<Image>> detail = SkyNoise::bake_volume(32, 2025);
	const uint64_t end = OS::get_singleton()->get_ticks_usec();
	print_line(vformat("SkyNoise volumes: 64 cubed in %s ms, 32 cubed in %s ms", String::num((middle - start) / 1000.0, 1), String::num((end - middle) / 1000.0, 1)));
	CHECK_FALSE(shape.is_empty());
	CHECK_FALSE(detail.is_empty());
}

} // namespace TestSkyNoise
