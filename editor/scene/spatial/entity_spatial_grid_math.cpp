/**************************************************************************/
/*  entity_spatial_grid_math.cpp                                          */

#include "editor/scene/spatial/entity_spatial_grid_math.h"

#include "core/math/math_funcs.h"
#include "core/math/plane.h"

namespace EntityGridMath {

namespace {

// The grid is drawn at one detail level, which fades into the next one.
struct DetailLevel {
	real_t blend = 0;
	real_t small_step = 1;
	real_t large_step = 1;
	real_t fade_step = 1;
};

DetailLevel pick_detail_level(real_t in_camera_distance, const Settings &in_settings) {
	const int steps = in_settings.primary_steps;
	const real_t level = Math::log(Math::abs(in_camera_distance)) / Math::log((double)steps) + in_settings.division_bias;

	const real_t clamped = CLAMP(level, in_settings.division_min, in_settings.division_max);
	const real_t whole = Math::floor(clamped);

	DetailLevel result;
	result.blend = clamped - whole;
	result.small_step = Math::pow(steps, whole);
	result.large_step = result.small_step * steps;

	const real_t lowest = Math::pow(steps, float(in_settings.division_min));
	const real_t highest = Math::pow(steps, float(in_settings.division_max));
	const real_t wanted = Math::pow(steps, level - 1.0);
	result.fade_step = CLAMP(wanted, lowest, highest);
	return result;
}

// Writes the two ends of each line into arrays of a size that was counted before.
struct LineWriter {
	Vector3 *points = nullptr;
	Color *colors = nullptr;
	Vector3 *normals = nullptr;
	int used = 0;

	void add_line(const Vector3 &in_from, const Vector3 &in_to, const Color &in_color, const Vector3 &in_normal) {
		points[used] = in_from;
		points[used + 1] = in_to;
		colors[used] = in_color;
		colors[used + 1] = in_color;
		normals[used] = in_normal;
		normals[used + 1] = in_normal;
		used += 2;
	}
};

bool is_line_drawn(real_t in_position, const Settings &in_settings) {
	return !(in_settings.skip_origin_lines && Math::is_zero_approx(in_position));
}

int count_end_points(real_t in_center_a, real_t in_center_b, real_t in_step, const Settings &in_settings) {
	int total = 0;
	for (int i = -in_settings.line_count; i <= in_settings.line_count; i++) {
		total += is_line_drawn(in_center_a + i * in_step, in_settings) ? 2 : 0;
		total += is_line_drawn(in_center_b + i * in_step, in_settings) ? 2 : 0;
	}
	return total;
}

Color line_color_at(int in_index, real_t in_blend, const Settings &in_settings) {
	if (in_index % in_settings.primary_steps == 0) {
		return in_settings.primary_color.lerp(in_settings.secondary_color, in_blend);
	}
	Color color = in_settings.secondary_color;
	color.a = color.a * (1 - in_blend);
	return color;
}

} // namespace

DivisionRange rescale_division_range(int in_min_level, int in_max_level, int in_primary_steps) {
	DivisionRange range;
	range.min_level = in_min_level;
	range.max_level = in_max_level;
	if (in_primary_steps != 10) {
		const real_t base_change = Math::log((real_t)in_primary_steps) / (real_t)2.302585092994045901094;
		range.max_level = (int)(in_max_level / base_change);
		range.min_level = (int)(in_min_level / base_change);
	}
	return range;
}

PlaneGrid build_plane_grid(int in_axis, const Settings &in_settings, const CameraView &in_view) {
	const int axis_a = in_axis;
	const int axis_b = (in_axis + 1) % 3;
	const int axis_c = (in_axis + 2) % 3;

	PlaneGrid grid;
	grid.camera_position = in_view.position;

	Vector3 normal;
	normal[axis_c] = 1.0;

	real_t camera_distance = Math::abs(grid.camera_position[axis_c]);
	if (in_view.orthogonal) {
		camera_distance = in_view.ortho_size / 2.0;
		Vector3 hit;
		if (Plane(normal).intersects_ray(grid.camera_position, in_view.direction, &hit)) {
			grid.camera_position = hit;
		}
	}

	const DetailLevel detail = pick_detail_level(camera_distance, in_settings);
	grid.fade_distance = (in_settings.line_count - in_settings.primary_steps) * detail.fade_step;

	const real_t center_a = detail.large_step * (int)(grid.camera_position[axis_a] / detail.large_step);
	const real_t center_b = detail.large_step * (int)(grid.camera_position[axis_b] / detail.large_step);
	const real_t reach = in_settings.line_count * detail.small_step;

	const int end_points = count_end_points(center_a, center_b, detail.small_step, in_settings);
	grid.points.resize(end_points);
	grid.normals.resize(end_points);
	grid.colors.resize(end_points);
	LineWriter writer;
	writer.points = grid.points.ptrw();
	writer.colors = grid.colors.ptrw();
	writer.normals = grid.normals.ptrw();

	for (int i = -in_settings.line_count; i <= in_settings.line_count; i++) {
		const Color color = line_color_at(i, detail.blend, in_settings);
		const real_t position_a = center_a + i * detail.small_step;
		const real_t position_b = center_b + i * detail.small_step;

		if (is_line_drawn(position_a, in_settings)) {
			Vector3 from;
			Vector3 to;
			from[axis_a] = to[axis_a] = position_a;
			from[axis_b] = center_b - reach;
			to[axis_b] = center_b + reach;
			writer.add_line(from, to, color, normal);
		}

		if (is_line_drawn(position_b, in_settings)) {
			Vector3 from;
			Vector3 to;
			from[axis_b] = to[axis_b] = position_b;
			from[axis_a] = center_a - reach;
			to[axis_a] = center_a + reach;
			writer.add_line(from, to, color, normal);
		}
	}
	return grid;
}

} // namespace EntityGridMath
