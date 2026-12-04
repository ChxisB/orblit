/**************************************************************************/
/*  math_fieldwise.cpp                                                    */

#ifdef DEBUG_ENABLED

#include "math_fieldwise.h"

namespace {

// The position of a one letter field among in_letters, or -1.
int find_field(const String &in_field, const char *in_letters) {
	return in_field.length() == 1 ? String(in_letters).find_char(in_field[0]) : -1;
}

// The positions of a two letter field's letters, each -1 if it is not there.
Vector2i find_pair(const String &in_field, const char *in_first, const char *in_second) {
	if (in_field.length() != 2) {
		return Vector2i(-1, -1);
	}
	return Vector2i(String(in_first).find_char(in_field[0]), String(in_second).find_char(in_field[1]));
}

bool is_pair(const Vector2i &in_pair) {
	return in_pair.x >= 0 && in_pair.y >= 0;
}

// Each of these returns the target with the named component taken from the
// source. A name the type lacks leaves the target as it was.

template <typename T>
Variant with_axis(const Variant &in_target, const Variant &in_source, int in_axis) {
	T target = in_target;
	if (in_axis >= 0) {
		const T source = in_source;
		target[in_axis] = source[in_axis];
	}
	return target;
}

// x and y are the position, w and h the size.
template <typename T>
Variant with_rect_side(const Variant &in_target, const Variant &in_source, const String &in_field) {
	T target = in_target;
	const T source = in_source;
	const int side = find_field(in_field, "xywh");
	if (side >= 2) {
		target.size[side - 2] = source.size[side - 2];
	} else if (side >= 0) {
		target.position[side] = source.position[side];
	}
	return target;
}

Variant with_plane_part(const Variant &in_target, const Variant &in_source, const String &in_field) {
	Plane target = in_target;
	const Plane source = in_source;
	const int part = find_field(in_field, "xyzd");
	if (part == 3) {
		target.d = source.d;
	} else if (part >= 0) {
		target.normal[part] = source.normal[part];
	}
	return target;
}

// p or s for position or size, then the axis.
Variant with_box_side(const Variant &in_target, const Variant &in_source, const String &in_field) {
	AABB target = in_target;
	const AABB source = in_source;
	const Vector2i at = find_pair(in_field, "ps", "xyz");
	if (is_pair(at)) {
		Vector3 &side = at.x == 0 ? target.position : target.size;
		side[at.y] = (at.x == 0 ? source.position : source.size)[at.y];
	}
	return target;
}

// The column, then the row. The third column is the origin.
Variant with_cell_2d(const Variant &in_target, const Variant &in_source, const String &in_field) {
	Transform2D target = in_target;
	const Transform2D source = in_source;
	const Vector2i at = find_pair(in_field, "xyo", "xy");
	if (is_pair(at)) {
		target.columns[at.x][at.y] = source.columns[at.x][at.y];
	}
	return target;
}

// The row, then the column.
Variant with_basis_cell(const Variant &in_target, const Variant &in_source, const String &in_field) {
	Basis target = in_target;
	const Basis source = in_source;
	const Vector2i at = find_pair(in_field, "xyz", "xyz");
	if (is_pair(at)) {
		target.rows[at.x][at.y] = source.rows[at.x][at.y];
	}
	return target;
}

// A basis cell, or an axis of the origin followed by o.
Variant with_cell_3d(const Variant &in_target, const Variant &in_source, const String &in_field) {
	Transform3D target = in_target;
	const Transform3D source = in_source;
	const Vector2i at = find_pair(in_field, "xyz", "xyzo");
	if (!is_pair(at)) {
		return target;
	}
	if (at.y == 3) {
		target.origin[at.x] = source.origin[at.x];
	} else {
		target.basis.rows[at.x][at.y] = source.basis.rows[at.x][at.y];
	}
	return target;
}

// The column then the component, or a component of the last column
// followed by o.
Variant with_projection_cell(const Variant &in_target, const Variant &in_source, const String &in_field) {
	Projection target = in_target;
	const Projection source = in_source;
	const Vector2i at = find_pair(in_field, "xyzw", "xyzwo");
	if (!is_pair(at)) {
		return target;
	}
	if (at.y == 4) {
		target.columns[3][at.x] = source.columns[3][at.x];
	} else if (at.x < 3) {
		target.columns[at.x][at.y] = source.columns[at.x][at.y];
	}
	return target;
}

} // namespace

Variant fieldwise_assign(const Variant &in_target, const Variant &in_source, const String &in_field) {
	RETURN_VALUE_IF(in_target.get_type() != in_source.get_type(), in_target);

	switch (in_source.get_type()) {
		case Variant::VECTOR2:
			return with_axis<Vector2>(in_target, in_source, find_field(in_field, "xy"));
		case Variant::VECTOR2I:
			return with_axis<Vector2i>(in_target, in_source, find_field(in_field, "xy"));
		case Variant::VECTOR3:
			return with_axis<Vector3>(in_target, in_source, find_field(in_field, "xyz"));
		case Variant::VECTOR3I:
			return with_axis<Vector3i>(in_target, in_source, find_field(in_field, "xyz"));
		case Variant::VECTOR4:
			return with_axis<Vector4>(in_target, in_source, find_field(in_field, "xyzw"));
		case Variant::VECTOR4I:
			return with_axis<Vector4i>(in_target, in_source, find_field(in_field, "xyzw"));
		case Variant::QUATERNION:
			return with_axis<Quaternion>(in_target, in_source, find_field(in_field, "xyzw"));
		case Variant::RECT2:
			return with_rect_side<Rect2>(in_target, in_source, in_field);
		case Variant::RECT2I:
			return with_rect_side<Rect2i>(in_target, in_source, in_field);
		case Variant::PLANE:
			return with_plane_part(in_target, in_source, in_field);
		case Variant::AABB:
			return with_box_side(in_target, in_source, in_field);
		case Variant::TRANSFORM2D:
			return with_cell_2d(in_target, in_source, in_field);
		case Variant::BASIS:
			return with_basis_cell(in_target, in_source, in_field);
		case Variant::TRANSFORM3D:
			return with_cell_3d(in_target, in_source, in_field);
		case Variant::PROJECTION:
			return with_projection_cell(in_target, in_source, in_field);
		default:
			RETURN_VALUE_AFTER_ERROR(in_target);
	}
}

#endif // DEBUG_ENABLED
