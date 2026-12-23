/**************************************************************************/
/*  editor_audio_stream_picker.cpp                                        */

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/audio/audio_stream_preview.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_resource_picker.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "systems/audio/audio_system.h"
#include "systems/rendering/rendering_system.h"

// The stream's own name, else its file name, else what kind of stream it is.
static String _picker_stream_caption(const Ref<AudioStream> &p_stream) {
	if (!p_stream->get_name().is_empty()) {
		return p_stream->get_name();
	}
	if (p_stream->get_path().is_resource_file()) {
		return p_stream->get_path().get_file();
	}
	const String class_name = p_stream->get_class();
	return class_name == "AudioStream" ? class_name : class_name.replace_first("AudioStream", "");
}

void EditorAudioStreamPicker::_notification(int p_what) {
	if (p_what == NOTIFICATION_START || p_what == NOTIFICATION_THEME_CHANGED) {
		_update_resource();
		return;
	}
	if (p_what != NOTIFICATION_INTERNAL_FRAME) {
		return;
	}
	const Ref<AudioStream> stream = get_edited_resource();
	if (stream.is_valid()) {
		_poll_preview(stream);
		_poll_playback(stream);
	}
}

// The preview is generated in the background, so the waveform fills in over several frames.
void EditorAudioStreamPicker::_poll_preview(const Ref<AudioStream> &p_stream) {
	if (p_stream->get_length() <= 0) {
		return;
	}
	const Ref<AudioStreamPreview> preview = AudioStreamPreviewGenerator::get_singleton()->generate_preview(p_stream);
	if (preview.is_valid() && preview->get_version() != last_preview_version) {
		stream_preview_rect->queue_redraw();
		last_preview_version = preview->get_version();
	}
}

// Keeps the playheads in step with what the mixer reported in the last 300 ms.
void EditorAudioStreamPicker::_poll_playback(const Ref<AudioStream> &p_stream) {
	AudioSystem *audio = AudioSystem::get_singleton();
	const uint64_t silent_frames = audio->get_mixed_frames() - p_stream->get_tagged_frame();

	if (silent_frames * 1000 / audio->get_mix_rate() >= 300) {
		if (tagged_frame_offset_count != 0) {
			stream_preview_rect->queue_redraw();
		}
		tagged_frame_offset_count = 0;
		return;
	}

	const uint32_t count = p_stream->get_tagged_frame_count();
	const uint32_t kept = MIN(count, uint32_t(MAX_TAGGED_FRAMES));
	float offsets[MAX_TAGGED_FRAMES];
	bool differ = count != tagged_frame_offset_count;
	for (uint32_t i = 0; i < kept; i++) {
		offsets[i] = p_stream->get_tagged_frame_offset(i);
		differ = differ || offsets[i] != tagged_frame_offsets[i];
	}

	if (differ) {
		tagged_frame_offset_count = kept;
		for (uint32_t i = 0; i < kept; i++) {
			tagged_frame_offsets[i] = offsets[i];
		}
	}
	stream_preview_rect->queue_redraw();
}

void EditorAudioStreamPicker::_update_resource() {
	EditorResourcePicker::_update_resource();

	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const Ref<AudioStream> stream = get_edited_resource();

	// A stream with a length gets room for a waveform above its caption.
	const bool has_waveform = stream.is_valid() && stream->get_length() > 0.0;
	set_assign_button_min_size(Size2(1, font->get_height(font_size) * (has_waveform ? 3.0 : 1.5)));

	stream_preview_rect->queue_redraw();
}

void EditorAudioStreamPicker::_preview_draw() {
	const Ref<AudioStream> stream = get_edited_resource();
	if (stream.is_null()) {
		get_assign_button()->set_text(TTR("<empty>"));
		return;
	}
	get_assign_button()->set_text("");

	const Size2i size = stream_preview_rect->get_size();
	Rect2 area(Point2(), size);
	const float length = stream->get_length();

	if (length > 0 && size.width > 0) {
		// The waveform takes the top half and the caption moves under it.
		area.size.height *= 0.5;
		_draw_waveform(stream, area);
		area.position.y += area.size.height;
	}
	_draw_caption(stream, area);
}

// One vertical line per pixel column, from the quietest to the loudest sample under it.
void EditorAudioStreamPicker::_draw_waveform(const Ref<AudioStream> &p_stream, const Rect2 &p_area) {
	const Ref<AudioStreamPreview> preview = AudioStreamPreviewGenerator::get_singleton()->generate_preview(p_stream);
	const float length = preview->get_length();
	const int columns = p_area.size.width;

	Vector<Vector2> points;
	points.resize(columns * 2);
	Vector2 *write = points.ptrw();

	for (int i = 0; i < columns; i++) {
		const float from = i * length / columns;
		const float to = (i + 1) * length / columns;
		const float low = preview->get_min(from, to) * 0.5 + 0.5;
		const float high = preview->get_max(from, to) * 0.5 + 0.5;
		write[i * 2] = Vector2(i + 1, p_area.position.y + low * p_area.size.y);
		write[i * 2 + 1] = Vector2(i + 1, p_area.position.y + high * p_area.size.y);
	}

	const Vector<Color> colors = { get_theme_color(CACHED_NAME("contrast_color_2"), EditorStringName(Editor)) };
	RS::get_singleton()->canvas_item_add_multiline(stream_preview_rect->get_canvas_item(), points, colors);
	_draw_playheads(length, p_area);
}

void EditorAudioStreamPicker::_draw_playheads(float p_length, const Rect2 &p_area) {
	if (!tagged_frame_offset_count) {
		return;
	}
	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	const int width = p_area.size.width;

	for (uint32_t i = 0; i < tagged_frame_offset_count; i++) {
		const int x = CLAMP(tagged_frame_offsets[i] * width / p_length, 0, width);
		// Some streams always report 0, so the very start is never marked.
		if (x != 0) {
			stream_preview_rect->draw_rect(Rect2i(x, 0, 2, p_area.size.height), accent);
		}
	}
}

// The icon and name, centered in `p_area`. A playing stream shows a blinking play icon.
void EditorAudioStreamPicker::_draw_caption(const Ref<AudioStream> &p_stream, const Rect2 &p_area) {
	Ref<Texture2D> icon;
	Color modulate(1, 1, 1, 1);
	if (tagged_frame_offset_count > 0) {
		icon = get_editor_theme_icon(CACHED_NAME("Play"));
		if ((OS::get_singleton()->get_ticks_msec() % 500) > 250) {
			modulate = Color(1, 0.5, 0.5, 1);
		}
	} else {
		icon = EditorNode::get_singleton()->get_object_icon(p_stream.ptr());
	}
	const float icon_y = p_area.position.y + (p_area.size.height - icon->get_height()) / 2;
	stream_preview_rect->draw_texture(icon, Point2i(EDSCALE * 4, icon_y), modulate);

	const int width = p_area.size.width;
	const float text_width = width - 4 * EDSCALE - icon->get_width();
	if (text_width <= 0) {
		return;
	}
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const float baseline = p_area.position.y + font->get_ascent(font_size) + (p_area.size.height - font->get_height(font_size)) / 2;
	const Color color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	stream_preview_rect->draw_string(font, Point2i(width - text_width, baseline), _picker_stream_caption(p_stream), HORIZONTAL_ALIGNMENT_CENTER, text_width, font_size, color);
}

EditorAudioStreamPicker::EditorAudioStreamPicker() :
		EditorResourcePicker(true) {
	// The drawing sits under the assign button's own contents and lets clicks through.
	stream_preview_rect = heap_new(Control);
	stream_preview_rect->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	stream_preview_rect->set_offset(SIDE_TOP, 1);
	stream_preview_rect->set_offset(SIDE_BOTTOM, -1);
	stream_preview_rect->set_offset(SIDE_RIGHT, -1);
	stream_preview_rect->set_mouse_filter(MOUSE_FILTER_IGNORE);
	stream_preview_rect->connect(SCENE_NAME(draw), member_callable(this, &EditorAudioStreamPicker::_preview_draw));

	get_assign_button()->add_child(stream_preview_rect);
	get_assign_button()->move_child(stream_preview_rect, 0);
	set_internal_frame_enabled(true);
}
