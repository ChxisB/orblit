/**************************************************************************/
/*  surface_builder.h                                                     */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/math_funcs.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/variant/array.h"
#include "systems/rendering/rendering_system_enums.h"

// The optional stream a surface carries next to position, normal, tangent and uv.
// No generated shape needs both at once.
enum class SurfaceExtras {
	NONE,
	UV2,
	SKIN,
};

// Collects the streams of one triangle surface in plain vectors and moves them
// into a mesh array in one step. Appending to the copy on write vectors of an
// Array is slow in a loop, so the conversion waits until the surface is complete.
class SurfaceBuilder {
	LocalVector<Vector3> positions;
	LocalVector<Vector3> normals;
	LocalVector<float> tangents;
	LocalVector<Vector2> uvs;
	LocalVector<Vector2> uv2s;
	LocalVector<int> bone_indices;
	LocalVector<float> bone_weights;
	LocalVector<int> indices;
	SurfaceExtras extras;

public:
	// The estimates only size the allocations, so a wrong guess costs time and not correctness.
	SurfaceBuilder(int in_vertex_estimate, int in_index_estimate, SurfaceExtras in_extras) :
			extras(in_extras) {
		const uint32_t vertex_reserve = MAX(in_vertex_estimate, 0);
		positions.reserve(vertex_reserve);
		normals.reserve(vertex_reserve);
		tangents.reserve(vertex_reserve * 4);
		uvs.reserve(vertex_reserve);
		if (extras == SurfaceExtras::UV2) {
			uv2s.reserve(vertex_reserve);
		}
		if (extras == SurfaceExtras::SKIN) {
			bone_indices.reserve(vertex_reserve * 4);
			bone_weights.reserve(vertex_reserve * 4);
		}
		indices.reserve(MAX(in_index_estimate, 0));
	}

	// The index the next vertex will get.
	[[nodiscard]] int vertex_count() const { return positions.size(); }
	[[nodiscard]] bool has_uv2() const { return extras == SurfaceExtras::UV2; }

	// Every generated tangent has a binormal sign of +1, so only its direction is passed.
	void add_vertex(const Vector3 &in_position, const Vector3 &in_normal, const Vector3 &in_tangent, const Vector2 &in_uv) {
		positions.push_back(in_position);
		normals.push_back(in_normal);
		tangents.push_back(in_tangent.x);
		tangents.push_back(in_tangent.y);
		tangents.push_back(in_tangent.z);
		tangents.push_back(1.0);
		uvs.push_back(in_uv);
	}

	// Call right after add_vertex on a surface made with SurfaceExtras::UV2.
	void add_uv2(const Vector2 &in_uv2) { uv2s.push_back(in_uv2); }

	// Blends a vertex between two bones. Call right after add_vertex on a SKIN surface.
	void add_skin(int in_bone, int in_next_bone, float in_weight) {
		bone_indices.push_back(in_bone);
		bone_indices.push_back(in_next_bone);
		bone_indices.push_back(0);
		bone_indices.push_back(0);

		bone_weights.push_back(in_weight);
		bone_weights.push_back(1.0 - in_weight);
		bone_weights.push_back(0);
		bone_weights.push_back(0);
	}

	void add_triangle(int in_a, int in_b, int in_c) {
		indices.push_back(in_a);
		indices.push_back(in_b);
		indices.push_back(in_c);
	}

	// Two triangles over a quad. In a, b above c, d the cut runs from b to c.
	void add_quad(int in_a, int in_b, int in_c, int in_d) {
		add_triangle(in_a, in_b, in_c);
		add_triangle(in_b, in_d, in_c);
	}

	// Joins two rows of a grid that were added one after the other. A row of N
	// columns has N + 1 vertices, so the strip holds N quads.
	void add_row_strip(int in_upper_row, int in_lower_row, int in_columns) {
		for (int i = 1; i <= in_columns; i++) {
			add_quad(in_upper_row + i - 1, in_upper_row + i, in_lower_row + i - 1, in_lower_row + i);
		}
	}

	// Joins two rows that each hold two faces side by side. The vertices alternate
	// between the faces, so every second vertex belongs to the same face. Each cell
	// gets one quad per face.
	void add_paired_row_strip(int in_upper_row, int in_lower_row, int in_columns) {
		for (int i = 1; i <= in_columns; i++) {
			const int offset = i * 2;
			add_quad(in_upper_row + offset - 2, in_upper_row + offset, in_lower_row + offset - 2, in_lower_row + offset);
			add_quad(in_upper_row + offset - 1, in_upper_row + offset + 1, in_lower_row + offset - 1, in_lower_row + offset + 1);
		}
	}

	void write_arrays(Array &out_arrays) const {
		out_arrays[RenderingSystemEnums::ARRAY_VERTEX] = Vector<Vector3>(positions);
		out_arrays[RenderingSystemEnums::ARRAY_NORMAL] = Vector<Vector3>(normals);
		out_arrays[RenderingSystemEnums::ARRAY_TANGENT] = Vector<float>(tangents);
		out_arrays[RenderingSystemEnums::ARRAY_TEX_UV] = Vector<Vector2>(uvs);
		if (extras == SurfaceExtras::UV2) {
			out_arrays[RenderingSystemEnums::ARRAY_TEX_UV2] = Vector<Vector2>(uv2s);
		}
		if (extras == SurfaceExtras::SKIN) {
			out_arrays[RenderingSystemEnums::ARRAY_BONES] = Vector<int>(bone_indices);
			out_arrays[RenderingSystemEnums::ARRAY_WEIGHTS] = Vector<float>(bone_weights);
		}
		out_arrays[RenderingSystemEnums::ARRAY_INDEX] = Vector<int>(indices);
	}
};

// One step around a unit circle in the XZ plane.
struct CirclePoint {
	float fraction; // 0 at the start of the loop, 1 at its end.
	float x;
	float z;
};

// Returns in_segments + 1 points. The last point sits on the first one but keeps
// its own vertex, so the texture can wrap around the seam. It is set exactly to
// (0, 1) because sin(TAU) is not exactly zero.
inline LocalVector<CirclePoint> make_unit_circle(int in_segments) {
	LocalVector<CirclePoint> circle;
	circle.reserve(MAX(in_segments + 1, 0));
	for (int i = 0; i <= in_segments; i++) {
		const float fraction = static_cast<float>(i) / static_cast<float>(in_segments);
		if (i == in_segments) {
			circle.push_back({ fraction, 0.0, 1.0 });
		} else {
			circle.push_back({ fraction, static_cast<float>(Math::sin(fraction * Math::TAU)), static_cast<float>(Math::cos(fraction * Math::TAU)) });
		}
	}
	return circle;
}
