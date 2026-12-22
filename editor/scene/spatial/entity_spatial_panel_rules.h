/**************************************************************************/
/*  entity_spatial_panel_rules.h                                          */

#pragma once

#include "core/containers/vector.h"
#include "core/math/aabb.h"
#include "core/math/color.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"

// The choices behind the toolbar and the popups of the 3D editor: how the viewports are arranged, which
// texture quality is which pair of levels, how the preview sun is aimed, and where a node lands on the floor.
// Nothing here reads the scene or a widget.
namespace EntityPanelRules {

// The order is the order of the entries in the View menu.
enum class ViewLayout {
	ONE,
	TWO,
	TWO_ALT,
	THREE,
	THREE_ALT,
	FOUR,
};

constexpr int VIEW_LAYOUT_COUNT = 6;

// The number a layout has in the saved editor state.
int get_layout_state_code(ViewLayout in_layout);

// False when the code names no layout.
bool find_layout_for_state_code(int in_code, ViewLayout &r_layout);

int get_layout_viewport_count(ViewLayout in_layout);

// The viewport that was used last, or the first one when a layout hides it.
int clamp_last_used_viewport(ViewLayout in_layout, int in_last_used);

struct LodRange {
	int min_lod = 0;
	int max_lod = 0;
};

constexpr int TEXTURE_PRESET_COUNT = 6;

// Presets run from very low (0) to max (5). False when the number is no preset.
bool find_texture_preset_lods(int in_preset, LodRange &r_range);

// The preset that has exactly these levels, or -1.
int find_texture_preset(int in_min_lod, int in_max_lod);

// The sun is stored as two angles in radians. The sliders show degrees.
double get_sun_altitude_degrees(const Vector2 &in_rotation);
double get_sun_azimuth_degrees(const Vector2 &in_rotation);
Vector2 get_sun_rotation(double in_altitude_degrees, double in_azimuth_degrees);

// Dragging in the sun circle turns the sun. The altitude stops at straight up and down.
Vector2 drag_sun_rotation(const Vector2 &in_rotation, const Vector2 &in_mouse_motion, real_t in_scale);

// The color at the horizon of the preview sky. It is the middle of sky and ground, pulled halfway to gray.
Color get_horizon_color(const Color &in_sky, const Color &in_ground);

struct ShapeBounds {
	bool valid = false;
	AABB bounds;
};

struct FloorProbe {
	// A point above the node, from which a ray looks for the floor.
	Vector3 from;
	// How far the node origin sits above the bottom of what was measured.
	real_t origin_height = 0;
};

// Collision shapes count before visual bounds, and the origin counts last. The bounds are in world space.
// Quirk: when the first collision shape has no shape but a later one has, the world origin joins the bounds.
FloorProbe plan_floor_probe(const Vector<ShapeBounds> &in_collision, const Vector<AABB> &in_visual, const Vector3 &in_origin);

} // namespace EntityPanelRules
