/**************************************************************************/
/*  sky_noise.cpp                                                         */

#include "sky_noise.h"

#include "core/math/math_funcs.h"
#include "core/math/math_funcs_binary.h"

namespace {

constexpr int OCTAVES = 4;
// The first octave has this many cells across the tile. Each next octave has twice as many.
constexpr int BASE_CELLS = 4;
constexpr int CHANNELS = 2;

uint32_t hash(uint32_t in_x_arg, uint32_t in_y_arg, uint32_t in_salt) {
	uint32_t h = in_x_arg * 0x27d4eb2du ^ in_y_arg * 0x165667b1u ^ in_salt * 0x9e3779b9u;
	h ^= h >> 15;
	h *= 0x2c1b3c6du;
	h ^= h >> 12;
	h *= 0x297a2d39u;
	h ^= h >> 15;
	return h;
}

// One random value in 0 to 1 for each corner of a lattice that wraps.
Vector<real_t> make_lattice(int in_cells, uint32_t in_seed, int in_channel, int in_octave) {
	const uint32_t salt = hash(in_seed, in_channel, in_octave);
	Vector<real_t> lattice;
	lattice.resize(in_cells * in_cells);
	for (int y = 0; y < in_cells; y++) {
		for (int x = 0; x < in_cells; x++) {
			lattice.write[y * in_cells + x] = (hash(x, y, salt) >> 8) * (1.0 / 16777216.0);
		}
	}
	return lattice;
}

real_t quintic(real_t in_t) {
	return in_t * in_t * in_t * (in_t * (in_t * 6.0 - 15.0) + 10.0);
}

// Value noise at a point of the tile, with the lattice wrapping at the tile edge.
real_t sample(const Vector<real_t> &in_lattice, int in_cells, real_t in_u_arg, real_t in_v_arg) {
	const real_t fx = in_u_arg * in_cells;
	const real_t fy = in_v_arg * in_cells;
	const int ix = int(Math::floor(fx));
	const int iy = int(Math::floor(fy));
	const real_t tx = quintic(fx - ix);
	const real_t ty = quintic(fy - iy);
	const int x0 = ix % in_cells;
	const int y0 = iy % in_cells;
	const int x1 = (x0 + 1) % in_cells;
	const int y1 = (y0 + 1) % in_cells;
	const real_t top = Math::lerp(in_lattice[y0 * in_cells + x0], in_lattice[y0 * in_cells + x1], tx);
	const real_t bottom = Math::lerp(in_lattice[y1 * in_cells + x0], in_lattice[y1 * in_cells + x1], tx);
	return Math::lerp(top, bottom, ty);
}

// The octaves added up at a point and scaled to 0 to 1. Each has half the weight of the one before it.
real_t fractal(const Vector<real_t> (&in_octaves)[OCTAVES], real_t in_u_arg, real_t in_v_arg) {
	constexpr real_t TOTAL_WEIGHT = 2.0 - 1.0 / (1 << (OCTAVES - 1));
	real_t sum = 0.0;
	real_t weight = 1.0;
	for (int octave = 0; octave < OCTAVES; octave++) {
		sum += weight * sample(in_octaves[octave], BASE_CELLS << octave, in_u_arg, in_v_arg);
		weight *= 0.5;
	}
	return sum / TOTAL_WEIGHT;
}

} // namespace

Ref<Image> SkyNoise::bake(int in_size_arg, uint32_t in_seed) {
	RETURN_VALUE_IF_MSG(in_size_arg < 1 || in_size_arg > MAX_SIZE || !Math::is_power_of_2(in_size_arg), Ref<Image>(), "The sky noise size must be a power of two from 1 to 1024.");

	Vector<real_t> lattices[CHANNELS][OCTAVES];
	for (int channel = 0; channel < CHANNELS; channel++) {
		for (int octave = 0; octave < OCTAVES; octave++) {
			lattices[channel][octave] = make_lattice(BASE_CELLS << octave, in_seed, channel, octave);
		}
	}

	Vector<uint8_t> bytes;
	bytes.resize(in_size_arg * in_size_arg * CHANNELS);
	uint8_t *out = bytes.ptrw();
	for (int y = 0; y < in_size_arg; y++) {
		for (int x = 0; x < in_size_arg; x++) {
			for (int channel = 0; channel < CHANNELS; channel++) {
				*out++ = uint8_t(CLAMP(fractal(lattices[channel], real_t(x) / in_size_arg, real_t(y) / in_size_arg), real_t(0), real_t(1)) * 255.0 + 0.5);
			}
		}
	}

	Ref<Image> image = Image::create_from_data(in_size_arg, in_size_arg, false, Image::FORMAT_RG8, bytes);
	image->generate_mipmaps();
	return image;
}
