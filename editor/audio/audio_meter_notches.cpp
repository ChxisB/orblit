/**************************************************************************/
/*  audio_meter_notches.cpp                                               */

#include "audio_meter_notches.h"

#include "core/object/class_registry.h"
#include "editor/audio/audio_bus_rules.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/font.h"
#include "scene/scene_string_names.h"

void EditorAudioMeterNotches::add_notch(float in_normalized_offset, float in_db_value, bool in_render_value) {
	notches.push_back({ in_normalized_offset, in_db_value, in_render_value });
}

Size2 EditorAudioMeterNotches::get_minimum_size() const {
	Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const float font_height = font->get_height(font_size);

	float width = 0;
	float height = 0;
	for (const Notch &notch : notches) {
		if (!notch.labeled) {
			continue;
		}
		width = MAX(width, font->get_string_size(audio_bus_rules::notch_text(notch.db), HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x);
		height += font_height;
	}

	return Size2(width + (LINE_LENGTH + LABEL_SPACE), height);
}

void EditorAudioMeterNotches::_update_theme_item_cache() {
	Control::_update_theme_item_cache();

	theme_cache.notch_color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));

	theme_cache.font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	theme_cache.font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
}

void EditorAudioMeterNotches::register_members() {
	ClassRegistry::bind_method("add_notch", &EditorAudioMeterNotches::add_notch);
	ClassRegistry::bind_method("_draw_audio_notches", &EditorAudioMeterNotches::_draw_audio_notches);
}

void EditorAudioMeterNotches::_notification(int in_what) {
	if (in_what == NOTIFICATION_DRAW) {
		_draw_audio_notches();
	}
}

void EditorAudioMeterNotches::_draw_audio_notches() {
	const float font_height = theme_cache.font->get_height(theme_cache.font_size);

	for (const Notch &notch : notches) {
		const float y = (1.0f - notch.position) * get_size().y;
		draw_line(Vector2(0, y), Vector2(LINE_LENGTH * EDSCALE, y), theme_cache.notch_color, Math::round(EDSCALE));

		if (notch.labeled) {
			const Vector2 baseline((LINE_LENGTH + LABEL_SPACE) * EDSCALE, y + (font_height / 4));
			draw_string(theme_cache.font, baseline, audio_bus_rules::notch_text(notch.db), HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size, theme_cache.notch_color);
		}
	}
}
