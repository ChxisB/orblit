/**************************************************************************/
/*  audio_stream_editor_plugin.cpp                                        */

#include "audio_stream_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/audio/audio_stream_preview.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/audio/audio_stream_wav.h"
#include "systems/rendering/rendering_system.h"

// AudioStreamEditor

void AudioStreamEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			AudioStreamPreviewGenerator::get_singleton()->connect(CACHED_NAME("preview_updated"), member_callable(this, &AudioStreamEditor::_preview_changed));
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			Ref<Font> font = get_theme_font(CACHED_NAME("status_source"), EditorStringName(EditorFonts));

			_current_label->add_theme_font_override(SCENE_NAME(font), font);
			_duration_label->add_theme_font_override(SCENE_NAME(font), font);

			_play_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("MainPlay")));
			_stop_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Stop")));
			_preview->set_color(get_theme_color(CACHED_NAME("dark_color_2"), EditorStringName(Editor)));

			set_color(get_theme_color(CACHED_NAME("dark_color_1"), EditorStringName(Editor)));

			_indicator->queue_redraw();
			_preview->queue_redraw();
		} break;
		case NOTIFICATION_FRAME: {
			_current = _player->get_playback_position();
			_indicator->queue_redraw();
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible_in_stage()) {
				_stop();
			}
		} break;
		default: {
		} break;
	}
}

void AudioStreamEditor::_draw_preview() {
	if (stream.is_null() || stream->get_length() <= 0.0) {
		return;
	}

	Size2 size = get_size();
	int width = size.width;
	if (width <= 0) {
		return; // No points to draw.
	}

	Ref<AudioStreamPreview> preview = AudioStreamPreviewGenerator::get_singleton()->generate_preview(stream);

	Rect2 rect = _preview->get_rect();

	float preview_len = preview->get_length();

	Vector<Vector2> points;
	points.resize(width * 2);

	for (int i = 0; i < width; i++) {
		float ofs = i * preview_len / size.width;
		float ofs_n = (i + 1) * preview_len / size.width;
		float max = preview->get_max(ofs, ofs_n) * 0.5 + 0.5;
		float min = preview->get_min(ofs, ofs_n) * 0.5 + 0.5;

		int idx = i;
		points.write[idx * 2 + 0] = Vector2(i + 1, rect.position.y + min * rect.size.y);
		points.write[idx * 2 + 1] = Vector2(i + 1, rect.position.y + max * rect.size.y);
	}

	Vector<Color> colors = { get_theme_color(CACHED_NAME("contrast_color_2"), EditorStringName(Editor)) };

	RS::get_singleton()->canvas_item_add_multiline(_preview->get_canvas_item(), points, colors);
}

void AudioStreamEditor::_preview_changed(ObjectID in_which) {
	if (stream.is_valid() && stream->get_instance_id() == in_which) {
		_preview->queue_redraw();
	}
}

void AudioStreamEditor::_stream_changed() {
	if (!is_visible()) {
		return;
	}
	queue_redraw();
}

void AudioStreamEditor::_play() {
	if (_player->is_playing()) {
		_pausing = true;
		_player->stop();
		_play_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("MainPlay")));
		set_frame_enabled(false);
	} else {
		_pausing = false;
		_player->play(_current);
		_play_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Pause")));
		set_frame_enabled(true);
	}
}

void AudioStreamEditor::_stop() {
	_player->stop();
	_play_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("MainPlay")));
	_current = 0;
	_indicator->queue_redraw();
	set_frame_enabled(false);
}

void AudioStreamEditor::_on_finished() {
	_play_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("MainPlay")));
	if (!_pausing) {
		_current = 0;
		_indicator->queue_redraw();
	} else {
		_pausing = false;
	}
	set_frame_enabled(false);
}

void AudioStreamEditor::_draw_indicator() {
	if (stream.is_null()) {
		return;
	}

	Rect2 rect = _preview->get_rect();
	float len = stream->get_length();
	if (len <= 0.0f) {
		_current_label->set_text(String::num(_current, 2).pad_decimals(2) + " /");
		return;
	}

	float ofs_x = _current / len * rect.size.width;
	const Color col = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	Ref<Texture2D> icon = get_editor_theme_icon(CACHED_NAME("TimelineIndicator"));
	_indicator->draw_line(Point2(ofs_x, 0), Point2(ofs_x, rect.size.height), col, Math::round(2 * EDSCALE));
	_indicator->draw_texture(
			icon,
			Point2(ofs_x - icon->get_width() * 0.5, 0),
			col);

	_current_label->set_text(String::num(_current, 2).pad_decimals(2) + " /");
}

void AudioStreamEditor::_on_input_indicator(Ref<InputEvent> in_event) {
	const Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT) {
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
	}
}

void AudioStreamEditor::_seek_to(real_t in_x_arg) {
	_current = in_x_arg / _preview->get_rect().size.x * stream->get_length();
	_current = CLAMP(_current, 0, stream->get_length());
	_player->seek(_current);
	_indicator->queue_redraw();
}

void AudioStreamEditor::set_stream(const Ref<AudioStream> &in_stream) {
	if (stream.is_valid()) {
		stream->disconnect_changed(member_callable(this, &AudioStreamEditor::_stream_changed));
	}

	stream = in_stream;
	if (stream.is_null()) {
		hide();
		return;
	}
	stream->connect_changed(member_callable(this, &AudioStreamEditor::_stream_changed));

	_player->set_stream(stream);
	_current = 0;

	const double length = stream->get_length();

	if (length > 0.0) {
		_duration_label->set_text(String::num(length, 2).pad_decimals(2) + "s");
	} else {
		_duration_label->set_text(TTR("Dynamic"));
	}

	queue_redraw();
}

AudioStreamEditor::AudioStreamEditor() {
	set_custom_minimum_size(Size2(1, 100) * EDSCALE);

	_player = heap_new(AudioStreamPlayer);
	_player->connect(SCENE_NAME(finished), member_callable(this, &AudioStreamEditor::_on_finished));
	add_child(_player);

	VBoxContainer *vbox = heap_new(VBoxContainer);
	vbox->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	add_child(vbox);

	_preview = heap_new(ColorRect);
	_preview->set_v_size_flags(SIZE_EXPAND_FILL);
	_preview->connect(SCENE_NAME(draw), member_callable(this, &AudioStreamEditor::_draw_preview));
	vbox->add_child(_preview);

	_indicator = heap_new(Control);
	_indicator->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	_indicator->connect(SCENE_NAME(draw), member_callable(this, &AudioStreamEditor::_draw_indicator));
	_indicator->connect(SCENE_NAME(gui_input), member_callable(this, &AudioStreamEditor::_on_input_indicator));
	_preview->add_child(_indicator);

	HBoxContainer *hbox = heap_new(HBoxContainer);
	hbox->add_theme_constant_override("separation", 0);
	vbox->add_child(hbox);

	_play_button = heap_new(Button);
	hbox->add_child(_play_button);
	_play_button->set_flat(true);
	_play_button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	_play_button->connect(SCENE_NAME(pressed), member_callable(this, &AudioStreamEditor::_play));
	_play_button->set_shortcut(ED_SHORTCUT("audio_stream_editor/audio_preview_play_pause", TTRC("Audio Preview Play/Pause"), Key::SPACE));
	_play_button->set_accessibility_name(TTRC("Play"));

	_stop_button = heap_new(Button);
	hbox->add_child(_stop_button);
	_stop_button->set_flat(true);
	_stop_button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	_stop_button->connect(SCENE_NAME(pressed), member_callable(this, &AudioStreamEditor::_stop));
	_stop_button->set_accessibility_name(TTRC("Stop"));

	_current_label = heap_new(Label);
	_current_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	_current_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	_current_label->set_modulate(Color(1, 1, 1, 0.5));
	hbox->add_child(_current_label);

	_duration_label = heap_new(Label);
	hbox->add_child(_duration_label);
}

void EditorInspectorPluginAudioStream::parse_begin(Object *in_object) {
	AudioStream *stream = Object::cast_to<AudioStream>(in_object);

	AudioStreamEditor *editor = heap_new(AudioStreamEditor);
	editor->set_stream(Ref<AudioStream>(stream));
	add_custom_control(editor);
}

// EditorInspectorPluginAudioStream

bool EditorInspectorPluginAudioStreamWAV::can_handle(Object *in_object) {
	return Object::cast_to<AudioStreamWAV>(in_object) != nullptr;
}
