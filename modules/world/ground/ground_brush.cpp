/**************************************************************************/
/*  ground_brush.cpp                                                      */

#include "ground_brush.h"

#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

float GroundBrush::_slope_height_at(const Vector2 &in_position) const {
	const Vector2 start(slope_start.x, slope_start.z);
	const Vector2 along = Vector2(slope_end.x, slope_end.z) - start;
	const float length_squared = along.length_squared();
	const float t = length_squared > 0.0f ? CLAMP((in_position - start).dot(along) / length_squared, 0.0f, 1.0f) : 0.0f;
	return Math::lerp(float(slope_start.y), float(slope_end.y), t);
}

void GroundBrush::set_mode(Mode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, MODE_MAX);
	mode = in_mode;
}

GroundBrush::Mode GroundBrush::get_mode() const {
	return mode;
}

GroundBrush::Layer GroundBrush::get_layer() const {
	if (mode <= MODE_SLOPE) {
		return LAYER_HEIGHT;
	}
	return mode == MODE_COLOR ? LAYER_COLOR : LAYER_COVER;
}

void GroundBrush::set_radius(float in_radius) {
	RETURN_IF_MSG(!(in_radius > 0.0f) || !Math::is_finite(in_radius), "Brush radius must be above zero.");
	radius = in_radius;
}

float GroundBrush::get_radius() const {
	return radius;
}

void GroundBrush::set_strength(float in_strength) {
	RETURN_IF_MSG(!(in_strength >= 0.0f) || !Math::is_finite(in_strength), "Brush strength must not be negative.");
	strength = in_strength;
}

float GroundBrush::get_strength() const {
	return strength;
}

void GroundBrush::set_falloff(float in_falloff) {
	RETURN_IF_MSG(!(in_falloff >= 0.0f && in_falloff <= 1.0f), "Brush falloff must be from 0 to 1.");
	falloff = in_falloff;
}

float GroundBrush::get_falloff() const {
	return falloff;
}

void GroundBrush::set_height(float in_height_arg) {
	RETURN_IF_MSG(!Math::is_finite(in_height_arg), "Brush height must be a finite number.");
	height = in_height_arg;
}

float GroundBrush::get_height() const {
	return height;
}

void GroundBrush::set_slope_start(const Vector3 &in_point) {
	RETURN_IF_MSG(!in_point.is_finite(), "Slope start must be finite.");
	slope_start = in_point;
}

Vector3 GroundBrush::get_slope_start() const {
	return slope_start;
}

void GroundBrush::set_slope_end(const Vector3 &in_point) {
	RETURN_IF_MSG(!in_point.is_finite(), "Slope end must be finite.");
	slope_end = in_point;
}

Vector3 GroundBrush::get_slope_end() const {
	return slope_end;
}

void GroundBrush::set_texture_id(int in_id_arg) {
	RETURN_IF_BAD_INDEX(in_id_arg, int(CoverTexel::BASE_MAX) + 1);
	texture_id = in_id_arg;
}

int GroundBrush::get_texture_id() const {
	return texture_id;
}

void GroundBrush::set_replace_id(int in_id_arg) {
	RETURN_IF_BAD_INDEX(in_id_arg, int(CoverTexel::BASE_MAX) + 1);
	replace_id = in_id_arg;
}

int GroundBrush::get_replace_id() const {
	return replace_id;
}

void GroundBrush::set_color(const Color &in_color) {
	color = in_color;
}

Color GroundBrush::get_color() const {
	return color;
}

void GroundBrush::set_erase(bool in_erase) {
	erase = in_erase;
}

bool GroundBrush::is_erase() const {
	return erase;
}

float GroundBrush::get_weight(float in_fraction) const {
	if (in_fraction > 1.0f) {
		return 0.0f;
	}
	const float inner = 1.0f - falloff;
	if (in_fraction <= inner) {
		return 1.0f;
	}
	return 1.0f - Math::smoothstep(0.0f, 1.0f, (in_fraction - inner) / falloff);
}

float GroundBrush::shape_height(float in_height_arg, float in_neighbour_mean, const Vector2 &in_position, float in_weight) const {
	const float blend = MIN(1.0f, strength * in_weight);
	switch (mode) {
		case MODE_RAISE:
			return in_height_arg + strength * in_weight;
		case MODE_LOWER:
			return in_height_arg - strength * in_weight;
		case MODE_SMOOTH:
			return Math::lerp(in_height_arg, in_neighbour_mean, blend);
		case MODE_FLATTEN:
			return Math::lerp(in_height_arg, height, blend);
		case MODE_SLOPE:
			return Math::lerp(in_height_arg, _slope_height_at(in_position), blend);
		default:
			return in_height_arg;
	}
}

uint32_t GroundBrush::_spray(const CoverTexel &in_texel, float in_weight) const {
	const uint32_t amount = uint32_t(Math::round(float(CoverTexel::BLEND_MAX) * MIN(1.0f, strength * in_weight)));
	if (amount == 0) {
		return in_texel.to_bits();
	}
	// A different overlay starts again from the new amount.
	const bool same = in_texel.get_overlay() == uint32_t(texture_id);
	const uint32_t blend = same ? MIN(in_texel.get_blend() + amount, CoverTexel::BLEND_MAX) : amount;
	return in_texel.with_overlay(texture_id).with_blend(blend).to_bits();
}

uint32_t GroundBrush::shape_cover(uint32_t in_bits_arg, float in_weight) const {
	const CoverTexel texel = CoverTexel::from_bits(in_bits_arg);
	if (mode == MODE_SPRAY) {
		return _spray(texel, in_weight);
	}
	// A texel holds one texture or another, so the other modes act where the falloff is past half.
	if (in_weight < 0.5f) {
		return in_bits_arg;
	}
	switch (mode) {
		case MODE_PAINT:
			return texel.with_base(texture_id).to_bits();
		case MODE_REPLACE:
			return texel.get_base() == uint32_t(replace_id) ? texel.with_base(texture_id).to_bits() : in_bits_arg;
		case MODE_AUTO:
			return texel.with_automatic(!erase).to_bits();
		case MODE_HOLE:
			return texel.with_hole(!erase).to_bits();
		case MODE_NAVIGATION:
			return texel.with_navigation(!erase).to_bits();
		default:
			return in_bits_arg;
	}
}

Color GroundBrush::shape_color(const Color &in_color, float in_weight) const {
	return in_color.lerp(color, MIN(1.0f, strength * in_weight));
}

void GroundBrush::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mode", "mode"), &GroundBrush::set_mode);
	ClassRegistry::bind_method(D_METHOD("get_mode"), &GroundBrush::get_mode);
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &GroundBrush::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &GroundBrush::get_radius);
	ClassRegistry::bind_method(D_METHOD("set_strength", "strength"), &GroundBrush::set_strength);
	ClassRegistry::bind_method(D_METHOD("get_strength"), &GroundBrush::get_strength);
	ClassRegistry::bind_method(D_METHOD("set_falloff", "falloff"), &GroundBrush::set_falloff);
	ClassRegistry::bind_method(D_METHOD("get_falloff"), &GroundBrush::get_falloff);
	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &GroundBrush::set_height);
	ClassRegistry::bind_method(D_METHOD("get_height"), &GroundBrush::get_height);
	ClassRegistry::bind_method(D_METHOD("set_slope_start", "point"), &GroundBrush::set_slope_start);
	ClassRegistry::bind_method(D_METHOD("get_slope_start"), &GroundBrush::get_slope_start);
	ClassRegistry::bind_method(D_METHOD("set_slope_end", "point"), &GroundBrush::set_slope_end);
	ClassRegistry::bind_method(D_METHOD("get_slope_end"), &GroundBrush::get_slope_end);
	ClassRegistry::bind_method(D_METHOD("set_texture_id", "id"), &GroundBrush::set_texture_id);
	ClassRegistry::bind_method(D_METHOD("get_texture_id"), &GroundBrush::get_texture_id);
	ClassRegistry::bind_method(D_METHOD("set_replace_id", "id"), &GroundBrush::set_replace_id);
	ClassRegistry::bind_method(D_METHOD("get_replace_id"), &GroundBrush::get_replace_id);
	ClassRegistry::bind_method(D_METHOD("set_color", "color"), &GroundBrush::set_color);
	ClassRegistry::bind_method(D_METHOD("get_color"), &GroundBrush::get_color);
	ClassRegistry::bind_method(D_METHOD("set_erase", "erase"), &GroundBrush::set_erase);
	ClassRegistry::bind_method(D_METHOD("is_erase"), &GroundBrush::is_erase);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "mode", PROPERTY_HINT_ENUM, "Raise,Lower,Smooth,Flatten,Slope,Paint,Spray,Replace,Auto,Hole,Navigation,Color"), "set_mode", "get_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.01,512,0.01,or_greater,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "strength", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater"), "set_strength", "get_strength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "falloff", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_falloff", "get_falloff");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_NONE, "suffix:m"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "slope_start"), "set_slope_start", "get_slope_start");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "slope_end"), "set_slope_end", "get_slope_end");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_id", PROPERTY_HINT_RANGE, "0,31,1"), "set_texture_id", "get_texture_id");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "replace_id", PROPERTY_HINT_RANGE, "0,31,1"), "set_replace_id", "get_replace_id");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_color", "get_color");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "erase"), "set_erase", "is_erase");

	BIND_ENUM_VALUE(MODE_RAISE);
	BIND_ENUM_VALUE(MODE_LOWER);
	BIND_ENUM_VALUE(MODE_SMOOTH);
	BIND_ENUM_VALUE(MODE_FLATTEN);
	BIND_ENUM_VALUE(MODE_SLOPE);
	BIND_ENUM_VALUE(MODE_PAINT);
	BIND_ENUM_VALUE(MODE_SPRAY);
	BIND_ENUM_VALUE(MODE_REPLACE);
	BIND_ENUM_VALUE(MODE_AUTO);
	BIND_ENUM_VALUE(MODE_HOLE);
	BIND_ENUM_VALUE(MODE_NAVIGATION);
	BIND_ENUM_VALUE(MODE_COLOR);
}
