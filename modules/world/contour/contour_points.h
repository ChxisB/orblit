/**************************************************************************/
/*  contour_points.h                                                      */

#pragma once

#include "core/io/resource.h"
#include "core/variant/binder_common.h"

// The point list of a shape and the rules that keep it valid. A point has a
// position, two handles relative to it, a width, a texture index and a flip.
// A point may follow one leader. Its constraint says what it takes from the
// leader and what it may no longer change by itself.
//
// Every change returns the indices of the points it touched, in order. An
// empty result means nothing changed, because the change was refused or a
// constraint blocked it.
// F5 exception: a constraint can move points the caller never named, and the
// editor must redraw each one, so a change answers with what it touched.
class ContourPoints : public Resource {
	ORBLIT_CLASS(ContourPoints, Resource);

public:
	// The values are bits. A point holds one of these six.
	enum Constraint {
		CONSTRAINT_NONE = 0,
		CONSTRAINT_AXIS_X = 1,
		CONSTRAINT_AXIS_Y = 2,
		CONSTRAINT_CONTROL_POINTS = 4,
		CONSTRAINT_PROPERTIES = 8,
		CONSTRAINT_ALL = 15,
	};

private:
	struct Point {
		Vector2 position;
		Vector2 in_handle;
		Vector2 out_handle;
		float width = 1.0f;
		int texture_index = 0;
		bool flip = false;
		Constraint constraint = CONSTRAINT_NONE;
		int follows = -1;
	};

	Vector<Point> points;
	bool closed = false;

	static bool _parse(const Dictionary &in_data_arg, Vector<Point> &out_points_arg, bool &out_closed);
	static bool _has_sane_values(const Point &in_point);
	static bool _has_valid_link(const Point &in_point, int in_count);
	static bool _has_follow_cycle(const Vector<Point> &in_points_arg);

	PackedInt32Array _span(int in_first, int in_last) const;
	Vector<int> _find_followers(int in_leader) const;
	// True when a point that followed in_leader would lead back to in_index.
	bool _would_loop(int in_index, int in_leader) const;

	// Writes one aspect of a point, then copies it to every follower that
	// carries that aspect.
	template <typename Write>
	PackedInt32Array _write_aspect(int in_index, Constraint in_aspect, const Write &in_write);

protected:
	static void register_members();

public:
	int get_point_count() const;
	bool is_closed() const;
	Vector2 get_position(int in_index) const;
	Vector2 get_in_handle(int in_index) const;
	Vector2 get_out_handle(int in_index) const;
	float get_width(int in_index) const;
	int get_texture_index(int in_index) const;
	bool is_flipped(int in_index) const;
	Constraint get_constraint(int in_index) const;
	// The index of the leader, or -1.
	int get_follows(int in_index) const;

	// A list of fewer than three points cannot close.
	PackedInt32Array set_closed(bool in_closed);

	PackedInt32Array add_point(const Vector2 &in_position);
	PackedInt32Array insert_point(int in_index, const Vector2 &in_position);
	// Followers of the removed point are detached.
	PackedInt32Array remove_point(int in_index);

	// Moves a point by an offset. Followers take the part of it their
	// constraint carries.
	PackedInt32Array move_point(int in_index, const Vector2 &in_delta_arg);

	PackedInt32Array set_in_handle(int in_index, const Vector2 &in_handle_arg);
	PackedInt32Array set_out_handle(int in_index, const Vector2 &in_handle_arg);
	PackedInt32Array set_width(int in_index, float in_width_arg);
	PackedInt32Array set_texture_index(int in_index, int in_texture_index);
	PackedInt32Array set_flip(int in_index, bool in_flip);

	// A point has a leader exactly when its constraint is not none. A
	// constraint carries later changes. It does not move the point now.
	PackedInt32Array set_follow(int in_index, int in_leader, Constraint in_constraint);

	// The curve through the points, cut into straight pieces. A closed list
	// ends on its first point.
	PackedVector2Array get_outline(int in_max_stages = 5, float in_tolerance = 4.0f) const;

	// Arrays of one value for each point. A load that breaks a rule is
	// refused and leaves the list as it was.
	void set_data(const Dictionary &in_data_arg);
	Dictionary get_data() const;
};

DECLARE_VARIANT_ENUM(ContourPoints::Constraint);
