/**************************************************************************/
/*  line_builder.h                                                        */

#pragma once

#include "scene/planar/line_planar.h"

// Turns a polyline and its style into the triangles that Line2D draws.
//
// Fill in the input fields, call build(), then read the output arrays. build() adds to the
// output arrays. Only a line with fewer than two points clears them first. Use a new builder
// for every mesh.
class LineBuilder {
public:
	Vector<Vector2> points;
	Line2D::LineJointMode joint_mode = Line2D::LINE_JOINT_SHARP;
	Line2D::LineCapMode begin_cap_mode = Line2D::LINE_CAP_NONE;
	Line2D::LineCapMode end_cap_mode = Line2D::LINE_CAP_NONE;
	bool closed = false;
	float width = 10.0;
	Curve *curve = nullptr;
	Color default_color = Color(0.4, 0.5, 1);
	Gradient *gradient = nullptr;
	Line2D::LineTextureMode texture_mode = Line2D::LineTextureMode::LINE_TEXTURE_NONE;
	float sharp_limit = 2.f;
	int round_precision = 8;
	float tile_aspect = 1.f; // Texture width divided by height.

	Vector<Vector2> vertices;
	Vector<Color> colors;
	Vector<Vector2> uvs;
	Vector<int> indices;

	void build();

private:
	// The two edges of the line. Every vertex of the triangle strip lies on one of them.
	enum Side {
		UP = 0,
		DOWN = 1
	};

	// One end of a strip segment: where its two edges stop, and the color and texture
	// column they carry.
	struct StripEnd {
		Vector2 up;
		Vector2 down;
		Color color;
		float uv_x = 0.f;
	};

	// Where the walk along the polyline stands: the last point reached, the direction it was
	// reached in, and everything measured on the way.
	struct Walk {
		float half_width = 0.f;
		float width_factor = 1.f; // The width curve at the current distance.
		float scaled_half_width = 0.f;
		float total_length = 0.f;
		float distance = 0.f;
		bool is_loop = false;
		bool uses_gradient = false;
		bool uses_curve = false;
		bool measures_distance = false;
		Vector2 position;
		Vector2 forward;
		Vector2 normal;
		Color color;
		// Where a closed line's first joint ended. The last segment reconnects to it.
		Vector2 first_up;
		Vector2 first_down;
		bool first_joint_is_sharp = false;
	};

	// The corner between the segment just walked and the next one.
	struct Joint {
		Vector2 position;
		Vector2 forward; // Direction of the next segment.
		Vector2 normal;
		Side inner_side = UP;
		bool has_miter = false; // False when the inner edges do not cross.
		Line2D::LineJointMode mode = Line2D::LINE_JOINT_SHARP;
		StripEnd body_end; // Where the segment before the corner stops.
		Vector2 next_up; // Where the segment after the corner starts.
		Vector2 next_down;
	};

	// A standalone fan of triangles that rounds off the end of a line.
	struct RoundCap {
		Vector2 center;
		Vector2 from; // First rim point, relative to the center.
		float angle_delta = 0.f;
		Color color;
		Rect2 uv_rect;
	};

	void _clear_output();
	float _measure_length() const;
	float _width_factor_at(float in_offset) const;
	float _uv_x_at(float in_distance) const;
	float _begin_cap_uv_x() const;
	Vector2 _wrapped_point(int in_index) const;

	void _begin_walk();
	void _add_begin_cap();
	void _walk_joints();
	void _move_to_point(int in_index);
	void _remember_first_joint(const Joint &in_joint);
	void _add_closing_quad(const Joint &in_joint);
	void _add_joint_fill(const Joint &in_joint, bool in_is_closing_joint);
	void _add_last_segment();
	Joint _find_joint(int in_index) const;
	void _choose_joint_outline(Joint &io_joint, const Vector2 &in_corner_up, const Vector2 &in_corner_down) const;

	void _push_vertex(const Vector2 &in_position, const Color &in_color, const Vector2 &in_uv);
	void _start_strip(const StripEnd &in_end);
	void _add_strip_quad(const StripEnd &in_end);
	void _add_strip_triangle(const Vector2 &in_outer, Side in_side);
	void _add_strip_arc(const Vector2 &in_center, float in_angle_delta, Side in_side);
	void _add_round_cap(const RoundCap &in_cap);
	void _add_cap_rim_vertex(const RoundCap &in_cap, float in_radius, float in_angle, float in_uv_angle);

	Walk _walk;
	int _strip_tail[2] = {}; // Index of the newest up and down vertices of the strip.
};
