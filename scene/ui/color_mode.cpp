/**************************************************************************/
/*  color_mode.cpp                                                        */

#include "color_mode.h"

#include "scene/ui/slider.h"

HSlider *ColorMode::_get_slider(int in_channel) const {
	return picker->slider_rows[in_channel].slider;
}

float ColorMode::_get_track_height() const {
	return picker->_get_track_height();
}

void ColorMode::draw_gradient(Control *in_control, float in_height, const PackedColorArray &in_stops) {
	const float width = in_control->get_size().x;
	const int last = in_stops.size() - 1;
	PackedVector2Array points;
	PackedColorArray colors;
	// Along the top edge from left to right, then back along the bottom.
	for (int i = 0; i <= last; i++) {
		points.push_back(Vector2(width * i / last, 0));
		colors.push_back(in_stops[i]);
	}
	for (int i = last; i >= 0; i--) {
		points.push_back(Vector2(width * i / last, in_height));
		colors.push_back(in_stops[i]);
	}
	in_control->draw_polygon(points, colors);
}

void ColorMode::_draw_gradient_texture(int in_channel, Ref<GradientTexture2D> &r_texture, const PackedColorArray &in_stops, Gradient::ColorSpace in_space) const {
	if (r_texture.is_null()) {
		r_texture.instantiate();
		r_texture->set_width(400);
		r_texture->set_height(6);
	}

	Ref<Gradient> gradient = r_texture->get_gradient();
	if (gradient.is_null()) {
		gradient.instantiate();
		PackedFloat32Array offsets;
		for (int i = 0; i < in_stops.size(); i++) {
			offsets.push_back(i / float(in_stops.size() - 1));
		}
		gradient->set_offsets(offsets);
		gradient->set_interpolation_color_space(in_space);
		r_texture->set_gradient(gradient);
	}
	gradient->set_colors(in_stops);

	HSlider *slider = _get_slider(in_channel);
	slider->draw_texture_rect(r_texture, Rect2(Vector2(), Vector2(slider->get_size().x, _get_track_height())), false);
}

void ColorMode::_set_overbright_sliders(const Color &in_channels, float in_multiplier) const {
	for (int i = 0; i < ColorPicker::MODE_SLIDER_COUNT; i++) {
		_get_slider(i)->set_value_no_signal(in_channels[i]);
	}
	picker->intensity = Math::log2(in_multiplier);
	picker->slider_rows[ColorPicker::SLIDER_INTENSITY].slider->set_value_no_signal(picker->intensity);
}

float ColorMode::get_alpha_slider_value() const {
	return picker->get_pick_color().a * scale.alpha_maximum;
}

void ColorModeChannels::draw_track(int in_channel) {
	// The track runs from none of this channel to all of it, with the other two
	// as they are now.
	const Color current = picker->color_normalized;
	Color empty(current.r, current.g, current.b);
	Color full = empty;
	empty[in_channel] = 0;
	full[in_channel] = 1;
	_draw_gradient_texture(in_channel, tracks[in_channel], { empty, full }, track_space);
}

float ColorModeRGB::get_slider_value(int in_channel) const {
	return picker->color_normalized[in_channel] * 255;
}

Color ColorModeRGB::get_color() const {
	const Vector<float> values = picker->_get_slider_values();
	Color color;
	for (int i = 0; i < 4; i++) {
		color[i] = values[i] / 255.0;
	}
	return color;
}

void ColorModeRGB::absorb_overbright() {
	Color typed = picker->color;
	for (int i = 0; i < 3; i++) {
		const double value = _get_slider(i)->get_value();
		if (value > 255) {
			typed[i] = value / 255.0;
		}
	}
	const Color linear = typed.srgb_to_linear();
	const float multiplier = peak_multiplier(linear);
	const Color fitted = Color(linear.r / multiplier, linear.g / multiplier, linear.b / multiplier, linear.a).linear_to_srgb();
	_set_overbright_sliders(Color(fitted.r * 255, fitted.g * 255, fitted.b * 255), multiplier);
}

float ColorModeLinear::get_slider_value(int in_channel) const {
	return picker->color_normalized.srgb_to_linear()[in_channel];
}

Color ColorModeLinear::get_color() const {
	const Vector<float> values = picker->_get_slider_values();
	return Color(values[0], values[1], values[2], values[3]).linear_to_srgb();
}

void ColorModeLinear::absorb_overbright() {
	Color linear = picker->color.srgb_to_linear();
	for (int i = 0; i < 3; i++) {
		const double value = _get_slider(i)->get_value();
		if (value > 1 + CMP_EPSILON) {
			linear[i] = value;
		}
	}
	const float multiplier = peak_multiplier(linear);
	_set_overbright_sliders(Color(linear.r / multiplier, linear.g / multiplier, linear.b / multiplier), multiplier);
}

float ColorModeHue::get_slider_value(int in_channel) const {
	const Vector3 parts = _split(picker->color_normalized);
	switch (in_channel) {
		case 0:
			// No saturation means no hue to read.
			return parts.y > 0 ? parts.x * 360.0 : cached_hue;
		case 1:
			// No level means no saturation to read.
			return parts.z > 0 ? parts.y * 100.0 : cached_saturation;
		default:
			return parts.z * 100.0;
	}
}

Color ColorModeHue::get_color() const {
	const Vector<float> values = picker->_get_slider_values();
	return _join(values[0] / 360.0, values[1] / 100.0, values[2] / 100.0, values[3] / 255.0);
}

void ColorModeHue::store_in_picker() {
	const Vector<float> values = picker->_get_slider_values();
	// The sliders are the only record of these once the color turns black or
	// gray, so remember them now.
	cached_hue = values[0];
	cached_saturation = values[1];
	_keep_in_picker(_get_slider(0)->get_value() / 360.0, _get_slider(1)->get_value() / 100.0, _get_slider(2)->get_value() / 100.0);
}

Vector3 ColorModeHSV::_split(const Color &in_color) const {
	return Vector3(in_color.get_h(), in_color.get_s(), in_color.get_v());
}

Color ColorModeHSV::_join(float in_hue, float in_saturation, float in_level, float in_alpha) const {
	return Color::from_hsv(in_hue, in_saturation, in_level, in_alpha);
}

void ColorModeHSV::_keep_in_picker(float in_hue, float in_saturation, float in_level) {
	picker->h = in_hue;
	picker->s = in_saturation;
	picker->v = in_level;
	picker->hsv_cached = true;
}

void ColorModeHSV::draw_track(int in_channel) {
	const Color color = picker->color_normalized;
	const float level = color.get_v();
	Color left;
	Color right;
	if (in_channel == 0) {
		left = Color(level, level, level);
		right = left;
	} else if (in_channel == 1) {
		const float hue = Math::is_zero_approx(color.get_s()) ? cached_hue / 360.0 : color.get_h();
		left = Color::from_hsv(color.get_h(), 0, level);
		right = Color::from_hsv(hue, 1, level);
	} else {
		left = Color(0, 0, 0);
		right = Color::from_hsv(color.get_h(), color.get_s(), 1);
	}

	HSlider *slider = _get_slider(in_channel);
	draw_gradient(slider, _get_track_height(), { left, right });
	if (in_channel == 0) {
		// The rainbow, faded to match the current saturation and level.
		slider->draw_texture_rect(picker->theme_cache.color_hue, Rect2(Vector2(), Vector2(slider->get_size().x, _get_track_height())), false, Color::from_hsv(0, 0, level, color.get_s()));
	}
}

Vector3 ColorModeOKHSL::_split(const Color &in_color) const {
	return Vector3(in_color.get_ok_hsl_h(), in_color.get_ok_hsl_s(), in_color.get_ok_hsl_l());
}

Color ColorModeOKHSL::_join(float in_hue, float in_saturation, float in_level, float in_alpha) const {
	return Color::from_ok_hsl(in_hue, in_saturation, in_level, in_alpha);
}

void ColorModeOKHSL::_keep_in_picker(float in_hue, float in_saturation, float in_level) {
	picker->ok_hsl_h = in_hue;
	picker->ok_hsl_s = in_saturation;
	picker->ok_hsl_l = in_level;
	picker->okhsl_cached = true;
}

void ColorModeOKHSL::draw_track(int in_channel) {
	const Color color = picker->color_normalized;
	const float lightness = color.get_ok_hsl_l();
	// Black, white and gray lose the hue or saturation, so use the remembered ones.
	const float hue = Math::is_zero_approx(color.get_ok_hsl_s()) ? cached_hue / 360.0 : color.get_ok_hsl_h();
	const bool is_black_or_white = Math::is_zero_approx(lightness) || Math::is_equal_approx(lightness, 1);
	const float saturation = is_black_or_white ? cached_saturation / 100.0 : color.get_ok_hsl_s();

	if (in_channel == 2) {
		draw_gradient(_get_slider(in_channel), _get_track_height(), { Color(0, 0, 0), Color::from_ok_hsl(hue, saturation, 0.5), Color::from_ok_hsl(hue, saturation, 1) });
	} else if (in_channel == 1) {
		draw_gradient(_get_slider(in_channel), _get_track_height(), { Color::from_ok_hsl(hue, 0, lightness), Color::from_ok_hsl(hue, 1, lightness) });
	} else {
		// Enough stops for the hues between them to look right.
		constexpr int STOP_COUNT = 7;
		PackedColorArray stops;
		for (int i = 0; i < STOP_COUNT; i++) {
			stops.push_back(Color::from_ok_hsl(i / float(STOP_COUNT - 1), saturation, lightness));
		}
		_draw_gradient_texture(in_channel, hue_track, stops, Gradient::GRADIENT_COLOR_SPACE_OKLAB);
	}
}
