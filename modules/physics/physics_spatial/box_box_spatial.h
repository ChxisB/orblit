/**************************************************************************/
/*  box_box_spatial.h                                                        */

#pragma once

#include "core/math/transform_spatial.h"

// Box against box. A pile is mostly boxes, and the generic shape test pays for shapes a box does not have.
class OrblitBoxBox3D final {
public:
	// Fifteen axes can part two boxes: three faces of each and nine edge pairs.
	static constexpr uint8_t AXIS_COUNT = 15;

	// A box shape seen through a transform: its center, its unit axes and its half size along each.
	struct Box {
		Vector3 center;
		Vector3 axes[3];
		Vector3 half_extents;

		Box(const Transform3D &in_transform, const Vector3 &in_half_extents);

		// A sheared or flattened transform turns the box into a shape this test does not cover.
		[[nodiscard]] bool is_orthogonal() const;
	};

	// The points of a touching pair. Each point sits on the surface of A and of B, and the normal runs from A to B.
	struct Manifold {
		static constexpr int MAX_POINTS = 8;

		Vector3 on_A[MAX_POINTS];
		Vector3 on_B[MAX_POINTS];
		real_t depth[MAX_POINTS] = {};
		Vector3 normal;
		int count = 0;
		bool touching = false;
	};

	// Finds the points where the boxes lie closer than in_margin. out_separating_axis is tried first and holds the axis
	// that parted the boxes last. Most pairs in a pile are near but apart, and that axis usually still parts them.
	static void collide(const Box &in_A, const Box &in_B, real_t in_margin, uint8_t &out_separating_axis, Manifold &out_manifold);
};
