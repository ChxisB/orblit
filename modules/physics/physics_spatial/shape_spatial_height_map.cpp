/**************************************************************************/
/*  shape_spatial_height_map.cpp                                          */

#include "core/io/image.h"

#include "modules/physics/physics_spatial/shape_spatial.h"
#include "modules/physics/physics_spatial/shape_spatial_queries.h"

// OrblitHeightMapShape3D is based on Bullet btHeightfieldTerrainShape.

/*
Bullet Continuous Collision Detection and Physics Library
Copyright (c) 2003-2009 Erwin Coumans  http://bulletphysics.org

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the use of this software.
Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it freely,
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

namespace {

// The two triangles of a cell, as corners in the order (x, z), (x + 1, z), (x, z + 1), (x + 1, z + 1).
constexpr int HEIGHT_MAP_TRIANGLES[2][3] = { { 0, 1, 2 }, { 1, 3, 2 } };

void get_height_map_cell(const OrblitHeightMapShape3D &in_map, int in_x, int in_z, Vector3 (&out_corners)[4]) {
	for (int i = 0; i < 4; i++) {
		in_map._get_point(in_x + (i & 1), in_z + (i >> 1), out_corners[i]);
	}
}

// A hole in the map is stored as a NaN height. Its triangles have no surface, and a normal made from them would
// only print a warning.
bool load_height_map_triangle(OrblitFaceShape3D &out_face, const Vector3 (&in_corners)[4], int in_triangle) {
	for (int i = 0; i < 3; i++) {
		out_face.vertex[i] = in_corners[HEIGHT_MAP_TRIANGLES[in_triangle][i]];
	}
	if (!out_face.vertex[0].is_finite() || !out_face.vertex[1].is_finite() || !out_face.vertex[2].is_finite()) {
		return false;
	}
	out_face.normal = Plane(out_face.vertex[0], out_face.vertex[1], out_face.vertex[2]).normal;
	return true;
}

// A ray against single cells. The point and normal hold a result only after a hit.
struct HeightMapProbe {
	Vector3 from;
	Vector3 to;
	OrblitFaceShape3D *face = nullptr;
	Vector3 point;
	Vector3 normal;
};

bool probe_height_map_cell(const OrblitHeightMapShape3D &in_map, int in_x, int in_z, HeightMapProbe &out_probe) {
	Vector3 corners[4];
	get_height_map_cell(in_map, in_x, in_z, corners);
	for (int triangle = 0; triangle < 2; triangle++) {
		int face_index = -1;
		if (load_height_map_triangle(*out_probe.face, corners, triangle) &&
				out_probe.face->intersect_segment(out_probe.from, out_probe.to, out_probe.point, out_probe.normal, face_index, true)) {
			return true;
		}
	}
	return false;
}

// A segment crossing a grid, in cell units. The offset moves it into grid coordinates.
struct HeightMapWalk {
	Vector3 from;
	Vector3 to;
	Vector3 offset;
	int width = 0; // Points along X, one more than the cells.
	int depth = 0;
};

// The part of a walk inside one cell, as distances along the flat projection of the segment.
struct HeightMapStep {
	int x = 0;
	int z = 0;
	real_t enter = 0.0;
	real_t leave = 0.0;
	real_t length = 0.0;
	real_t length_flat = 0.0;
};

// One axis of a walk. It holds the cell and the distance at which the ray next leaves it.
struct HeightMapLane {
	int step = 0;
	int cell = 0;
	real_t stride = 1e20; // An axis the ray does not move along is never crossed.
	real_t crossing = 1e20;

	HeightMapLane(real_t in_start, real_t in_heading, int in_points) {
		step = in_heading > CMP_EPSILON ? 1 : (in_heading < -CMP_EPSILON ? -1 : 0);
		if (step != 0) {
			stride = 1.f / Math::abs(in_heading);
			crossing = (step == 1 ? Math::ceil(in_start) - in_start : in_start - Math::floor(in_start)) * stride;
		}
		cell = Math::floor(in_start);
		// A ray that starts on a grid line has not crossed it yet. Going backwards it starts in the cell before.
		if (Math::is_zero_approx(crossing)) {
			crossing += stride;
			if (step == -1) {
				cell -= 1;
			}
		}
		// A start off the grid moves to the nearest cell, and the next crossing moves with it.
		const int inside = MAX(MIN(cell, in_points - 2), 0);
		crossing += stride * step * (inside - cell);
		cell = inside;
	}

	void advance() {
		cell += step;
		crossing += stride;
	}

	[[nodiscard]] bool is_outside(int in_points) const { return cell < 0 || cell >= in_points - 1; }
};

// Visits the cells under the flat projection of the segment, nearest first, until the visitor returns true.
template <typename Visit>
bool walk_height_map_grid(const HeightMapWalk &in_walk, Visit in_visit) {
	const Vector3 delta = in_walk.to - in_walk.from;
	HeightMapStep step;
	step.length = delta.length();
	if (step.length < CMP_EPSILON) {
		return false;
	}
	Vector2 heading(delta.x, delta.z);
	step.length_flat = heading.length();
	if (step.length_flat < CMP_EPSILON) {
		heading = Vector2();
	} else {
		heading /= step.length_flat;
	}
	const Vector3 start = in_walk.from + in_walk.offset;
	HeightMapLane x_lane(start.x, heading.x, in_walk.width);
	HeightMapLane z_lane(start.z, heading.y, in_walk.depth);

	bool done = false;
	while (!done) {
		step.x = x_lane.cell;
		step.z = z_lane.cell;
		step.enter = step.leave;
		HeightMapLane &lane = x_lane.crossing < z_lane.crossing ? x_lane : z_lane;
		const real_t reached = lane.crossing;
		lane.advance();
		const bool past_end = reached > step.length_flat;
		step.leave = past_end ? step.length_flat : reached;
		if (in_visit(step)) {
			return true;
		}
		done = past_end || x_lane.is_outside(in_walk.width) || z_lane.is_outside(in_walk.depth);
	}
	return false;
}

struct HeightMapCull {
	OrblitFaceShape3D *face = nullptr;
	OrblitConcaveShape3D::QueryCallback callback = nullptr;
	void *userdata = nullptr;
};

// True when the callback asks to stop.
bool cull_height_map_cell(const OrblitHeightMapShape3D &in_map, int in_x, int in_z, const HeightMapCull &in_cull) {
	Vector3 corners[4];
	get_height_map_cell(in_map, in_x, in_z, corners);
	for (int triangle = 0; triangle < 2; triangle++) {
		in_cull.face->active_features = in_map._get_face_features(in_x, in_z, triangle == 1);
		if (load_height_map_triangle(*in_cull.face, corners, triangle) && in_cull.callback(in_cull.userdata, in_cull.face)) {
			return true;
		}
	}
	return false;
}

// Holes are NaN and do not count. A map of nothing but holes is flat at zero.
OrblitHeightMapShape3D::Range get_height_span(const Vector<real_t> &in_heights) {
	OrblitHeightMapShape3D::Range span;
	span.min = Math::INF;
	span.max = -Math::INF;
	for (const real_t height : in_heights) {
		if (Math::is_finite(height)) {
			span.min = MIN(span.min, height);
			span.max = MAX(span.max, height);
		}
	}
	return span.min > span.max ? OrblitHeightMapShape3D::Range() : span;
}

// The pixels of the image are 32-bit floats whatever the size of real_t.
Vector<real_t> get_image_heights(const Image &in_image) {
	const PackedByteArray data = in_image.get_data();
	const float *pixels = reinterpret_cast<const float *>(data.ptr());
	Vector<real_t> heights;
	heights.resize(in_image.get_width() * in_image.get_height());
	real_t *written = heights.ptrw();
	for (int i = 0; i < heights.size(); i++) {
		written[i] = pixels[i];
	}
	return heights;
}

} // namespace

Vector<real_t> OrblitHeightMapShape3D::get_heights() const {
	return heights;
}

int OrblitHeightMapShape3D::get_width() const {
	return width;
}

int OrblitHeightMapShape3D::get_depth() const {
	return depth;
}

// The box is a loose answer. Collision works on the faces, one at a time.
void OrblitHeightMapShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	in_transform.xform(get_aabb()).project_range_in_plane(Plane(in_normal), out_min, out_max_arg);
}

Vector3 OrblitHeightMapShape3D::get_support(const Vector3 &in_normal) const {
	return get_aabb().get_support(in_normal);
}

bool OrblitHeightMapShape3D::_intersect_cells(const Vector3 &in_begin, const Vector3 &in_end, Vector3 &out_point, Vector3 &out_normal) const {
	OrblitFaceShape3D face;
	face.backface_collision = false;
	HeightMapProbe probe = { in_begin, in_end, &face, Vector3(), Vector3() };
	const HeightMapWalk walk = { in_begin, in_end, local_origin, width, depth };
	const bool hit = walk_height_map_grid(walk, [&](const HeightMapStep &in_step) {
		return probe_height_map_cell(*this, in_step.x, in_step.z, probe);
	});
	if (hit) {
		out_point = probe.point;
		out_normal = probe.normal;
	}
	return hit;
}

bool OrblitHeightMapShape3D::_intersect_chunks(const Vector3 &in_begin, const Vector3 &in_end, Vector3 &out_point, Vector3 &out_normal) const {
	// The chunk grid is walked like the cell grid, so it counts one more point than it has chunks.
	const HeightMapWalk walk = { in_begin / BOUNDS_CHUNK_SIZE, in_end / BOUNDS_CHUNK_SIZE, local_origin / BOUNDS_CHUNK_SIZE, bounds_grid_width + 1, bounds_grid_depth + 1 };
	return walk_height_map_grid(walk, [&](const HeightMapStep &in_step) {
		Vector3 enter_point = walk.from;
		Vector3 leave_point = walk.to;
		// A segment with no flat length keeps both ends.
		if (in_step.length_flat > CMP_EPSILON) {
			const real_t flat_to_full = in_step.length / in_step.length_flat;
			const Vector3 direction = (walk.to - walk.from) / in_step.length;
			enter_point = walk.from + direction * (in_step.enter * flat_to_full);
			leave_point = walk.from + direction * (in_step.leave * flat_to_full);
		}
		enter_point *= BOUNDS_CHUNK_SIZE;
		leave_point *= BOUNDS_CHUNK_SIZE;
		// The flat projection crosses this chunk, but the segment can still pass over or under it.
		const Range &chunk = _get_bounds_chunk(in_step.x, in_step.z);
		const bool over = enter_point.y > chunk.max && leave_point.y > chunk.max;
		const bool under = enter_point.y < chunk.min && leave_point.y < chunk.min;
		return !over && !under && _intersect_cells(enter_point, leave_point, out_point, out_normal);
	});
}

bool OrblitHeightMapShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_point, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	// A strip one point wide has no cells.
	if (width < 2 || depth < 2) {
		return false;
	}

	const Vector3 local_begin = in_begin + local_origin;
	const Vector3 local_end = in_end_arg + local_origin;
	const int begin_x = Math::floor(local_begin.x);
	const int begin_z = Math::floor(local_begin.z);

	if (begin_x == int(Math::floor(local_end.x)) && begin_z == int(Math::floor(local_end.z))) {
		// A ray that stays over one cell needs no walk. Only this path can hit back faces.
		OrblitFaceShape3D face;
		face.backface_collision = in_hit_back_faces;
		HeightMapProbe probe = { in_begin, in_end_arg, &face, Vector3(), Vector3() };
		if (!probe_height_map_cell(*this, MAX(MIN(begin_x, width - 2), 0), MAX(MIN(begin_z, depth - 2), 0), probe)) {
			return false;
		}
		out_point = probe.point;
		out_normal = probe.normal;
		return true;
	}

	// Chunks only pay off for a ray that is long across the map.
	const Vector3 ray = in_end_arg - in_begin;
	if (bounds_grid.is_empty() || ray.x * ray.x + ray.z * ray.z < BOUNDS_CHUNK_SIZE * BOUNDS_CHUNK_SIZE) {
		return _intersect_cells(in_begin, in_end_arg, out_point, out_normal);
	}
	return _intersect_chunks(in_begin, in_end_arg, out_point, out_normal);
}

bool OrblitHeightMapShape3D::intersect_point(const Vector3 &in_point) const {
	return false;
}

Vector3 OrblitHeightMapShape3D::get_closest_point_to(const Vector3 &in_point) const {
	return Vector3();
}

Vector3i OrblitHeightMapShape3D::_get_cell(const Vector3 &in_point) const {
	const AABB &bounds = get_aabb();
	const Vector3 low = bounds.position + local_origin;
	const Vector3 inside = in_point.clamp(low, low + bounds.size);
	Vector3i cell;
	for (int axis = 0; axis < 3; axis++) {
		// Rounds half away from zero.
		cell[axis] = int(inside[axis] < 0.0 ? inside[axis] - 0.5 : inside[axis] + 0.5);
	}
	return cell;
}

void OrblitHeightMapShape3D::cull(const AABB &in_local_aabb, QueryCallback in_callback, void *in_userdata, bool in_invert_backface_collision) const {
	if (heights.is_empty()) {
		return;
	}

	// One cell is added on every side, so that a box falling between grid points still finds its cell.
	const Vector3 corner = in_local_aabb.position + local_origin;
	const Vector3i low = _get_cell(corner) - Vector3i(1, 1, 1);
	const Vector3i high = _get_cell(corner + in_local_aabb.size) + Vector3i(1, 1, 1);
	const int end_x = MIN(width - 1, high.x);
	const int end_z = MIN(depth - 1, high.z);

	OrblitFaceShape3D face;
	face.backface_collision = !in_invert_backface_collision;
	face.invert_backface_collision = in_invert_backface_collision;
	const HeightMapCull query = { &face, in_callback, in_userdata };

	for (int z = MAX(0, low.z); z < end_z; z++) {
		for (int x = MAX(0, low.x); x < end_x; x++) {
			if (cull_height_map_cell(*this, x, z, query)) {
				return;
			}
		}
	}
}

// The box around the map stands in for its surface.
Vector3 OrblitHeightMapShape3D::get_moment_of_inertia(real_t in_mass) const {
	return get_box_shape_inertia(get_aabb().size * 0.5, in_mass);
}

OrblitHeightMapShape3D::Range OrblitHeightMapShape3D::_get_chunk_range(int in_chunk_x, int in_chunk_z) const {
	// A chunk also takes the first points of the next one, or a ray could slip between two chunks at different
	// heights.
	const int first_x = in_chunk_x * BOUNDS_CHUNK_SIZE;
	const int first_z = in_chunk_z * BOUNDS_CHUNK_SIZE;
	const int end_x = MIN(first_x + BOUNDS_CHUNK_SIZE + 1, width);
	const int end_z = MIN(first_z + BOUNDS_CHUNK_SIZE + 1, depth);

	Range range;
	range.min = _get_height(first_x, first_z);
	range.max = range.min;
	for (int z = first_z; z < end_z; z++) {
		for (int x = first_x; x < end_x; x++) {
			const real_t height = _get_height(x, z);
			if (height < range.min) {
				range.min = height;
			} else if (height > range.max) {
				range.max = height;
			}
		}
	}
	return range;
}

void OrblitHeightMapShape3D::_build_accelerator() {
	bounds_grid.clear();

	// A last, partial chunk counts as one.
	bounds_grid_width = width / BOUNDS_CHUNK_SIZE + int(width % BOUNDS_CHUNK_SIZE > 0);
	bounds_grid_depth = depth / BOUNDS_CHUNK_SIZE + int(depth % BOUNDS_CHUNK_SIZE > 0);

	const uint32_t count = uint32_t(bounds_grid_width * bounds_grid_depth);
	// A single chunk tells a ray nothing that its cells do not.
	if (count < 2) {
		return;
	}

	bounds_grid.resize(count);
	for (int z = 0; z < bounds_grid_depth; z++) {
		for (int x = 0; x < bounds_grid_width; x++) {
			bounds_grid[x + z * bounds_grid_width] = _get_chunk_range(x, z);
		}
	}
}

void OrblitHeightMapShape3D::_setup(const Vector<real_t> &in_heights, int in_width, int in_depth, const Range &in_range) {
	heights = in_heights;
	width = in_width;
	depth = in_depth;

	// The origin sits under the middle of the grid, at height zero.
	Vector3 position(0.0, in_range.min, 0.0);
	const Vector3 size(in_width - 1, in_range.max - in_range.min, in_depth - 1);
	local_origin = position + 0.5 * size;
	local_origin.y = 0.0;
	position -= local_origin;

	_build_accelerator();
	_find_seams();
	configure(AABB(position, size));
}

// Takes the heights as an array of real_t or as an image, and the height range when the caller already knows it.
void OrblitHeightMapShape3D::_set_map(const Dictionary &d, int width_new, int depth_new) {
	const Variant heights_variant = d["heights"];
	Vector<real_t> heights_buffer;
#ifdef REAL_T_IS_DOUBLE
	if (heights_variant.get_type() == Variant::PACKED_FLOAT64_ARRAY) {
#else
	if (heights_variant.get_type() == Variant::PACKED_FLOAT32_ARRAY) {
#endif
		heights_buffer = heights_variant;
	} else if (heights_variant.get_type() == Variant::OBJECT) {
		// Converting an image from a script would be slow, so it is done here.
		Ref<Image> image = heights_variant;
		RETURN_IF(image.is_null());
		RETURN_IF(image->get_format() != Image::FORMAT_RF);
		heights_buffer = get_image_heights(**image);
	} else {
#ifdef REAL_T_IS_DOUBLE
		RETURN_AFTER_ERROR_MSG("Expected PackedFloat64Array or float Image.");
#else
		RETURN_AFTER_ERROR_MSG("Expected PackedFloat32Array or float Image.");
#endif
	}

	// The member still holds the previous heights here, so the span is read from the new ones.
	Range range;
	if (d.has("min_height") && d.has("max_height")) {
		range.min = d["min_height"];
		range.max = d["max_height"];
	} else {
		range = get_height_span(heights_buffer);
	}
	const real_t min_height = range.min;
	const real_t max_height = range.max;

	RETURN_IF(min_height > max_height);
	// A product that does not fit an int could match a much shorter array.
	RETURN_IF(int64_t(width_new) * depth_new > INT32_MAX);
	RETURN_IF(heights_buffer.size() != (width_new * depth_new));

	_setup(heights_buffer, width_new, depth_new, range);
}

void OrblitHeightMapShape3D::set_data(const Variant &in_data_arg) {
	RETURN_IF(in_data_arg.get_type() != Variant::DICTIONARY);

	const Dictionary d = in_data_arg;
	RETURN_IF(!d.has("width"));
	RETURN_IF(!d.has("depth"));
	RETURN_IF(!d.has("heights"));

	const int width_new = d["width"];
	const int depth_new = d["depth"];
	RETURN_IF(width_new <= 0.0);
	RETURN_IF(depth_new <= 0.0);

	_set_map(d, width_new, depth_new);
}

Variant OrblitHeightMapShape3D::get_data() const {
	const AABB &bounds = get_aabb();
	Dictionary d;
	d["width"] = width;
	d["depth"] = depth;
	d["min_height"] = bounds.position.y;
	d["max_height"] = bounds.position.y + bounds.size.y;
	d["heights"] = heights;
	return d;
}

OrblitHeightMapShape3D::OrblitHeightMapShape3D() {
}
