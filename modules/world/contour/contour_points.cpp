/**************************************************************************/
/*  contour_points.cpp                                                    */

#include "contour_points.h"

#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"
#include "scene/resources/curve.h"

#include <algorithm>
#include <initializer_list>

static constexpr int MIN_CLOSED_POINTS = 3;

static bool is_valid_constraint(int in_value) {
	switch (in_value) {
		case ContourPoints::CONSTRAINT_NONE:
		case ContourPoints::CONSTRAINT_AXIS_X:
		case ContourPoints::CONSTRAINT_AXIS_Y:
		case ContourPoints::CONSTRAINT_CONTROL_POINTS:
		case ContourPoints::CONSTRAINT_PROPERTIES:
		case ContourPoints::CONSTRAINT_ALL:
			return true;
		default:
			return false;
	}
}

static PackedInt32Array sorted_unique(PackedInt32Array in_values_arg) {
	in_values_arg.sort();
	int32_t *data = in_values_arg.ptrw();
	in_values_arg.resize(int(std::unique(data, data + in_values_arg.size()) - data));
	return in_values_arg;
}

// The part of a move that reaches a follower. Axis bits name what it takes.
static Vector2 carried_delta(int in_constraint, const Vector2 &in_delta_arg) {
	return Vector2((in_constraint & ContourPoints::CONSTRAINT_AXIS_X) ? in_delta_arg.x : 0.0f, (in_constraint & ContourPoints::CONSTRAINT_AXIS_Y) ? in_delta_arg.y : 0.0f);
}

// The part of a move a follower may make by itself. Axis bits name what it may not.
static Vector2 free_delta(int in_constraint, const Vector2 &in_delta_arg) {
	return Vector2((in_constraint & ContourPoints::CONSTRAINT_AXIS_X) ? 0.0f : in_delta_arg.x, (in_constraint & ContourPoints::CONSTRAINT_AXIS_Y) ? 0.0f : in_delta_arg.y);
}

static bool has_size(int64_t in_size_arg, std::initializer_list<int64_t> in_sizes) {
	for (const int64_t size : in_sizes) {
		if (size != in_size_arg) {
			return false;
		}
	}
	return true;
}

int ContourPoints::get_point_count() const {
	return points.size();
}

bool ContourPoints::is_closed() const {
	return closed;
}

Vector2 ContourPoints::get_position(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), Vector2());
	return points[in_index].position;
}

Vector2 ContourPoints::get_in_handle(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), Vector2());
	return points[in_index].in_handle;
}

Vector2 ContourPoints::get_out_handle(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), Vector2());
	return points[in_index].out_handle;
}

float ContourPoints::get_width(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), 0.0f);
	return points[in_index].width;
}

int ContourPoints::get_texture_index(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), 0);
	return points[in_index].texture_index;
}

bool ContourPoints::is_flipped(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), false);
	return points[in_index].flip;
}

ContourPoints::Constraint ContourPoints::get_constraint(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), CONSTRAINT_NONE);
	return points[in_index].constraint;
}

int ContourPoints::get_follows(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), -1);
	return points[in_index].follows;
}

// shortcut: a scan for each point dragged, so a drag costs O(n) for each point it reaches. Keep an index from leader to followers when shapes of tens of thousands of points are dragged.
Vector<int> ContourPoints::_find_followers(int in_leader) const {
	Vector<int> followers;
	for (int i = 0; i < points.size(); i++) {
		if (points[i].follows == in_leader) {
			followers.push_back(i);
		}
	}
	return followers;
}

bool ContourPoints::_would_loop(int in_index, int in_leader) const {
	for (int at = in_leader; at >= 0; at = points[at].follows) {
		if (at == in_index) {
			return true;
		}
	}
	return false;
}

// The indices from in_first to in_last. A closed list wraps. An open one drops
// what lies outside it.
PackedInt32Array ContourPoints::_span(int in_first, int in_last) const {
	PackedInt32Array indices;
	for (int i = in_first; i <= in_last; i++) {
		if (closed) {
			indices.push_back(Math::posmod(i, points.size()));
		} else if (i >= 0 && i < points.size()) {
			indices.push_back(i);
		}
	}
	return sorted_unique(indices);
}

PackedInt32Array ContourPoints::set_closed(bool in_closed) {
	RETURN_VALUE_IF_MSG(in_closed && points.size() < MIN_CLOSED_POINTS, PackedInt32Array(), "A list of fewer than three points cannot close.");
	if (closed == in_closed) {
		return PackedInt32Array();
	}
	closed = in_closed;
	emit_changed();
	return PackedInt32Array({ 0, int32_t(points.size() - 1) });
}

PackedInt32Array ContourPoints::add_point(const Vector2 &in_position) {
	return insert_point(points.size(), in_position);
}

PackedInt32Array ContourPoints::insert_point(int in_index, const Vector2 &in_position) {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size() + 1, PackedInt32Array());
	RETURN_VALUE_IF_MSG(!in_position.is_finite(), PackedInt32Array(), "A position must be finite.");
	Point *data = points.ptrw();
	for (int i = 0; i < points.size(); i++) {
		if (data[i].follows >= in_index) {
			data[i].follows++;
		}
	}
	Point added;
	added.position = in_position;
	points.insert(in_index, added);
	emit_changed();
	return _span(in_index - 1, in_index + 1);
}

PackedInt32Array ContourPoints::remove_point(int in_index) {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), PackedInt32Array());
	const bool was_closed = closed;
	points.remove_at(in_index);
	if (points.size() < MIN_CLOSED_POINTS) {
		closed = false;
	}
	PackedInt32Array touched = _span(in_index - 1, in_index);
	if (was_closed && !closed && !points.is_empty()) {
		// The closing segment is gone, so both of its ends changed.
		touched.push_back(0);
		touched.push_back(points.size() - 1);
	}
	// A follower of the removed point stands alone. The followers after it keep their leaders at the shifted indices.
	Point *data = points.ptrw();
	for (int i = 0; i < points.size(); i++) {
		if (data[i].follows == in_index) {
			data[i].follows = -1;
			data[i].constraint = CONSTRAINT_NONE;
			touched.push_back(i);
		} else if (data[i].follows > in_index) {
			data[i].follows--;
		}
	}
	emit_changed();
	return sorted_unique(touched);
}

PackedInt32Array ContourPoints::move_point(int in_index, const Vector2 &in_delta_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), PackedInt32Array());
	RETURN_VALUE_IF_MSG(!in_delta_arg.is_finite(), PackedInt32Array(), "A move must be finite.");
	struct Drag {
		int index;
		Vector2 delta;
	};
	const Vector2 own = free_delta(points[in_index].constraint, in_delta_arg);
	if (own == Vector2()) {
		return PackedInt32Array();
	}
	PackedInt32Array touched;
	Vector<Drag> pending = { { in_index, own } };
	while (!pending.is_empty()) {
		const Drag drag = pending[pending.size() - 1];
		pending.resize(pending.size() - 1);
		points.write[drag.index].position += drag.delta;
		touched.push_back(drag.index);
		for (const int follower : _find_followers(drag.index)) {
			const Vector2 carried = carried_delta(points[follower].constraint, drag.delta);
			if (carried != Vector2()) {
				pending.push_back({ follower, carried });
			}
		}
	}
	emit_changed();
	return sorted_unique(touched);
}

template <typename Write>
PackedInt32Array ContourPoints::_write_aspect(int in_index, Constraint in_aspect, const Write &in_write) {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), PackedInt32Array());
	if (points[in_index].constraint & in_aspect) {
		return PackedInt32Array();
	}
	PackedInt32Array touched;
	Vector<int> pending = { in_index };
	while (!pending.is_empty()) {
		const int index = pending[pending.size() - 1];
		pending.resize(pending.size() - 1);
		in_write(points.write[index]);
		touched.push_back(index);
		for (const int follower : _find_followers(index)) {
			if (points[follower].constraint & in_aspect) {
				pending.push_back(follower);
			}
		}
	}
	emit_changed();
	return sorted_unique(touched);
}

PackedInt32Array ContourPoints::set_in_handle(int in_index, const Vector2 &in_handle_arg) {
	RETURN_VALUE_IF_MSG(!in_handle_arg.is_finite(), PackedInt32Array(), "A handle must be finite.");
	return _write_aspect(in_index, CONSTRAINT_CONTROL_POINTS, [&](Point &in_point) { in_point.in_handle = in_handle_arg; });
}

PackedInt32Array ContourPoints::set_out_handle(int in_index, const Vector2 &in_handle_arg) {
	RETURN_VALUE_IF_MSG(!in_handle_arg.is_finite(), PackedInt32Array(), "A handle must be finite.");
	return _write_aspect(in_index, CONSTRAINT_CONTROL_POINTS, [&](Point &in_point) { in_point.out_handle = in_handle_arg; });
}

PackedInt32Array ContourPoints::set_width(int in_index, float in_width_arg) {
	RETURN_VALUE_IF_MSG(!Math::is_finite(in_width_arg) || in_width_arg < 0.0f, PackedInt32Array(), "A width must be finite and not negative.");
	return _write_aspect(in_index, CONSTRAINT_PROPERTIES, [&](Point &in_point) { in_point.width = in_width_arg; });
}

PackedInt32Array ContourPoints::set_texture_index(int in_index, int in_texture_index) {
	RETURN_VALUE_IF_MSG(in_texture_index < 0, PackedInt32Array(), "A texture index must not be negative.");
	return _write_aspect(in_index, CONSTRAINT_PROPERTIES, [&](Point &in_point) { in_point.texture_index = in_texture_index; });
}

PackedInt32Array ContourPoints::set_flip(int in_index, bool in_flip) {
	return _write_aspect(in_index, CONSTRAINT_PROPERTIES, [&](Point &in_point) { in_point.flip = in_flip; });
}

PackedInt32Array ContourPoints::set_follow(int in_index, int in_leader, Constraint in_constraint) {
	RETURN_VALUE_IF_BAD_INDEX(in_index, points.size(), PackedInt32Array());
	RETURN_VALUE_IF_MSG(!is_valid_constraint(in_constraint), PackedInt32Array(), "A constraint must be one of the six values.");
	RETURN_VALUE_IF_MSG((in_leader >= 0) != (in_constraint != CONSTRAINT_NONE), PackedInt32Array(), "A point has a leader exactly when its constraint is not none.");
	if (in_leader >= 0) {
		RETURN_VALUE_IF_BAD_INDEX(in_leader, points.size(), PackedInt32Array());
		RETURN_VALUE_IF_MSG(_would_loop(in_index, in_leader), PackedInt32Array(), "A point cannot follow itself, directly or through other points.");
	}
	Point &point = points.write[in_index];
	point.follows = in_leader >= 0 ? in_leader : -1;
	point.constraint = in_constraint;
	emit_changed();
	return PackedInt32Array({ in_index });
}

PackedVector2Array ContourPoints::get_outline(int in_max_stages, float in_tolerance) const {
	Ref<Curve2D> curve;
	curve.instantiate();
	for (const Point &point : points) {
		curve->add_point(point.position, point.in_handle, point.out_handle);
	}
	if (closed) {
		curve->add_point(points[0].position, points[0].in_handle, points[0].out_handle);
	}
	return curve->tessellate(in_max_stages, in_tolerance);
}

Dictionary ContourPoints::get_data() const {
	PackedVector2Array positions;
	PackedVector2Array in_handles;
	PackedVector2Array out_handles;
	PackedFloat32Array widths;
	PackedInt32Array texture_indices;
	PackedByteArray flips;
	PackedByteArray constraints;
	PackedInt32Array follows;
	for (const Point &point : points) {
		positions.push_back(point.position);
		in_handles.push_back(point.in_handle);
		out_handles.push_back(point.out_handle);
		widths.push_back(point.width);
		texture_indices.push_back(point.texture_index);
		flips.push_back(point.flip ? 1 : 0);
		constraints.push_back(point.constraint);
		follows.push_back(point.follows);
	}
	Dictionary data;
	data["positions"] = positions;
	data["in_handles"] = in_handles;
	data["out_handles"] = out_handles;
	data["widths"] = widths;
	data["texture_indices"] = texture_indices;
	data["flips"] = flips;
	data["constraints"] = constraints;
	data["follows"] = follows;
	data["closed"] = closed;
	return data;
}

bool ContourPoints::_has_sane_values(const Point &in_point) {
	if (!in_point.position.is_finite() || !in_point.in_handle.is_finite() || !in_point.out_handle.is_finite()) {
		return false;
	}
	return Math::is_finite(in_point.width) && in_point.width >= 0.0f && in_point.texture_index >= 0;
}

bool ContourPoints::_has_valid_link(const Point &in_point, int in_count) {
	const bool in_range = in_point.follows >= -1 && in_point.follows < in_count;
	return in_range && (in_point.follows >= 0) == (in_point.constraint != CONSTRAINT_NONE);
}

// Each point has one leader, so a walk from every point either ends or meets
// a point of its own walk. Three marks keep the whole check linear.
bool ContourPoints::_has_follow_cycle(const Vector<Point> &in_points_arg) {
	enum Mark : uint8_t {
		UNSEEN,
		ON_WALK,
		CLEAR,
	};
	Vector<uint8_t> marks;
	marks.resize_initialized(in_points_arg.size());
	uint8_t *mark = marks.ptrw();
	for (int start = 0; start < in_points_arg.size(); start++) {
		int at = start;
		while (at >= 0 && mark[at] == UNSEEN) {
			mark[at] = ON_WALK;
			at = in_points_arg[at].follows;
		}
		if (at >= 0 && mark[at] == ON_WALK) {
			return true;
		}
		for (at = start; at >= 0 && mark[at] == ON_WALK; at = in_points_arg[at].follows) {
			mark[at] = CLEAR;
		}
	}
	return false;
}

bool ContourPoints::_parse(const Dictionary &in_data_arg, Vector<Point> &out_points_arg, bool &out_closed) {
	static const char *const KEYS[] = { "positions", "in_handles", "out_handles", "widths", "texture_indices", "flips", "constraints", "follows", "closed" };
	for (const char *key : KEYS) {
		if (!in_data_arg.has(key)) {
			return false;
		}
	}
	const PackedVector2Array positions = in_data_arg["positions"];
	const PackedVector2Array in_handles = in_data_arg["in_handles"];
	const PackedVector2Array out_handles = in_data_arg["out_handles"];
	const PackedFloat32Array widths = in_data_arg["widths"];
	const PackedInt32Array texture_indices = in_data_arg["texture_indices"];
	const PackedByteArray flips = in_data_arg["flips"];
	const PackedByteArray constraints = in_data_arg["constraints"];
	const PackedInt32Array follows = in_data_arg["follows"];
	const int count = positions.size();
	if (!has_size(count, { in_handles.size(), out_handles.size(), widths.size(), texture_indices.size(), flips.size(), constraints.size(), follows.size() })) {
		return false;
	}
	out_points_arg.resize(count);
	Point *parsed = out_points_arg.ptrw();
	for (int i = 0; i < count; i++) {
		if (!is_valid_constraint(constraints[i])) {
			return false;
		}
		parsed[i] = { positions[i], in_handles[i], out_handles[i], widths[i], texture_indices[i], flips[i] != 0, Constraint(constraints[i]), follows[i] };
		if (!_has_sane_values(parsed[i]) || !_has_valid_link(parsed[i], count)) {
			return false;
		}
	}
	out_closed = in_data_arg["closed"];
	return (!out_closed || count >= MIN_CLOSED_POINTS) && !_has_follow_cycle(out_points_arg);
}

void ContourPoints::set_data(const Dictionary &in_data_arg) {
	Vector<Point> parsed;
	bool parsed_closed = false;
	RETURN_IF_MSG(!_parse(in_data_arg, parsed, parsed_closed), "The point data breaks a rule of the list.");
	points = parsed;
	closed = parsed_closed;
	emit_changed();
}

void ContourPoints::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_point_count"), &ContourPoints::get_point_count);
	ClassRegistry::bind_method(D_METHOD("is_closed"), &ContourPoints::is_closed);
	ClassRegistry::bind_method(D_METHOD("get_position", "index"), &ContourPoints::get_position);
	ClassRegistry::bind_method(D_METHOD("get_in_handle", "index"), &ContourPoints::get_in_handle);
	ClassRegistry::bind_method(D_METHOD("get_out_handle", "index"), &ContourPoints::get_out_handle);
	ClassRegistry::bind_method(D_METHOD("get_width", "index"), &ContourPoints::get_width);
	ClassRegistry::bind_method(D_METHOD("get_texture_index", "index"), &ContourPoints::get_texture_index);
	ClassRegistry::bind_method(D_METHOD("is_flipped", "index"), &ContourPoints::is_flipped);
	ClassRegistry::bind_method(D_METHOD("get_constraint", "index"), &ContourPoints::get_constraint);
	ClassRegistry::bind_method(D_METHOD("get_follows", "index"), &ContourPoints::get_follows);

	ClassRegistry::bind_method(D_METHOD("set_closed", "closed"), &ContourPoints::set_closed);
	ClassRegistry::bind_method(D_METHOD("add_point", "position"), &ContourPoints::add_point);
	ClassRegistry::bind_method(D_METHOD("insert_point", "index", "position"), &ContourPoints::insert_point);
	ClassRegistry::bind_method(D_METHOD("remove_point", "index"), &ContourPoints::remove_point);
	ClassRegistry::bind_method(D_METHOD("move_point", "index", "delta"), &ContourPoints::move_point);
	ClassRegistry::bind_method(D_METHOD("set_in_handle", "index", "handle"), &ContourPoints::set_in_handle);
	ClassRegistry::bind_method(D_METHOD("set_out_handle", "index", "handle"), &ContourPoints::set_out_handle);
	ClassRegistry::bind_method(D_METHOD("set_width", "index", "width"), &ContourPoints::set_width);
	ClassRegistry::bind_method(D_METHOD("set_texture_index", "index", "texture_index"), &ContourPoints::set_texture_index);
	ClassRegistry::bind_method(D_METHOD("set_flip", "index", "flip"), &ContourPoints::set_flip);
	ClassRegistry::bind_method(D_METHOD("set_follow", "index", "leader", "constraint"), &ContourPoints::set_follow);

	ClassRegistry::bind_method(D_METHOD("get_outline", "max_stages", "tolerance_degrees"), &ContourPoints::get_outline, DEFVAL(5), DEFVAL(4.0f));
	ClassRegistry::bind_method(D_METHOD("set_data", "data"), &ContourPoints::set_data);
	ClassRegistry::bind_method(D_METHOD("get_data"), &ContourPoints::get_data);

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE), "set_data", "get_data");

	BIND_ENUM_VALUE(CONSTRAINT_NONE);
	BIND_ENUM_VALUE(CONSTRAINT_AXIS_X);
	BIND_ENUM_VALUE(CONSTRAINT_AXIS_Y);
	BIND_ENUM_VALUE(CONSTRAINT_CONTROL_POINTS);
	BIND_ENUM_VALUE(CONSTRAINT_PROPERTIES);
	BIND_ENUM_VALUE(CONSTRAINT_ALL);
}
