/**************************************************************************/
/*  color_mode.h                                                          */

#pragma once

#include "scene/resources/gradient_texture.h"
#include "scene/ui/color_picker.h"

// One way of editing a color with three sliders, such as RGB or HSV.
//
// A mode turns the picker's color into slider positions and back. The picker
// owns the sliders. A mode reads them and paints their tracks.
class ColorMode {
public:
	// How the three sliders of a mode are set up.
	struct Scale {
		const char *labels[ColorPicker::MODE_SLIDER_COUNT];
		float maximums[ColorPicker::MODE_SLIDER_COUNT];
		float step;
		float spin_step;
		float alpha_maximum;
		// Whether a channel may be typed above its maximum to add intensity.
		bool takes_overbright;
	};

private:
	const Scale scale;

protected:
	ColorPicker *const picker;

	HSlider *_get_slider(int in_channel) const;
	float _get_track_height() const;
	// Draws a gradient texture along a track. The gradient is made on first
	// use, with its stops spread evenly.
	void _draw_gradient_texture(int in_channel, Ref<GradientTexture2D> &r_texture, const PackedColorArray &in_stops, Gradient::ColorSpace in_space) const;
	// Takes channels that were scaled back into range, and moves what was cut
	// off into the intensity slider.
	void _set_overbright_sliders(const Color &in_channels, float in_multiplier) const;

public:
	// How far a linear color reaches past white. Never below 1.
	static float peak_multiplier(const Color &in_linear) {
		return MAX(1, MAX(MAX(in_linear.r, in_linear.g), in_linear.b));
	}
	// Draws evenly spaced color stops from left to right across a control.
	static void draw_gradient(Control *in_control, float in_height, const PackedColorArray &in_stops);

	virtual String get_name() const = 0;
	const Scale &get_scale() const { return scale; }

	virtual float get_slider_value(int in_channel) const = 0;
	float get_alpha_slider_value() const;
	virtual Color get_color() const = 0;

	// Lets the picker keep values that would not survive a trip through RGB.
	virtual void store_in_picker() {}
	// Folds a channel typed above its maximum into the intensity.
	virtual void absorb_overbright() {}

	virtual void draw_track(int in_channel) = 0;

	ColorMode(ColorPicker *in_picker, const Scale &in_scale) :
			scale(in_scale), picker(in_picker) {}
	virtual ~ColorMode() = default;
};

// A mode whose sliders are the red, green and blue channels.
class ColorModeChannels : public ColorMode {
	const Gradient::ColorSpace track_space;
	Ref<GradientTexture2D> tracks[ColorPicker::MODE_SLIDER_COUNT];

public:
	virtual void draw_track(int in_channel) override;

	ColorModeChannels(ColorPicker *in_picker, const Scale &in_scale, Gradient::ColorSpace in_track_space) :
			ColorMode(in_picker, in_scale), track_space(in_track_space) {}
};

class ColorModeRGB final : public ColorModeChannels {
public:
	virtual String get_name() const override { return "RGB"; }
	virtual float get_slider_value(int in_channel) const override;
	virtual Color get_color() const override;
	virtual void absorb_overbright() override;

	ColorModeRGB(ColorPicker *in_picker) :
			ColorModeChannels(in_picker, { { "R", "G", "B" }, { 255, 255, 255 }, 1, 1, 255, true }, Gradient::GRADIENT_COLOR_SPACE_SRGB) {}
};

class ColorModeLinear final : public ColorModeChannels {
public:
	virtual String get_name() const override { return ETR("Linear"); }
	virtual float get_slider_value(int in_channel) const override;
	virtual Color get_color() const override;
	virtual void absorb_overbright() override;

	ColorModeLinear(ColorPicker *in_picker) :
			ColorModeChannels(in_picker, { { "R", "G", "B" }, { 1, 1, 1 }, 0.001, 0.01, 1, true }, Gradient::GRADIENT_COLOR_SPACE_LINEAR_SRGB) {}
};

// A mode with a hue slider, then a saturation slider and a level slider.
class ColorModeHue : public ColorMode {
protected:
	// A gray has no hue and black has no saturation. The sliders show the last
	// values the user chose instead of jumping to zero.
	float cached_hue = 0;
	float cached_saturation = 0;

	// Hue, saturation and level of a color, each from 0 to 1.
	virtual Vector3 _split(const Color &in_color) const = 0;
	virtual Color _join(float in_hue, float in_saturation, float in_level, float in_alpha) const = 0;
	virtual void _keep_in_picker(float in_hue, float in_saturation, float in_level) = 0;

public:
	virtual float get_slider_value(int in_channel) const override;
	virtual Color get_color() const override;
	virtual void store_in_picker() override;

	ColorModeHue(ColorPicker *in_picker, const char *in_level_label) :
			ColorMode(in_picker, { { "H", "S", in_level_label }, { 359, 100, 100 }, 1, 1, 255, false }) {}
};

class ColorModeHSV final : public ColorModeHue {
protected:
	virtual Vector3 _split(const Color &in_color) const override;
	virtual Color _join(float in_hue, float in_saturation, float in_level, float in_alpha) const override;
	virtual void _keep_in_picker(float in_hue, float in_saturation, float in_level) override;

public:
	virtual String get_name() const override { return "HSV"; }
	virtual void draw_track(int in_channel) override;

	ColorModeHSV(ColorPicker *in_picker) :
			ColorModeHue(in_picker, "V") {}
};

class ColorModeOKHSL final : public ColorModeHue {
	Ref<GradientTexture2D> hue_track;

protected:
	virtual Vector3 _split(const Color &in_color) const override;
	virtual Color _join(float in_hue, float in_saturation, float in_level, float in_alpha) const override;
	virtual void _keep_in_picker(float in_hue, float in_saturation, float in_level) override;

public:
	virtual String get_name() const override { return "OKHSL"; }
	virtual void draw_track(int in_channel) override;

	ColorModeOKHSL(ColorPicker *in_picker) :
			ColorModeHue(in_picker, "L") {}
};
