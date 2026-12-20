/**************************************************************************/
/*  ground_palette.h                                                      */

#pragma once

#include "ground_slot.h"

#include "core/containers/local_vector.h"
#include "core/variant/typed_array.h"

// The textures of a ground and the rules that pick between them. A cover
// texel names a slot by its number, so a palette holds as many slots as the
// cover map has ids. One palette can serve several grounds.
class GroundPalette : public Resource {
	ORBLIT_CLASS(GroundPalette, Resource);

public:
	static constexpr int MAX_SLOTS = 32;

	enum Kind {
		KIND_ALBEDO,
		KIND_NORMAL,
	};

private:
	LocalVector<Ref<GroundSlot>> slots;
	int auto_base = 0;
	int auto_overlay = 1;
	float auto_slope = 35.0f;
	float blend_depth = 0.2f;

	void _on_slot_changed();
	int _find_size() const;

protected:
	static void register_members();

public:
	// A null entry is an empty slot. It draws as gray ground.
	void set_slots(const TypedArray<GroundSlot> &in_slots);
	TypedArray<GroundSlot> get_slots() const;
	int get_slot_count() const;

	// Where a texel has the auto flag, flat ground takes the base slot and
	// steep ground takes the overlay slot.
	void set_auto_base(int in_slot);
	int get_auto_base() const;
	void set_auto_overlay(int in_slot);
	int get_auto_overlay() const;

	// The angle, in degrees, where the ground turns from base to overlay.
	void set_auto_slope(float in_degrees);
	float get_auto_slope() const;

	// How far the heights of two textures reach into each other, from 0 to 1.
	// A small value keeps a hard edge along the peaks of the upper texture.
	void set_blend_depth(float in_depth);
	float get_blend_depth() const;

	// One image for each slot, all of one square size taken from the first
	// texture found, of either kind. Every image is RGBA8 with mipmaps. A
	// missing texture is a gray layer for albedo and a flat layer for normal.
	// Empty when no slot has a texture at all.
	Vector<Ref<Image>> make_images(Kind in_kind) const;

	// MAX_SLOTS values, so the shader can index them by slot number.
	Vector<float> get_repeat_lengths() const;
};
