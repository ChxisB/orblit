/**************************************************************************/
/*  entity_spatial_panel_rules.cpp                                        */

#include "editor/scene/spatial/entity_spatial_panel_rules.h"

#include "core/math/math_funcs.h"

namespace EntityPanelRules {

namespace {

struct LayoutInfo {
	ViewLayout layout;
	int state_code;
	int viewport_count;
};

// Older saved states count the plain layouts first and the alternate ones after them.
const LayoutInfo LAYOUTS[VIEW_LAYOUT_COUNT] = {
	{ ViewLayout::ONE, 1, 1 },
	{ ViewLayout::TWO, 2, 2 },
	{ ViewLayout::TWO_ALT, 5, 2 },
	{ ViewLayout::THREE, 3, 3 },
	{ ViewLayout::THREE_ALT, 6, 3 },
	{ ViewLayout::FOUR, 4, 4 },
};

const LayoutInfo &layout_info(ViewLayout in_layout) {
	return LAYOUTS[static_cast<int>(in_layout)];
}

// Level pairs of the texture presets, from very low to max.
const LodRange TEXTURE_PRESETS[TEXTURE_PRESET_COUNT] = {
	{ 4, 8 },
	{ 3, 7 },
	{ 2, 6 },
	{ 1, 5 },
	{ 0, 4 },
	{ 0, 0 },
};

// The middle of the bounds on the ground plane, at the height of their lowest side.
Vector3 footprint_center(const AABB &in_bounds) {
	return in_bounds.position + in_bounds.size * Vector3(0.5, 0.0, 0.5);
}

} // namespace

int get_layout_state_code(ViewLayout in_layout) {
	return layout_info(in_layout).state_code;
}

bool find_layout_for_state_code(int in_code, ViewLayout &r_layout) {
	for (const LayoutInfo &info : LAYOUTS) {
		if (info.state_code == in_code) {
			r_layout = info.layout;
			return true;
		}
	}
	return false;
}

int get_layout_viewport_count(ViewLayout in_layout) {
	return layout_info(in_layout).viewport_count;
}

int clamp_last_used_viewport(ViewLayout in_layout, int in_last_used) {
	return in_last_used >= get_layout_viewport_count(in_layout) ? 0 : in_last_used;
}

bool find_texture_preset_lods(int in_preset, LodRange &r_range) {
	if (in_preset < 0 || in_preset >= TEXTURE_PRESET_COUNT) {
		return false;
	}
	r_range = TEXTURE_PRESETS[in_preset];
	return true;
}

int find_texture_preset(int in_min_lod, int in_max_lod) {
	for (int i = 0; i < TEXTURE_PRESET_COUNT; i++) {
		if (TEXTURE_PRESETS[i].min_lod == in_min_lod && TEXTURE_PRESETS[i].max_lod == in_max_lod) {
			return i;
		}
	}
	return -1;
}

double get_sun_altitude_degrees(const Vector2 &in_rotation) {
	return -Math::rad_to_deg(in_rotation.x);
}

double get_sun_azimuth_degrees(const Vector2 &in_rotation) {
	return 180.0 - Math::rad_to_deg(in_rotation.y);
}

Vector2 get_sun_rotation(double in_altitude_degrees, double in_azimuth_degrees) {
	return Vector2(Math::deg_to_rad(-in_altitude_degrees), Math::deg_to_rad(180.0 - in_azimuth_degrees));
}

Vector2 drag_sun_rotation(const Vector2 &in_rotation, const Vector2 &in_mouse_motion, real_t in_scale) {
	Vector2 turned = in_rotation;
	turned.x += in_mouse_motion.y * (0.02 * in_scale);
	turned.y -= in_mouse_motion.x * (0.02 * in_scale);
	turned.x = CLAMP(turned.x, -Math::TAU / 4, Math::TAU / 4);
	return turned;
}

Color get_horizon_color(const Color &in_sky, const Color &in_ground) {
	const Color middle = in_sky.lerp(in_ground, 0.5);
	const float gray = middle.get_luminance() * 3.333;
	return middle.lerp(Color(gray, gray, gray), 0.5);
}

FloorProbe plan_floor_probe(const Vector<ShapeBounds> &in_collision, const Vector<AABB> &in_visual, const Vector3 &in_origin) {
	FloorProbe probe;
	bool measured = false;

	if (!in_collision.is_empty()) {
		// The first entry starts the bounds. A later one grows them, even if the first had no shape.
		AABB merged;
		if (in_collision[0].valid) {
			merged = in_collision[0].bounds;
			measured = true;
		}
		for (int i = 1; i < in_collision.size(); i++) {
			if (in_collision[i].valid) {
				merged.merge_with(in_collision[i].bounds);
				measured = true;
			}
		}
		if (measured) {
			probe.from = footprint_center(merged);
			probe.origin_height = probe.from.y - in_origin.y;
		}
	}

	if (!measured && !in_visual.is_empty()) {
		AABB merged = in_visual[0];
		for (const AABB &bounds : in_visual) {
			merged.merge_with(bounds);
		}
		probe.from = footprint_center(merged);
		probe.origin_height = probe.from.y - in_origin.y;
	} else if (!measured) {
		probe.from = in_origin;
	}

	// The extra height keeps the ray from starting under a floor the node already stands on.
	probe.from = probe.from + Vector3(0.0, 1, 0.0);
	return probe;
}

} // namespace EntityPanelRules
