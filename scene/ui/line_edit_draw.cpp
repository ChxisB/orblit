/**************************************************************************/
/*  line_edit_draw.cpp                                                    */

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "scene/ui/line_edit.h"
#include "systems/display/accessibility_system.h"
#include "systems/rendering/rendering_system.h"
#include "systems/text/text_system.h"

namespace line_edit_draw {

// Calls `in_draw` for each glyph that fits inside the text area, in drawing order. A glyph can
// repeat, and every repeat counts. The walk stops once it passes the right edge.
template <typename DrawGlyph>
void visit_glyphs_in_view(const Glyph *in_glyphs, int in_count, Vector2 in_origin, int in_start_x, int in_end_x, DrawGlyph in_draw) {
	for (int i = 0; i < in_count; i++) {
		for (int repeat = 0; repeat < in_glyphs[i].repeat; repeat++) {
			if (std::ceil(in_origin.x) >= in_start_x && (in_origin.x + in_glyphs[i].advance) <= in_end_x) {
				in_draw(in_glyphs[i], in_origin);
			}
			in_origin.x += in_glyphs[i].advance;
		}
		if (in_origin.x >= in_end_x) {
			break;
		}
	}
}

} // namespace line_edit_draw

/* Layout. */

// What drawing needs to know about the field, worked out once per draw.
struct LineEdit::FieldLayout {
	Ref<StyleBox> style;
	Size2 size;
	bool rtl = false;
	bool using_placeholder = false;
	float text_width = 0.0;
	float text_height = 0.0;
	int text_start_x = 0;
	int text_end_x = 0;
	int content_height = 0;
	int text_top = 0;
};

// Drawing rounds the room after the text up to whole pixels. Hit testing does not.
int LineEdit::_get_drawn_text_start_x(const Ref<StyleBox> &in_style) const {
	const float text_width = TS->shaped_text_get_size(text_rid).x;
	return _get_text_start_x(in_style, get_size().width - Math::ceil(in_style->get_margin(SIDE_RIGHT) + text_width));
}

LineEdit::FieldLayout LineEdit::_get_field_layout() const {
	FieldLayout layout;
	layout.style = is_editable() ? theme_cache.normal : theme_cache.read_only;
	layout.size = get_size();
	layout.rtl = is_layout_rtl();
	layout.using_placeholder = _is_showing_placeholder();
	layout.text_width = TS->shaped_text_get_size(text_rid).x;
	layout.text_height = TS->shaped_text_get_size(text_rid).y;
	layout.text_start_x = _get_drawn_text_start_x(layout.style);

	const int width = layout.size.width;
	const int height = layout.size.height;
	layout.text_end_x = width - layout.style->get_margin(SIDE_RIGHT);
	if (_has_edge_icon() && !layout.rtl) {
		layout.text_end_x -= _get_edge_icon_size().width;
	}
	layout.content_height = height - layout.style->get_minimum_size().height;
	layout.text_top = layout.style->get_offset().y + (layout.content_height - layout.text_height) / 2;
	return layout;
}

/* Drawing. */

void LineEdit::_draw_field() {
	const FieldLayout layout = _get_field_layout();
	const RID item_rid = get_canvas_item();

	if (!flat) {
		layout.style->draw(item_rid, Rect2(Point2(), layout.size));
	}

	if (has_focus(Engine::get_singleton()->is_editor_hint() || GET_PROJECT_SETTING_CACHED(int, "gui/common/show_focus_state_on_pointer_event") != 1)) {
		theme_cache.focus->draw(item_rid, Rect2(Point2(), layout.size));
	}

	if (_has_edge_icon()) {
		_draw_edge_icon(item_rid, layout);
	}
	_draw_selection(item_rid, layout);
	_draw_text(item_rid, layout);
	_draw_carets(item_rid, layout);

	if (editing) {
		_update_ime_window_position();
	}
}

void LineEdit::_draw_edge_icon(const RID &in_canvas_item, const FieldLayout &in_layout) {
	const Ref<Texture2D> icon = _get_edge_icon();
	const Point2 icon_size = _get_right_icon_size(icon);
	const int width = in_layout.size.width;
	const int height = in_layout.size.height;

	Color tint(1, 1, 1, !is_editable() ? .5 * .9 : .9);
	if (_is_clear_button_shown()) {
		const bool is_pressed = clear_button_status.press_attempt && clear_button_status.pressing_inside;
		tint = is_pressed ? theme_cache.clear_button_color_pressed : theme_cache.clear_button_color;
	}

	Point2 icon_position = Point2(width - icon_size.width - in_layout.style->get_margin(SIDE_RIGHT), height / 2 - icon_size.height / 2);
	if (in_layout.rtl) {
		icon_position.x = in_layout.style->get_margin(SIDE_LEFT);
	}
	draw_texture_rect(icon, Rect2(icon_position, icon_size), false, tint);
}

void LineEdit::_draw_selection(const RID &in_canvas_item, const FieldLayout &in_layout) {
	if (!selection.enabled) {
		return;
	}

	const Vector2 origin = Point2(in_layout.text_start_x + scroll_offset, in_layout.text_top);
	const Vector<Vector2> spans = TS->shaped_text_get_selection(text_rid, selection.begin, selection.end);
	for (int i = 0; i < spans.size(); i++) {
		Rect2 rect = Rect2(spans[i].x + origin.x, origin.y, spans[i].y - spans[i].x, in_layout.text_height);
		if (rect.position.x + rect.size.x <= in_layout.text_start_x || rect.position.x > in_layout.text_end_x) {
			continue;
		}
		if (rect.position.x < in_layout.text_start_x) {
			rect.size.x -= (in_layout.text_start_x - rect.position.x);
			rect.position.x = in_layout.text_start_x;
		}
		if (rect.position.x + rect.size.x > in_layout.text_end_x) {
			rect.size.x = in_layout.text_end_x - rect.position.x;
		}
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas_item, rect, theme_cache.selection_color);
	}
}

void LineEdit::_draw_text(const RID &in_canvas_item, const FieldLayout &in_layout) {
	const Vector2 origin = _get_baseline_origin(in_layout);
	const Glyph *glyphs = TS->shaped_text_get_glyphs(text_rid);
	const int glyph_count = TS->shaped_text_get_glyph_count(text_rid);

	const Color outline_color = theme_cache.font_outline_color;
	const int outline_size = theme_cache.font_outline_size;
	if (outline_size > 0 && outline_color.a > 0) {
		line_edit_draw::visit_glyphs_in_view(glyphs, glyph_count, origin, in_layout.text_start_x, in_layout.text_end_x, [&](const Glyph &in_glyph, const Vector2 &in_position) {
			if (in_glyph.font_rid != RID()) {
				TS->font_draw_glyph_outline(in_glyph.font_rid, in_canvas_item, in_glyph.font_size, outline_size, in_position + Vector2(in_glyph.x_off, in_glyph.y_off), in_glyph.index, outline_color);
			}
		});
	}

	Color font_color = is_editable() ? theme_cache.font_color : theme_cache.font_uneditable_color;
	if (in_layout.using_placeholder) {
		font_color = theme_cache.font_placeholder_color;
	}
	line_edit_draw::visit_glyphs_in_view(glyphs, glyph_count, origin, in_layout.text_start_x, in_layout.text_end_x, [&](const Glyph &in_glyph, const Vector2 &in_position) {
		const bool selected = selection.enabled && in_glyph.start >= selection.begin && in_glyph.end <= selection.end;
		const Color color = selected ? theme_cache.font_selected_color : font_color;
		const Vector2 glyph_position = in_position + Vector2(in_glyph.x_off, in_glyph.y_off);
		if (in_glyph.font_rid != RID()) {
			TS->font_draw_glyph(in_glyph.font_rid, in_canvas_item, in_glyph.font_size, glyph_position, in_glyph.index, color);
		} else if (((in_glyph.flags & TextSystem::GRAPHEME_IS_VIRTUAL) != TextSystem::GRAPHEME_IS_VIRTUAL) && ((in_glyph.flags & TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT) != TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT)) {
			// A glyph that the font lacks is drawn as a box with its code.
			TS->draw_hex_code_box(in_canvas_item, in_glyph.font_size, glyph_position, in_glyph.index, color);
		}
	});
}

// The point where the first glyph sits on its baseline. Carets and the IME underline are placed from it too.
Vector2 LineEdit::_get_baseline_origin(const FieldLayout &in_layout) const {
	return Vector2(in_layout.text_start_x + scroll_offset, in_layout.text_top + TS->shaped_text_get_ascent(text_rid));
}

void LineEdit::_draw_carets(const RID &in_canvas_item, const FieldLayout &in_layout) {
	if (!((caret_can_draw && draw_caret) || drag_caret_force_displayed)) {
		return;
	}

	// The caret keeps a visible width at theme scales below 1.
	const int caret_width = theme_cache.caret_width * MAX(1, theme_cache.base_scale);
	const Vector2 origin = _get_baseline_origin(in_layout);

	if (ime_text.is_empty() || ime_selection.y == 0) {
		_draw_normal_caret(in_canvas_item, in_layout, origin, caret_width);
	}

	if (ime_text.is_empty()) {
		return;
	}

	// The whole composition is underlined, and the part that is being converted gets a thicker line.
	_draw_ime_underline(in_canvas_item, in_layout, origin, TS->shaped_text_get_selection(text_rid, caret_column, caret_column + ime_text.length()), caret_width);
	if (ime_selection.y > 0) {
		_draw_ime_underline(in_canvas_item, in_layout, origin, TS->shaped_text_get_selection(text_rid, caret_column + ime_selection.x, caret_column + ime_selection.x + ime_selection.y), caret_width * 3);
	}
}

void LineEdit::_draw_normal_caret(const RID &in_canvas_item, const FieldLayout &in_layout, const Vector2 &in_origin, int in_caret_width) {
	CaretInfo caret = TS->shaped_text_get_carets(text_rid, ime_text.is_empty() ? caret_column : caret_column + ime_selection.x);
	if (in_layout.using_placeholder || (caret.l_caret == Rect2() && caret.t_caret == Rect2())) {
		// There is no text to place the caret in, so it goes to where text would start.
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas_item, _get_empty_field_caret(in_layout, in_caret_width), theme_cache.caret_color);
		return;
	}

	_draw_caret_direction_markers(in_canvas_item, caret, in_origin, in_caret_width);

	caret.l_caret.position += in_origin;
	caret.l_caret.size.x = in_caret_width;
	RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas_item, caret.l_caret, theme_cache.caret_color);

	caret.t_caret.position += in_origin;
	caret.t_caret.size.x = in_caret_width;
	RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas_item, caret.t_caret, theme_cache.caret_color);
}

Rect2 LineEdit::_get_empty_field_caret(const FieldLayout &in_layout, int in_caret_width) const {
	const int height = theme_cache.font->get_height(theme_cache.font_size);
	const int y = in_layout.style->get_offset().y + (in_layout.content_height - height) / 2;
	const Size2 caret_size = Size2(in_caret_width, height);

	switch (alignment) {
		case HORIZONTAL_ALIGNMENT_CENTER: {
			const int icon_width = right_icon.is_valid() ? right_icon->get_width() : 0;
			const int total_margin = in_layout.style->get_margin(SIDE_LEFT) + in_layout.style->get_margin(SIDE_RIGHT);
			const int center = int(in_layout.size.width - total_margin - icon_width) / 2;
			return Rect2(Vector2(in_layout.style->get_margin(SIDE_LEFT) + MAX(0, center), y), caret_size);
		}
		case HORIZONTAL_ALIGNMENT_RIGHT:
			return Rect2(Vector2(in_layout.rtl ? in_layout.text_start_x : in_layout.text_end_x, y), caret_size);
		case HORIZONTAL_ALIGNMENT_FILL:
		case HORIZONTAL_ALIGNMENT_LEFT:
		default:
			return Rect2(Vector2(in_layout.rtl ? in_layout.text_end_x : in_layout.style->get_offset().x, y), caret_size);
	}
}

// A caret in the middle of a grapheme gets a bar on top, and a caret that splits between two text directions gets a bar for each side.
void LineEdit::_draw_caret_direction_markers(const RID &in_canvas_item, const CaretInfo &in_caret, const Vector2 &in_origin, int in_caret_width) {
	if (in_caret.l_caret != Rect2() && in_caret.l_dir == TextSystem::DIRECTION_AUTO) {
		Rect2 marker = Rect2(in_caret.l_caret.position.x - 2.5 * in_caret_width, in_caret.l_caret.position.y, 6 * in_caret_width, in_caret_width);
		marker.position += in_origin;
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas_item, marker, theme_cache.caret_color);
	} else if (in_caret.l_caret != Rect2() && in_caret.t_caret != Rect2() && in_caret.l_dir != in_caret.t_dir) {
		float shift = (in_caret.l_dir == TextSystem::DIRECTION_LTR) ? 0.5 : -3;
		Rect2 marker = Rect2(in_caret.l_caret.position.x + shift * in_caret_width, in_caret.l_caret.position.y + in_caret.l_caret.size.y - in_caret_width, 3 * in_caret_width, in_caret_width);
		marker.position += in_origin;
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas_item, marker, theme_cache.caret_color);

		shift = (in_caret.t_dir == TextSystem::DIRECTION_LTR) ? 0.5 : -3;
		marker = Rect2(in_caret.t_caret.position.x + shift * in_caret_width, in_caret.t_caret.position.y, 3 * in_caret_width, in_caret_width);
		marker.position += in_origin;
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas_item, marker, theme_cache.caret_color);
	}
}

void LineEdit::_draw_ime_underline(const RID &in_canvas_item, const FieldLayout &in_layout, const Vector2 &in_origin, const Vector<Vector2> &in_spans, int in_thickness) {
	for (int i = 0; i < in_spans.size(); i++) {
		Rect2 rect = Rect2(in_spans[i].x + in_origin.x, in_origin.y, in_spans[i].y - in_spans[i].x, in_layout.text_height);
		if (rect.position.x + rect.size.x <= in_layout.text_start_x || rect.position.x > in_layout.text_end_x) {
			continue;
		}
		if (rect.position.x < in_layout.text_start_x) {
			rect.size.x -= (in_layout.text_start_x - rect.position.x);
			rect.position.x = in_layout.text_start_x;
		} else if (rect.position.x + rect.size.x > in_layout.text_end_x) {
			rect.size.x = in_layout.text_end_x - rect.position.x;
		}
		rect.size.y = in_thickness;
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas_item, rect, theme_cache.caret_color);
	}
}

/* Accessibility. */

void LineEdit::_update_accessibility() {
	const RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	access->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_TEXT_FIELD);
	const bool using_placeholder = _is_showing_placeholder();
	if (using_placeholder && !placeholder.is_empty()) {
		access->update_set_placeholder(element, atr(placeholder));
	}
	access->update_set_flag(element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_READONLY, !editable);

	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_TEXT_SELECTION, member_callable(this, &LineEdit::_accessibility_action_set_selection));
	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_REPLACE_SELECTED_TEXT, member_callable(this, &LineEdit::_accessibility_action_replace_selected));
	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_VALUE, member_callable(this, &LineEdit::_accessibility_action_set_value));
	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SHOW_CONTEXT_MENU, member_callable(this, &LineEdit::_accessibility_action_menu));
	const String &lang = language.is_empty() ? _get_locale() : language;
	access->update_set_language(element, lang);

	const Ref<StyleBox> &style = theme_cache.normal;
	const Size2 size = get_size();
	const float text_height = TS->shaped_text_get_size(text_rid).y;
	const int content_height = size.height - style->get_minimum_size().height;
	const int text_top = style->get_offset().y + (content_height - text_height) / 2;
	const float text_left = _get_drawn_text_start_x(style) + scroll_offset;

	if (accessibility_text_root_element.is_null()) {
		accessibility_text_root_element = access->create_sub_text_edit_elements(element, using_placeholder ? RID() : text_rid, text_height, -1, true);
	}

	Transform2D text_transform;
	text_transform.set_origin(Vector2i(text_left, text_top));
	access->update_set_transform(accessibility_text_root_element, text_transform);

	// Without a selection the caret is reported as an empty selection.
	const int selection_start = selection.enabled ? selection.begin : caret_column;
	const int selection_end = selection.enabled ? selection.end : caret_column;
	access->update_set_text_selection(element, accessibility_text_root_element, selection_start, accessibility_text_root_element, selection_end);
}
