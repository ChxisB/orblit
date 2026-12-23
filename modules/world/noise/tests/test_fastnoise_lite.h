/**************************************************************************/
/*  test_fastnoise_lite.h                                                 */

#pragma once

#include "../fastnoise_lite.h"

#include "tests/test_macros.h"

// These tests cover the wrapper around the noise generator, not the noise math.
namespace TestFastNoiseLite {

// Samples along the diagonal, using the given number of coordinates.
static Vector<real_t> sample_noise(const FastNoiseLite &in_noise, int in_dimensions) {
	Vector<real_t> samples;
	for (int i = 0; i < 32; i++) {
		switch (in_dimensions) {
			case 1:
				samples.push_back(in_noise.get_noise_1d(i));
				break;
			case 2:
				samples.push_back(in_noise.get_noise_2d(i, i));
				break;
			default:
				samples.push_back(in_noise.get_noise_3d(i, i, i));
		}
	}
	return samples;
}

static bool samples_match(const Vector<real_t> &in_first, const Vector<real_t> &in_second) {
	if (in_first.size() != in_second.size()) {
		return false;
	}
	for (int i = 0; i < in_first.size(); i++) {
		if (!Math::is_equal_approx(in_first[i], in_second[i])) {
			return false;
		}
	}
	return true;
}

// Every value of a setting has to give noise unlike that of all the others.
// 1D sampling is a 2D slice in the generator, so few settings need it.
template <typename T>
static void check_values_differ(FastNoiseLite &r_noise, void (FastNoiseLite::*in_set)(T), const Vector<std::decay_t<T>> &in_values, int in_first_dimension = 2) {
	for (int dimensions = in_first_dimension; dimensions <= 3; dimensions++) {
		Vector<Vector<real_t>> seen;
		for (int i = 0; i < in_values.size(); i++) {
			(r_noise.*in_set)(in_values[i]);
			const Vector<real_t> samples = sample_noise(r_noise, dimensions);
			for (int j = 0; j < seen.size(); j++) {
				CHECK_MESSAGE(!samples_match(seen[j], samples), "Values ", j, " and ", i, " give the same ", dimensions, "D noise.");
			}
			seen.push_back(samples);
		}
	}
}

template <typename T>
static void check_round_trip(FastNoiseLite &r_noise, void (FastNoiseLite::*in_set)(T), std::decay_t<T> (FastNoiseLite::*in_get)() const, std::decay_t<T> in_value) {
	(r_noise.*in_set)(in_value);
	CHECK((r_noise.*in_get)() == in_value);
}

static const Vector<FastNoiseLite::NoiseType> all_noise_types() {
	return { FastNoiseLite::TYPE_SIMPLEX, FastNoiseLite::TYPE_SIMPLEX_SMOOTH, FastNoiseLite::TYPE_CELLULAR, FastNoiseLite::TYPE_PERLIN, FastNoiseLite::TYPE_VALUE, FastNoiseLite::TYPE_VALUE_CUBIC };
}

TEST_CASE("[FastNoiseLite] Settings are stored") {
	FastNoiseLite noise;

	check_round_trip(noise, &FastNoiseLite::set_noise_type, &FastNoiseLite::get_noise_type, FastNoiseLite::TYPE_SIMPLEX_SMOOTH);
	check_round_trip(noise, &FastNoiseLite::set_seed, &FastNoiseLite::get_seed, 123);
	check_round_trip(noise, &FastNoiseLite::set_frequency, &FastNoiseLite::get_frequency, 0.123);
	check_round_trip(noise, &FastNoiseLite::set_offset, &FastNoiseLite::get_offset, Vector3(1, 2, 3));

	check_round_trip(noise, &FastNoiseLite::set_fractal_type, &FastNoiseLite::get_fractal_type, FastNoiseLite::FRACTAL_PING_PONG);
	check_round_trip(noise, &FastNoiseLite::set_fractal_octaves, &FastNoiseLite::get_fractal_octaves, 2);
	check_round_trip(noise, &FastNoiseLite::set_fractal_lacunarity, &FastNoiseLite::get_fractal_lacunarity, 1.123);
	check_round_trip(noise, &FastNoiseLite::set_fractal_gain, &FastNoiseLite::get_fractal_gain, 0.123);
	check_round_trip(noise, &FastNoiseLite::set_fractal_weighted_strength, &FastNoiseLite::get_fractal_weighted_strength, 0.123);
	check_round_trip(noise, &FastNoiseLite::set_fractal_ping_pong_strength, &FastNoiseLite::get_fractal_ping_pong_strength, 0.123);

	check_round_trip(noise, &FastNoiseLite::set_cellular_distance_function, &FastNoiseLite::get_cellular_distance_function, FastNoiseLite::DISTANCE_MANHATTAN);
	check_round_trip(noise, &FastNoiseLite::set_cellular_return_type, &FastNoiseLite::get_cellular_return_type, FastNoiseLite::RETURN_DISTANCE2_SUB);
	check_round_trip(noise, &FastNoiseLite::set_cellular_jitter, &FastNoiseLite::get_cellular_jitter, 0.123);

	check_round_trip(noise, &FastNoiseLite::set_domain_warp_enabled, &FastNoiseLite::is_domain_warp_enabled, true);
	check_round_trip(noise, &FastNoiseLite::set_domain_warp_enabled, &FastNoiseLite::is_domain_warp_enabled, false);
	check_round_trip(noise, &FastNoiseLite::set_domain_warp_type, &FastNoiseLite::get_domain_warp_type, FastNoiseLite::DOMAIN_WARP_SIMPLEX_REDUCED);
	check_round_trip(noise, &FastNoiseLite::set_domain_warp_amplitude, &FastNoiseLite::get_domain_warp_amplitude, 0.123);
	check_round_trip(noise, &FastNoiseLite::set_domain_warp_frequency, &FastNoiseLite::get_domain_warp_frequency, 0.123);
	check_round_trip(noise, &FastNoiseLite::set_domain_warp_fractal_type, &FastNoiseLite::get_domain_warp_fractal_type, FastNoiseLite::DOMAIN_WARP_FRACTAL_INDEPENDENT);
	check_round_trip(noise, &FastNoiseLite::set_domain_warp_fractal_octaves, &FastNoiseLite::get_domain_warp_fractal_octaves, 2);
	check_round_trip(noise, &FastNoiseLite::set_domain_warp_fractal_lacunarity, &FastNoiseLite::get_domain_warp_fractal_lacunarity, 1.123);
	check_round_trip(noise, &FastNoiseLite::set_domain_warp_fractal_gain, &FastNoiseLite::get_domain_warp_fractal_gain, 0.123);
}

TEST_CASE("[FastNoiseLite] Plain noise repeats itself and follows its settings") {
	FastNoiseLite noise;
	noise.set_noise_type(FastNoiseLite::TYPE_SIMPLEX);
	noise.set_fractal_type(FastNoiseLite::FRACTAL_NONE);
	noise.set_seed(123);
	noise.set_offset(Vector3(10, 10, 10));

	SUBCASE("The same settings give the same noise") {
		for (const FastNoiseLite::NoiseType type : all_noise_types()) {
			noise.set_noise_type(type);
			CHECK(sample_noise(noise, 2) == sample_noise(noise, 2));
			CHECK(sample_noise(noise, 3) == sample_noise(noise, 3));
		}
	}
	SUBCASE("Seed") {
		check_values_differ(noise, &FastNoiseLite::set_seed, { 456, 123 }, 1);
	}
	SUBCASE("Frequency") {
		check_values_differ(noise, &FastNoiseLite::set_frequency, { 0.1, 1.0 }, 1);
	}
	SUBCASE("Offset") {
		check_values_differ(noise, &FastNoiseLite::set_offset, { Vector3(1, 2, 3), Vector3(4, 5, 6) }, 1);
	}
	SUBCASE("Noise type") {
		check_values_differ(noise, &FastNoiseLite::set_noise_type, all_noise_types());
	}
}

TEST_CASE("[FastNoiseLite] Each fractal setting changes the noise") {
	FastNoiseLite noise;
	noise.set_noise_type(FastNoiseLite::TYPE_SIMPLEX);
	noise.set_offset(Vector3(10, 10, 10));
	noise.set_frequency(0.01);
	noise.set_fractal_type(FastNoiseLite::FRACTAL_FBM);
	noise.set_fractal_octaves(4);
	noise.set_fractal_lacunarity(2.0);
	noise.set_fractal_gain(0.5);
	noise.set_fractal_weighted_strength(0.5);
	noise.set_fractal_ping_pong_strength(2.0);

	SUBCASE("Type") {
		check_values_differ(noise, &FastNoiseLite::set_fractal_type, { FastNoiseLite::FRACTAL_NONE, FastNoiseLite::FRACTAL_FBM, FastNoiseLite::FRACTAL_RIDGED, FastNoiseLite::FRACTAL_PING_PONG });
	}
	SUBCASE("Octaves") {
		check_values_differ(noise, &FastNoiseLite::set_fractal_octaves, { 1, 8 });
	}
	SUBCASE("Lacunarity") {
		check_values_differ(noise, &FastNoiseLite::set_fractal_lacunarity, { 1.0, 2.0 });
	}
	SUBCASE("Gain") {
		check_values_differ(noise, &FastNoiseLite::set_fractal_gain, { 0.5, 0.75 });
	}
	SUBCASE("Weighted strength") {
		check_values_differ(noise, &FastNoiseLite::set_fractal_weighted_strength, { 0.5, 0.75 });
	}
	SUBCASE("Ping pong strength") {
		noise.set_fractal_type(FastNoiseLite::FRACTAL_PING_PONG);
		check_values_differ(noise, &FastNoiseLite::set_fractal_ping_pong_strength, { 0.5, 0.75 });
	}
}

TEST_CASE("[FastNoiseLite] Each cellular setting changes the noise") {
	FastNoiseLite noise;
	noise.set_noise_type(FastNoiseLite::TYPE_CELLULAR);
	noise.set_fractal_type(FastNoiseLite::FRACTAL_NONE);
	noise.set_cellular_distance_function(FastNoiseLite::DISTANCE_EUCLIDEAN);
	noise.set_cellular_return_type(FastNoiseLite::RETURN_DISTANCE);
	noise.set_frequency(1.0);

	SUBCASE("Distance function") {
		check_values_differ(noise, &FastNoiseLite::set_cellular_distance_function, { FastNoiseLite::DISTANCE_EUCLIDEAN, FastNoiseLite::DISTANCE_EUCLIDEAN_SQUARED, FastNoiseLite::DISTANCE_MANHATTAN, FastNoiseLite::DISTANCE_HYBRID });
	}
	SUBCASE("Return type") {
		check_values_differ(noise, &FastNoiseLite::set_cellular_return_type, { FastNoiseLite::RETURN_CELL_VALUE, FastNoiseLite::RETURN_DISTANCE, FastNoiseLite::RETURN_DISTANCE2, FastNoiseLite::RETURN_DISTANCE2_ADD, FastNoiseLite::RETURN_DISTANCE2_SUB, FastNoiseLite::RETURN_DISTANCE2_MUL, FastNoiseLite::RETURN_DISTANCE2_DIV });
	}
	SUBCASE("Jitter") {
		check_values_differ(noise, &FastNoiseLite::set_cellular_jitter, { 0.0, 0.5 });
	}
}

TEST_CASE("[FastNoiseLite] Each domain warp setting changes the noise") {
	FastNoiseLite noise;
	noise.set_noise_type(FastNoiseLite::TYPE_SIMPLEX);
	noise.set_frequency(1.0);
	noise.set_domain_warp_enabled(true);
	noise.set_domain_warp_amplitude(200.0);

	SUBCASE("Type") {
		check_values_differ(noise, &FastNoiseLite::set_domain_warp_type, { FastNoiseLite::DOMAIN_WARP_SIMPLEX, FastNoiseLite::DOMAIN_WARP_SIMPLEX_REDUCED, FastNoiseLite::DOMAIN_WARP_BASIC_GRID });
	}
	SUBCASE("Amplitude") {
		check_values_differ(noise, &FastNoiseLite::set_domain_warp_amplitude, { 0.0, 100.0 });
	}
	SUBCASE("Frequency") {
		check_values_differ(noise, &FastNoiseLite::set_domain_warp_frequency, { 0.1, 2.0 });
	}
	SUBCASE("Fractal type") {
		check_values_differ(noise, &FastNoiseLite::set_domain_warp_fractal_type, { FastNoiseLite::DOMAIN_WARP_FRACTAL_NONE, FastNoiseLite::DOMAIN_WARP_FRACTAL_PROGRESSIVE, FastNoiseLite::DOMAIN_WARP_FRACTAL_INDEPENDENT });
	}
	SUBCASE("Fractal octaves") {
		check_values_differ(noise, &FastNoiseLite::set_domain_warp_fractal_octaves, { 1, 6 });
	}
	SUBCASE("Fractal lacunarity") {
		check_values_differ(noise, &FastNoiseLite::set_domain_warp_fractal_lacunarity, { 0.5, 5.0 });
	}
	SUBCASE("Fractal gain") {
		check_values_differ(noise, &FastNoiseLite::set_domain_warp_fractal_gain, { 0.1, 0.9 });
	}
}

// The blend rounds to a byte, and double precision rounds a few the other way.
static bool pixels_match(const Vector<uint8_t> &in_first, const Vector<uint8_t> &in_second) {
	if (in_first.size() != in_second.size()) {
		return false;
	}
	for (int i = 0; i < in_first.size(); i++) {
		if (Math::abs(in_first[i] - in_second[i]) > 1) {
			return false;
		}
	}
	return true;
}

// With no jitter the cell points sit on a grid. A narrow blend skirt leaves
// that untouched and a full one does not.
TEST_CASE("[FastNoiseLite] A seamless image matches its reference") {
	constexpr int SIZE = 11;
	const Vector<uint8_t> narrow_skirt = {
		// clang-format off
		0xff, 0xe6, 0xd2, 0xc2, 0xb7, 0xb4, 0xb4, 0xb7, 0xc2, 0xd2, 0xe6,
		0xe6, 0xcb, 0xb4, 0xa1, 0x94, 0x90, 0x90, 0x94, 0xa1, 0xb4, 0xcb,
		0xd2, 0xb4, 0x99, 0x82, 0x72, 0x6c, 0x6c, 0x72, 0x82, 0x99, 0xb4,
		0xc2, 0xa1, 0x82, 0x65, 0x50, 0x48, 0x48, 0x50, 0x65, 0x82, 0xa1,
		0xb7, 0x94, 0x72, 0x50, 0x32, 0x24, 0x24, 0x32, 0x50, 0x72, 0x94,
		0xb4, 0x90, 0x6c, 0x48, 0x24, 0x00, 0x00, 0x24, 0x48, 0x6c, 0x90,
		0xb4, 0x90, 0x6c, 0x48, 0x24, 0x00, 0x00, 0x24, 0x48, 0x6c, 0x90,
		0xb7, 0x94, 0x72, 0x50, 0x32, 0x24, 0x24, 0x33, 0x50, 0x72, 0x94,
		0xc2, 0xa1, 0x82, 0x65, 0x50, 0x48, 0x48, 0x50, 0x66, 0x82, 0xa1,
		0xd2, 0xb4, 0x99, 0x82, 0x72, 0x6c, 0x6c, 0x72, 0x82, 0x99, 0xb4,
		0xe6, 0xcb, 0xb4, 0xa1, 0x94, 0x90, 0x90, 0x94, 0xa1, 0xb4, 0xcc,
		// clang-format on
	};
	const Vector<uint8_t> full_skirt = {
		// clang-format off
		0xeb, 0xd6, 0xc4, 0xb5, 0xa9, 0xa5, 0xa9, 0xb5, 0xc4, 0xd6, 0xeb,
		0xd6, 0xbf, 0xab, 0x99, 0x8b, 0x87, 0x8b, 0x99, 0xab, 0xbf, 0xd6,
		0xc4, 0xab, 0x93, 0x7e, 0x6e, 0x68, 0x6e, 0x7d, 0x93, 0xab, 0xc4,
		0xb5, 0x99, 0x7d, 0x63, 0x4f, 0x47, 0x4f, 0x64, 0x7d, 0x99, 0xb4,
		0xa9, 0x8b, 0x6e, 0x4f, 0x32, 0x24, 0x32, 0x4f, 0x6e, 0x8b, 0xa9,
		0xa5, 0x87, 0x68, 0x47, 0x24, 0x00, 0x24, 0x47, 0x67, 0x87, 0xa5,
		0xa9, 0x8b, 0x6e, 0x4f, 0x32, 0x24, 0x33, 0x4f, 0x6e, 0x8b, 0xa9,
		0xb5, 0x99, 0x7d, 0x64, 0x4f, 0x47, 0x4f, 0x64, 0x7e, 0x99, 0xb4,
		0xc4, 0xab, 0x93, 0x7e, 0x6e, 0x67, 0x6e, 0x7e, 0x93, 0xab, 0xc4,
		0xd6, 0xbf, 0xab, 0x99, 0x8b, 0x87, 0x8b, 0x99, 0xab, 0xbf, 0xd6,
		0xeb, 0xd6, 0xc4, 0xb4, 0xa9, 0xa5, 0xa9, 0xb4, 0xc4, 0xd6, 0xeb,
		// clang-format on
	};

	FastNoiseLite noise;
	noise.set_noise_type(FastNoiseLite::TYPE_CELLULAR);
	noise.set_fractal_type(FastNoiseLite::FRACTAL_NONE);
	noise.set_cellular_distance_function(FastNoiseLite::DISTANCE_EUCLIDEAN);
	noise.set_cellular_jitter(0.0);
	noise.set_frequency(0.1);

	for (const real_t skirt : { 0.0, 0.1, 1.0 }) {
		const Ref<Image> image = noise.get_seamless_image(SIZE, SIZE, false, false, skirt);
		CHECK(image->get_format() == Image::FORMAT_L8);
		CHECK_MESSAGE(pixels_match(image->get_data(), skirt < 1.0 ? narrow_skirt : full_skirt), "Blend skirt ", skirt);
	}
}

} //namespace TestFastNoiseLite
