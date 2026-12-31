/**************************************************************************/
/*  sky_noise.cpp                                                         */

#include "sky_noise.h"

#include "core/math/math_funcs.h"
#include "core/math/math_funcs_binary.h"
#include "core/math/vector3i.h"
#include "core/object/worker_thread_pool.h"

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

constexpr int VOLUME_OCTAVES = 3;
// The first volume octave has this many cells across. Each next one has twice as many.
constexpr int VOLUME_CELLS = 4;
constexpr real_t WORLEY_WEIGHTS[VOLUME_OCTAVES] = { 0.625, 0.25, 0.125 };
// Stretches the gradient noise, which seldom leaves -0.6 to 0.6, over 0 to 1.
constexpr real_t PERLIN_CONTRAST = 0.8;

// For each cell of each octave, the point Worley measures to and the slope
// Perlin blends from. The cells wrap, so the noise tiles.
struct VolumeLattices {
	Vector<Vector3> points[VOLUME_OCTAVES];
	Vector<Vector3> slopes[VOLUME_OCTAVES];
};

// `in_cells` is a power of two, so the mask wraps cells on both sides.
int cell_index(const Vector3i &in_cell, int in_cells) {
	const int mask = in_cells - 1;
	return ((in_cell.z & mask) * in_cells + (in_cell.y & mask)) * in_cells + (in_cell.x & mask);
}

Vector3 random_point(uint32_t in_index, uint32_t in_salt) {
	const uint32_t first = hash(in_index, 0, in_salt);
	const uint32_t second = hash(in_index, 1, in_salt);
	return Vector3(first >> 16, first & 0xffff, second >> 16) * (1.0 / 65536.0);
}

VolumeLattices make_volume_lattices(uint32_t in_seed) {
	VolumeLattices lattices;
	for (int octave = 0; octave < VOLUME_OCTAVES; octave++) {
		const int cells = VOLUME_CELLS << octave;
		const int count = cells * cells * cells;
		lattices.points[octave].resize(count);
		lattices.slopes[octave].resize(count);
		const uint32_t point_salt = hash(in_seed, CHANNELS, octave);
		const uint32_t slope_salt = hash(in_seed, CHANNELS + 1, octave);
		for (int i = 0; i < count; i++) {
			lattices.points[octave].write[i] = random_point(i, point_salt);
			lattices.slopes[octave].write[i] = (random_point(i, slope_salt) - Vector3(0.5, 0.5, 0.5)).normalized();
		}
	}
	return lattices;
}

// The distance from a point to the nearest feature point, both in cells.
real_t nearest_point(const Vector<Vector3> &in_points, int in_cells, const Vector3 &in_at) {
	const Vector3i home = Vector3i(in_at.floor());
	real_t nearest = 4.0;
	for (int z = -1; z <= 1; z++) {
		for (int y = -1; y <= 1; y++) {
			for (int x = -1; x <= 1; x++) {
				const Vector3i cell = home + Vector3i(x, y, z);
				const Vector3 point = Vector3(cell) + in_points[cell_index(cell, in_cells)];
				nearest = MIN(nearest, point.distance_squared_to(in_at));
			}
		}
	}
	return Math::sqrt(nearest);
}

// Perlin noise at a point in cells, about -0.6 to 0.6.
real_t gradient_noise(const Vector<Vector3> &in_slopes, int in_cells, const Vector3 &in_at) {
	const Vector3i home = Vector3i(in_at.floor());
	const Vector3 within = in_at - Vector3(home);
	const Vector3 blend(quintic(within.x), quintic(within.y), quintic(within.z));
	real_t sum = 0.0;
	for (int corner = 0; corner < 8; corner++) {
		const Vector3i step(corner & 1, (corner >> 1) & 1, corner >> 2);
		const Vector3 weight(step.x ? blend.x : 1.0 - blend.x, step.y ? blend.y : 1.0 - blend.y, step.z ? blend.z : 1.0 - blend.z);
		const Vector3 slope = in_slopes[cell_index(home + step, in_cells)];
		sum += slope.dot(within - Vector3(step)) * weight.x * weight.y * weight.z;
	}
	return sum;
}

// The two channels of one voxel, at a point of the tile from 0 to 1.
void bake_voxel(const VolumeLattices &in_lattices, const Vector3 &in_at, uint8_t *out_pixel) {
	real_t worley = 0.0;
	real_t perlin = 0.0;
	for (int octave = 0; octave < VOLUME_OCTAVES; octave++) {
		const int cells = VOLUME_CELLS << octave;
		const Vector3 at = in_at * real_t(cells);
		worley += WORLEY_WEIGHTS[octave] * (1.0 - MIN(nearest_point(in_lattices.points[octave], cells, at), real_t(1)));
		perlin += gradient_noise(in_lattices.slopes[octave], cells, at) / real_t(1 << octave);
	}
	const real_t smooth = CLAMP(0.5 + perlin * PERLIN_CONTRAST, real_t(0), real_t(1));
	// Worley lifts the floor of the Perlin noise, which rounds its blobs into billows.
	out_pixel[0] = uint8_t(CLAMP(worley + smooth * (1.0 - worley), real_t(0), real_t(1)) * 255.0 + 0.5);
	out_pixel[1] = uint8_t(CLAMP(worley, real_t(0), real_t(1)) * 255.0 + 0.5);
}

struct VolumeJob {
	const VolumeLattices *lattices = nullptr;
	uint8_t *out = nullptr;
	int size = 0;
};

void bake_slice(void *in_job, uint32_t in_z) {
	const VolumeJob &job = *static_cast<const VolumeJob *>(in_job);
	uint8_t *out = job.out + size_t(in_z) * job.size * job.size * CHANNELS;
	for (int y = 0; y < job.size; y++) {
		for (int x = 0; x < job.size; x++) {
			bake_voxel(*job.lattices, Vector3(x, y, in_z) / real_t(job.size), out);
			out += CHANNELS;
		}
	}
}

// The next mipmap level: each voxel is the mean of the eight it covers.
Vector<uint8_t> halve_volume(const Vector<uint8_t> &in_volume, int in_size) {
	const int half = in_size / 2;
	Vector<uint8_t> smaller;
	smaller.resize(half * half * half * CHANNELS);
	const uint8_t *from = in_volume.ptr();
	uint8_t *out = smaller.ptrw();
	for (int i = 0; i < half * half * half * CHANNELS; i++) {
		const int voxel = i / CHANNELS;
		const int x = (voxel % half) * 2;
		const int y = (voxel / half % half) * 2;
		const int z = (voxel / half / half) * 2;
		const int first = ((z * in_size + y) * in_size + x) * CHANNELS + i % CHANNELS;
		int sum = 4;
		for (int corner = 0; corner < 8; corner++) {
			sum += from[first + ((corner >> 2) * in_size * in_size + ((corner >> 1) & 1) * in_size + (corner & 1)) * CHANNELS];
		}
		out[i] = uint8_t(sum / 8);
	}
	return smaller;
}

void add_slices(const Vector<uint8_t> &in_volume, int in_size, Vector<Ref<Image>> &out_slices) {
	const int bytes = in_size * in_size * CHANNELS;
	for (int z = 0; z < in_size; z++) {
		out_slices.push_back(Image::create_from_data(in_size, in_size, false, Image::FORMAT_RG8, in_volume.slice(z * bytes, (z + 1) * bytes)));
	}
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

Vector<Ref<Image>> SkyNoise::bake_volume(int in_size_arg, uint32_t in_seed) {
	RETURN_VALUE_IF_MSG(in_size_arg < 1 || in_size_arg > MAX_VOLUME_SIZE || !Math::is_power_of_2(in_size_arg), Vector<Ref<Image>>(), "The sky noise volume size must be a power of two from 1 to 128.");

	const VolumeLattices lattices = make_volume_lattices(in_seed);
	Vector<uint8_t> volume;
	volume.resize(in_size_arg * in_size_arg * in_size_arg * CHANNELS);
	VolumeJob job;
	job.lattices = &lattices;
	job.out = volume.ptrw();
	job.size = in_size_arg;
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	pool->wait_for_group_task_completion(pool->add_native_group_task(&bake_slice, &job, in_size_arg, -1, true, "SkyNoise"));

	Vector<Ref<Image>> slices;
	for (int size = in_size_arg; size > 1; size /= 2) {
		add_slices(volume, size, slices);
		volume = halve_volume(volume, size);
	}
	add_slices(volume, 1, slices);
	return slices;
}
