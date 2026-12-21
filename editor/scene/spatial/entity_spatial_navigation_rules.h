/**************************************************************************/
/*  entity_spatial_navigation_rules.h                                     */

#pragma once

#include "core/containers/vector.h"
#include "core/math/basis.h"
#include "core/math/color.h"
#include "core/math/vector2.h"
#include "core/string/ustring.h"
#include "scene/debugger/view_spatial_controller.h"

// The numbers behind the two navigation pads of the 3D viewport. Nothing here touches the scene or the theme.
namespace EntityNavigationRules {

// How hard a pad pushes the camera. The stick length is how far the stick is from the pad center.
// The result is a factor of the freelook speed and never passes the cap.
real_t get_stick_speed_factor(View3DController::NavigationMode in_mode, real_t in_stick_length, real_t in_pad_width);

// One end of a world axis, as drawn on the rotation gizmo.
struct AxisPoint {
	Vector2 screen_point;
	// Depth toward the camera. The points furthest from the camera are drawn first.
	float z_axis = -99.0;
	// 0 to 2 for +X, +Y and +Z. 3 to 5 for -X, -Y and -Z.
	int axis = -1;
	bool is_positive = true;
};

// The six axis ends, sorted back to front. An axis that looks straight at the camera is one point at the center.
Vector<AxisPoint> get_axis_points(const Basis &in_camera_basis, const Vector2 &in_center, real_t in_radius);

struct AxisPalette {
	Color fill;
	Color label;
};

// The colors of an axis end. A focused end is bright. Other ends fade with their depth, and
// the label of a negative end shows only on focus.
AxisPalette get_axis_palette(const Color &in_base, bool in_focused, bool in_positive, double in_depth);

// "X" or "-X", by the axis number modulo three.
String get_axis_label(int in_axis, bool in_positive);

} //namespace EntityNavigationRules
