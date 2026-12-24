/**************************************************************************/
/*  area_pull_spatial.h                                                   */

#pragma once

#include "area_spatial.h"

// One quantity that areas add to, highest priority first. A replacing area closes it.
template <typename T>
struct OrblitAreaSum3D {
	T total = T();
	bool closed = false;

	void blend(PS3DE::AreaSpaceOverrideMode in_mode, const T &in_share) {
		switch (in_mode) {
			case PS3DE::AREA_SPACE_OVERRIDE_COMBINE:
			case PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE:
				total += in_share;
				break;
			case PS3DE::AREA_SPACE_OVERRIDE_REPLACE:
			case PS3DE::AREA_SPACE_OVERRIDE_REPLACE_COMBINE:
				total = in_share;
				break;
			default:
				return;
		}
		closed = in_mode == PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE || in_mode == PS3DE::AREA_SPACE_OVERRIDE_REPLACE;
	}
};

// The gravity and damping a body takes from the areas it is in, for one step.
struct OrblitAreaPull3D {
	// Area gravity can point at a place, so it depends on where the body is.
	Vector3 position;
	OrblitAreaSum3D<Vector3> gravity;
	OrblitAreaSum3D<real_t> linear_damp;
	OrblitAreaSum3D<real_t> angular_damp;

	explicit OrblitAreaPull3D(const Vector3 &in_position) :
			position(in_position) {}

	[[nodiscard]] bool is_complete() const { return gravity.closed && linear_damp.closed && angular_damp.closed; }

	// Takes what this area gives to the sums that are still open.
	void blend(const OrblitArea3D &in_area);
	// Adds the default area of the space to every sum that is still open, and closes it.
	void finish_with(const OrblitArea3D *default_area);
};
