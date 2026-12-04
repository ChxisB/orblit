/**************************************************************************/
/*  code_edit_popup.cpp                                                   */

#include "core/string/translation_system.h"
#include "scene/resources/text_line.h"
#include "scene/ui/code_edit.h"
#include "systems/display/accessibility_system.h"
#include "systems/rendering/rendering_system.h"

namespace {
// Brackets the parameter being typed inside a code hint. In "f(a, <mark>b<mark>)" the span "b" is underlined.
constexpr char32_t HINT_PARAMETER_MARK = 0xFFFF;
// Icons fill this share of their square cell, which leaves a margin around them.
constexpr real_t COMPLETION_ICON_FILL = 0.7;

using AccessRole = AccessibilitySystemEnums::AccessibilityRole;
using AccessFlag = AccessibilitySystemEnums::AccessibilityFlags;
} // namespace

real_t CodeEdit::_measure_text(const String &in_text) const {
	return theme_cache.font->get_string_size(in_text, HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size).width;
}

bool CodeEdit::_has_completion_list() const {
	return code_completion_active && !code_completion_options.is_empty();
}

Size2 CodeEdit::_get_code_hint_size(const Vector<String> &in_lines) const {
	const int line_count = in_lines.size();
	int widest = 0;
	for (const String &line : in_lines) {
		widest = MAX(widest, _measure_text(line));
	}
	const int font_height = theme_cache.font->get_height(theme_cache.font_size);
	// Line spacing counts once per line, less one pixel. The list placement depends on this height.
	const Size2 text_size(widest, line_count * font_height + (theme_cache.line_spacing * line_count - 1));
	return theme_cache.code_hint_style->get_minimum_size() + text_size;
}

CodeEdit::CompletionPlacement CodeEdit::_place_completion_list(real_t in_hint_height) const {
	const int option_count = code_completion_options.size();

	CompletionPlacement placed;
	placed.visible_rows = MIN(option_count, theme_cache.code_completion_max_lines);
	placed.rect.size.width = code_completion_longest_line + theme_cache.code_completion_icon_separation + get_line_height() + 2;
	placed.scroll_width = option_count > theme_cache.code_completion_max_lines ? theme_cache.code_completion_scroll_width : 0;

	_fit_completion_vertically(placed, in_hint_height);
	_fit_completion_horizontally(placed);

	const int anchor_row = code_completion_force_item_center < 0 ? code_completion_current_selected : code_completion_force_item_center;
	placed.first_row = CLAMP(anchor_row - placed.visible_rows / 2, 0, option_count - placed.visible_rows);
	return placed;
}

void CodeEdit::_fit_completion_vertically(CompletionPlacement &out_placed, real_t in_hint_height) const {
	const int row_height = get_line_height();
	const real_t frame_height = theme_cache.code_completion_style->get_minimum_size().y;
	const Point2 caret = get_caret_draw_pos();

	out_placed.rect.size.height = out_placed.visible_rows * row_height;
	int total_height = frame_height + out_placed.rect.size.height;

	// The hint sits on the side of the caret that the list is not using, so it takes room from that side.
	int top_edge = caret.y - row_height;
	int bottom_edge = caret.y + row_height + total_height;
	if (code_hint_draw_below) {
		bottom_edge += in_hint_height;
	} else {
		top_edge -= in_hint_height;
	}

	const bool fits_above = top_edge > total_height;
	const bool fits_below = bottom_edge <= get_size().height;
	bool place_above = !fits_below && fits_above;

	if (!fits_below && !fits_above) {
		const int room_above = caret.y - row_height;
		const int room_below = get_size().height - caret.y;
		place_above = room_above > room_below;

		// Neither side fits the whole list, so keep as many rows as the larger side can hold.
		const int room = (place_above ? room_above : room_below) - frame_height;
		out_placed.visible_rows = MIN(out_placed.visible_rows, MAX(1, room / row_height));
		out_placed.rect.size.height = out_placed.visible_rows * row_height;
		total_height = frame_height + out_placed.rect.size.height;
	}

	if (place_above) {
		out_placed.rect.position.y = (caret.y - total_height - row_height) + theme_cache.line_spacing;
		if (!code_hint_draw_below) {
			out_placed.rect.position.y -= in_hint_height;
		}
	} else {
		out_placed.rect.position.y = caret.y + (theme_cache.line_spacing / 2.0f);
		if (code_hint_draw_below) {
			out_placed.rect.position.y += in_hint_height;
		}
	}
}

void CodeEdit::_fit_completion_horizontally(CompletionPlacement &out_placed) const {
	const Point2 caret = get_caret_draw_pos();
	// The list starts where the word being completed starts, and slides left when it would leave the editor.
	const int base_width = _measure_text(code_completion_base);
	if (caret.x - base_width + out_placed.rect.size.width + out_placed.scroll_width > get_size().width) {
		out_placed.rect.position.x = get_size().width - out_placed.rect.size.width - out_placed.scroll_width;
	} else {
		out_placed.rect.position.x = caret.x - base_width;
	}
}

void CodeEdit::_draw_code_popups() {
	const RID item_rid = get_text_canvas_item();

	Size2 hint_size;
	if (!code_hint.is_empty()) {
		const Vector<String> hint_lines = code_hint.split("\n");
		hint_size = _get_code_hint_size(hint_lines);
		_draw_code_hint(item_rid, hint_lines, hint_size);
	}
	if (_has_completion_list()) {
		_draw_code_completion(item_rid, hint_size.y);
	}
}

void CodeEdit::_draw_code_hint(RID in_canvas_item, const Vector<String> &in_lines, const Size2 &in_size) {
	const String mark = String::chr(HINT_PARAMETER_MARK);
	const int font_height = theme_cache.font->get_height(theme_cache.font_size);

	// Placing once keeps the hint still while the caret moves through its arguments.
	if (code_hint_xpos == HINT_UNPLACED) {
		const String &first_line = in_lines[0];
		const int offset_to_mark = _measure_text(first_line.substr(0, first_line.find(mark)));
		code_hint_xpos = get_caret_draw_pos().x - offset_to_mark;
	}
	Point2 hint_pos = Vector2(code_hint_xpos, get_caret_draw_pos().y);
	if (code_hint_draw_below) {
		hint_pos.y += theme_cache.line_spacing / 2.0f;
	} else {
		hint_pos.y -= (in_size.y + get_line_height()) - theme_cache.line_spacing;
	}
	theme_cache.code_hint_style->draw(in_canvas_item, Rect2(hint_pos, in_size));

	const Point2 text_origin = hint_pos + theme_cache.code_hint_style->get_offset();
	const real_t ascent = theme_cache.font->get_ascent(theme_cache.font_size);
	int spacing_so_far = 0;
	for (int row = 0; row < in_lines.size(); row++) {
		const String &line = in_lines[row];
		const Point2 text_pos = (text_origin + Vector2(0, ascent + font_height * row + spacing_so_far)).round();
		theme_cache.font->draw_string(in_canvas_item, text_pos, line.remove_char(HINT_PARAMETER_MARK), HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size, theme_cache.code_hint_color);

		if (line.contains(mark)) {
			const int span_begin = _measure_text(line.substr(0, line.find(mark)));
			const int span_end = _measure_text(line.substr(0, line.rfind(mark)));
			if (span_end > 0) {
				const Point2 baseline = text_origin + Vector2(span_begin, font_height + font_height * row + spacing_so_far);
				_draw_hint_parameter_span(in_canvas_item, baseline, span_end - span_begin, font_height);
			}
		}
		spacing_so_far += theme_cache.line_spacing;
	}
}

void CodeEdit::_draw_hint_parameter_span(RID in_canvas_item, const Point2 &in_baseline, real_t in_width, int in_font_height) {
	RenderingSystem *rendering = RenderingSystem::get_singleton();
	rendering->canvas_item_add_line(in_canvas_item, in_baseline, in_baseline + Vector2(in_width, 0), theme_cache.code_hint_color, 2);
	// A faint fill behind the text makes the parameter stand out from the rest of the line.
	const Rect2 fill(in_baseline - Vector2(0, in_font_height), Vector2(in_width, in_font_height));
	rendering->canvas_item_add_rect(in_canvas_item, fill, theme_cache.code_hint_color * Color(1, 1, 1, 0.2));
}

void CodeEdit::_draw_code_completion(RID in_canvas_item, real_t in_hint_height) {
	RenderingSystem *rendering = RenderingSystem::get_singleton();
	const int row_height = get_line_height();
	const int option_count = code_completion_options.size();

	CompletionPlacement placed = _place_completion_list(in_hint_height);
	// Unlike the accessibility bounds, the drawn list never starts left of the editor.
	placed.rect.position.x = MAX(0, placed.rect.position.x);
	code_completion_rect = placed.rect;
	code_completion_line_ofs = placed.first_row;
	code_completion_scroll_rect = Rect2i(placed.rect.position + Vector2i(placed.rect.size.width, 0), Size2i(placed.scroll_width, placed.rect.size.height));

	const Ref<StyleBox> &frame = theme_cache.code_completion_style;
	const Size2 list_size = code_completion_rect.size + Size2(placed.scroll_width, 0);
	frame->draw(in_canvas_item, Rect2(code_completion_rect.position - frame->get_offset(), list_size + frame->get_minimum_size()));
	if (theme_cache.code_completion_background_color.a > 0.01) {
		rendering->canvas_item_add_rect(in_canvas_item, Rect2(code_completion_rect.position, list_size), theme_cache.code_completion_background_color);
	}

	const int selected_row = code_completion_current_selected - code_completion_line_ofs;
	const Rect2 selected_band(Point2(code_completion_rect.position.x, code_completion_rect.position.y + selected_row * row_height), Size2(code_completion_rect.size.width, row_height));
	rendering->canvas_item_add_rect(in_canvas_item, selected_band, theme_cache.code_completion_selected_color);

	for (int row = 0; row < placed.visible_rows; row++) {
		const int option_index = code_completion_line_ofs + row;
		CONTINUE_IF(option_index < 0 || option_index >= option_count);
		_draw_completion_row(in_canvas_item, option_index, row);
	}

	if (placed.scroll_width) {
		// The thumb shows which part of the option list is on screen.
		const bool active = is_code_completion_scroll_hovered || is_code_completion_scroll_pressed;
		const Color thumb_color = active ? theme_cache.code_completion_scroll_hovered_color : theme_cache.code_completion_scroll_color;
		const real_t thumb_share = (real_t)theme_cache.code_completion_max_lines / option_count;
		const real_t thumb_start = (real_t)code_completion_line_ofs / option_count;
		const Rect2 thumb(code_completion_rect.position.x + code_completion_rect.size.width, code_completion_rect.position.y + thumb_start * code_completion_rect.size.y, placed.scroll_width, code_completion_rect.size.y * thumb_share);
		rendering->canvas_item_add_rect(in_canvas_item, thumb, thumb_color);
	}
}

void CodeEdit::_draw_completion_row(RID in_canvas_item, int in_option, int in_row) {
	const CodeCompletionOption &option = code_completion_options[in_option];
	const bool rtl = is_layout_rtl();
	const int row_height = get_line_height();
	const Rect2i &list = code_completion_rect;
	const Rect2 icon_cell(list.position.x, list.position.y + in_row * row_height, row_height, row_height);

	Ref<TextLine> title;
	title.instantiate();
	title->add_string(option.display, theme_cache.font, theme_cache.font_size, _get_locale());
	const int centering = (row_height - title->get_size().y) / 2;
	title->set_width(list.size.width - (row_height + theme_cache.code_completion_icon_separation));
	title->set_horizontal_alignment(rtl ? HORIZONTAL_ALIGNMENT_RIGHT : HORIZONTAL_ALIGNMENT_LEFT);

	// Only a texture can be drawn as the icon. Other resources are skipped.
	const Ref<Texture2D> icon = option.icon;
	if (icon.is_valid()) {
		const Size2 icon_size = icon_cell.size * COMPLETION_ICON_FILL;
		icon->draw_rect(in_canvas_item, Rect2(icon_cell.position + (icon_cell.size - icon_size) / 2, icon_size));
	}

	// An option that carries a color shows it as a swatch at the end of the row.
	if (option.default_value.get_type() == Variant::COLOR) {
		const Color swatch_color = option.default_value;
		const real_t swatch_x = rtl ? list.position.x : list.position.x + list.size.width - row_height;
		const Rect2 swatch(Point2(swatch_x, icon_cell.position.y), icon_cell.size);
		if (!rtl && swatch_color.a < 1.0) {
			theme_cache.completion_color_bg->draw_rect(in_canvas_item, swatch, true);
		}
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas_item, swatch, swatch_color);
	}

	const real_t text_x = icon_cell.position.x + icon_cell.size.width + theme_cache.code_completion_icon_separation;
	_draw_completion_matches(in_canvas_item, option, Point2(text_x, icon_cell.position.y));

	title->draw(in_canvas_item, Point2(text_x, icon_cell.position.y + centering), option.font_color);
}

void CodeEdit::_draw_completion_matches(RID in_canvas_item, const CodeCompletionOption &in_option, const Point2 &in_text_origin) {
	const int row_height = get_line_height();
	for (const Pair<int, int> &segment : in_option.matches) {
		const int before = _measure_text(in_option.display.substr(0, segment.first));
		const int width = _measure_text(in_option.display.substr(segment.first, segment.second));
		RenderingSystem::get_singleton()->canvas_item_add_rect(in_canvas_item, Rect2(in_text_origin + Point2(before, 0), Size2(width, row_height)), theme_cache.code_completion_existing_color);
	}
}

void CodeEdit::_update_completion_accessibility() {
	const RID owner_element = get_accessibility_element();
	RETURN_IF(owner_element.is_null());

	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	if (code_completion_ac_root_element.is_null()) {
		code_completion_ac_root_element = access->create_sub_element(owner_element, AccessRole::ROLE_MENU);
	}
	if (code_completion_ac_scroll_element.is_null()) {
		code_completion_ac_scroll_element = access->create_sub_element(code_completion_ac_root_element, AccessRole::ROLE_CONTAINER);
	}

	const bool selection_valid = code_completion_current_selected >= 0 && code_completion_current_selected < code_completion_options.size();
	if (_has_completion_list() && selection_valid) {
		_show_completion_accessibility();
	} else {
		_hide_completion_accessibility();
	}
}

void CodeEdit::_hide_completion_accessibility() {
	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	access->update_set_flag(code_completion_ac_root_element, AccessFlag::FLAG_HIDDEN, true);
	access->update_set_list_item_count(code_completion_ac_root_element, 0);
	access->update_set_bounds(code_completion_ac_root_element, Rect2(0, 0, 1, 1));

	access->update_set_flag(code_completion_ac_scroll_element, AccessFlag::FLAG_HIDDEN, true);
	access->update_set_bounds(code_completion_ac_scroll_element, Rect2(0, 0, 1, 1));
}

void CodeEdit::_show_completion_accessibility() {
	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	const int row_height = get_line_height();
	const int option_count = code_completion_options.size();

	const Size2 hint_size = code_hint.is_empty() ? Size2() : _get_code_hint_size(code_hint.split("\n"));
	const CompletionPlacement placed = _place_completion_list(hint_size.y);
	code_completion_rect = placed.rect;
	code_completion_line_ofs = placed.first_row;

	// Every option is a child of the scroll element, which is shifted so the visible rows land inside the list bounds.
	Transform2D scroll_transform;
	scroll_transform.set_origin(Vector2i(0, -row_height * code_completion_line_ofs));
	access->update_set_flag(code_completion_ac_root_element, AccessFlag::FLAG_HIDDEN, false);
	access->update_set_list_item_count(code_completion_ac_root_element, option_count);
	access->update_set_bounds(code_completion_ac_root_element, code_completion_rect);
	access->update_set_name(code_completion_ac_root_element, ETR("Code completion list:"));

	access->update_set_flag(code_completion_ac_scroll_element, AccessFlag::FLAG_HIDDEN, false);
	access->update_set_transform(code_completion_ac_scroll_element, scroll_transform);
	access->update_set_bounds(code_completion_ac_scroll_element, code_completion_rect);

	for (int i = 0; i < option_count; i++) {
		if (code_completion_ac_items[i].is_null()) {
			code_completion_ac_items.write[i] = access->create_sub_element(code_completion_ac_scroll_element, AccessRole::ROLE_MENU_ITEM);
		}
		const RID item = code_completion_ac_items[i];
		access->update_set_role(item, AccessRole::ROLE_MENU_ITEM);
		access->update_set_list_item_index(item, i);
		access->update_set_list_item_level(item, 0);
		access->update_set_list_item_selected(item, i == code_completion_current_selected);
		access->update_set_name(item, code_completion_options[i].display);
		access->update_set_bounds(item, Rect2(code_completion_rect.position.x, code_completion_rect.position.y + row_height * i, code_completion_rect.size.x, row_height));
	}
}
