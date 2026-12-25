/**************************************************************************/
/*  ground_grass.h                                                        */

#pragma once

#include "core/containers/local_vector.h"
#include "core/io/resource.h"
#include "core/math/color.h"
#include "core/math/vector2.h"
#include "core/math/vector3i.h"
#include "core/variant/variant.h"

// The grass a Ground3D grows around the camera. Tufts sit in rings of cells,
// each ring twice as wide as the one inside it, so the far field costs as
// little as the ground at the feet.
class GroundGrass final : public Resource {
	ORBLIT_CLASS(GroundGrass, Resource);

	float density = 20.0f;
	float range = 80.0f;
	float blade_height = 0.35f;
	float blade_width = 0.04f;
	Color base_color = Color(0.1f, 0.18f, 0.04f);
	Color tip_color = Color(0.45f, 0.56f, 0.17f);
	Vector<int> slots;
	float max_slope = 40.0f;
	Vector2 wind = Vector2(0.28f, 0.1f);
	float push_radius = 0.8f;

	void _append_ring(int in_ring, LocalVector<Vector3i> &out_cells) const;

protected:
	static void register_members();

public:
	// The radius of the first ring. Each later ring reaches twice as far.
	static constexpr float NEAR_RANGE = 10.0f;
	// The outer share of a ring where it cross fades with the next one.
	static constexpr float RING_FADE = 0.15f;

	// Tufts for each square meter at the feet.
	void set_density(float in_density);
	float get_density() const { return density; }
	// How far out grass grows.
	void set_range(float in_range);
	float get_range() const { return range; }
	void set_blade_height(float in_height);
	float get_blade_height() const { return blade_height; }
	void set_blade_width(float in_width);
	float get_blade_width() const { return blade_width; }
	void set_base_color(const Color &in_color);
	Color get_base_color() const { return base_color; }
	void set_tip_color(const Color &in_color);
	Color get_tip_color() const { return tip_color; }
	// The palette slots that grow grass. Empty means all of them.
	void set_slots(const Vector<int> &in_slots);
	Vector<int> get_slots() const { return slots; }
	// Grass stops where the ground is steeper than this, in degrees.
	void set_max_slope(float in_degrees);
	float get_max_slope() const { return max_slope; }
	// Which way the wind blows on the XZ plane. Its length is how hard.
	void set_wind(const Vector2 &in_wind);
	Vector2 get_wind() const { return wind; }
	// How far from an entity of the grass_push group the blades part.
	void set_push_radius(float in_radius);
	float get_push_radius() const { return push_radius; }

	// One bit for each slot that grows grass.
	uint32_t get_slot_mask() const;
	// The width of a cell of the first ring.
	float get_spacing() const;
	int get_ring_count() const;
	float get_ring_radius(int in_ring) const;
	// Every cell a tuft is drawn for, as (x, z, ring). The x and z count from
	// the grid corner nearest the camera in that ring.
	LocalVector<Vector3i> make_cells() const;
};
