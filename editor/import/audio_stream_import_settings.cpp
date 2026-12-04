/**************************************************************************/
/*  audio_stream_import_settings.cpp                                      */

#include "audio_stream_import_settings.h"

#include "core/object/callable_mp.h"
#include "editor/audio/audio_stream_preview.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/check_box.h"
#include "systems/audio/audio_system.h"
#include "systems/rendering/rendering_system.h"

AudioStreamImportSettingsDialog *AudioStreamImportSettingsDialog::singleton = nullptr;

void AudioStreamImportSettingsDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			AudioStreamPreviewGenerator::get_singleton()->connect("preview_updated", member_callable(this, &AudioStreamImportSettingsDialog::_preview_changed));
			connect(SCENE_NAME(confirmed), member_callable(this, &AudioStreamImportSettingsDialog::_reimport));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_play_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("MainPlay")));
			_stop_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Stop")));

			_preview->set_color(get_theme_color(CACHED_NAME("dark_color_2"), EditorStringName(Editor)));
			color_rect->set_color(get_theme_color(CACHED_NAME("dark_color_1"), EditorStringName(Editor)));

			_current_label->begin_bulk_theme_override();
			_current_label->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("status_source"), EditorStringName(EditorFonts)));
			_current_label->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("status_source_size"), EditorStringName(EditorFonts)));
			_current_label->end_bulk_theme_override();

			_duration_label->begin_bulk_theme_override();
			_duration_label->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("status_source"), EditorStringName(EditorFonts)));
			_duration_label->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("status_source_size"), EditorStringName(EditorFonts)));
			_duration_label->end_bulk_theme_override();

			zoom_in->set_button_icon(get_editor_theme_icon(CACHED_NAME("ZoomMore")));
			zoom_out->set_button_icon(get_editor_theme_icon(CACHED_NAME("ZoomLess")));
			zoom_reset->set_button_icon(get_editor_theme_icon(CACHED_NAME("ZoomReset")));

			_indicator->queue_redraw();
			_preview->queue_redraw();
		} break;

		case NOTIFICATION_FRAME: {
			_current = _player->get_playback_position();
			_indicator->queue_redraw();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible()) {
				_stop();
			}
		} break;
	}
}

void AudioStreamImportSettingsDialog::_draw_preview() {
	Rect2 rect = _preview->get_rect();
	Size2 rect_size = rect.size;
	int width = rect_size.width;

	Ref<AudioStreamPreview> preview = AudioStreamPreviewGenerator::get_singleton()->generate_preview(stream);
	float preview_offset = zoom_bar->get_value();
	float preview_len = zoom_bar->get_page();

	Ref<Font> beat_font = get_theme_font(CACHED_NAME("main"), EditorStringName(EditorFonts));
	int main_size = get_theme_font_size(CACHED_NAME("main_size"), EditorStringName(EditorFonts));
	Vector<Vector2> points;
	points.resize(width * 2);
	Color color_active = get_theme_color(CACHED_NAME("contrast_color_2"), EditorStringName(Editor));
	Color color_inactive = color_active;
	color_inactive.a *= 0.5;
	Vector<Color> colors;
	colors.resize(width);

	float inactive_from = 1e20;
	float beat_size = 0;
	int last_beat = 0;
	if (stream->get_bpm() > 0) {
		beat_size = 60 / float(stream->get_bpm());
		int y_ofs = beat_font->get_height(main_size) + 4 * EDSCALE;
		rect.position.y += y_ofs;
		rect.size.y -= y_ofs;

		if (stream->get_beat_count() > 0) {
			last_beat = stream->get_beat_count();
			inactive_from = last_beat * beat_size;
		}
	}

	for (int i = 0; i < width; i++) {
		float ofs = preview_offset + i * preview_len / rect_size.width;
		float ofs_n = preview_offset + (i + 1) * preview_len / rect_size.width;
		float max = preview->get_max(ofs, ofs_n) * 0.5 + 0.5;
		float min = preview->get_min(ofs, ofs_n) * 0.5 + 0.5;

		int idx = i;
		points.write[idx * 2 + 0] = Vector2(i + 1, rect.position.y + min * rect.size.y);
		points.write[idx * 2 + 1] = Vector2(i + 1, rect.position.y + max * rect.size.y);

		colors.write[idx] = ofs > inactive_from ? color_inactive : color_active;
	}

	if (!points.is_empty()) {
		RS::get_singleton()->canvas_item_add_multiline(_preview->get_canvas_item(), points, colors);
	}

	if (beat_size) {
		Color beat_color = Color(1, 1, 1, 1);
		Color final_beat_color = beat_color;
		Color bar_color = beat_color;
		beat_color.a *= 0.4;
		bar_color.a *= 0.6;

		int prev_beat = 0; // Do not draw beat zero
		Color color_bg = color_active;
		color_bg.a *= 0.2;
		_preview->draw_rect(Rect2(0, 0, rect.size.width, rect.position.y), color_bg);
		int bar_beats = stream->get_bar_beats();

		int last_text_end_x = 0;
		for (int i = 0; i < width; i++) {
			float ofs = preview_offset + i * preview_len / rect_size.width;
			int beat = int(ofs / beat_size);
			if (beat != prev_beat) {
				String text = itos(beat);
				int text_w = beat_font->get_string_size(text).width;
				if (i - text_w / 2 > last_text_end_x + 2 * EDSCALE) {
					int x_ofs = i - text_w / 2;
					_preview->draw_string(beat_font, Point2(x_ofs, 2 * EDSCALE + beat_font->get_ascent(main_size)), text, HORIZONTAL_ALIGNMENT_LEFT, rect.size.width - x_ofs, Font::DEFAULT_FONT_SIZE, color_active);
					last_text_end_x = i + text_w / 2;
				}

				if (beat == last_beat) {
					_preview->draw_rect(Rect2i(i, rect.position.y, 2, rect.size.height), final_beat_color);
					// Darken subsequent beats
					beat_color.a *= 0.3;
					color_active.a *= 0.3;
				} else {
					_preview->draw_rect(Rect2i(i, rect.position.y, 1, rect.size.height), (beat % bar_beats) == 0 ? bar_color : beat_color);
				}
				prev_beat = beat;
			}
		}
	}
}

void AudioStreamImportSettingsDialog::_preview_changed(ObjectID in_which) {
	if (stream.is_valid() && stream->get_instance_id() == in_which) {
		_preview->queue_redraw();
	}
}

void AudioStreamImportSettingsDialog::_preview_zoom_in() {
	if (stream.is_null()) {
		return;
	}
	float page_size = zoom_bar->get_page();
	zoom_bar->set_page(page_size * 0.5);
	zoom_bar->set_value(zoom_bar->get_value() + page_size * 0.25);
	zoom_bar->show();

	_preview->queue_redraw();
	_indicator->queue_redraw();
}

void AudioStreamImportSettingsDialog::_preview_zoom_out() {
	if (stream.is_null()) {
		return;
	}
	float page_size = zoom_bar->get_page();
	zoom_bar->set_page(MIN(zoom_bar->get_max(), page_size * 2.0));
	zoom_bar->set_value(zoom_bar->get_value() - page_size * 0.5);
	if (zoom_bar->get_value() == 0) {
		zoom_bar->hide();
	}

	_preview->queue_redraw();
	_indicator->queue_redraw();
}

void AudioStreamImportSettingsDialog::_preview_zoom_reset() {
	if (stream.is_null()) {
		return;
	}
	zoom_bar->set_max(stream->get_length());
	zoom_bar->set_page(zoom_bar->get_max());
	zoom_bar->set_value(0);
	zoom_bar->hide();

	_preview->queue_redraw();
	_indicator->queue_redraw();
}

void AudioStreamImportSettingsDialog::_preview_zoom_offset_changed(double) {
	_preview->queue_redraw();
	_indicator->queue_redraw();
}

void AudioStreamImportSettingsDialog::_reset_master() {
	master_state.bypass = AudioSystem::get_singleton()->is_bus_bypassing_effects(0);
	master_state.mute = AudioSystem::get_singleton()->is_bus_mute(0);
	master_state.volume = AudioSystem::get_singleton()->get_bus_volume_db(0);

	AudioSystem::get_singleton()->set_bus_bypass_effects(0, true); // We don't want effects interfering.
	AudioSystem::get_singleton()->set_bus_mute(0, false);
	AudioSystem::get_singleton()->set_bus_volume_db(0, 0);

	// Prevent the modifications from being saved.
	AudioSystem::get_singleton()->set_edited(false);
}

void AudioStreamImportSettingsDialog::_load_master_state() {
	AudioSystem::get_singleton()->set_bus_bypass_effects(0, master_state.bypass);
	AudioSystem::get_singleton()->set_bus_mute(0, master_state.mute);
	AudioSystem::get_singleton()->set_bus_volume_db(0, master_state.volume);

	// Prevent the modifications from being saved.
	AudioSystem::get_singleton()->set_edited(false);
}

void AudioStreamImportSettingsDialog::_audio_changed() {
	if (!is_visible()) {
		return;
	}
	_preview->queue_redraw();
	_indicator->queue_redraw();
	color_rect->queue_redraw();
}

void AudioStreamImportSettingsDialog::_play() {
	if (_player->is_playing()) {
		_load_master_state();

		// '_pausing' variable indicates that we want to pause the audio player, not stop it. See '_on_finished()'.
		_pausing = true;
		_player->stop();
		_play_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("MainPlay")));
		set_frame_enabled(false);
	} else {
		_reset_master();

		_player->play(_current);
		_play_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Pause")));
		set_frame_enabled(true);
	}
}

void AudioStreamImportSettingsDialog::_stop() {
	if (_player->is_playing()) {
		_load_master_state();
	}

	_player->stop();
	_play_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("MainPlay")));
	_current = 0;
	_indicator->queue_redraw();
	set_frame_enabled(false);
}

void AudioStreamImportSettingsDialog::_on_finished() {
	_load_master_state();

	_play_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("MainPlay")));
	if (!_pausing) {
		_current = 0;
		_indicator->queue_redraw();
	} else {
		_pausing = false;
	}
	set_frame_enabled(false);
}

void AudioStreamImportSettingsDialog::_draw_indicator() {
	if (stream.is_null()) {
		return;
	}

	Rect2 rect = _preview->get_rect();

	Ref<Font> beat_font = get_theme_font(CACHED_NAME("main"), EditorStringName(EditorFonts));
	int main_size = get_theme_font_size(CACHED_NAME("main_size"), EditorStringName(EditorFonts));

	if (stream->get_bpm() > 0) {
		int y_ofs = beat_font->get_height(main_size) + 4 * EDSCALE;
		rect.position.y += y_ofs;
		rect.size.height -= y_ofs;
	}

	_current_label->set_text(String::num(_current, 2).pad_decimals(2) + " /");

	float ofs_x = (_current - zoom_bar->get_value()) * rect.size.width / zoom_bar->get_page();
	if (ofs_x < 0 || ofs_x > rect.size.width) {
		return;
	}

	const Color color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	_indicator->draw_line(Point2(ofs_x, rect.position.y), Point2(ofs_x, rect.position.y + rect.size.height), color, Math::round(2 * EDSCALE));
	_indicator->draw_texture(
			get_editor_theme_icon(CACHED_NAME("TimelineIndicator")),
			Point2(ofs_x - get_editor_theme_icon(CACHED_NAME("TimelineIndicator"))->get_width() * 0.5, rect.position.y),
			color);

	if (stream->get_bpm() > 0 && _hovering_beat != -1) {
		// Draw hovered beat.
		float preview_offset = zoom_bar->get_value();
		float preview_len = zoom_bar->get_page();
		float beat_size = 60 / float(stream->get_bpm());
		int prev_beat = 0;
		for (int i = 0; i < rect.size.width; i++) {
			float ofs = preview_offset + i * preview_len / rect.size.width;
			int beat = int(ofs / beat_size);
			if (beat != prev_beat) {
				String text = itos(beat);
				int text_w = beat_font->get_string_size(text).width;
				if (i - text_w / 2 > 2 * EDSCALE && beat == _hovering_beat) {
					int x_ofs = i - text_w / 2;
					_indicator->draw_string(beat_font, Point2(x_ofs, 2 * EDSCALE + beat_font->get_ascent(main_size)), text, HORIZONTAL_ALIGNMENT_LEFT, rect.size.width - x_ofs, Font::DEFAULT_FONT_SIZE, color);
					break;
				}
				prev_beat = beat;
			}
		}
	}
}

void AudioStreamImportSettingsDialog::_on_indicator_mouse_exited() {
	_hovering_beat = -1;
	_indicator->queue_redraw();
}

void AudioStreamImportSettingsDialog::_on_input_indicator(Ref<InputEvent> in_event) {
	const Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT) {
		if (stream->get_bpm() > 0) {
			int main_size = get_theme_font_size(CACHED_NAME("main_size"), EditorStringName(EditorFonts));
			Ref<Font> beat_font = get_theme_font(CACHED_NAME("main"), EditorStringName(EditorFonts));
			int y_ofs = beat_font->get_height(main_size) + 4 * EDSCALE;
			if ((!_dragging && mb->get_position().y < y_ofs) || _beat_len_dragging) {
				if (mb->is_pressed()) {
					_set_beat_len_to(mb->get_position().x);
					_beat_len_dragging = true;
				} else {
					_beat_len_dragging = false;
				}
				return;
			}
		}

		if (mb->is_pressed()) {
			_seek_to(mb->get_position().x);
		}
		_dragging = mb->is_pressed();
	}

	const Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid()) {
		if (_dragging) {
			_seek_to(mm->get_position().x);
		}
		if (_beat_len_dragging) {
			_set_beat_len_to(mm->get_position().x);
		}
		if (stream->get_bpm() > 0) {
			int main_size = get_theme_font_size(CACHED_NAME("main_size"), EditorStringName(EditorFonts));
			Ref<Font> beat_font = get_theme_font(CACHED_NAME("main"), EditorStringName(EditorFonts));
			int y_ofs = beat_font->get_height(main_size) + 4 * EDSCALE;
			if (mm->get_position().y < y_ofs) {
				int new_hovering_beat = _get_beat_at_pos(mm->get_position().x);
				if (new_hovering_beat != _hovering_beat) {
					_hovering_beat = new_hovering_beat;
					_indicator->queue_redraw();
				}
			} else if (_hovering_beat != -1) {
				_hovering_beat = -1;
				_indicator->queue_redraw();
			}
		}
	}
}

int AudioStreamImportSettingsDialog::_get_beat_at_pos(real_t in_x_arg) {
	float ofs_sec = zoom_bar->get_value() + in_x_arg * zoom_bar->get_page() / _preview->get_size().width;
	ofs_sec = CLAMP(ofs_sec, 0, stream->get_length());
	float beat_size = 60 / float(stream->get_bpm());
	int beat = int(ofs_sec / beat_size + 0.5);

	if (beat * beat_size > stream->get_length() + 0.001) { // Stream may end few audio frames before but may still want to use full loop.
		beat--;
	}
	return beat;
}

void AudioStreamImportSettingsDialog::_set_beat_len_to(real_t in_x_arg) {
	int beat = _get_beat_at_pos(in_x_arg);
	if (beat < 1) {
		beat = 1; // Because 0 is disable.
	}
	updating_settings = true;
	beats_enabled->set_pressed(true);
	beats_edit->set_value(beat);
	updating_settings = false;
	_settings_changed();
}

void AudioStreamImportSettingsDialog::_seek_to(real_t in_x_arg) {
	_current = zoom_bar->get_value() + in_x_arg / _preview->get_rect().size.x * zoom_bar->get_page();
	_current = CLAMP(_current, 0, stream->get_length());
	_player->seek(_current);
	_indicator->queue_redraw();
}

void AudioStreamImportSettingsDialog::edit(const String &in_path, const String &in_importer, const Ref<AudioStream> &in_stream) {
	if (stream.is_valid()) {
		stream->disconnect_changed(member_callable(this, &AudioStreamImportSettingsDialog::_audio_changed));
	}

	importer = in_importer;
	path = in_path;

	stream = in_stream;
	_player->set_stream(stream);
	_current = 0;
	String text = String::num(stream->get_length(), 2).pad_decimals(2) + "s";
	_duration_label->set_text(text);

	if (stream.is_valid()) {
		stream->connect_changed(member_callable(this, &AudioStreamImportSettingsDialog::_audio_changed));
		_preview->queue_redraw();
		_indicator->queue_redraw();
		color_rect->queue_redraw();
	} else {
		hide();
	}
	params.clear();

	if (stream.is_valid()) {
		Ref<ConfigFile> config_file;
		config_file.instantiate();
		Error err = config_file->load(in_path + ".import");
		updating_settings = true;
		if (err == OK) {
			double bpm = config_file->get_value("params", "bpm", 0);
			int beats = config_file->get_value("params", "beat_count", 0);
			bpm_edit->set_value(bpm > 0 ? bpm : 120);
			bpm_enabled->set_pressed(bpm > 0);
			beats_edit->set_max(99999); // Temporarily disable `max` in case current `beat_count` > previously set `beat_max`. It will be set to the appropriate value in `_settings_changed()` right afterwards.
			beats_edit->set_value(beats);
			beats_enabled->set_pressed(beats > 0);
			loop->set_pressed(config_file->get_value("params", "loop", false));
			loop_offset->set_value(config_file->get_value("params", "loop_offset", 0));
			bar_beats_edit->set_value(config_file->get_value("params", "bar_beats", 4));

			Vector<String> keys = config_file->get_section_keys("params");
			for (const String &K : keys) {
				params[K] = config_file->get_value("params", K);
			}
		} else {
			bpm_edit->set_value(false);
			bpm_enabled->set_pressed(false);
			beats_edit->set_value(0);
			beats_enabled->set_pressed(false);
			bar_beats_edit->set_value(4);
			loop->set_pressed(false);
			loop_offset->set_value(0);
		}

		_preview_zoom_reset();
		updating_settings = false;
		_settings_changed();

		set_title(vformat(TTR("Audio Stream Importer: %s"), in_path.get_file()));
		popup_centered();
	}
}

void AudioStreamImportSettingsDialog::_settings_changed() {
	if (updating_settings) {
		return;
	}

	updating_settings = true;
	stream->call("set_loop", loop->is_pressed());
	stream->call("set_loop_offset", loop_offset->get_value());
	if (loop->is_pressed()) {
		loop_offset->set_editable(true);
	} else {
		loop_offset->set_editable(false);
	}

	if (bpm_enabled->is_pressed()) {
		stream->call("set_bpm", bpm_edit->get_value());
		beats_enabled->set_disabled(false);
		beats_edit->set_editable(true);
		bar_beats_edit->set_editable(true);
		double bpm = bpm_edit->get_value();
		if (bpm > 0) {
			float beat_size = 60 / float(bpm);
			int beat_max = int((stream->get_length() + 0.001) / beat_size);
			int current_beat = beats_edit->get_value();
			beats_edit->set_max(beat_max);
			if (current_beat > beat_max) {
				beats_edit->set_value(beat_max);
				stream->call("set_beat_count", beat_max);
			}
		}
		stream->call("set_bar_beats", bar_beats_edit->get_value());
	} else {
		stream->call("set_bpm", 0);
		stream->call("set_bar_beats", 4);
		beats_enabled->set_disabled(true);
		beats_edit->set_editable(false);
		bar_beats_edit->set_editable(false);
	}
	if (bpm_enabled->is_pressed() && beats_enabled->is_pressed()) {
		stream->call("set_beat_count", beats_edit->get_value());
	} else {
		stream->call("set_beat_count", 0);
	}

	updating_settings = false;

	_preview->queue_redraw();
	_indicator->queue_redraw();
	color_rect->queue_redraw();
}

void AudioStreamImportSettingsDialog::_reimport() {
	params["loop"] = loop->is_pressed();
	params["loop_offset"] = loop_offset->get_value();
	params["bpm"] = bpm_enabled->is_pressed() ? double(bpm_edit->get_value()) : double(0);
	params["beat_count"] = (bpm_enabled->is_pressed() && beats_enabled->is_pressed()) ? int(beats_edit->get_value()) : int(0);
	params["bar_beats"] = (bpm_enabled->is_pressed()) ? int(bar_beats_edit->get_value()) : int(4);

	EditorFileSystem::get_singleton()->reimport_file_with_custom_parameters(path, importer, params);
}

AudioStreamImportSettingsDialog::AudioStreamImportSettingsDialog() {
	get_ok_button()->set_text(TTR("Reimport"));
	get_cancel_button()->set_text(TTR("Close"));

	VBoxContainer *main_vbox = heap_new(VBoxContainer);
	add_child(main_vbox);

	HBoxContainer *loop_hb = heap_new(HBoxContainer);
	loop_hb->add_theme_constant_override("separation", 4 * EDSCALE);
	loop = heap_new(CheckBox);
	loop->set_text(TTR("Enable"));
	loop->set_tooltip_text(TTR("Enables looping."));
	loop->connect(SCENE_NAME(toggled), member_callable(this, &AudioStreamImportSettingsDialog::_settings_changed).unbind(1));
	loop_hb->add_child(loop);
	loop_hb->add_spacer();
	loop_hb->add_child(heap_new(Label(TTR("Offset:"))));
	loop_offset = heap_new(SpinBox);
	loop_offset->set_accessibility_name(TTRC("Offset:"));
	loop_offset->set_max(10000);
	loop_offset->set_step(0.001);
	loop_offset->set_format("%s s");
	loop_offset->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	loop_offset->set_stretch_ratio(0.33);
	loop_offset->set_tooltip_text(TTR("The loop start position, in seconds.\nThis is the position the stream's playback will return to when the end of the loop is reached."));
	loop_offset->connect(SCENE_NAME(value_changed), member_callable(this, &AudioStreamImportSettingsDialog::_settings_changed).unbind(1));
	loop_hb->add_child(loop_offset);
	main_vbox->add_margin_child(TTR("Loop:"), loop_hb);

	HBoxContainer *interactive_hb = heap_new(HBoxContainer);
	interactive_hb->add_theme_constant_override("separation", 4 * EDSCALE);
	bpm_enabled = heap_new(CheckBox);
	bpm_enabled->set_text((TTR("BPM:")));
	bpm_enabled->connect(SCENE_NAME(toggled), member_callable(this, &AudioStreamImportSettingsDialog::_settings_changed).unbind(1));
	interactive_hb->add_child(bpm_enabled);
	bpm_edit = heap_new(SpinBox);
	bpm_edit->set_max(400);
	bpm_edit->set_step(0.01);
	bpm_edit->set_accessibility_name(TTRC("BPM:"));
	bpm_edit->set_tooltip_text(TTR("The stream's tempo, in beats per minute, used for tempo-synced looping and interactive streams.\nThis is required in order to configure beat and bar information."));
	bpm_edit->connect(SCENE_NAME(value_changed), member_callable(this, &AudioStreamImportSettingsDialog::_settings_changed).unbind(1));
	interactive_hb->add_child(bpm_edit);
	interactive_hb->add_spacer();
	beats_enabled = heap_new(CheckBox);
	beats_enabled->set_text(TTR("Beat Count:"));
	beats_enabled->connect(SCENE_NAME(toggled), member_callable(this, &AudioStreamImportSettingsDialog::_settings_changed).unbind(1));
	interactive_hb->add_child(beats_enabled);
	beats_edit = heap_new(SpinBox);
	beats_edit->set_tooltip_text(TTR("The stream's length, in number of beats, used for tempo-synced looping and interactive streams.\nIf 0, the stream's duration will be used instead.\nIt is recommended to set this value (either manually or by clicking on a beat number in the preview) to ensure tempo-synced looping works properly."));
	beats_edit->set_max(99999);
	beats_edit->set_accessibility_name(TTRC("Beat Count:"));
	beats_edit->connect(SCENE_NAME(value_changed), member_callable(this, &AudioStreamImportSettingsDialog::_settings_changed).unbind(1));
	interactive_hb->add_child(beats_edit);
	bar_beats_label = heap_new(Label(TTR("Bar Beats:")));
	interactive_hb->add_child(bar_beats_label);
	bar_beats_edit = heap_new(SpinBox);
	bar_beats_edit->set_tooltip_text(TTR("The number of beats in a single bar of the stream, used for beat-synced looping and interactive streams."));
	bar_beats_edit->set_min(2);
	bar_beats_edit->set_max(32);
	bar_beats_edit->set_accessibility_name(TTRC("Bar Beats:"));
	bar_beats_edit->connect(SCENE_NAME(value_changed), member_callable(this, &AudioStreamImportSettingsDialog::_settings_changed).unbind(1));
	interactive_hb->add_child(bar_beats_edit);
	main_vbox->add_margin_child(TTR("Music Information:"), interactive_hb);

	color_rect = heap_new(ColorRect);
	main_vbox->add_margin_child(TTR("Preview:"), color_rect, true);
	color_rect->set_custom_minimum_size(Size2(600, 200) * EDSCALE);
	color_rect->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	_player = heap_new(AudioStreamPlayer);
	_player->connect(SCENE_NAME(finished), member_callable(this, &AudioStreamImportSettingsDialog::_on_finished));
	color_rect->add_child(_player);

	VBoxContainer *vbox = heap_new(VBoxContainer);
	vbox->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT, Control::PRESET_MODE_MINSIZE, 0);
	color_rect->add_child(vbox);
	vbox->set_v_size_flags(Control::SIZE_EXPAND_FILL);

	_preview = heap_new(ColorRect);
	_preview->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	_preview->connect(SCENE_NAME(draw), member_callable(this, &AudioStreamImportSettingsDialog::_draw_preview));
	_preview->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vbox->add_child(_preview);

	zoom_bar = heap_new(HScrollBar);
	zoom_bar->hide();
	vbox->add_child(zoom_bar);
	zoom_bar->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	zoom_bar->connect(SCENE_NAME(value_changed), member_callable(this, &AudioStreamImportSettingsDialog::_preview_zoom_offset_changed));

	HBoxContainer *hbox = heap_new(HBoxContainer);
	hbox->add_theme_constant_override("separation", 0);
	vbox->add_child(hbox);

	_indicator = heap_new(Control);
	_indicator->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	_indicator->connect(SCENE_NAME(draw), member_callable(this, &AudioStreamImportSettingsDialog::_draw_indicator));
	_indicator->connect(SCENE_NAME(gui_input), member_callable(this, &AudioStreamImportSettingsDialog::_on_input_indicator));
	_indicator->connect(SCENE_NAME(mouse_exited), member_callable(this, &AudioStreamImportSettingsDialog::_on_indicator_mouse_exited));
	_preview->add_child(_indicator);

	_play_button = heap_new(Button);
	_play_button->set_accessibility_name(TTRC("Play"));
	_play_button->set_flat(true);
	hbox->add_child(_play_button);
	_play_button->connect(SCENE_NAME(pressed), member_callable(this, &AudioStreamImportSettingsDialog::_play));

	_stop_button = heap_new(Button);
	_stop_button->set_accessibility_name(TTRC("Stop"));
	_stop_button->set_flat(true);
	hbox->add_child(_stop_button);
	_stop_button->connect(SCENE_NAME(pressed), member_callable(this, &AudioStreamImportSettingsDialog::_stop));

	_current_label = heap_new(Label);
	_current_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	_current_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	_current_label->set_modulate(Color(1, 1, 1, 0.5));
	hbox->add_child(_current_label);

	_duration_label = heap_new(Label);
	hbox->add_child(_duration_label);

	zoom_in = heap_new(Button);
	zoom_in->set_accessibility_name(TTRC("Zoom In"));
	zoom_in->set_flat(true);
	zoom_reset = heap_new(Button);
	zoom_reset->set_accessibility_name(TTRC("Reset Zoom"));
	zoom_reset->set_flat(true);
	zoom_out = heap_new(Button);
	zoom_out->set_accessibility_name(TTRC("Zoom Out"));
	zoom_out->set_flat(true);
	hbox->add_child(zoom_out);
	hbox->add_child(zoom_reset);
	hbox->add_child(zoom_in);
	zoom_in->connect(SCENE_NAME(pressed), member_callable(this, &AudioStreamImportSettingsDialog::_preview_zoom_in));
	zoom_reset->connect(SCENE_NAME(pressed), member_callable(this, &AudioStreamImportSettingsDialog::_preview_zoom_reset));
	zoom_out->connect(SCENE_NAME(pressed), member_callable(this, &AudioStreamImportSettingsDialog::_preview_zoom_out));

	singleton = this;
}
