/**************************************************************************/
/*  audio_bus_meter.cpp                                                   */

#include "audio_bus_meter.h"

#include "editor/audio/audio_bus_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/scene_string_names.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/panel.h"
#include "scene/ui/texture_progress_bar.h"

static Ref<GradientTexture2D> audio_meter_texture(const Ref<Gradient> &in_gradient) {
	Ref<GradientTexture2D> texture;
	texture.instantiate();
	texture->set_gradient(in_gradient);
	texture->set_width(AudioMeterLook::WIDTH * EDSCALE);
	texture->set_height(AudioMeterLook::HEIGHT * EDSCALE);
	texture->set_fill_from(Vector2(0.0, 1.0));
	texture->set_fill_to(Vector2(0.0, 0.0));
	return texture;
}

void AudioMeterLook::create() {
	// Splits the positive and negative dB ranges.
	const PackedFloat32Array offsets = { 0.0, 0.72, 0.74 };
	active_gradient.instantiate();
	active_gradient->set_offsets(offsets);
	inactive_gradient.instantiate();
	inactive_gradient->set_offsets(offsets);
	load_colors();
	active_texture = audio_meter_texture(active_gradient);
	inactive_texture = audio_meter_texture(inactive_gradient);

	for (Ref<StyleBoxFlat> &box : hold_boxes) {
		box.instantiate();
		box->set_bg_color(Color(1.0, 1.0, 1.0, 0.75));
	}
	travel = HEIGHT * EDSCALE - 2.0;
}

void AudioMeterLook::load_colors() {
	active_gradient->set_colors({ GET_EDITOR_SETTING("editors/audio_buses/active_min_db_color"), GET_EDITOR_SETTING("editors/audio_buses/active_normalized_db_color"), GET_EDITOR_SETTING("editors/audio_buses/active_max_db_color") });
	inactive_gradient->set_colors({ GET_EDITOR_SETTING("editors/audio_buses/inactive_min_db_color"), GET_EDITOR_SETTING("editors/audio_buses/inactive_normalized_db_color"), GET_EDITOR_SETTING("editors/audio_buses/inactive_max_db_color") });
}

void AudioBusMeter::build(HBoxContainer *in_row, int in_channel, const AudioMeterLook &in_look, const Callable &in_hold_expired) {
	const String names[VUS] = { vformat(TTR("Channel %d, Left VU"), in_channel), vformat(TTR("Channel %d, Right VU"), in_channel) };
	for (int i = 0; i < VUS; i++) {
		_build_bar(vus[i], in_row, in_look, names[i]);
		_build_hold_line(i, in_look, in_hold_expired);
	}
}

void AudioBusMeter::_build_bar(Vu &r_vu, HBoxContainer *in_row, const AudioMeterLook &in_look, const String &in_name) {
	TextureProgressBar *bar = heap_new(TextureProgressBar);
	r_vu.bar = bar;
	bar->set_fill_mode(TextureProgressBar::FILL_BOTTOM_TO_TOP);
	bar->set_custom_minimum_size(Size2(AudioMeterLook::WIDTH, AudioMeterLook::HEIGHT) * EDSCALE);
	bar->set_progress_texture(in_look.active_texture);
	bar->set_under_texture(in_look.active_texture);
	bar->set_over_texture(in_look.inactive_texture);
	bar->set_tint_under(GET_EDITOR_SETTING("editors/audio_buses/tint_under_color"));
	bar->set_tint_over(GET_EDITOR_SETTING("editors/audio_buses/tint_over_color"));
	in_row->add_child(bar);
	bar->set_min(0);
	bar->set_max(1);
	bar->set_step(0.0001);
	bar->set_accessibility_name(in_name);
}

void AudioBusMeter::_build_hold_line(int in_vu, const AudioMeterLook &in_look, const Callable &in_hold_expired) {
	Vu &vu = vus[in_vu];
	vu.hold_line = heap_new(Panel);
	vu.hold_line->set_custom_minimum_size(Size2(AudioMeterLook::WIDTH * EDSCALE, 2.0));
	vu.hold_line->add_theme_style_override(SCENE_NAME(panel), in_look.hold_boxes[in_vu]);
	vu.bar->add_child(vu.hold_line);
	vu.hold_line->set_position(Point2(0.0, in_look.travel));

	vu.hold_timer = heap_new(Timer);
	vu.hold_timer->set_wait_time(1.5f);
	vu.hold_timer->set_one_shot(true);
	vu.hold_timer->set_paused(true);
	vu.hold_line->add_child(vu.hold_timer);
	vu.hold_timer->connect("timeout", in_hold_expired);
}

void AudioBusMeter::apply_tints() {
	for (Vu &vu : vus) {
		vu.bar->set_tint_under(GET_EDITOR_SETTING("editors/audio_buses/tint_under_color"));
		vu.bar->set_tint_over(GET_EDITOR_SETTING("editors/audio_buses/tint_over_color"));
	}
}

void AudioBusMeter::set_shown(bool in_shown) {
	for (Vu &vu : vus) {
		vu.bar->set_visible(in_shown);
		vu.hold_line->set_visible(in_shown);
	}
}

void AudioBusMeter::silence() {
	for (Vu &vu : vus) {
		vu.level = -100;
	}
}

void AudioBusMeter::assume_active(bool in_active) {
	was_active = in_active;
}

void AudioBusMeter::advance(const AudioBusReading &in_reading, double in_delta, const AudioMeterLook &in_look) {
	for (int i = 0; i < VUS; i++) {
		_advance_side(i, in_reading.db[i], in_delta, in_look);
	}
	_show_activity(in_reading.active, in_look);

	for (Vu &vu : vus) {
		if (in_reading.active) {
			vu.hold_line->show();
		} else if (vu.hold_line->get_position().height > (in_look.travel - 2.0)) {
			// A silent channel drops its line once it has fallen to the bottom.
			vu.hold_line->hide();
		}
	}
}

void AudioBusMeter::_advance_side(int in_vu, float in_db, double in_delta, const AudioMeterLook &in_look) {
	Vu &vu = vus[in_vu];
	const float travel = in_look.travel;

	// Taking equal values too avoids jitter. Otherwise the level falls at 60 dB a second.
	if (in_db >= vu.level) {
		vu.level = in_db;
	} else {
		vu.level -= in_delta * 60.0;
	}
	vu.bar->set_value(audio_bus_rules::db_to_normalized(vu.level));

	// A held line only moves up. A released one falls until it reaches the bottom.
	const float height = vu.hold_line->get_position().height;
	const double target = vu.falling ? MIN(travel, height + in_delta * 60.0) : MIN(height, travel - vu.bar->get_value() * travel);
	vu.hold_line->set_position(Point2(0.0, target));

	const double held = (vu.hold_line->get_position().height - travel) / -travel;
	if (vu.bar->get_value() > held || Math::is_equal_approx(vu.bar->get_value(), held, 0.01)) {
		// The level carries the line, so the hold time has not started.
		if (!vu.hold_timer->is_paused() || vu.falling) {
			vu.hold_timer->set_paused(true);
			vu.falling = false;
		}
	} else if (vu.hold_timer->is_paused()) {
		vu.hold_timer->set_paused(false);
		vu.hold_timer->start();
	}

	in_look.hold_boxes[in_vu]->set_bg_color(in_look.active_gradient->get_color_at_offset(held));
}

void AudioBusMeter::_show_activity(bool in_active, const AudioMeterLook &in_look) {
	if (in_active == was_active) {
		return;
	}
	was_active = in_active;

	// The over texture grays out a silent bar.
	Ref<Texture2D> over;
	if (!in_active) {
		over = in_look.inactive_texture;
	}
	for (Vu &vu : vus) {
		vu.bar->set_over_texture(over);
	}
}

void AudioBusMeter::release_holds(float in_travel) {
	for (Vu &vu : vus) {
		if (vu.hold_timer->get_time_left() <= 0.0 && Math::snapped(vu.hold_line->get_position().height, 0.0001) < in_travel) {
			vu.falling = true;
		}
	}
}
