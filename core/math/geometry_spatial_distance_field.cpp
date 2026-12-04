/**************************************************************************/
/*  geometry_spatial_distance_field.cpp                                   */

#include "core/math/geometry_spatial.h"

namespace {

// Stands for "no solid cell found yet".
constexpr float GEOMETRY_DISTANCE_FAR = 1e20f;

// Scratch space shared by every row, so a volume allocates only once.
struct GeometryDistanceRow {
	LocalVector<float> distance;
	LocalVector<int> site; // Cells whose parabolas form the lower envelope.
	LocalVector<float> start; // Where each of those parabolas takes over.

	explicit GeometryDistanceRow(uint32_t in_longest) {
		distance.resize(in_longest);
		site.resize(in_longest);
		start.resize(in_longest + 1);
	}

	void transform(float *in_line, int in_stride, int in_count);
};

// One dimensional squared distance transform, after Felzenszwalb and
// Huttenlocher. It takes the lower envelope of one parabola per cell.
void GeometryDistanceRow::transform(float *in_line, int in_stride, int in_count) {
	const auto crossing = [in_line, in_stride](int in_right, int in_left) {
		return ((in_line[in_right * in_stride] + in_right * in_right) - (in_line[in_left * in_stride] + in_left * in_left)) / (2 * in_right - 2 * in_left);
	};

	int last = 0;
	site[0] = 0;
	start[0] = -GEOMETRY_DISTANCE_FAR;
	start[1] = GEOMETRY_DISTANCE_FAR;
	for (int cell = 1; cell < in_count; cell++) {
		float meet = crossing(cell, site[last]);
		while (meet <= start[last]) {
			last--;
			meet = crossing(cell, site[last]);
		}
		last++;
		site[last] = cell;
		start[last] = meet;
		start[last + 1] = GEOMETRY_DISTANCE_FAR;
	}

	int current = 0;
	for (int cell = 0; cell < in_count; cell++) {
		while (start[current + 1] < cell) {
			current++;
		}
		const int offset = cell - site[current];
		distance[cell] = offset * offset + in_line[site[current] * in_stride];
	}
	for (int cell = 0; cell < in_count; cell++) {
		in_line[cell * in_stride] = distance[cell];
	}
}

} // namespace

Vector<uint32_t> Geometry3D::generate_edf(const Vector<bool> &in_voxels, const Vector3i &in_size_arg, bool in_negative) {
	const uint32_t float_count = in_size_arg.x * in_size_arg.y * in_size_arg.z;
	RETURN_VALUE_IF((uint32_t)in_voxels.size() != float_count, Vector<uint32_t>());
	if (float_count == 0) {
		return Vector<uint32_t>();
	}

	LocalVector<float> field;
	field.resize(float_count);
	for (uint32_t i = 0; i < float_count; i++) {
		field[i] = (in_voxels[i] != in_negative) ? 0.0f : GEOMETRY_DISTANCE_FAR;
	}

	// Each pass runs along one axis, for every row of the other two.
	const int stride[3] = { 1, in_size_arg.x, in_size_arg.x * in_size_arg.y };
	GeometryDistanceRow row(MAX(in_size_arg.x, MAX(in_size_arg.y, in_size_arg.z)));
	for (int axis = 2; axis >= 0; axis--) {
		const int first = axis == 0 ? 1 : 0;
		const int second = axis == 2 ? 1 : 2;
		for (int i = 0; i < in_size_arg[first]; i++) {
			for (int j = 0; j < in_size_arg[second]; j++) {
				row.transform(&field[i * stride[first] + j * stride[second]], stride[axis], in_size_arg[axis]);
			}
		}
	}

	Vector<uint32_t> distances;
	distances.resize(float_count);
	uint32_t *write = distances.ptrw();
	for (uint32_t i = 0; i < float_count; i++) {
		write[i] = uint32_t(Math::sqrt(field[i]));
	}
	return distances;
}

Vector<int8_t> Geometry3D::generate_sdf8(const Vector<uint32_t> &in_positive, const Vector<uint32_t> &in_negative) {
	RETURN_VALUE_IF(in_positive.size() != in_negative.size(), Vector<int8_t>());
	Vector<int8_t> field;
	field.resize(in_positive.size());
	int8_t *write = field.ptrw();
	for (int i = 0; i < in_positive.size(); i++) {
		const int32_t difference = int32_t(in_positive[i]) - int32_t(in_negative[i]);
		write[i] = int8_t(CLAMP(difference, -128, 127));
	}
	return field;
}
