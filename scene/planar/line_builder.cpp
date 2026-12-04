/**************************************************************************/
/*  line_builder.cpp                                                      */

#include "line_builder.h"

#include "core/math/geometry_planar.h"

namespace {

// Maps a point of the unit square into the rectangle.
Vector2 map_to_rect(const Rect2 &in_rect, const Vector2 &in_unit_point) {
	return Vector2(
			Math::lerp(in_rect.position.x, in_rect.position.x + in_rect.get_size().x, in_unit_point.x),
			Math::lerp(in_rect.position.y, in_rect.position.y + in_rect.get_size().y, in_unit_point.y));
}

bool cap_extends_line(Line2D::LineCapMode in_mode) {
	return in_mode == Line2D::LINE_CAP_BOX || in_mode == Line2D::LINE_CAP_ROUND;
}

// The angles that walk an arc around a center. `step` is signed and `count` is the number of
// whole steps. The arc then ends with one extra vertex at `end_angle`.
struct ArcSweep {
	float start_angle = 0.f;
	float step = 0.f;
	float count = 0.f;
	float end_angle = 0.f;
};

ArcSweep make_arc_sweep(const Vector2 &in_from, float in_angle_delta, int in_precision) {
	ArcSweep sweep;
	sweep.step = Math::PI / static_cast<float>(in_precision);
	sweep.count = Math::abs(in_angle_delta) / sweep.step;
	if (in_angle_delta < 0.f) {
		sweep.step = -sweep.step;
	}
	sweep.start_angle = Vector2(1, 0).angle_to(in_from);
	sweep.end_angle = sweep.start_angle + in_angle_delta;
	return sweep;
}

// The signed angle that turns `in_from` onto `in_to`. A cross product of exactly zero
// would give -PI when its sign bit is set, so the sign is dropped. A reversal then
// always sweeps +PI.
float joint_arc_angle(const Vector2 &in_from, const Vector2 &in_to) {
	float cross = in_from.cross(in_to);
	const float dot = in_from.dot(in_to);
	if (cross == 0.f) {
		cross = 0.f;
	}
	return Math::atan2(cross, dot);
}

} // namespace

void LineBuilder::build() {
	if (points.size() < 2) {
		_clear_output();
		return;
	}
	RETURN_IF(tile_aspect <= 0.f);

	_begin_walk();
	if (_walk.measures_distance && Math::is_zero_approx(_walk.total_length)) {
		return;
	}
	if (!_walk.uses_gradient) {
		colors.push_back(default_color);
	}

	if (!_walk.is_loop) {
		_add_begin_cap();
	}
	_walk_joints();
	if (!_walk.is_loop) {
		_add_last_segment();
	}
}

void LineBuilder::_clear_output() {
	vertices.clear();
	colors.clear();
	indices.clear();
	uvs.clear();
}

// Takes the facts about the line that stay fixed during the walk, then puts the walk on the
// first point, facing the second.
void LineBuilder::_begin_walk() {
	_walk = Walk();
	_walk.half_width = width / 2.f;
	_walk.is_loop = closed && points.size() > 2;
	_walk.uses_gradient = gradient != nullptr;
	_walk.uses_curve = curve != nullptr;
	_walk.measures_distance = _walk.uses_gradient || _walk.uses_curve ||
			texture_mode == Line2D::LINE_TEXTURE_TILE || texture_mode == Line2D::LINE_TEXTURE_STRETCH;

	_walk.position = points[0];
	_walk.forward = (points[1] - points[0]).normalized();
	_walk.normal = _walk.forward.orthogonal();
	_walk.width_factor = _width_factor_at(0.f);
	_walk.scaled_half_width = _walk.half_width * _walk.width_factor;
	if (_walk.measures_distance) {
		_walk.total_length = _measure_length();
	}
	if (_walk.uses_gradient) {
		_walk.color = gradient->get_color_at_offset(0.0f);
	}
}

// The length of the center line, plus what the caps add past the end points. Needs the walk
// to be set up for the first point.
float LineBuilder::_measure_length() const {
	const int count = points.size();
	float length = 0.f;
	for (int i = 1; i < count; ++i) {
		length += points[i].distance_to(points[i - 1]);
	}
	if (_walk.is_loop) {
		return length + points[count - 1].distance_to(points[0]);
	}
	if (cap_extends_line(begin_cap_mode)) {
		length += _walk.scaled_half_width;
	}
	if (cap_extends_line(end_cap_mode)) {
		length += _walk.half_width * _width_factor_at(1.f);
	}
	return length;
}

float LineBuilder::_width_factor_at(float in_offset) const {
	return _walk.uses_curve ? curve->sample_baked(in_offset) : 1.f;
}

float LineBuilder::_uv_x_at(float in_distance) const {
	switch (texture_mode) {
		case Line2D::LINE_TEXTURE_TILE:
			return in_distance / (width * tile_aspect);
		case Line2D::LINE_TEXTURE_STRETCH:
			return in_distance / _walk.total_length;
		default:
			return 0.f;
	}
}

// A closed line has a joint at every point, so the index may run one step past either end.
Vector2 LineBuilder::_wrapped_point(int in_index) const {
	const int count = points.size();
	return points[(in_index + count) % count];
}

void LineBuilder::_add_begin_cap() {
	const float half_width = _walk.scaled_half_width;
	StripEnd start;
	start.up = _walk.position + _walk.normal * half_width;
	start.down = _walk.position - _walk.normal * half_width;
	start.color = _walk.color;

	if (begin_cap_mode == Line2D::LINE_CAP_BOX) {
		start.up -= _walk.forward * half_width;
		start.down -= _walk.forward * half_width;
		_walk.distance = half_width;
	} else if (begin_cap_mode == Line2D::LINE_CAP_ROUND) {
		start.uv_x = _begin_cap_uv_x();
		RoundCap cap;
		cap.center = _walk.position;
		cap.from = start.up - _walk.position;
		cap.angle_delta = -Math::PI;
		cap.color = _walk.color;
		cap.uv_rect = Rect2(0.f, 0.f, start.uv_x * 2, 1.f);
		_add_round_cap(cap);
		_walk.distance = half_width;
	}
	_start_strip(start);
}

// The texture column where the strip starts after a round begin cap.
float LineBuilder::_begin_cap_uv_x() const {
	switch (texture_mode) {
		case Line2D::LINE_TEXTURE_TILE:
			return _walk.width_factor * 0.5f / tile_aspect;
		case Line2D::LINE_TEXTURE_STRETCH:
			return width * _walk.width_factor / _walk.total_length;
		default:
			return 0.f;
	}
}

// Walks from point to point and adds the body of each segment and the fill of each joint.
// An open line has a joint at every inner point. A closed line has one at every point, and
// starts one step early so that its first joint is known before anything is drawn.
void LineBuilder::_walk_joints() {
	const int count = points.size();
	const int first = _walk.is_loop ? -1 : 1;
	const int last = _walk.is_loop ? count : count - 2;

	for (int i = first; i <= last; ++i) {
		_move_to_point(i);
		const Joint joint = _find_joint(i);
		_walk.position = joint.position;
		_walk.forward = joint.forward;
		_walk.normal = joint.normal;
		if (i == -1) {
			continue;
		}

		const bool is_closing_joint = _walk.is_loop && i == last;
		if (_walk.is_loop && i == 0) {
			_remember_first_joint(joint);
		}
		if (is_closing_joint && _walk.uses_curve && !_walk.first_joint_is_sharp) {
			_add_closing_quad(joint);
			return;
		}
		_add_strip_quad(joint.body_end);
		_add_joint_fill(joint, is_closing_joint);
	}
}

// Brings distance, color and width up to date for the point that the walk reaches next.
void LineBuilder::_move_to_point(int in_index) {
	if (_walk.measures_distance && in_index >= 1) {
		_walk.distance += _walk.position.distance_to(_wrapped_point(in_index));
	}
	const float offset = _walk.distance / _walk.total_length;
	if (_walk.uses_gradient) {
		_walk.color = gradient->get_color_at_offset(offset);
	}
	_walk.width_factor = _width_factor_at(offset);
	_walk.scaled_half_width = _walk.half_width * _walk.width_factor;
}

// Computes the corner at the point the walk just reached. The inner edges of the two segments
// cross there. Mirroring that crossing through the point gives the outer corner.
LineBuilder::Joint LineBuilder::_find_joint(int in_index) const {
	const Vector2 previous = _walk.position;
	const Vector2 next = _wrapped_point(in_index + 1);
	const float half_width = _walk.scaled_half_width;

	Joint joint;
	joint.position = _wrapped_point(in_index);
	joint.forward = (next - joint.position).normalized();
	joint.normal = joint.forward.orthogonal();
	joint.inner_side = _walk.normal.dot(joint.forward) > 0.f ? UP : DOWN;
	joint.mode = joint_mode;

	Vector2 inner_offset_before = _walk.normal * half_width;
	Vector2 inner_offset_after = joint.normal * half_width;
	if (joint.inner_side == DOWN) {
		inner_offset_before = -inner_offset_before;
		inner_offset_after = -inner_offset_after;
	}

	Vector2 inner_corner;
	Vector2 outer_corner;
	joint.has_miter = Geometry2D::segment_intersects_segment(
			previous + inner_offset_before, joint.position + inner_offset_before,
			joint.position + inner_offset_after, next + inner_offset_after,
			&inner_corner);
	if (joint.has_miter) {
		outer_corner = 2.f * joint.position - inner_corner;
	} else {
		inner_corner = joint.position + inner_offset_before;
		outer_corner = joint.position - inner_offset_before;
	}

	const bool inner_is_up = joint.inner_side == UP;
	_choose_joint_outline(joint, inner_is_up ? inner_corner : outer_corner, inner_is_up ? outer_corner : inner_corner);

	joint.body_end.color = _walk.color;
	joint.body_end.uv_x = _uv_x_at(_walk.distance);
	return joint;
}

// Decides where the segment before the joint stops and the one after it starts. A sharp joint
// shares the corner points between both. Bevel and round joints stop at the point's own
// offset on the outer side, which leaves a gap for the fill. A sharp joint falls back to a bevel
// when its miter would be too long, or when there is no miter at all.
void LineBuilder::_choose_joint_outline(Joint &io_joint, const Vector2 &in_corner_up, const Vector2 &in_corner_down) const {
	const Vector2 &point = io_joint.position;
	const float half_width = _walk.scaled_half_width;
	StripEnd &end = io_joint.body_end;

	if (!io_joint.has_miter) {
		if (io_joint.mode == Line2D::LINE_JOINT_SHARP) {
			io_joint.mode = Line2D::LINE_JOINT_BEVEL;
		}
		end.up = in_corner_up;
		end.down = in_corner_down;
		io_joint.next_up = point + io_joint.normal * half_width;
		io_joint.next_down = point - io_joint.normal * half_width;
		return;
	}

	const Vector2 &outer_corner = io_joint.inner_side == UP ? in_corner_down : in_corner_up;
	const float limit_squared = sharp_limit * sharp_limit;
	const float width_squared = _walk.half_width * _walk.half_width;
	const float factor_squared = _walk.width_factor * _walk.width_factor;
	if (io_joint.mode == Line2D::LINE_JOINT_SHARP &&
			outer_corner.distance_squared_to(point) / (width_squared * factor_squared) > limit_squared) {
		io_joint.mode = Line2D::LINE_JOINT_BEVEL;
	}

	if (io_joint.mode == Line2D::LINE_JOINT_SHARP) {
		end.up = in_corner_up;
		end.down = in_corner_down;
		io_joint.next_up = end.up;
		io_joint.next_down = end.down;
	} else if (io_joint.inner_side == UP) {
		end.up = in_corner_up;
		end.down = point - _walk.normal * half_width;
		io_joint.next_up = in_corner_up;
		io_joint.next_down = point - io_joint.normal * half_width;
	} else {
		end.up = point + _walk.normal * half_width;
		end.down = in_corner_down;
		io_joint.next_up = point + io_joint.normal * half_width;
		io_joint.next_down = in_corner_down;
	}
}

void LineBuilder::_remember_first_joint(const Joint &in_joint) {
	const Vector2 center = (in_joint.body_end.up + in_joint.body_end.down) / 2;
	const float lerp_factor = 1.f / _walk.width_factor;
	_walk.first_up = center.lerp(in_joint.body_end.up, lerp_factor);
	_walk.first_down = center.lerp(in_joint.body_end.down, lerp_factor);
	_walk.first_joint_is_sharp = in_joint.mode == Line2D::LINE_JOINT_SHARP;
}

// With a width curve the end of a closed line may not be as wide as its start. This quad joins
// the last segment to the first joint's points, scaled to the width at the end.
void LineBuilder::_add_closing_quad(const Joint &in_joint) {
	const Vector2 center = (_walk.first_up + _walk.first_down) / 2;
	StripEnd end = in_joint.body_end;
	end.up = center.lerp(_walk.first_up, _walk.width_factor);
	end.down = center.lerp(_walk.first_down, _walk.width_factor);
	_add_strip_quad(end);
}

// Fills the gap that a bevel or round joint leaves on the outer edge. The closing joint of a
// closed line is not filled, because the first segment already covers it.
void LineBuilder::_add_joint_fill(const Joint &in_joint, bool in_is_closing_joint) {
	if (in_joint.mode == Line2D::LINE_JOINT_SHARP) {
		return;
	}

	if (!in_is_closing_joint) {
		const bool inner_is_up = in_joint.inner_side == UP;
		const Vector2 gap_start = inner_is_up ? in_joint.body_end.down : in_joint.body_end.up;
		const Vector2 gap_end = inner_is_up ? in_joint.next_down : in_joint.next_up;
		if (in_joint.mode == Line2D::LINE_JOINT_BEVEL) {
			_add_strip_triangle(gap_end, in_joint.inner_side);
		} else {
			const float angle_delta = joint_arc_angle(gap_start - in_joint.position, gap_end - in_joint.position);
			_add_strip_arc(in_joint.position, angle_delta, in_joint.inner_side);
		}
	}

	if (!in_joint.has_miter) {
		// The corner points cannot be reused, so the strip starts again from the next segment.
		StripEnd restart = in_joint.body_end;
		restart.up = in_joint.next_up;
		restart.down = in_joint.next_down;
		_start_strip(restart);
	}
}

void LineBuilder::_add_last_segment() {
	const Vector2 end_point = points[points.size() - 1];
	if (_walk.measures_distance) {
		_walk.distance += _walk.position.distance_to(end_point);
	}
	if (_walk.uses_gradient) {
		_walk.color = gradient->get_color_at_offset(1.0f);
	}
	_walk.width_factor = _width_factor_at(1.f);
	const float half_width = _walk.half_width * _walk.width_factor;

	StripEnd tip;
	tip.up = end_point + _walk.normal * half_width;
	tip.down = end_point - _walk.normal * half_width;
	if (end_cap_mode == Line2D::LINE_CAP_BOX) {
		tip.up += _walk.forward * half_width;
		tip.down += _walk.forward * half_width;
		_walk.distance += half_width;
	}
	tip.color = _walk.color;
	tip.uv_x = _uv_x_at(_walk.distance);
	_add_strip_quad(tip);

	if (end_cap_mode != Line2D::LINE_CAP_ROUND) {
		return;
	}
	float uv_width = 0.f;
	if (texture_mode == Line2D::LINE_TEXTURE_TILE) {
		uv_width = _walk.width_factor / tile_aspect;
	} else if (texture_mode == Line2D::LINE_TEXTURE_STRETCH) {
		uv_width = width * _walk.width_factor / _walk.total_length;
	}
	RoundCap cap;
	cap.center = end_point;
	cap.from = tip.up - end_point;
	cap.angle_delta = Math::PI;
	cap.color = _walk.color;
	cap.uv_rect = Rect2(tip.uv_x - 0.5f * uv_width, 0.f, uv_width, 1.f);
	_add_round_cap(cap);
}

// Adds one vertex. Each output array only grows if the line uses it: colors with a gradient,
// uvs with a texture.
void LineBuilder::_push_vertex(const Vector2 &in_position, const Color &in_color, const Vector2 &in_uv) {
	vertices.push_back(in_position);
	if (_walk.uses_gradient) {
		colors.push_back(in_color);
	}
	if (texture_mode != Line2D::LINE_TEXTURE_NONE) {
		uvs.push_back(in_uv);
	}
}

void LineBuilder::_start_strip(const StripEnd &in_end) {
	const int first = vertices.size();
	_push_vertex(in_end.up, in_end.color, Vector2(in_end.uv_x, 0.f));
	_push_vertex(in_end.down, in_end.color, Vector2(in_end.uv_x, 1.f));
	_strip_tail[UP] = first;
	_strip_tail[DOWN] = first + 1;
}

// Closes a quad between the strip's current end and the new end.
// A closed line starts without a strip, so its first quad reuses vertex 0 for both tail
// indices and its first two triangles are empty.
void LineBuilder::_add_strip_quad(const StripEnd &in_end) {
	const int first = vertices.size();
	_push_vertex(in_end.up, in_end.color, Vector2(in_end.uv_x, 0.f));
	_push_vertex(in_end.down, in_end.color, Vector2(in_end.uv_x, 1.f));

	indices.push_back(_strip_tail[UP]);
	indices.push_back(first + 1);
	indices.push_back(_strip_tail[DOWN]);
	indices.push_back(_strip_tail[UP]);
	indices.push_back(first);
	indices.push_back(first + 1);

	_strip_tail[UP] = first;
	_strip_tail[DOWN] = first + 1;
}

// Adds a triangle on one side of the strip. It shares the other side's newest vertex, so
// repeated calls fan out around it.
void LineBuilder::_add_strip_triangle(const Vector2 &in_outer, Side in_side) {
	const Side other = in_side == UP ? DOWN : UP;
	const int index = vertices.size();
	const Color color = _walk.uses_gradient ? colors[colors.size() - 1] : Color();
	// The fan covers one narrow strip of the texture, so the shared vertex's uv is reused.
	const Vector2 uv = texture_mode != Line2D::LINE_TEXTURE_NONE ? uvs[_strip_tail[other]] : Vector2();
	_push_vertex(in_outer, color, uv);

	indices.push_back(_strip_tail[other]);
	indices.push_back(index);
	indices.push_back(_strip_tail[in_side]);

	_strip_tail[other] = index;
}

// Rounds a joint by fanning triangles around its center, starting from the strip's newest
// vertex on the other side.
void LineBuilder::_add_strip_arc(const Vector2 &in_center, float in_angle_delta, Side in_side) {
	const Side other = in_side == UP ? DOWN : UP;
	const Vector2 from = vertices[_strip_tail[other]] - in_center;
	const float radius = from.length();
	const ArcSweep sweep = make_arc_sweep(from, in_angle_delta, round_precision);

	float angle = sweep.start_angle;
	for (int i = 0; i < sweep.count; ++i, angle += sweep.step) {
		_add_strip_triangle(in_center + Vector2(Math::cos(angle), Math::sin(angle)) * radius, in_side);
	}
	_add_strip_triangle(in_center + Vector2(Math::cos(sweep.end_angle), Math::sin(sweep.end_angle)) * radius, in_side);
}

// Adds a fan that does not touch the strip. Its uvs cut a circle out of the cap's uv rectangle,
// so the texture is not stretched.
void LineBuilder::_add_round_cap(const RoundCap &in_cap) {
	const float radius = in_cap.from.length();
	const ArcSweep sweep = make_arc_sweep(in_cap.from, in_cap.angle_delta, round_precision);
	const float uv_start_angle = -Math::PI / 2.0f;

	const int center_index = vertices.size();
	_push_vertex(in_cap.center, in_cap.color, map_to_rect(in_cap.uv_rect, Vector2(0.5f, 0.5f)));

	float angle = sweep.start_angle;
	float uv_angle = uv_start_angle;
	for (int i = 0; i < sweep.count; ++i, angle += sweep.step) {
		_add_cap_rim_vertex(in_cap, radius, angle, uv_angle);
		uv_angle += sweep.step;
	}
	_add_cap_rim_vertex(in_cap, radius, sweep.end_angle, uv_start_angle + in_cap.angle_delta);

	for (int i = 0; i < sweep.count; ++i) {
		indices.push_back(center_index);
		indices.push_back(center_index + 1 + i);
		indices.push_back(center_index + 2 + i);
	}
}

void LineBuilder::_add_cap_rim_vertex(const RoundCap &in_cap, float in_radius, float in_angle, float in_uv_angle) {
	const Vector2 direction = Vector2(Math::cos(in_angle), Math::sin(in_angle));
	const Vector2 uv_direction = Vector2(Math::cos(in_uv_angle), Math::sin(in_uv_angle));
	_push_vertex(in_cap.center + direction * in_radius, in_cap.color, map_to_rect(in_cap.uv_rect, 0.5f * (uv_direction + Vector2(1.f, 1.f))));
}
