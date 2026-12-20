/**************************************************************************/
/*  ground_brush.h                                                        */

#pragma once

#include "cover_texel.h"

#include "core/object/ref_counted.h"
#include "core/variant/binder_common.h"

// A brush is a pure function over one texel. It holds no state besides its
// settings, and it reads no clock and no random number. Ground3D walks the
// texels and asks the brush what each one becomes.
class GroundBrush : public RefCounted {
	ORBLIT_CLASS(GroundBrush, RefCounted);

public:
	enum Mode {
		MODE_RAISE,
		MODE_LOWER,
		MODE_SMOOTH,
		MODE_FLATTEN,
		MODE_SLOPE,
		MODE_PAINT,
		MODE_SPRAY,
		MODE_REPLACE,
		MODE_AUTO,
		MODE_HOLE,
		MODE_NAVIGATION,
		MODE_COLOR,
		MODE_MAX,
	};

	// The layer a mode edits.
	enum Layer {
		LAYER_HEIGHT,
		LAYER_COVER,
		LAYER_COLOR,
	};

private:
	Mode mode = MODE_RAISE;
	float radius = 8.0f;
	float strength = 0.1f;
	float falloff = 0.5f;
	float height = 0.0f;
	Vector3 slope_start;
	Vector3 slope_end;
	int texture_id = 0;
	int replace_id = 0;
	Color color = Color(1, 1, 1);
	bool erase = false;

	float _slope_height_at(const Vector2 &in_position) const;
	uint32_t _spray(const CoverTexel &in_texel, float in_weight) const;

protected:
	static void register_members();

public:
	void set_mode(Mode in_mode);
	Mode get_mode() const;
	Layer get_layer() const;

	// Local units. Must be above zero.
	void set_radius(float in_radius);
	float get_radius() const;

	// Raise and lower change the height by this much at the center. The other
	// modes use it as a blend amount, cut to 1. Must not be negative.
	void set_strength(float in_strength);
	float get_strength() const;

	// 0 is a hard edge. 1 fades from the center.
	void set_falloff(float in_falloff);
	float get_falloff() const;

	void set_height(float in_height_arg);
	float get_height() const;

	// Local space. X and Z give the line, Y gives the height at each end.
	void set_slope_start(const Vector3 &in_point);
	Vector3 get_slope_start() const;
	void set_slope_end(const Vector3 &in_point);
	Vector3 get_slope_end() const;

	void set_texture_id(int in_id_arg);
	int get_texture_id() const;
	void set_replace_id(int in_id_arg);
	int get_replace_id() const;

	void set_color(const Color &in_color);
	Color get_color() const;

	// Clears the flag or the texture instead of setting it.
	void set_erase(bool in_erase);
	bool is_erase() const;

	// Takes the distance from the center as a fraction of the radius.
	float get_weight(float in_fraction) const;

	// The new value of one texel. The weight comes from get_weight.
	// `in_neighbour_mean` is the mean height of the texels around it, used by smooth.
	float shape_height(float in_height_arg, float in_neighbour_mean, const Vector2 &in_position, float in_weight) const;
	uint32_t shape_cover(uint32_t in_bits_arg, float in_weight) const;
	Color shape_color(const Color &in_color, float in_weight) const;
};

DECLARE_VARIANT_ENUM(GroundBrush::Mode);
