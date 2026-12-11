/**************************************************************************/
/*  font_preview.cpp                                                      */

#include "editor/scene/ui/font_preview.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"

void FontPreview::_notification(int in_what) {
	if (in_what == NOTIFICATION_DRAW) {
		_draw_preview();
	} else if (in_what == NOTIFICATION_EXIT_STAGE) {
		_release_font();
	}
}

void FontPreview::_release_font() {
	if (shown_font.is_valid()) {
		shown_font->disconnect_changed(member_callable(static_cast<CanvasItem *>(this), &CanvasItem::queue_redraw));
	}
}

void FontPreview::set_data(const Ref<Font> &in_font) {
	_release_font();
	shown_font = in_font;
	if (shown_font.is_valid()) {
		shown_font->connect_changed(member_callable(static_cast<CanvasItem *>(this), &CanvasItem::queue_redraw));
	}
	queue_redraw();
}

String FontPreview::_title() const {
	String title = shown_font->get_font_name();
	const String style = shown_font->get_font_style_name();
	if (!style.is_empty()) {
		title = vformat("%s (%s)", title, style);
	}
	if (shown_font->is_class("FontVariation")) {
		// TRANSLATORS: This refers to variable font config, appended to the font name.
		title += " - " + TTR("Variation");
	}
	return title;
}

String FontPreview::_sample() const {
	// One or two letters of many scripts. A font shows the ones it has.
	static const String candidates = U"12漢字ԱբΑαАбΑαאבابܐܒހށआআਆઆଆஆఆಆആආกิກິༀကႠა한글ሀᎣᐁᚁᚠᜀᜠᝀᝠកᠠᤁᥐAb😀";
	String sample;
	for (int i = 0; i < candidates.length(); i++) {
		if (shown_font->has_char(candidates[i])) {
			sample += candidates[i];
		}
	}
	if (sample.is_empty()) {
		sample = shown_font->get_supported_chars().substr(0, 6);
	}
	return sample;
}

void FontPreview::_draw_preview() {
	if (shown_font.is_null()) {
		return;
	}
	const Ref<Font> label_font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int label_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	Color color = get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
	const Point2 title_position(0, label_font->get_height(label_size) + 2 * EDSCALE);

	// A font without a name is one that did not load.
	if (!shown_font->get_font_name().is_empty()) {
		label_font->draw_string(get_canvas_item(), title_position, _title(), HORIZONTAL_ALIGNMENT_CENTER, get_size().x, label_size, color);
		const String sample = _sample();
		if (!sample.is_empty()) {
			const Point2 sample_position(0, label_font->get_height(label_size) + shown_font->get_height(25 * EDSCALE));
			shown_font->draw_string(get_canvas_item(), sample_position, sample, HORIZONTAL_ALIGNMENT_CENTER, get_size().x, 25 * EDSCALE, color);
			return;
		}
	}
	color.a *= 0.5;
	label_font->draw_string(get_canvas_item(), title_position, TTR("Unable to preview font"), HORIZONTAL_ALIGNMENT_CENTER, get_size().x, label_size, color);
}

Size2 FontPreview::get_minimum_size() const {
	return Vector2(64, 64) * EDSCALE;
}

FontPreview::FontPreview() {
	set_clip_contents(true);
}

bool EditorInspectorPluginFontPreview::can_handle(Object *in_object) {
	return Object::cast_to<Font>(in_object) != nullptr;
}

void EditorInspectorPluginFontPreview::parse_begin(Object *in_object) {
	Font *font = Object::cast_to<Font>(in_object);
	RETURN_IF_NULL(font);

	FontPreview *preview = heap_new(FontPreview);
	preview->set_data(font);
	add_custom_control(preview);
}
