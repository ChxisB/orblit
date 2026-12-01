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

uint32_t hash(uint32_t p_x, uint32_t p_y, uint32_t p_salt) {
	uint32_t h = p_x * 0x27d4eb2du ^ p_y * 0x165667b1u ^ p_salt * 0x9e3779b9u;
	h ^= h >> 15;
	h *= 0x2c1b3c6du;
	h ^= h >> 12;
	h *= 0x297a2d39u;
	h ^= h >> 15;
	return h;
}

// One random value in 0 to 1 for each corner of a lattice that wraps.
Vector<real_t> make_lattice(int p_cells, uint32_t p_seed, int p_channel, int p_octave) {
	const uint32_t salt = hash(p_seed, p_channel, p_octave);
	Vector<real_t> lattice;
	lattice.resize(p_cells * p_cells);
	for (int y = 0; y < p_cells; y++) {
		for (int x = 0; x < p_cells; x++) {
			lattice.write[y * p_cells + x] = (hash(x, y, salt) >> 8) * (1.0 / 16777216.0);
		}
	}
	return lattice;
}

real_t quintic(real_t p_t) {
	return p_t * p_t * p_t * (p_t * (p_t * 6.0 - 15.0) + 10.0);
}

// Value noise at a point of the tile, with the lattice wrapping at the tile edge.
real_t sample(const Vector<real_t> &p_lattice, int p_cells, real_t p_u, real_t p_v) {
	const real_t fx = p_u * p_cells;
	const real_t fy = p_v * p_cells;
	const int ix = int(Math::floor(fx));
	const int iy = int(Math::floor(fy));
	const real_t tx = quintic(fx - ix);
	const real_t ty = quintic(fy - iy);
	const int x0 = ix % p_cells;
	const int y0 = iy % p_cells;
	const int x1 = (x0 + 1) % p_cells;
	const int y1 = (y0 + 1) % p_cells;
	const real_t top = Math::lerp(p_lattice[y0 * p_cells + x0], p_lattice[y0 * p_cells + x1], tx);
	const real_t bottom = Math::lerp(p_lattice[y1 * p_cells + x0], p_lattice[y1 * p_cells + x1], tx);
	return Math::lerp(top, bottom, ty);
}

// The octaves added up at a point and scaled to 0 to 1. Each has half the weight of the one before it.
real_t fractal(const Vector<real_t> (&p_octaves)[OCTAVES], real_t p_u, real_t p_v) {
	constexpr real_t TOTAL_WEIGHT = 2.0 - 1.0 / (1 << (OCTAVES - 1));
	real_t sum = 0.0;
	real_t weight = 1.0;
	for (int octave = 0; octave < OCTAVES; octave++) {
		sum += weight * sample(p_octaves[octave], BASE_CELLS << octave, p_u, p_v);
		weight *= 0.5;
	}
	return sum / TOTAL_WEIGHT;
}

} // namespace

Ref<Image> SkyNoise::bake(int p_size, uint32_t p_seed) {
	ERR_FAIL_COND_V_MSG(p_size < 1 || p_size > MAX_SIZE || !Math::is_power_of_2(p_size), Ref<Image>(), "The sky noise size must be a power of two from 1 to 1024.");

	Vector<real_t> lattices[CHANNELS][OCTAVES];
	for (int channel = 0; channel < CHANNELS; channel++) {
		for (int octave = 0; octave < OCTAVES; octave++) {
			lattices[channel][octave] = make_lattice(BASE_CELLS << octave, p_seed, channel, octave);
		}
	}

	Vector<uint8_t> bytes;
	bytes.resize(p_size * p_size * CHANNELS);
	uint8_t *out = bytes.ptrw();
	for (int y = 0; y < p_size; y++) {
		for (int x = 0; x < p_size; x++) {
			for (int channel = 0; channel < CHANNELS; channel++) {
				*out++ = uint8_t(CLAMP(fractal(lattices[channel], real_t(x) / p_size, real_t(y) / p_size), real_t(0), real_t(1)) * 255.0 + 0.5);
			}
		}
	}

	Ref<Image> image = Image::create_from_data(p_size, p_size, false, Image::FORMAT_RG8, bytes);
	image->generate_mipmaps();
	return image;
}
