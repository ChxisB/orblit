/**************************************************************************/
/*  entity_spatial_grid_math.h                                            */

#pragma once

#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/math/vector3.h"

// The lines of the editor grid. Nothing here reads the scene or draws.
namespace EntityGridMath {

struct Settings {
	// Number of lines on each side of the center line.
	int line_count = 0;
	// How many small cells make one cell of the next division level.
	int primary_steps = 10;
	real_t division_bias = 0;
	int division_min = 0;
	int division_max = 0;
	Color primary_color;
	Color secondary_color;
	// The origin axes are drawn separately, so lines that lie on them are left out.
	bool skip_origin_lines = false;
};

struct CameraView {
	Vector3 position;
	// Where the camera looks. Only used when the projection is orthogonal.
	Vector3 direction;
	real_t ortho_size = 1.0;
	bool orthogonal = false;
};

struct PlaneGrid {
	Vector<Vector3> points;
	Vector<Color> colors;
	Vector<Vector3> normals;
	// The distance at which the shader fades the lines out.
	real_t fade_distance = 0;
	// The camera position after an orthogonal camera was moved onto this plane.
	Vector3 camera_position;
};

struct DivisionRange {
	int min_level = 0;
	int max_level = 0;
};

// The levels are counted in tens. A different step count changes the base of the logarithm.
// The cast back to int cuts towards zero.
DivisionRange rescale_division_range(int in_min_level, int in_max_level, int in_primary_steps);

// The grid on the plane that is perpendicular to the axis (in_axis + 2) % 3.
PlaneGrid build_plane_grid(int in_axis, const Settings &in_settings, const CameraView &in_view);

} // namespace EntityGridMath
