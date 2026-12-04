/**************************************************************************/
/*  gradient.cpp                                                          */

#include "gradient.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

Gradient::Gradient() {
	//Set initial gradient transition from black to white
	points.resize(2);
	points[0].color = Color(0, 0, 0, 1);
	points[0].offset = 0;
	points[1].color = Color(1, 1, 1, 1);
	points[1].offset = 1;
}

Gradient::~Gradient() {
}

void Gradient::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_point", "offset", "color"), &Gradient::add_point);
	ClassRegistry::bind_method(D_METHOD("remove_point", "point"), &Gradient::remove_point);

	ClassRegistry::bind_method(D_METHOD("set_offset", "point", "offset"), &Gradient::set_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset", "point"), &Gradient::get_offset);

	ClassRegistry::bind_method(D_METHOD("reverse"), &Gradient::reverse);

	ClassRegistry::bind_method(D_METHOD("set_color", "point", "color"), &Gradient::set_color);
	ClassRegistry::bind_method(D_METHOD("get_color", "point"), &Gradient::get_color);

	ClassRegistry::bind_method(D_METHOD("sample", "offset"), &Gradient::get_color_at_offset);

	ClassRegistry::bind_method(D_METHOD("get_point_count"), &Gradient::get_point_count);

	ClassRegistry::bind_method(D_METHOD("set_offsets", "offsets"), &Gradient::set_offsets);
	ClassRegistry::bind_method(D_METHOD("get_offsets"), &Gradient::get_offsets);

	ClassRegistry::bind_method(D_METHOD("set_colors", "colors"), &Gradient::set_colors);
	ClassRegistry::bind_method(D_METHOD("get_colors"), &Gradient::get_colors);

	ClassRegistry::bind_method(D_METHOD("set_interpolation_mode", "interpolation_mode"), &Gradient::set_interpolation_mode);
	ClassRegistry::bind_method(D_METHOD("get_interpolation_mode"), &Gradient::get_interpolation_mode);

	ClassRegistry::bind_method(D_METHOD("set_interpolation_color_space", "interpolation_color_space"), &Gradient::set_interpolation_color_space);
	ClassRegistry::bind_method(D_METHOD("get_interpolation_color_space"), &Gradient::get_interpolation_color_space);

	ADD_GROUP("Interpolation", "interpolation_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "interpolation_mode", PROPERTY_HINT_ENUM, "Linear,Constant,Cubic"), "set_interpolation_mode", "get_interpolation_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "interpolation_color_space", PROPERTY_HINT_ENUM, "sRGB,Linear sRGB,Oklab"), "set_interpolation_color_space", "get_interpolation_color_space");

	ADD_GROUP("Raw Data", "");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT32_ARRAY, "offsets"), "set_offsets", "get_offsets");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_COLOR_ARRAY, "colors"), "set_colors", "get_colors");

	BIND_ENUM_VALUE(GRADIENT_INTERPOLATE_LINEAR);
	BIND_ENUM_VALUE(GRADIENT_INTERPOLATE_CONSTANT);
	BIND_ENUM_VALUE(GRADIENT_INTERPOLATE_CUBIC);

	BIND_ENUM_VALUE(GRADIENT_COLOR_SPACE_SRGB);
	BIND_ENUM_VALUE(GRADIENT_COLOR_SPACE_LINEAR_SRGB);
	BIND_ENUM_VALUE(GRADIENT_COLOR_SPACE_OKLAB);
}

void Gradient::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (in_property.name == "interpolation_color_space" && interpolation_mode == GRADIENT_INTERPOLATE_CONSTANT) {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

Vector<float> Gradient::get_offsets() const {
	Vector<float> offsets;
	offsets.resize(points.size());
	for (uint32_t i = 0; i < points.size(); i++) {
		offsets.write[i] = points[i].offset;
	}
	return offsets;
}

Vector<Color> Gradient::get_colors() const {
	Vector<Color> colors;
	colors.resize(points.size());
	for (uint32_t i = 0; i < points.size(); i++) {
		colors.write[i] = points[i].color;
	}
	return colors;
}

void Gradient::set_interpolation_mode(Gradient::InterpolationMode in_interp_mode) {
	if (in_interp_mode == interpolation_mode) {
		return;
	}

	interpolation_mode = in_interp_mode;
	emit_changed();
	notify_property_list_changed();
}

Gradient::InterpolationMode Gradient::get_interpolation_mode() {
	return interpolation_mode;
}

void Gradient::set_interpolation_color_space(Gradient::ColorSpace in_color_space_arg) {
	if (in_color_space_arg == interpolation_color_space) {
		return;
	}

	interpolation_color_space = in_color_space_arg;
	emit_changed();
}

Gradient::ColorSpace Gradient::get_interpolation_color_space() {
	return interpolation_color_space;
}

void Gradient::set_offsets(const Vector<float> &in_offsets) {
	points.resize(in_offsets.size());
	for (uint32_t i = 0; i < points.size(); i++) {
		points[i].offset = in_offsets[i];
	}
	is_sorted = false;
	emit_changed();
}

void Gradient::set_colors(const Vector<Color> &in_colors) {
	if (points.size() < in_colors.size()) {
		is_sorted = false;
	}
	points.resize(in_colors.size());
	for (uint32_t i = 0; i < points.size(); i++) {
		points[i].color = in_colors[i];
	}
	emit_changed();
}

void Gradient::add_point(float in_offset_arg, const Color &in_color) {
	Point p;
	p.offset = in_offset_arg;
	p.color = in_color;
	is_sorted = false;
	points.push_back(p);

	emit_changed();
}

void Gradient::remove_point(int in_index) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)in_index, points.size());
	RETURN_IF(points.size() <= 1);
	points.remove_at(in_index);
	emit_changed();
}

void Gradient::reverse() {
	for (uint32_t i = 0; i < points.size(); i++) {
		points[i].offset = 1.0 - points[i].offset;
	}

	is_sorted = false;
	_update_sorting();
	emit_changed();
}

void Gradient::set_offset(int pos, const float offset) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)pos, points.size());
	_update_sorting();
	points[pos].offset = offset;
	is_sorted = false;
	emit_changed();
}

float Gradient::get_offset(int pos) {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)pos, points.size(), 0.0);
	_update_sorting();
	return points[pos].offset;
}

void Gradient::set_color(int pos, const Color &color) {
	RETURN_IF_BAD_UNSIGNED_INDEX((uint32_t)pos, points.size());
	_update_sorting();
	points[pos].color = color;
	emit_changed();
}

Color Gradient::get_color(int pos) {
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)pos, points.size(), Color());
	_update_sorting();
	return points[pos].color;
}

int Gradient::get_point_count() const {
	return points.size();
}
