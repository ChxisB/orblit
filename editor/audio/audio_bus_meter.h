/**************************************************************************/
/*  audio_bus_meter.h                                                     */

#pragma once

#include "core/variant/callable.h"
#include "scene/resources/gradient_texture.h"
#include "scene/resources/style_box_flat.h"

class HBoxContainer;
class Panel;
class TextureProgressBar;
class Timer;

// The colors and textures that all meters of one bus strip draw with.
struct AudioMeterLook {
	static constexpr float WIDTH = 16;
	static constexpr float HEIGHT = 128;

	Ref<Gradient> active_gradient;
	Ref<Gradient> inactive_gradient;
	Ref<GradientTexture2D> active_texture;
	Ref<GradientTexture2D> inactive_texture;
	// One box per side: all left hold lines share a color, and so do all right ones.
	Ref<StyleBoxFlat> hold_boxes[2];
	float travel = 0; // How far a hold line can move, in pixels.

	void create();
	void load_colors();
};

struct AudioBusReading {
	float db[2] = { -100, -100 };
	bool active = false;
};

// The left and right VU bars of one output channel, each with a peak hold line.
// The widgets belong to the scene tree; this only drives them.
class AudioBusMeter {
public:
	static constexpr int VUS = 2;

	void build(HBoxContainer *in_row, int in_channel, const AudioMeterLook &in_look, const Callable &in_hold_expired);
	void apply_tints();
	void set_shown(bool in_shown);
	void silence();
	// Makes the next advance() treat a different activity state as a change.
	void assume_active(bool in_active);
	void advance(const AudioBusReading &in_reading, double in_delta, const AudioMeterLook &in_look);
	// Lets the hold lines whose timers ran out start falling.
	void release_holds(float in_travel);

private:
	struct Vu {
		TextureProgressBar *bar = nullptr;
		Panel *hold_line = nullptr;
		Timer *hold_timer = nullptr;
		float level = -100.0f;
		bool falling = false;
	};

	Vu vus[VUS];
	bool was_active = false;

	void _build_bar(Vu &r_vu, HBoxContainer *in_row, const AudioMeterLook &in_look, const String &in_name);
	void _build_hold_line(int in_vu, const AudioMeterLook &in_look, const Callable &in_hold_expired);
	void _advance_side(int in_vu, float in_db, double in_delta, const AudioMeterLook &in_look);
	void _show_activity(bool in_active, const AudioMeterLook &in_look);
};
