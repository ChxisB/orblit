/**************************************************************************/
/*  text_edit.cpp                                                         */

#include "text_edit.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/string/string_builder.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/label.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"

void TextEdit::Text::set_font(const Ref<Font> &in_font) {
	if (font == in_font) {
		return;
	}
	font = in_font;
	is_dirty = true;
}

void TextEdit::Text::set_font_size(int in_font_size) {
	if (font_size == in_font_size) {
		return;
	}
	font_size = in_font_size;
	is_dirty = true;
}

void TextEdit::Text::set_tab_size(int in_tab_size) {
	if (tab_size == in_tab_size) {
		return;
	}
	tab_size = in_tab_size;
}

int TextEdit::Text::get_tab_size() const {
	return tab_size;
}

void TextEdit::Text::set_indent_wrapped_lines(bool in_enabled) {
	if (indent_wrapped_lines == in_enabled) {
		return;
	}
	indent_wrapped_lines = in_enabled;
}

bool TextEdit::Text::is_indent_wrapped_lines() const {
	return indent_wrapped_lines;
}

void TextEdit::Text::set_direction_and_language(TextSystem::Direction in_direction, const String &in_language) {
	if (direction == in_direction && language == in_language) {
		return;
	}
	direction = in_direction;
	language = in_language;
	is_dirty = true;
}

void TextEdit::Text::set_draw_control_chars(bool in_enabled) {
	if (draw_control_chars == in_enabled) {
		return;
	}
	draw_control_chars = in_enabled;
	is_dirty = true;
}

void TextEdit::Text::set_inline_object_parser(const Callable &in_parser) {
	inline_object_parser = in_parser;
	is_dirty = true;
	invalidate_all();
}

int TextEdit::Text::get_line_width(int in_line, int in_wrap_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, (int)text.size(), 0);
	if (in_wrap_index != -1) {
		return text[in_line].data_buf->get_line_width(in_wrap_index);
	}
	return text[in_line].data_buf->get_size().x;
}

void TextEdit::Text::set_width(float in_width_arg) {
	width = in_width_arg;
}

float TextEdit::Text::get_width() const {
	return width;
}

void TextEdit::Text::set_brk_flags(BitField<TextSystem::LineBreakFlag> in_flags_arg) {
	brk_flags = in_flags_arg;
}

BitField<TextSystem::LineBreakFlag> TextEdit::Text::get_brk_flags() const {
	return brk_flags;
}

int TextEdit::Text::get_line_wrap_amount(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, (int)text.size(), 0);

	return text[in_line].line_count - 1;
}

Vector<Vector2i> TextEdit::Text::get_line_wrap_ranges(int in_line) const {
	Vector<Vector2i> ret;
	RETURN_VALUE_IF_BAD_INDEX(in_line, (int)text.size(), ret);

	Ref<TextParagraph> data_buf = text[in_line].data_buf;
	int line_count = data_buf->get_line_count();
	ret.reserve_exact(line_count);
	for (int i = 0; i < line_count; i++) {
		ret.push_back(data_buf->get_line_range(i));
	}
	return ret;
}

const Ref<TextParagraph> TextEdit::Text::get_line_data(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, (int)text.size(), Ref<TextParagraph>());
	return text[in_line].data_buf;
}

float TextEdit::Text::get_indent_offset(int in_line, bool in_rtl) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, (int)text.size(), 0);
	const Line &text_line = text[in_line];
	if (text_line.indent_ofs < 0.0) {
		text_line.indent_ofs = _measure_indent_offset(text_line, in_rtl);
	}
	return text_line.indent_ofs;
}

// The indent ends where the farthest selection box of its white space ends, counted from the right edge for
// right to left text.
float TextEdit::Text::_measure_indent_offset(const Line &in_line, bool in_rtl) const {
	int indent_length = 0;
	while (indent_length < in_line.data.length() && (in_line.data[indent_length] == '\t' || in_line.data[indent_length] == ' ')) {
		indent_length++;
	}

	const RID row_rid = in_line.data_buf->get_line_rid(0);
	const float row_width = TS->shaped_text_get_size(row_rid).x;
	float edge = in_rtl ? row_width : 0;
	for (const Vector2 &box : TS->shaped_text_get_selection(row_rid, 0, indent_length)) {
		edge = in_rtl ? MIN(box.x, MIN(box.y, edge)) : MAX(box.x, MAX(box.y, edge));
	}
	return in_rtl ? row_width - edge : edge;
}

_FORCE_INLINE_ const String &TextEdit::Text::get_text_with_ime(int in_line) const {
	if (!text[in_line].ime_data.is_empty()) {
		return text[in_line].ime_data;
	} else {
		return text[in_line].data;
	}
}

const Vector<RID> TextEdit::Text::get_accessibility_elements(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, (int)text.size(), Vector<RID>());

	return text[in_line].accessibility_text_root_element;
}

void TextEdit::Text::update_accessibility(int in_line, RID in_root) {
	RETURN_IF_BAD_INDEX(in_line, (int)text.size());

	Line &l = text[in_line];
	if (l.accessibility_text_root_element.is_empty()) {
		for (int i = 0; i < l.data_buf->get_line_count(); i++) {
			bool is_last_line = (in_line == (int)text.size() - 1) && (i == l.data_buf->get_line_count() - 1);
			RID rid = AccessibilitySystem::get_singleton()->create_sub_text_edit_elements(in_root, l.data_buf->get_line_rid(i), max_line_height, in_line, is_last_line);
			l.accessibility_text_root_element.push_back(rid);
		}
	}
}

bool TextEdit::_is_inline_info_valid(const Variant &in_info) {
	if (in_info.get_type() != Variant::DICTIONARY) {
		return false;
	}
	Dictionary info = in_info;
	return info.get_valid("column").is_num() && info.get_valid("width_ratio").is_num();
}

void TextEdit::Text::clear() {
	text.clear();

	max_line_width_dirty = true;
	max_line_height_dirty = true;
	total_visible_line_count = 0;

	Line line;
	line.gutters.resize(gutter_count);
	text.insert(0, line);
	invalidate_cache(0, true);
}

void TextEdit::Text::swap_additional_data(int in_from_line, int in_to_line) {
	RETURN_IF_BAD_INDEX(in_from_line, (int)text.size());
	RETURN_IF_BAD_INDEX(in_to_line, (int)text.size());

	SWAP(text[in_to_line].gutters, text[in_from_line].gutters);
	SWAP(text[in_to_line].background_color, text[in_from_line].background_color);
	SWAP(text[in_to_line].hidden, text[in_from_line].hidden);
}

int TextEdit::Text::get_total_visible_line_count() const {
	return total_visible_line_count;
}

void TextEdit::Text::set(int in_line, const String &in_text, const Array &in_bidi_override) {
	RETURN_IF_BAD_INDEX(in_line, (int)text.size());

	if (text[in_line].data == in_text && text[in_line].bidi_override == in_bidi_override && text[in_line].ime_data == String()) {
		return;
	}

	text[in_line].data = in_text;
	text[in_line].ime_data = String();
	text[in_line].bidi_override = in_bidi_override;
	text[in_line].ime_bidi_override.clear();
	invalidate_cache(in_line, true);
}

void TextEdit::Text::set_ime(int in_line, const String &in_text, const Array &in_bidi_override) {
	RETURN_IF_BAD_INDEX(in_line, (int)text.size());

	text[in_line].ime_data = in_text;
	text[in_line].ime_bidi_override = in_bidi_override;
	invalidate_cache(in_line, true);
}

void TextEdit::Text::set_hidden(int in_line, bool in_hidden) {
	RETURN_IF_BAD_INDEX(in_line, (int)text.size());

	Line &text_line = text[in_line];
	if (text_line.hidden == in_hidden) {
		return;
	}
	text_line.hidden = in_hidden;

	if (!in_hidden) {
		// A line that shows again can be the largest one.
		total_visible_line_count += text_line.line_count;
		max_line_width = MAX(text_line.width, max_line_width);
		max_line_height = MAX(text_line.height, max_line_height);
		return;
	}

	// A line that was the largest one leaves the largest size to be found again.
	total_visible_line_count -= text_line.line_count;
	max_line_width_dirty = max_line_width_dirty || text_line.width == max_line_width;
	max_line_height_dirty = max_line_height_dirty || text_line.height == max_line_height;
}

bool TextEdit::Text::is_hidden(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, (int)text.size(), true);
	return text[in_line].hidden;
}

void TextEdit::Text::insert(int in_at, const Vector<String> &in_text, const Vector<Array> &in_bidi_override) {
	RETURN_IF_BAD_INDEX(in_at, (int)text.size() + 1);

	set(in_at, in_text[0], in_bidi_override[0]);

	const uint32_t new_line_count = in_text.size() - 1;
	if (new_line_count == 0) {
		return;
	}

	text.resize(text.size() + new_line_count);
	const uint32_t first_new_line = in_at + new_line_count;
	for (uint32_t i = text.size() - 1; i > first_new_line; i--) {
		text[i] = std::move(text[i - new_line_count]);
	}

	for (uint32_t i = 1; i < in_text.size(); i++) {
		Line line;
		line.gutters.resize(gutter_count);
		line.data = in_text[i];
		line.bidi_override = in_bidi_override[i];
		text[in_at + i] = line;
		invalidate_cache(in_at + i, true);
	}
}

void TextEdit::Text::remove_range(int in_from_line, int in_to_line) {
	if (in_from_line >= in_to_line) {
		return;
	}

	for (int i = in_from_line + 1; i <= in_to_line; i++) {
		const Line &text_line = text[i];
		if (text_line.hidden) {
			continue;
		}

		if (text_line.height == max_line_height) {
			max_line_height_dirty = true;
		}
		if (text_line.width == max_line_width) {
			max_line_width_dirty = true;
		}
		total_visible_line_count -= text_line.line_count;
	}

	const uint32_t diff = in_to_line - in_from_line;
	for (uint32_t i = in_to_line + 1; i < text.size(); i++) {
		text[i - diff] = std::move(text[i]);
	}
	text.resize(text.size() - diff);

	RETURN_IF(total_visible_line_count < 0); // BUG
}

void TextEdit::Text::add_gutter(int in_at) {
	for (Line &line : text) {
		if (in_at < 0 || in_at > gutter_count) {
			line.gutters.push_back(Gutter());
		} else {
			line.gutters.insert(in_at, Gutter());
		}
	}
	gutter_count++;
}

void TextEdit::Text::remove_gutter(int in_gutter) {
	RETURN_IF_BAD_INDEX(in_gutter, (int)text.size());

	for (Line &line : text) {
		line.gutters.remove_at(in_gutter);
	}
	gutter_count--;
}

void TextEdit::Text::set_use_default_word_separators(bool in_enabled) {
	if (use_default_word_separators == in_enabled) {
		return;
	}
	use_default_word_separators = in_enabled;
	invalidate_all_lines();
}

void TextEdit::Text::set_use_custom_word_separators(bool in_enabled) {
	if (use_custom_word_separators == in_enabled) {
		return;
	}
	use_custom_word_separators = in_enabled;
	invalidate_all_lines();
}

bool TextEdit::Text::is_default_word_separators_enabled() const {
	return use_default_word_separators;
}

bool TextEdit::Text::is_custom_word_separators_enabled() const {
	return use_custom_word_separators;
}

String TextEdit::Text::get_custom_word_separators() const {
	return custom_word_separators;
}

String TextEdit::Text::get_default_word_separators() const {
	String separators = "!\"#$%&'()*+,-./:;<=>?@[\\]^`{|}~";
	separators.reserve(separators.length() + 0x70 + 0x40);
	const auto add_block = [&](char32_t in_first, char32_t in_last) {
		for (char32_t ch = in_first; ch <= in_last; ++ch) {
			separators += ch;
		}
	};
	add_block(0x2000, 0x206F); // General punctuation.
	add_block(0x3000, 0x303F); // CJK punctuation.
	return separators;
}

// Get default and/or custom word separators depending on the option enabled.
String TextEdit::Text::get_enabled_word_separators() const {
	const String defaults = use_default_word_separators ? get_default_word_separators() : String();
	const String customs = use_custom_word_separators ? get_custom_word_separators() : String();
	return defaults + customs;
}

///////////////////////////////////////////////////////////////////////////////
///                            TEXT EDIT                                    ///
///////////////////////////////////////////////////////////////////////////////

void TextEdit::_accessibility_action_set_selection(const Variant &in_data_arg) {
	Dictionary new_selection = in_data_arg;
	RID sel_start = new_selection["start_element"];
	Vector2i sel_start_line = AccessibilitySystem::get_singleton()->element_get_meta(sel_start);
	int sel_start_pos = new_selection["start_char"];

	RID sel_end = new_selection["end_element"];
	Vector2i sel_end_line = AccessibilitySystem::get_singleton()->element_get_meta(sel_end);
	int sel_end_pos = new_selection["end_char"];

	remove_secondary_carets();
	select(sel_start_line.x, sel_start_pos, sel_end_line.x, sel_end_pos, 0);
}

void TextEdit::_accessibility_action_replace_selected(const Variant &in_data_arg) {
	String new_text = in_data_arg;
	insert_text_at_caret(new_text);
}

void TextEdit::_accessibility_action_set_value(const Variant &in_data_arg) {
	String new_text = in_data_arg;
	set_text(new_text);
}

void TextEdit::_accessibility_action_menu(const Variant &in_data_arg) {
	if (context_menu_enabled) {
		_update_context_menu();
		adjust_viewport_to_caret();
		menu->set_position(get_screen_position() + get_caret_draw_pos());
		menu->reset_size();
		menu->popup();
		menu->grab_focus();
	}
}

void TextEdit::_accessibility_scroll_down(const Variant &in_data_arg) {
	if ((AccessibilitySystemEnums::AccessibilityScrollUnit)in_data_arg == AccessibilitySystemEnums::SCROLL_UNIT_ITEM) {
		v_scroll->set_value(v_scroll->get_value() + v_scroll->get_page() / 4);
	} else {
		v_scroll->set_value(v_scroll->get_value() + v_scroll->get_page());
	}
	queue_accessibility_update();
}

void TextEdit::_accessibility_scroll_left(const Variant &in_data_arg) {
	if ((AccessibilitySystemEnums::AccessibilityScrollUnit)in_data_arg == AccessibilitySystemEnums::SCROLL_UNIT_ITEM) {
		h_scroll->set_value(h_scroll->get_value() - h_scroll->get_page() / 4);
	} else {
		h_scroll->set_value(h_scroll->get_value() - h_scroll->get_page());
	}
	queue_accessibility_update();
}

void TextEdit::_accessibility_scroll_right(const Variant &in_data_arg) {
	if ((AccessibilitySystemEnums::AccessibilityScrollUnit)in_data_arg == AccessibilitySystemEnums::SCROLL_UNIT_ITEM) {
		h_scroll->set_value(h_scroll->get_value() + h_scroll->get_page() / 4);
	} else {
		h_scroll->set_value(h_scroll->get_value() + h_scroll->get_page());
	}
	queue_accessibility_update();
}

void TextEdit::_accessibility_scroll_up(const Variant &in_data_arg) {
	if ((AccessibilitySystemEnums::AccessibilityScrollUnit)in_data_arg == AccessibilitySystemEnums::SCROLL_UNIT_ITEM) {
		v_scroll->set_value(v_scroll->get_value() - v_scroll->get_page() / 4);
	} else {
		v_scroll->set_value(v_scroll->get_value() - v_scroll->get_page());
	}
	queue_accessibility_update();
}

void TextEdit::_accessibility_scroll_set(const Variant &in_data_arg) {
	const Point2 &pos = in_data_arg;
	h_scroll->set_value(pos.x);
	v_scroll->set_value(pos.y);
	queue_accessibility_update();
}

void TextEdit::_accessibility_action_scroll_into_view(const Variant &in_data_arg, int in_line, int in_wrap) {
	double delta = get_scroll_pos_for_line(in_line, in_wrap) - get_v_scroll();
	if (delta < 0) {
		_scroll_up(-delta, false);
	} else {
		_scroll_down(delta, false);
	}
}

Ref<StyleBox> TextEdit::_get_current_stylebox() const {
	return editable ? theme_cache.style_normal : theme_cache.style_readonly;
}

String TextEdit::_get_accessibility_name() const {
	if (!placeholder_text.is_empty() && get_accessibility_name().is_empty()) {
		return atr(placeholder_text);
	} else {
		return Control::_get_accessibility_name();
	}
}

void TextEdit::_draw_selection_handle(Vector2 in_pos_arg) const {
	Color handle_color = theme_cache.caret_color;
	int line_height = get_line_height();

	int handle_line_width = theme_cache.caret_width * MAX(1, theme_cache.base_scale);
	RS::get_singleton()->canvas_item_add_line(text_ci, in_pos_arg, in_pos_arg + Vector2(0, line_height), handle_color, handle_line_width);

	Vector2 circle_center = in_pos_arg + Vector2(0, line_height + selection_handle_radius);
	RS::get_singleton()->canvas_item_add_circle(text_ci, circle_center, selection_handle_radius, handle_color);
}

/*
 * Returns true if in_column is at index 0 or if it is the first character of a wrapped line segment.
 */
bool TextEdit::_is_first_column(int in_line, int in_column) const {
	bool is_first_column = in_column == 0;
	if (!is_first_column && is_line_wrapped(in_line)) {
		int wrap_index = get_line_wrap_index_at_column(in_line, in_column);
		int wrap_index_last_column = get_line_wrap_index_at_column(in_line, in_column - 1);
		is_first_column = wrap_index != wrap_index_last_column;
	}
	return is_first_column;
}

void TextEdit::unhandled_key_input(const Ref<InputEvent> &in_event) {
	Ref<InputEventKey> k = in_event;

	if (k.is_valid()) {
		if (!k->is_pressed()) {
			return;
		}

		// Handle Unicode (with modifiers active, process after shortcuts).
		if (has_focus() && editable && (k->get_unicode() >= 32)) {
			handle_unicode_input(k->get_unicode());
			accept_event();
		}
	}
}

bool TextEdit::alt_input(const Ref<InputEvent> &in_gui_input) {
	Ref<InputEventKey> k = in_gui_input;
	if (!editable || k.is_null()) {
		return false;
	}

	if (alt_code_entry.is_start_key(k)) {
		if (has_selection()) {
			delete_selection();
		}
		alt_code_entry.begin(k);
		_show_alt_code_preview();
		return true;
	}

	if (alt_code_entry.is_update_key(k)) {
		alt_code_entry.add_key(k);
		_show_alt_code_preview();
		return true;
	}

	if (alt_code_entry.is_submit_key(k)) {
		const char32_t typed = alt_code_entry.get_typed_character();
		alt_code_entry.end();
		_clear_alt_code_preview();
		if (typed != 0) {
			handle_unicode_input(typed);
		}
		_update_ime_text();
		return true;
	}

	if (alt_code_entry.is_cancel_key(k)) {
		alt_code_entry.end();
		_clear_alt_code_preview();
		_update_ime_text();
		return true;
	}
	return false;
}

// The typed number stands in for an IME composition, so the field draws it at the caret.
void TextEdit::_show_alt_code_preview() {
	ime_text = alt_code_entry.get_preview();
	ime_selection = Vector2i(0, -1);
	_update_ime_text();
}

void TextEdit::_clear_alt_code_preview() {
	ime_text = String();
	ime_selection = Vector2i();
}

void TextEdit::_cancel_inertial_scroll() {
	set_internal_frame_enabled(false);
	touch_dragging_deaccel = false;
	drag_speed = Vector2();
	drag_accum = Vector2();
	last_drag_accum = Vector2();
	drag_from = Vector2();
}

/* Input actions. */
void TextEdit::_swap_current_input_direction() {
	if (input_direction == TEXT_DIRECTION_LTR) {
		input_direction = TEXT_DIRECTION_RTL;
	} else {
		input_direction = TEXT_DIRECTION_LTR;
	}
	for (int i = 0; i < (int)carets.size(); i++) {
		set_caret_column(get_caret_column(i), i == 0, i);
	}
	queue_redraw();
}

void TextEdit::_new_line(bool in_split_current_line, bool in_above) {
	if (!editable) {
		return;
	}

	EditScope scope(this);
	for (int i = 0; i < get_caret_count(); i++) {
		if (multicaret_edit_ignore_caret(i)) {
			continue;
		}
		if (in_split_current_line) {
			insert_text_at_caret("\n", i);
		} else {
			int line = get_caret_line(i);
			insert_text("\n", line, in_above ? 0 : text[line].length(), in_above, in_above);
			deselect(i);
			set_caret_line(in_above ? line : line + 1, false, true, -1, i);
			set_caret_column(0, i == 0, i);
		}
	}
}

Vector3i TextEdit::_get_caret_state(int in_caret) const {
	return Vector3i(get_caret_line(in_caret), get_caret_column(in_caret), has_selection(in_caret));
}

Vector<Vector3i> TextEdit::_get_all_caret_states() const {
	Vector<Vector3i> states;
	for (int caret = 0; caret < get_caret_count(); caret++) {
		states.push_back(_get_caret_state(caret));
	}
	return states;
}

void TextEdit::_extend_or_drop_selection(int in_caret, bool in_extend) {
	if (in_extend) {
		_pre_shift_selection(in_caret);
	} else {
		deselect(in_caret);
	}
}

void TextEdit::_move_each_caret(const std::function<void(int in_caret)> &in_move_caret) {
	_push_current_op();

	// The state is taken just before each caret moves. After the loop it tells whether anything moved, which picks the sound.
	Vector<Vector3i> states_before;
	for (int caret = 0; caret < get_caret_count(); caret++) {
		states_before.push_back(_get_caret_state(caret));
		in_move_caret(caret);
	}

	_play_caret_moved_sound(states_before);
	merge_overlapping_carets();
}

int TextEdit::_column_left_of(int in_line, int in_column) const {
	return caret_mid_grapheme_enabled ? in_column - 1 : get_previous_composite_character_column(in_line, in_column);
}

int TextEdit::_column_right_of(int in_line, int in_column) const {
	return caret_mid_grapheme_enabled ? in_column + 1 : get_next_composite_character_column(in_line, in_column);
}

int TextEdit::_word_start_before(int in_line, int in_column) const {
	const PackedInt32Array word_breaks = TS->shaped_text_get_word_breaks(text.get_line_data(in_line)->get_rid());
	if (word_breaks.is_empty() || in_column <= word_breaks[0]) {
		return 0;
	}
	// Breaks come as start and end pairs. Starts sit at the even indices, so the search runs from the last pair back.
	for (int index = word_breaks.size() - 2; index >= 0; index -= 2) {
		if (word_breaks[index] < in_column) {
			return word_breaks[index];
		}
	}
	return in_column;
}

int TextEdit::_word_end_after(int in_line, int in_column) const {
	const PackedInt32Array word_breaks = TS->shaped_text_get_word_breaks(text.get_line_data(in_line)->get_rid());
	if (word_breaks.is_empty() || in_column >= word_breaks[word_breaks.size() - 1]) {
		return text[in_line].length();
	}
	// Ends sit at the odd indices.
	for (int index = 1; index < word_breaks.size(); index += 2) {
		if (word_breaks[index] > in_column) {
			return word_breaks[index];
		}
	}
	return in_column;
}

void TextEdit::_move_carets_left(CaretStep in_step, bool in_extend_selection) {
	_move_each_caret([&](int in_caret) {
		const bool is_main_caret = in_caret == 0;
		if (in_extend_selection) {
			_pre_shift_selection(in_caret);
		} else if (has_selection(in_caret) && in_step == CaretStep::CHARACTER) {
			// Pressing left on a selection puts the caret at its start and goes no further.
			set_caret_line(get_selection_from_line(in_caret), false, true, -1, in_caret);
			set_caret_column(get_selection_from_column(in_caret), is_main_caret, in_caret);
			deselect(in_caret);
			return;
		} else {
			deselect(in_caret);
		}

		const int line = get_caret_line(in_caret);
		const int column = get_caret_column(in_caret);
		if (column == 0) {
			if (line == 0) {
				return;
			}
			// At the start of a line the caret wraps to the end of the previous visible line.
			set_caret_line(line - get_next_visible_line_offset_from(line - 1, -1), false, true, -1, in_caret);
			set_caret_column(text[get_caret_line(in_caret)].length(), is_main_caret, in_caret);
		} else if (in_step == CaretStep::WHOLE_WORD) {
			set_caret_column(_word_start_before(line, column), is_main_caret, in_caret);
		} else {
			set_caret_column(_column_left_of(line, column), is_main_caret, in_caret);
		}
	});
}

void TextEdit::_move_carets_right(CaretStep in_step, bool in_extend_selection) {
	_move_each_caret([&](int in_caret) {
		const bool is_main_caret = in_caret == 0;
		if (in_extend_selection) {
			_pre_shift_selection(in_caret);
		} else if (has_selection(in_caret) && in_step == CaretStep::CHARACTER) {
			// Pressing right on a selection puts the caret at its end and goes no further.
			set_caret_line(get_selection_to_line(in_caret), false, true, -1, in_caret);
			set_caret_column(get_selection_to_column(in_caret), is_main_caret, in_caret);
			deselect(in_caret);
			return;
		} else {
			deselect(in_caret);
		}

		const int line = get_caret_line(in_caret);
		const int column = get_caret_column(in_caret);
		if (column == text[line].length()) {
			if (line >= text.size() - 1 || line == get_last_unhidden_line()) {
				return;
			}
			// At the end of a line the caret wraps to the start of the next visible line.
			set_caret_line(line + get_next_visible_line_offset_from(line + 1, 1), false, true, -1, in_caret);
			set_caret_column(0, is_main_caret, in_caret);
		} else if (in_step == CaretStep::WHOLE_WORD) {
			set_caret_column(_word_end_after(line, column), is_main_caret, in_caret);
		} else {
			set_caret_column(_column_right_of(line, column), is_main_caret, in_caret);
		}
	});
}

void TextEdit::_move_carets_up(bool in_extend_selection) {
	_move_each_caret([&](int in_caret) {
		_extend_or_drop_selection(in_caret, in_extend_selection);

		const bool is_main_caret = in_caret == 0;
		const int line = get_caret_line(in_caret);
		const int wrap_index = get_caret_wrap_index(in_caret);
		if (wrap_index > 0) {
			// A wrapped line shows several rows, so one step up is one row up.
			set_caret_line(line, true, false, wrap_index - 1, in_caret);
		} else if (line == 0) {
			set_caret_column(0, is_main_caret, in_caret);
		} else {
			const int line_above = line - get_next_visible_line_offset_from(line - 1, -1);
			// Coming from below, the caret lands on the last row of a wrapped line.
			const int row = is_line_wrapped(line_above) ? get_line_wrap_count(line_above) : 0;
			set_caret_line(line_above, is_main_caret, false, row, in_caret);
		}
	});
}
void TextEdit::_move_carets_down(bool in_extend_selection) {
	_move_each_caret([&](int in_caret) {
		_extend_or_drop_selection(in_caret, in_extend_selection);

		const bool is_main_caret = in_caret == 0;
		const int line = get_caret_line(in_caret);
		const int wrap_index = get_caret_wrap_index(in_caret);
		if (wrap_index < get_line_wrap_count(line)) {
			set_caret_line(line, is_main_caret, false, wrap_index + 1, in_caret);
		} else if (line == get_last_unhidden_line()) {
			set_caret_column(text[line].length(), true, in_caret);
		} else {
			const int line_below = line + get_next_visible_line_offset_from(CLAMP(line + 1, 0, text.size() - 1), 1);
			set_caret_line(line_below, is_main_caret, false, 0, in_caret);
		}
	});
}

void TextEdit::_move_carets_to_line_start(bool in_extend_selection) {
	_move_each_caret([&](int in_caret) {
		_extend_or_drop_selection(in_caret, in_extend_selection);

		const bool is_main_caret = in_caret == 0;
		const int line = get_caret_line(in_caret);
		const int column = get_caret_column(in_caret);

		// A wrapped line is split into rows, so the first stop is the start of the caret's own row.
		const Vector<String> rows = get_line_wrapped_text(line);
		const int wrap_index = get_caret_wrap_index(in_caret);
		int row_start_column = 0;
		for (int row = 0; row < wrap_index; row++) {
			row_start_column += rows[row].length();
		}
		if (column != row_start_column && wrap_index != 0) {
			set_caret_column(row_start_column, is_main_caret, in_caret);
			return;
		}

		// The key toggles between the first non-blank character and column 0.
		const int indent_end_column = get_first_non_whitespace_column(line);
		set_caret_column(column == indent_end_column ? 0 : indent_end_column, is_main_caret, in_caret);
	});
}

void TextEdit::_move_carets_to_line_end(bool in_extend_selection) {
	_move_each_caret([&](int in_caret) {
		_extend_or_drop_selection(in_caret, in_extend_selection);

		const bool is_main_caret = in_caret == 0;
		const int line = get_caret_line(in_caret);
		const int column = get_caret_column(in_caret);

		// A wrapped line is split into rows. The first stop is the end of the caret's own row.
		// A wrapped row usually ends with the break character, and the caret stops in front of it.
		const Vector<String> rows = get_line_wrapped_text(line);
		const int wrap_index = get_caret_wrap_index(in_caret);
		int row_end_column = -1;
		for (int row = 0; row <= wrap_index; row++) {
			row_end_column += rows[row].length();
		}
		const bool at_row_end = wrap_index == rows.size() - 1 || column == row_end_column;
		set_caret_column(at_row_end ? text[line].length() : row_end_column, is_main_caret, in_caret);
	});
}
void TextEdit::_move_carets_by_page(int in_direction, bool in_extend_selection) {
	_move_each_caret([&](int in_caret) {
		_extend_or_drop_selection(in_caret, in_extend_selection);

		const int line = get_caret_line(in_caret);
		// The offset counts visible lines, so folded lines are skipped. X is lines and Y is the wrap row.
		const Point2i offset = get_next_visible_line_index_offset_from(line, get_caret_wrap_index(in_caret), in_direction * get_visible_line_count());
		set_caret_line(line + in_direction * (offset.x - 1), in_caret == 0, false, offset.y, in_caret);
	});
}

void TextEdit::_erase_leftwards_on_caret_line(int in_caret, int in_start_column) {
	const int line = get_caret_line(in_caret);
	const int caret_column = get_caret_column(in_caret);

	_remove_text(line, in_start_column, line, caret_column);
	collapse_carets(line, in_start_column, line, caret_column);
	set_caret_column(in_start_column, in_caret == 0, in_caret);
	_offset_carets_after(line, caret_column, line, in_start_column);
	_offset_underlines_after(line, caret_column, line, in_start_column);
}

void TextEdit::_delete_backwards(DeleteSize in_size) {
	if (!editable) {
		return;
	}

	ActionScope scope(this, EditAction::ACTION_BACKSPACE);

	// Last caret first, so that an edit never shifts a caret that is still waiting.
	Vector<int> carets_last_first = get_sorted_carets();
	carets_last_first.reverse();
	for (const int caret : carets_last_first) {
		if (multicaret_edit_ignore_caret(caret)) {
			continue;
		}

		const int line = get_caret_line(caret);
		const int column = get_caret_column(caret);
		if (column == 0 && line == 0 && !has_selection(caret)) {
			play_theme_sound(theme_cache.text_change_rejected_sound);
			continue;
		}

		if (has_selection(caret) || in_size == DeleteSize::CHARACTER || column == 0) {
			backspace(caret);
		} else if (in_size == DeleteSize::LINE_EDGE) {
			_erase_leftwards_on_caret_line(caret, 0);
		} else {
			// A space right before the caret is deleted together with the word in front of it.
			const int search_from_column = is_whitespace(text[line][column - 1]) ? column - 1 : column;
			_erase_leftwards_on_caret_line(caret, _word_start_before(line, search_from_column));
		}
	}
}

void TextEdit::_delete_forwards(DeleteSize in_size) {
	if (!editable) {
		return;
	}

	ActionScope scope(this, EditAction::ACTION_DELETE);

	for (const int caret : get_sorted_carets()) {
		if (multicaret_edit_ignore_caret(caret)) {
			continue;
		}

		if (has_selection(caret)) {
			delete_selection(caret);
			continue;
		}

		const int line = get_caret_line(caret);
		const int column = get_caret_column(caret);
		const int line_length = text[line].length();
		if (line == text.size() - 1 && column == line_length) {
			play_theme_sound(theme_cache.text_change_rejected_sound);
			continue;
		}

		// The range to remove runs from the caret to this end point.
		int end_line = line;
		int end_column = 0;
		if (column == line_length) {
			if (in_size == DeleteSize::LINE_EDGE) {
				continue;
			}
			// The line break goes, which joins the next line to this one.
			end_line = line + 1;
		} else if (in_size == DeleteSize::LINE_EDGE) {
			end_column = line_length;
		} else if (in_size == DeleteSize::WHOLE_WORD && column < line_length - 1) {
			end_column = _word_end_after(line, column);
		} else {
			end_column = _column_right_of(line, column);
		}

		_remove_text(line, column, end_line, end_column);
		collapse_carets(line, column, end_line, end_column);
		_offset_carets_after(end_line, end_column, line, column);
		_offset_underlines_after(end_line, end_column, line, column);
	}
}

void TextEdit::_move_caret_to_document_start(bool in_extend_selection) {
	// Only the main caret survives a jump. The states are taken first so the sound can tell whether it moved.
	const Vector<Vector3i> states_before = _get_all_caret_states();
	remove_secondary_carets();
	_extend_or_drop_selection(0, in_extend_selection);

	set_caret_line(0, false, true, -1);
	set_caret_column(0);
	_play_caret_moved_sound(states_before);
}

void TextEdit::_move_caret_to_document_end(bool in_extend_selection) {
	const Vector<Vector3i> states_before = _get_all_caret_states();
	remove_secondary_carets();
	_extend_or_drop_selection(0, in_extend_selection);

	set_caret_line(get_last_unhidden_line(), true, false, -1);
	set_caret_column(text[get_caret_line()].length());
	_play_caret_moved_sound(states_before);
}

void TextEdit::_play_caret_moved_sound(const Vector<Vector3i> &in_previous_caret_positions_and_selections) {
	if (_has_any_caret_moved(in_previous_caret_positions_and_selections)) {
		play_theme_sound(theme_cache.caret_moved_sound);
	} else if (!last_key_is_echo) {
		// Only play the rejected sound if the last key was not a repeat
		// to avoid spamming the sound effect (since the caret won't have further moved).
		play_theme_sound(theme_cache.caret_move_rejected_sound);
	}
}

// For each caret, the Vector3i stores the line in X, column in Y,
// and a boolean in Z set to `true` if the caret had a selection active, `false` otherwise.
bool TextEdit::_has_any_caret_moved(const Vector<Vector3i> &in_previous_caret_positions) const {
	if (get_caret_count() != in_previous_caret_positions.size()) {
		// A caret merge has occurred, which means at least one caret has moved.
		return true;
	}

	for (int i = 0; i < get_caret_count(); i++) {
		if (in_previous_caret_positions[i] != Vector3i(get_caret_line(i), get_caret_column(i), has_selection(i))) {
			return true;
		}
	}

	return false;
}

bool TextEdit::_handle_delete_key(const Ref<InputEventKey> &in_key) {
	struct DeleteKeyAction {
		const char *action;
		bool backwards;
		DeleteSize size;
	};
	static const DeleteKeyAction actions[] = {
		{ "ui_text_backspace_all_to_left", true, DeleteSize::LINE_EDGE },
		{ "ui_text_backspace_word", true, DeleteSize::WHOLE_WORD },
		{ "ui_text_backspace", true, DeleteSize::CHARACTER },
		{ "ui_text_delete_all_to_right", false, DeleteSize::LINE_EDGE },
		{ "ui_text_delete_word", false, DeleteSize::WHOLE_WORD },
		{ "ui_text_delete", false, DeleteSize::CHARACTER },
	};

	for (const DeleteKeyAction &entry : actions) {
		if (!in_key->is_action(entry.action, true)) {
			continue;
		}
		if (entry.backwards) {
			_delete_backwards(entry.size);
		} else {
			_delete_forwards(entry.size);
		}
		return true;
	}
	return false;
}

bool TextEdit::_handle_caret_key(const Ref<InputEventKey> &in_key, bool in_extend_selection) {
	struct CaretKeyAction {
		const char *action;
		void (*move)(TextEdit *in_edit, bool in_extend_selection);
	};
	// The first action that matches wins when a key is bound to several of them.
	static const CaretKeyAction actions[] = {
		{ "ui_text_caret_word_left", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_carets_left(CaretStep::WHOLE_WORD, in_extend); } },
		{ "ui_text_caret_left", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_carets_left(CaretStep::CHARACTER, in_extend); } },
		{ "ui_text_caret_word_right", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_carets_right(CaretStep::WHOLE_WORD, in_extend); } },
		{ "ui_text_caret_right", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_carets_right(CaretStep::CHARACTER, in_extend); } },
		{ "ui_text_caret_up", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_carets_up(in_extend); } },
		{ "ui_text_caret_down", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_carets_down(in_extend); } },
		{ "ui_text_caret_document_start", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_caret_to_document_start(in_extend); } },
		{ "ui_text_caret_document_end", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_caret_to_document_end(in_extend); } },
		{ "ui_text_caret_line_start", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_carets_to_line_start(in_extend); } },
		{ "ui_text_caret_line_end", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_carets_to_line_end(in_extend); } },
		{ "ui_text_caret_page_up", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_carets_by_page(-1, in_extend); } },
		{ "ui_text_caret_page_down", [](TextEdit *in_edit, bool in_extend) { in_edit->_move_carets_by_page(1, in_extend); } },
	};

	for (const CaretKeyAction &entry : actions) {
		if (in_key->is_action(entry.action, true)) {
			entry.move(this, in_extend_selection);
			return true;
		}
	}
	return false;
}

bool TextEdit::_clear_carets_and_selection() {
	_push_current_op();
	if (get_caret_count() > 1) {
		remove_secondary_carets();
		return true;
	}

	if (has_selection()) {
		deselect();
		return true;
	}

	return false;
}

void TextEdit::_update_placeholder() {
	if (theme_cache.font.is_null() || theme_cache.font_size <= 0) {
		return; // Not in tree?
	}

	const String translated_text = atr(placeholder_text);

	// The placeholder is short and rarely changes, so it is shaped again from scratch.
	placeholder_data_buf->clear();
	_configure_placeholder_paragraph();
	const String &shown_language = language.is_empty() ? _get_locale() : language;
	placeholder_data_buf->add_string(translated_text, theme_cache.font, theme_cache.font_size, shown_language);

	placeholder_bidi_override = structured_text_parser(st_parser, st_args, translated_text);
	if (placeholder_bidi_override.is_empty()) {
		TS->shaped_text_set_bidi_override(placeholder_data_buf->get_rid(), placeholder_bidi_override);
	}
	if (get_tab_size() > 0) {
		placeholder_data_buf->tab_align(_get_tab_stops(theme_cache.font, theme_cache.font_size, get_tab_size()));
	}
	_measure_placeholder(translated_text);
}

void TextEdit::_configure_placeholder_paragraph() {
	BitField<TextSystem::LineBreakFlag> flags = text.get_brk_flags();
	if (text.is_indent_wrapped_lines()) {
		flags.set_flag(TextSystem::BREAK_TRIM_INDENT);
	}

	placeholder_data_buf->set_width(text.get_width());
	placeholder_data_buf->set_break_flags(flags);
	if (text_direction == Control::TEXT_DIRECTION_INHERITED) {
		placeholder_data_buf->set_direction(is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR);
	} else {
		placeholder_data_buf->set_direction((TextSystem::Direction)text_direction);
	}
	placeholder_data_buf->set_preserve_control(draw_control_chars);
}

// Stores the height, the width and the text of each wrapped row of the shaped placeholder.
void TextEdit::_measure_placeholder(const String &in_text) {
	const int row_count = placeholder_data_buf->get_line_count();
	placeholder_line_height = theme_cache.font->get_height(theme_cache.font_size);
	for (int row = 0; row < row_count; row++) {
		placeholder_line_height = MAX(placeholder_line_height, placeholder_data_buf->get_line_size(row).y);
	}
	placeholder_max_width = placeholder_data_buf->get_size().x;

	placeholder_wrapped_rows.clear();
	for (int row = 0; row < row_count; row++) {
		const Vector2i range = placeholder_data_buf->get_line_range(row);
		placeholder_wrapped_rows.push_back(in_text.substr(range.x, range.y - range.x));
	}
}

bool TextEdit::_is_text_empty() const {
	return text.size() == 1 && text[0].is_empty();
}

bool TextEdit::_using_placeholder() const {
	return _is_text_empty() && ime_text.is_empty();
}

void TextEdit::_update_theme_item_cache() {
	Control::_update_theme_item_cache();

	theme_cache.base_scale = get_theme_default_base_scale();
	use_selected_font_color = theme_cache.font_selected_color != Color(0, 0, 0, 0);

	if (text.get_line_height() + theme_cache.line_spacing < 1) {
		PRINT_WARNING("Line height is too small, please increase font_size and/or line_spacing");
	}

	// The value was chosen after trying a few different radii.
	// 10.0 provided the best balance between being easy to grab without making the touch area feel too large.
	selection_handle_radius = 10.0 * theme_cache.base_scale;
}

void TextEdit::_update_caches(bool in_invalidate_all) {
	/* Text properties. */
	TextSystem::Direction dir;
	if (text_direction == Control::TEXT_DIRECTION_INHERITED) {
		dir = is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR;
	} else {
		dir = (TextSystem::Direction)text_direction;
	}
	const String &lang = language.is_empty() ? _get_locale() : language;
	text.set_direction_and_language(dir, lang);
	text.set_draw_control_chars(draw_control_chars);
	text.set_font(theme_cache.font);
	text.set_font_size(theme_cache.font_size);
	if (in_invalidate_all) {
		text.invalidate_all();
	} else {
		text.invalidate_font();
	}
	_update_placeholder();

	/* Syntax highlighting. */
	if (syntax_highlighter.is_valid()) {
		syntax_highlighter->set_text_edit(this);
	}
	_clear_syntax_highlighting_cache();
	queue_accessibility_update();
}

void TextEdit::_close_ime_window() {
	DisplaySystemEnums::WindowID wid = get_window() ? get_window()->get_window_id() : DisplaySystemEnums::INVALID_WINDOW_ID;
	if (wid == DisplaySystemEnums::INVALID_WINDOW_ID || !DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_IME)) {
		return;
	}
	DisplaySystem::get_singleton()->window_set_ime_position(Point2i(), wid);
	DisplaySystem::get_singleton()->window_set_ime_rect(Rect2i(), wid);
	DisplaySystem::get_singleton()->window_set_ime_active(false, wid);
}

void TextEdit::_update_ime_window_position() {
	DisplaySystemEnums::WindowID wid = get_window() ? get_window()->get_window_id() : DisplaySystemEnums::INVALID_WINDOW_ID;
	if (wid == DisplaySystemEnums::INVALID_WINDOW_ID || !DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_IME)) {
		return;
	}
	if (!editable || carets.is_empty()) {
		DisplaySystem::get_singleton()->window_set_ime_active(false, wid);
		return;
	}
	const Caret &caret = carets[0];
	float h = theme_cache.font->get_height(theme_cache.font_size);
	Rect2i rect = Rect2i(Vector2i(0, caret.draw_pos.y - h) + get_global_position(), Size2i(get_size().width, h));
	Point2 pos = get_global_position() + caret.draw_pos;
	if (get_window()->get_embedder()) {
		pos += get_viewport()->get_popup_base_transform().get_origin();
		rect.position += get_viewport()->get_popup_base_transform().get_origin();
	}
	// Take into account the window's transform.
	pos = get_window()->get_screen_transform().xform(pos);
	rect = get_window()->get_screen_transform().xform(rect);
	// The window will move to the updated position the next time the IME is updated, not immediately.
	DisplaySystem::get_singleton()->window_set_ime_active(true, wid);
	DisplaySystem::get_singleton()->window_set_ime_position(pos, wid);
	DisplaySystem::get_singleton()->window_set_ime_rect(rect, wid);
}

void TextEdit::_update_ime_text() {
	if (has_ime_text()) {
		// Update text to visually include IME text.
		for (int i = 0; i < get_caret_count(); i++) {
			int l = get_caret_line(i);
			String text_with_ime = text[l].substr(0, get_caret_column(i)) + ime_text + text[l].substr(get_caret_column(i));
			text.set_ime(l, text_with_ime, structured_text_parser(st_parser, st_args, text_with_ime));
			emit_signal(CACHED_NAME("lines_edited_from"), l, l);
		}
	} else {
		// Reset text.
		for (int i = 0; i < get_caret_count(); i++) {
			int l = get_caret_line(i);
			text.set_ime(l, String(), Array());
			emit_signal(CACHED_NAME("lines_edited_from"), l, l);
		}
	}
	_clear_syntax_highlighting_cache();
	queue_accessibility_update();
	queue_redraw();
}

void TextEdit::_show_virtual_keyboard() {
	_update_ime_window_position();

	if (virtual_keyboard_enabled && DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_VIRTUAL_KEYBOARD)) {
		int caret_start = -1;
		int caret_end = -1;

		if (!has_selection(0)) {
			String full_text = _base_get_text(0, 0, get_caret_line(), get_caret_column());

			caret_start = full_text.length();
		} else {
			String pre_text = _base_get_text(0, 0, get_selection_from_line(), get_selection_from_column());
			String post_text = get_selected_text(0);

			caret_start = pre_text.length();
			caret_end = caret_start + post_text.length();
		}

		DisplaySystem::get_singleton()->virtual_keyboard_show(get_text(), get_global_rect(), DisplaySystemEnums::KEYBOARD_TYPE_MULTILINE, -1, caret_start, caret_end);
	}
}

/* General overrides. */
Size2 TextEdit::get_minimum_size() const {
	Size2 ms = _get_current_stylebox()->get_minimum_size();
	if (fit_content_height) {
		ms.height += content_size_cache.height;
	}
	if (fit_content_width) {
		ms.width += content_size_cache.width;
	}
	return ms;
}

bool TextEdit::is_text_field() const {
	return true;
}

Variant TextEdit::get_drag_data(const Point2 &in_point) {
	Variant ret = Control::get_drag_data(in_point);
	if (ret != Variant()) {
		return ret;
	}

	if (has_selection() && selection_drag_attempt) {
		String t = get_selected_text();
		Label *l = heap_new(Label);
		l->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED); // Don't translate user input.
		l->set_focus_mode(FOCUS_ACCESSIBILITY);
		l->set_text(t);
		l->add_theme_font_override(SCENE_NAME(font), theme_cache.font);
		l->add_theme_font_size_override(SCENE_NAME(font_size), theme_cache.font_size);
		l->add_theme_constant_override(CACHED_NAME("outline_size"), theme_cache.outline_size);
		l->add_theme_color_override(SCENE_NAME(font_color), theme_cache.font_color);
		l->add_theme_color_override(CACHED_NAME("font_outline_color"), theme_cache.outline_color);
		l->add_theme_style_override(CoreStringName(normal), heap_new(StyleBoxEmpty())); // Ensure that the label has no margins inherited from the theme.
		set_drag_preview(l);
		return t;
	}

	return Variant();
}

bool TextEdit::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	bool drop_override = Control::can_drop_data(in_point, in_data_arg); // In case user wants to drop custom data.
	if (drop_override) {
		return drop_override;
	}

	return is_editable() && in_data_arg.is_string();
}

void TextEdit::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	Control::drop_data(in_point, in_data_arg);

	// An infinite point means that the text is not dropped by the pointer, so it goes to the caret.
	if (in_point == Vector2(Math::INF, Math::INF)) {
		insert_text_at_caret(in_data_arg);
	} else if (in_data_arg.is_string() && is_editable()) {
		_drop_text(in_data_arg);
	}
}

void TextEdit::_drop_text(const String &in_text) {
	const bool copying = Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL);
	const Point2i pointed = get_line_column_at_pos(get_local_mouse_pos());
	const int dropped_on_selection = get_selection_at_line_column(pointed.y, pointed.x, !copying);

	// The drag caret only showed where the text would land. It is removed before the complex operation
	// starts, so that it does not appear in the undo history.
	remove_caret(drag_caret_index);

	if (selection_drag_attempt && dropped_on_selection >= 0 && dropped_on_selection == drag_and_drop_origin_caret_index) {
		// The text was dropped back onto its own selection.
		selection_drag_attempt = false;
		return;
	}

	EditScope scope(this);
	int drop_line = pointed.y;
	int drop_column = pointed.x;
	if (selection_drag_attempt) {
		selection_drag_attempt = false;
		if (!copying) {
			// Moving the text removes every selection. A temporary caret follows the drop position through that.
			const int position_caret = add_caret(drop_line, drop_column);
			delete_selection();
			drop_line = get_caret_line(position_caret);
			drop_column = get_caret_column(position_caret);
		}
	}
	remove_secondary_carets();
	deselect();

	set_caret_line(drop_line, true, false, -1);
	set_caret_column(drop_column);
	insert_text_at_caret(in_text);

	select(drop_line, drop_column, get_caret_line(), get_caret_column());
	grab_focus(true);
	adjust_viewport_to_caret();
}

Control::CursorShape TextEdit::get_cursor_shape(const Point2 &in_pos_arg) const {
	if (dragging_selection) {
		return get_default_cursor_shape();
	}
	if (dragging_minimap) {
		return CURSOR_ARROW;
	}

	const Vector2i gutter = _get_hovered_gutter(in_pos_arg);
	if (gutter != Vector2i(-1, -1)) {
		const bool clickable = gutters[gutter.x].clickable || is_line_gutter_clickable(gutter.y, gutter.x);
		return clickable ? CURSOR_POINTING_HAND : CURSOR_ARROW;
	}

	const Ref<StyleBox> style = _get_current_stylebox();
	const int left_margin = Math::ceil(style->get_margin(SIDE_LEFT));
	const int text_start = left_margin + gutters_width + gutter_padding;
	if (in_pos_arg.x < text_start) {
		return CURSOR_ARROW;
	}

	const int minimap_end = get_size().width - Math::floor(style->get_margin(SIDE_RIGHT));
	if (draw_minimap && in_pos_arg.x > minimap_end - minimap_width && in_pos_arg.x <= minimap_end) {
		return CURSOR_ARROW;
	}

	if (inline_object_click_handler.is_valid() && _is_over_inline_object(in_pos_arg, text_start)) {
		return CURSOR_POINTING_HAND;
	}
	return get_default_cursor_shape();
}

bool TextEdit::_is_over_inline_object(const Point2 &in_pos, int in_text_start) const {
	const Point2i pointed = get_line_column_at_pos(in_pos);
	const int wrap_index = get_line_wrap_index_at_column(pointed.y, pointed.x);
	const float wrap_indent = _get_wrap_indent_offset(pointed.y, wrap_index, is_layout_rtl());

	const Ref<TextParagraph> paragraph = text.get_line_data(pointed.y);
	for (const Variant &object : paragraph->get_line_objects(wrap_index)) {
		if (!_is_inline_info_valid(object)) {
			continue;
		}
		const Rect2 object_rect = paragraph->get_line_object_rect(wrap_index, object);
		const float left = object_rect.position.x + (in_text_start + wrap_indent - first_visible_col);
		if (in_pos.x > left && in_pos.x < left + object_rect.size.x) {
			return true;
		}
	}
	return false;
}

String TextEdit::get_tooltip(const Point2 &in_pos_arg) const {
	if (!tooltip_callback.is_valid()) {
		return Control::get_tooltip(in_pos_arg);
	}

	const Point2i pointed = get_line_column_at_pos(in_pos_arg);
	const String &line_text = text[pointed.y];
	if (line_text.is_empty()) {
		return Control::get_tooltip(in_pos_arg);
	}

	const PackedInt32Array breaks = TS->shaped_text_get_word_breaks(text.get_line_data(pointed.y)->get_rid());
	for (int i = 0; i < breaks.size(); i += 2) {
		if (breaks[i] <= pointed.x && breaks[i + 1] >= pointed.x) {
			return _get_tooltip_from_callback(line_text.substr(breaks[i], breaks[i + 1] - breaks[i]));
		}
	}
	return Control::get_tooltip(in_pos_arg);
}

String TextEdit::_get_tooltip_from_callback(const String &in_word) const {
	const Variant argument = in_word;
	const Variant *arguments[] = { &argument };
	Callable::CallError error;
	Variant result;
	tooltip_callback.callp(arguments, 1, result, error);
	RETURN_VALUE_IF_MSG(error.error != Callable::CallError::CALL_OK, "", "Failed to call custom tooltip.");
	return result;
}

void TextEdit::set_tooltip_request_func(const Callable &in_tooltip_callback) {
	tooltip_callback = in_tooltip_callback;
	queue_accessibility_update();
}

/* Text */
// Text properties.
bool TextEdit::has_ime_text() const {
	return !ime_text.is_empty();
}

void TextEdit::cancel_ime() {
	if (!has_ime_text()) {
		_close_ime_window();
		return;
	}
	ime_text = String();
	ime_selection = Vector2i();
	alt_code_entry.end();
	_close_ime_window();
	_update_ime_text();
}

void TextEdit::apply_ime() {
	if (!has_ime_text()) {
		_close_ime_window();
		return;
	}

	// An unfinished number is typed as it stands, without the code page table.
	if (alt_code_entry.is_active()) {
		const char32_t typed = alt_code_entry.get_number_as_character();
		cancel_ime();
		if (typed != 0) {
			handle_unicode_input(typed);
		}
	} else {
		String insert_ime_text = ime_text;
		cancel_ime();
		insert_text_at_caret(insert_ime_text);
	}
}

void TextEdit::set_editable(bool in_editable) {
	if (editable == in_editable) {
		return;
	}

	editable = in_editable;
	if (editable) {
		draw_caret = true;
	}
	queue_accessibility_update();
	queue_redraw();
	update_minimum_size();
}

bool TextEdit::is_editable() const {
	return editable;
}

void TextEdit::set_text_direction(Control::TextDirection in_text_direction) {
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);
	if (text_direction != in_text_direction) {
		text_direction = in_text_direction;
		if (text_direction != TEXT_DIRECTION_AUTO && text_direction != TEXT_DIRECTION_INHERITED) {
			input_direction = text_direction;
		}
		TextSystem::Direction dir;
		if (text_direction == Control::TEXT_DIRECTION_INHERITED) {
			dir = is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR;
		} else {
			dir = (TextSystem::Direction)text_direction;
		}
		const String &lang = language.is_empty() ? _get_locale() : language;
		text.set_direction_and_language(dir, lang);
		text.invalidate_all();
		_update_placeholder();

		_update_text_direction_checks();
		queue_accessibility_update();
		queue_redraw();
	}
}

Control::TextDirection TextEdit::get_text_direction() const {
	return text_direction;
}

void TextEdit::set_language(const String &in_language) {
	if (language != in_language) {
		language = in_language;
		TextSystem::Direction dir;
		if (text_direction == Control::TEXT_DIRECTION_INHERITED) {
			dir = is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR;
		} else {
			dir = (TextSystem::Direction)text_direction;
		}
		const String &lang = language.is_empty() ? _get_locale() : language;
		text.set_direction_and_language(dir, lang);
		text.invalidate_all();
		_update_placeholder();
		queue_accessibility_update();
		queue_redraw();
	}
}

String TextEdit::get_language() const {
	return language;
}

void TextEdit::set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser) {
	if (st_parser != in_parser) {
		st_parser = in_parser;
		for (int i = 0; i < text.size(); i++) {
			text.set(i, text[i], structured_text_parser(st_parser, st_args, text[i]));
		}
		queue_accessibility_update();
		queue_redraw();
	}
}

TextSystem::StructuredTextParser TextEdit::get_structured_text_bidi_override() const {
	return st_parser;
}

void TextEdit::set_structured_text_bidi_override_options(const Array &in_args) {
	if (st_args == in_args) {
		return;
	}

	st_args = Array(in_args);
	for (int i = 0; i < text.size(); i++) {
		text.set(i, text[i], structured_text_parser(st_parser, st_args, text[i]));
	}
	queue_accessibility_update();
	queue_redraw();
}

Array TextEdit::get_structured_text_bidi_override_options() const {
	return Array(st_args);
}

void TextEdit::set_tab_size(const int in_size_arg) {
	RETURN_IF_MSG(in_size_arg <= 0, "Tab size must be greater than 0.");
	if (in_size_arg == text.get_tab_size()) {
		return;
	}
	text.set_tab_size(in_size_arg);
	text.invalidate_all_lines();
	_update_placeholder();
	queue_accessibility_update();
	queue_redraw();
}

int TextEdit::get_tab_size() const {
	return text.get_tab_size();
}

void TextEdit::set_indent_wrapped_lines(bool in_enabled) {
	if (text.is_indent_wrapped_lines() == in_enabled) {
		return;
	}
	text.set_indent_wrapped_lines(in_enabled);
	text.invalidate_all_lines();
	_update_placeholder();
	queue_redraw();
}

bool TextEdit::is_indent_wrapped_lines() const {
	return text.is_indent_wrapped_lines();
}

void TextEdit::set_tab_input_mode(bool in_enabled) {
	tab_input_mode = in_enabled;
}

bool TextEdit::get_tab_input_mode() const {
	return tab_input_mode;
}

// User controls
void TextEdit::set_overtype_mode_enabled(bool in_enabled) {
	if (overtype_mode == in_enabled) {
		return;
	}

	overtype_mode = in_enabled;
	queue_redraw();
}

bool TextEdit::is_overtype_mode_enabled() const {
	return overtype_mode;
}

void TextEdit::set_context_menu_enabled(bool in_enabled) {
	context_menu_enabled = in_enabled;
}

bool TextEdit::is_context_menu_enabled() const {
	return context_menu_enabled;
}

void TextEdit::show_emoji_and_symbol_picker() {
	_update_ime_window_position();
	DisplaySystem::get_singleton()->show_emoji_and_symbol_picker();
}

void TextEdit::set_emoji_menu_enabled(bool in_enabled) {
	if (emoji_menu_enabled != in_enabled) {
		emoji_menu_enabled = in_enabled;
	}
}

bool TextEdit::is_emoji_menu_enabled() const {
	return emoji_menu_enabled;
}

void TextEdit::set_backspace_deletes_composite_character_enabled(bool in_enabled) {
	backspace_deletes_composite_character_enabled = in_enabled;
}

bool TextEdit::is_backspace_deletes_composite_character_enabled() const {
	return backspace_deletes_composite_character_enabled;
}

void TextEdit::set_shortcut_keys_enabled(bool in_enabled) {
	shortcut_keys_enabled = in_enabled;
}

bool TextEdit::is_shortcut_keys_enabled() const {
	return shortcut_keys_enabled;
}

void TextEdit::set_virtual_keyboard_enabled(bool in_enabled) {
	virtual_keyboard_enabled = in_enabled;
}

bool TextEdit::is_virtual_keyboard_enabled() const {
	return virtual_keyboard_enabled;
}

void TextEdit::set_virtual_keyboard_show_on_focus(bool in_show_on_focus) {
	virtual_keyboard_show_on_focus = in_show_on_focus;
}

bool TextEdit::get_virtual_keyboard_show_on_focus() const {
	return virtual_keyboard_show_on_focus;
}

void TextEdit::set_middle_mouse_paste_enabled(bool in_enabled) {
	middle_mouse_paste_enabled = in_enabled;
}

bool TextEdit::is_middle_mouse_paste_enabled() const {
	return middle_mouse_paste_enabled;
}

void TextEdit::set_empty_selection_clipboard_enabled(bool in_enabled) {
	empty_selection_clipboard_enabled = in_enabled;
}

bool TextEdit::is_empty_selection_clipboard_enabled() const {
	return empty_selection_clipboard_enabled;
}

// Text manipulation
void TextEdit::clear() {
	setting_text = true;
	_clear();
	setting_text = false;
	emit_signal(CACHED_NAME("text_set"));
}

void TextEdit::_remove_all_text() {
	const int last_line = MAX(0, get_line_count() - 1);
	_remove_text(0, 0, last_line, get_line(last_line).length());
}

void TextEdit::_clear() {
	if (editable && undo_enabled) {
		_clear_as_undoable_edit();
	} else {
		_clear_and_forget_history();
	}
}

void TextEdit::_clear_as_undoable_edit() {
	remove_secondary_carets();
	_move_caret_to_document_start(false);

	begin_complex_operation();
	_remove_all_text();
	insert_text_at_caret("");
	text.clear();
	end_complex_operation();
}

// A control that is not in the stage yet cannot go through the history, and the constructor clears it before it is.
void TextEdit::_clear_and_forget_history() {
	const int old_line_count = text.size();

	clear_undo_history();
	text.clear();
	remove_secondary_carets();
	set_caret_line(0, false, true, -1);
	set_caret_column(0);
	first_visible_col = 0;
	first_visible_line = 0;
	first_visible_line_wrap_ofs = 0;
	carets[0].last_fit_x = 0;
	deselect();

	emit_signal(CACHED_NAME("lines_edited_from"), old_line_count - 1, 0);
}

void TextEdit::_set_text(const String &in_text, bool in_emit_signal) {
	setting_text = true;

	if (undo_enabled) {
		remove_secondary_carets();
		set_caret_line(0);
		set_caret_column(0);

		begin_complex_operation();
		deselect();
		_remove_all_text();
	} else {
		_clear();
	}

	// The old text is gone by now, so this is what the text must differ from to count as a change.
	const String text_before_insert = in_emit_signal ? get_text() : String();

	insert_text_at_caret(in_text);

	if (in_emit_signal && get_text() != text_before_insert) {
		_text_changed();
	}

	if (undo_enabled) {
		end_complex_operation();
	}

	set_caret_line(0);
	set_caret_column(0);
	queue_accessibility_update();
	queue_redraw();
	setting_text = false;
	emit_signal(CACHED_NAME("text_set"));
}

void TextEdit::set_text(const String &in_text) {
	_set_text(in_text, false);
}

String TextEdit::get_text() const {
	StringBuilder joined;
	for (int line = 0; line < text.size(); line++) {
		if (line > 0) {
			joined += "\n";
		}
		joined += text[line];
	}
	return joined.as_string();
}

int TextEdit::get_line_count() const {
	return text.size();
}

void TextEdit::set_placeholder(const String &in_text) {
	if (placeholder_text == in_text) {
		return;
	}

	placeholder_text = in_text;
	_update_placeholder();
	update_configuration_warnings();
	queue_accessibility_update();
	queue_redraw();
}

String TextEdit::get_placeholder() const {
	return placeholder_text;
}

void TextEdit::set_line(int in_line, const String &in_new_text) {
	if (in_line < 0 || in_line >= text.size()) {
		return;
	}
	begin_complex_operation();

	const int old_length = text[in_line].length();
	const auto is_in_old_text = [&](int line, int column) {
		return _is_line_col_in_range(line, column, in_line, 0, in_line, old_length);
	};

	// Setting the column again updates the x offset that a caret keeps for vertical moves.
	for (int i = 0; i < get_caret_count(); i++) {
		if (is_in_old_text(get_caret_line(i), get_caret_column(i))) {
			set_caret_column(get_caret_column(i), false, i);
		}
		if (has_selection(i) && is_in_old_text(get_selection_origin_line(i), get_selection_origin_column(i))) {
			set_selection_origin_column(get_selection_origin_column(i), i);
		}
	}

	_remove_text(in_line, 0, in_line, old_length);
	int new_line, new_column;
	_insert_text(in_line, 0, in_new_text, &new_line, &new_column);

	// Carets that were on the old line stay where they are.
	_offset_carets_after(in_line, old_length, new_line, new_column, false, false);

	const int column_change = new_column - old_length;
	for (Underline &underline : underlines) {
		if (underline.start_line == new_line) {
			underline.start_column += column_change;
		}
		if (underline.end_line == new_line) {
			underline.end_column += column_change;
		}
	}

	// Setting the line again lets the caret column match the new text visually.
	for (int i = 0; i < get_caret_count(); i++) {
		if (is_in_old_text(get_caret_line(i), get_caret_column(i))) {
			set_caret_line(get_caret_line(i), false, true, 0, i);
		}
		if (has_selection(i) && is_in_old_text(get_selection_origin_line(i), get_selection_origin_column(i))) {
			set_selection_origin_line(get_selection_origin_line(i), true, 0, i);
		}
	}
	merge_overlapping_carets();
	end_complex_operation();
}

String TextEdit::get_line(int in_line) const {
	if (in_line < 0 || in_line >= text.size()) {
		return String();
	}
	return text[in_line];
}

String TextEdit::get_line_with_ime(int in_line) const {
	if (in_line < 0 || in_line >= text.size()) {
		return String();
	}
	return text.get_text_with_ime(in_line);
}

int TextEdit::get_line_width(int in_line, int in_wrap_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), 0);
	RETURN_VALUE_IF(in_wrap_index > get_line_wrap_count(in_line), 0);

	return text.get_line_width(in_line, in_wrap_index);
}

int TextEdit::get_line_height() const {
	return MAX(text.get_line_height() + theme_cache.line_spacing, 1);
}

int TextEdit::_get_wrapped_indent_level(int in_line, int &out_first_wrap) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), 0);

	const Vector<Vector2i> wr = text.get_line_wrap_ranges(in_line);
	out_first_wrap = 0;

	int tab_count = 0;
	int whitespace_count = 0;
	int line_length = text[in_line].size();
	for (int i = 0; i < line_length - 1; i++) {
		if (out_first_wrap < wr.size() && i >= wr[out_first_wrap].y) {
			tab_count = 0;
			whitespace_count = 0;
			out_first_wrap++;
		}
		if (text[in_line][i] == '\t') {
			tab_count++;
		} else if (text[in_line][i] == ' ') {
			whitespace_count++;
		} else {
			break;
		}
	}
	return tab_count * text.get_tab_size() + whitespace_count;
}

float TextEdit::_get_wrap_indent_offset(int in_line, int in_wrap_index, bool in_rtl) const {
	if (!text.is_indent_wrapped_lines()) {
		return 0;
	}
	int first_indent_line = 0;
	_get_wrapped_indent_level(in_line, first_indent_line);
	if (in_wrap_index > first_indent_line) {
		return MIN(text.get_indent_offset(in_line, in_rtl), wrap_at_column * 0.6);
	}
	return 0;
}

int TextEdit::get_indent_level(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), 0);

	int tab_count = 0;
	int whitespace_count = 0;
	int line_length = text[in_line].size();
	for (int i = 0; i < line_length - 1; i++) {
		if (text[in_line][i] == '\t') {
			tab_count++;
		} else if (text[in_line][i] == ' ') {
			whitespace_count++;
		} else {
			break;
		}
	}
	return tab_count * text.get_tab_size() + whitespace_count;
}

int TextEdit::get_first_non_whitespace_column(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), 0);

	int col = 0;
	while (col < text[in_line].length() && is_whitespace(text[in_line][col])) {
		col++;
	}
	return col;
}

void TextEdit::swap_lines(int in_from_line, int in_to_line) {
	RETURN_IF_BAD_INDEX(in_from_line, text.size());
	RETURN_IF_BAD_INDEX(in_to_line, text.size());
	if (in_from_line == in_to_line) {
		return;
	}

	const String from_text = get_line(in_from_line);
	const String to_text = get_line(in_to_line);

	// An underline that covers both lines is cut first, so that each piece moves with its own line.
	_cut_underlines_at_line(in_from_line);
	_cut_underlines_at_line(in_to_line);

	EditScope scope(this);
	// The text is replaced directly, because set_line would clamp the carets and move them.
	_remove_text(in_to_line, 0, in_to_line, text[in_to_line].length());
	_insert_text(in_to_line, 0, from_text);
	_remove_text(in_from_line, 0, in_from_line, text[in_from_line].length());
	_insert_text(in_from_line, 0, to_text);

	_swap_carets_between_lines(in_from_line, in_to_line);
	_swap_underlines_between_lines(in_from_line, in_to_line);

	// A selection that moved only in part may now overlap another one.
	merge_overlapping_carets();
}

// Cutting can add underlines at the end of the list, and those pieces need no cut.
void TextEdit::_cut_underlines_at_line(int in_line) {
	const int original_count = underlines.size();
	for (int i = 0; i < original_count; i++) {
		_cut_line_from_underline(underlines[i], in_line);
	}
}

void TextEdit::_swap_carets_between_lines(int in_first_line, int in_second_line) {
	for (int i = 0; i < get_caret_count(); i++) {
		const bool selected = has_selection(i);
		const int caret_line = get_caret_line(i);
		if (caret_line == in_first_line || caret_line == in_second_line) {
			const int caret_column = get_caret_column(i);
			set_caret_line(caret_line == in_first_line ? in_second_line : in_first_line, false, true, -1, i);
			set_caret_column(caret_column, false, i);
		}

		const int origin_line = get_selection_origin_line(i);
		if (selected && (origin_line == in_first_line || origin_line == in_second_line)) {
			const int origin_column = get_selection_origin_column(i);
			select(origin_line == in_first_line ? in_second_line : in_first_line, origin_column, get_caret_line(i), get_caret_column(i), i);
		}
	}
}

void TextEdit::_swap_underlines_between_lines(int in_first_line, int in_second_line) {
	for (Underline &underline : underlines) {
		if (underline.start_line != in_first_line && underline.start_line != in_second_line) {
			continue;
		}
		const int new_line = underline.start_line == in_first_line ? in_second_line : in_first_line;
		underline.start_line = new_line;
		underline.end_line = new_line;
	}
}

void TextEdit::_cut_line_from_underline(Underline &out_ul, int in_line) {
	// If this underline doesn't contain the line we want to cut,
	// then no cuts are needed.
	if (!out_ul.contains_line(in_line)) {
		return;
	}

	// If this underline is only on the line we want to cut,
	// then no cuts are needed.
	if (out_ul.start_line == in_line && out_ul.end_line == in_line) {
		return;
	}

	// If this underline ends after line we want to cut,
	// then add an underline starting after the line to cut.
	if (out_ul.end_line > in_line) {
		Underline new_ul;
		new_ul.start_line = in_line + 1;
		new_ul.start_column = 0;
		new_ul.end_line = out_ul.end_line;
		new_ul.end_column = out_ul.end_column;
		new_ul.color = out_ul.color;
		underlines.push_back(new_ul);

		out_ul.end_line = in_line;
		out_ul.end_column = text[out_ul.end_line].length();
	}

	// If this underline starts before the line we want to cut,
	// then add an underline ending before the line to cut.
	if (out_ul.start_line < in_line) {
		Underline new_ul;
		new_ul.start_line = out_ul.start_line;
		new_ul.start_column = out_ul.start_column;
		new_ul.end_line = in_line - 1;
		new_ul.end_column = text[in_line - 1].length();
		new_ul.color = out_ul.color;
		underlines.push_back(new_ul);

		out_ul.start_line = in_line;
		out_ul.start_column = 0;
	}
}

void TextEdit::insert_line_at(int in_line, const String &in_text) {
	RETURN_IF_BAD_INDEX(in_line, text.size());

	// Use a complex operation so subsequent calls aren't merged together.
	begin_complex_operation();

	int new_line, new_column;
	_insert_text(in_line, 0, in_text + "\n", &new_line, &new_column);
	_offset_carets_after(in_line, 0, new_line, new_column);
	_offset_underlines_after(in_line, 0, new_line, new_column);

	end_complex_operation();
}

void TextEdit::remove_line_at(int in_line, bool in_move_carets_down) {
	RETURN_IF_BAD_INDEX(in_line, text.size());

	begin_complex_operation();
	if (get_line_count() == 1) {
		// The only line cannot go away, so its contents are removed.
		const int line_length = get_line(in_line).length();
		_remove_text(in_line, 0, in_line, line_length);
		collapse_carets(in_line, 0, in_line, line_length, true);
		end_complex_operation();
		return;
	}

	// The last line is removed together with the line break in front of it.
	const bool is_last_line = in_line == get_line_count() - 1;
	const Vector2i removed_from = is_last_line ? Vector2i(in_line - 1, get_line(in_line - 1).length()) : Vector2i(in_line, 0);
	const Vector2i removed_to = is_last_line ? Vector2i(in_line, get_line(in_line).length()) : Vector2i(in_line + 1, 0);

	// With no neighboring line in the direction of the carets, they collapse to where the line was.
	const bool carets_collapse = (is_last_line && in_move_carets_down) || (in_line == 0 && !in_move_carets_down);
	if (!carets_collapse) {
		_refresh_caret_offsets_on_line(in_line);
	}

	_remove_text(removed_from.x, removed_from.y, removed_to.x, removed_to.y);

	begin_multicaret_edit();
	if (carets_collapse) {
		collapse_carets(removed_from.x, removed_from.y, removed_to.x, removed_to.y, true);
	} else {
		_move_carets_off_line(in_line, in_move_carets_down);
	}
	_offset_carets_after(removed_to.x, removed_to.y, removed_from.x, removed_from.y);
	_offset_underlines_after(removed_to.x, removed_to.y, removed_from.x, removed_from.y);
	end_multicaret_edit();
	end_complex_operation();

	queue_accessibility_update();
	queue_redraw();
}

// Sets the column of the carets on a line again, which updates the x offset that they keep for vertical moves.
void TextEdit::_refresh_caret_offsets_on_line(int in_line) {
	for (int i = 0; i < get_caret_count(); i++) {
		if (get_caret_line(i) == in_line) {
			set_caret_column(get_caret_column(i), false, i);
		}
		if (has_selection(i) && get_selection_origin_line(i) == in_line) {
			set_selection_origin_column(get_selection_origin_column(i), i);
		}
	}
}

// Moves the carets and selection origins on a line to the line that takes its place, or to the one above.
void TextEdit::_move_carets_off_line(int in_line, bool in_move_down) {
	const int target_line = in_move_down ? in_line : in_line - 1;
	for (int i = 0; i < get_caret_count(); i++) {
		const bool selected = has_selection(i);
		if (get_caret_line(i) == in_line) {
			set_caret_line(target_line, i == 0, true, 0, i);
		}
		if (selected && get_selection_origin_line(i) == in_line) {
			set_selection_origin_line(target_line, true, 0, i);
			select(get_selection_origin_line(i), get_selection_origin_column(i), get_caret_line(i), get_caret_column(i), i);
		}
	}
	merge_overlapping_carets();
}

void TextEdit::insert_text(const String &in_text, int in_line, int in_column, bool in_before_selection_begin, bool in_before_selection_end) {
	RETURN_IF_BAD_INDEX(in_line, text.size());
	RETURN_IF_BAD_INDEX(in_column, text[in_line].length() + 1);

	begin_complex_operation();

	int new_line, new_column;
	_insert_text(in_line, in_column, in_text, &new_line, &new_column);

	_offset_carets_after(in_line, in_column, new_line, new_column, in_before_selection_begin, in_before_selection_end);
	_offset_underlines_after(in_line, in_column, new_line, new_column);

	end_complex_operation();
}

void TextEdit::remove_text(int in_from_line, int in_from_column, int in_to_line, int in_to_column) {
	RETURN_IF_BAD_INDEX(in_from_line, text.size());
	RETURN_IF_BAD_INDEX(in_from_column, text[in_from_line].length() + 1);
	RETURN_IF_BAD_INDEX(in_to_line, text.size());
	RETURN_IF_BAD_INDEX(in_to_column, text[in_to_line].length() + 1);
	RETURN_IF(in_to_line < in_from_line);
	RETURN_IF(in_to_line == in_from_line && in_to_column < in_from_column);

	begin_complex_operation();

	_remove_text(in_from_line, in_from_column, in_to_line, in_to_column);
	collapse_carets(in_from_line, in_from_column, in_to_line, in_to_column);
	_offset_carets_after(in_to_line, in_to_column, in_from_line, in_from_column);
	_offset_underlines_after(in_to_line, in_to_column, in_from_line, in_from_column);

	end_complex_operation();
}

void TextEdit::set_inline_object_handlers(const Callable &in_parser, const Callable &in_drawer, const Callable &in_click_handler) {
	inline_object_drawer = in_drawer;
	inline_object_click_handler = in_click_handler;
	text.set_inline_object_parser(in_parser);
}

// Overridable actions
void TextEdit::handle_unicode_input(const uint32_t in_unicode, int in_caret) {
	if (ORBLIT_VIRTUAL_CALL(_handle_unicode_input, in_unicode, in_caret)) {
		return;
	}
	_handle_unicode_input_internal(in_unicode, in_caret);
}

void TextEdit::backspace(int in_caret) {
	if (ORBLIT_VIRTUAL_CALL(_backspace, in_caret)) {
		return;
	}
	_backspace_internal(in_caret);
}

void TextEdit::cut(int in_caret) {
	if (ORBLIT_VIRTUAL_CALL(_cut, in_caret)) {
		return;
	}
	_cut_internal(in_caret);
}

void TextEdit::copy(int in_caret) {
	if (ORBLIT_VIRTUAL_CALL(_copy, in_caret)) {
		return;
	}
	_copy_internal(in_caret);
}

void TextEdit::paste(int in_caret) {
	if (ORBLIT_VIRTUAL_CALL(_paste, in_caret)) {
		return;
	}
	_paste_internal(in_caret);
}

void TextEdit::paste_primary_clipboard(int in_caret) {
	if (ORBLIT_VIRTUAL_CALL(_paste_primary_clipboard, in_caret)) {
		return;
	}
	_paste_primary_clipboard_internal(in_caret);
}

/* Search */
void TextEdit::set_search_text(const String &in_search_text) {
	search_text = in_search_text;
}

void TextEdit::set_search_flags(uint32_t in_flags_arg) {
	search_flags = in_flags_arg;
}

/* Mouse */
Point2 TextEdit::get_local_mouse_pos() const {
	Point2 mp = get_local_mouse_position();
	if (is_layout_rtl()) {
		mp.x = get_size().width - mp.x;
	}
	return mp;
}

String TextEdit::get_word_at_pos(const Vector2 &in_pos_arg) const {
	Point2i pos = get_line_column_at_pos(in_pos_arg, false, false);
	int line = pos.y;
	int col = pos.x;
	return get_word(line, col);
}

String TextEdit::get_word(int in_line, int in_column) const {
	if (in_line < 0 || in_column < 0) {
		return String();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), String());

	const String &text_line = text.get_text_with_ime(in_line);
	if (text_line.is_empty()) {
		return String();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_column, text_line.size() + 1, String());

	const PackedInt32Array words = TS->shaped_text_get_word_breaks(text.get_line_data(in_line)->get_rid());
	for (int i = 0; i < words.size(); i = i + 2) {
		if (words[i] <= in_column && words[i + 1] >= in_column) {
			return text_line.substr(words[i], words[i + 1] - words[i]);
		}
	}
	return String();
}

Point2i TextEdit::get_pos_at_line_column(int in_line, int in_column) const {
	Rect2i rect = get_rect_at_line_column(in_line, in_column);
	return rect.position.x == -1 ? rect.position : rect.position + Vector2i(0, get_line_height());
}

int TextEdit::get_line_start_margin() const {
	return Math::ceil(_get_current_stylebox()->get_margin(SIDE_LEFT));
}

bool TextEdit::is_dragging_cursor() const {
	return dragging_selection || dragging_minimap;
}

bool TextEdit::is_mouse_over_selection(bool in_edges, int in_caret) const {
	Point2i pos = get_line_column_at_pos(get_local_mouse_pos());
	int line = pos.y;
	int column = pos.x;

	if ((in_caret == -1 && get_selection_at_line_column(line, column, in_edges) != -1) || (in_caret != -1 && _selection_contains(in_caret, line, column, in_edges))) {
		return true;
	}
	return false;
}

/* Caret */
void TextEdit::set_caret_type(CaretType in_type_arg) {
	if (caret_type == in_type_arg) {
		return;
	}

	caret_type = in_type_arg;
	queue_redraw();
}

TextEdit::CaretType TextEdit::get_caret_type() const {
	return caret_type;
}

void TextEdit::set_caret_blink_enabled(bool in_enabled) {
	if (caret_blink_enabled == in_enabled) {
		return;
	}

	caret_blink_enabled = in_enabled;

	if (has_focus()) {
		if (in_enabled) {
			caret_blink_timer->start();
		} else {
			caret_blink_timer->stop();
		}
	}
	draw_caret = true;
}

bool TextEdit::is_caret_blink_enabled() const {
	return caret_blink_enabled;
}

float TextEdit::get_caret_blink_interval() const {
	return caret_blink_timer->get_wait_time();
}

void TextEdit::set_caret_blink_interval(const float in_interval) {
	RETURN_IF(in_interval <= 0);
	caret_blink_timer->set_wait_time(in_interval);
}

void TextEdit::set_draw_caret_when_editable_disabled(bool in_enable) {
	if (draw_caret_when_editable_disabled == in_enable) {
		return;
	}
	draw_caret_when_editable_disabled = in_enable;
	queue_redraw();
}

bool TextEdit::is_drawing_caret_when_editable_disabled() const {
	return draw_caret_when_editable_disabled;
}

void TextEdit::set_move_caret_on_right_click_enabled(bool in_enabled) {
	move_caret_on_right_click = in_enabled;
}

bool TextEdit::is_move_caret_on_right_click_enabled() const {
	return move_caret_on_right_click;
}

void TextEdit::set_caret_mid_grapheme_enabled(bool in_enabled) {
	caret_mid_grapheme_enabled = in_enabled;
}

bool TextEdit::is_caret_mid_grapheme_enabled() const {
	return caret_mid_grapheme_enabled;
}

void TextEdit::set_multiple_carets_enabled(bool in_enabled) {
	multi_carets_enabled = in_enabled;
	if (!multi_carets_enabled) {
		remove_secondary_carets();
		multicaret_edit_count = 0;
		multicaret_edit_ignore_carets.clear();
		multicaret_edit_merge_queued = false;
	}
}

bool TextEdit::is_multiple_carets_enabled() const {
	return multi_carets_enabled;
}

int TextEdit::add_caret(int in_line, int in_column) {
	if (!multi_carets_enabled) {
		return -1;
	}
	_cancel_drag_and_drop_text();

	in_line = CLAMP(in_line, 0, text.size() - 1);
	in_column = CLAMP(in_column, 0, get_line(in_line).length());

	if (!is_in_mulitcaret_edit()) {
		// Carets cannot overlap.
		if (get_selection_at_line_column(in_line, in_column, true, false) != -1) {
			return -1;
		}
	}

	carets.push_back(Caret());
	int new_index = carets.size() - 1;
	set_caret_line(in_line, false, false, -1, new_index);
	set_caret_column(in_column, false, new_index);
	_caret_changed(new_index);

	if (is_in_mulitcaret_edit()) {
		multicaret_edit_ignore_carets.insert(new_index);
		merge_overlapping_carets();
	}
	return new_index;
}

void TextEdit::remove_caret(int in_caret) {
	RETURN_IF_MSG(carets.size() <= 1, "The main caret should not be removed.");
	RETURN_IF_BAD_INDEX(in_caret, (int)carets.size());

	_caret_changed(in_caret);
	carets.remove_at(in_caret);

	if (drag_caret_index >= 0) {
		if (in_caret == drag_caret_index) {
			drag_caret_index = -1;
		} else if (in_caret < drag_caret_index) {
			drag_caret_index -= 1;
		}
	}
}

void TextEdit::remove_drag_caret() {
	if (drag_caret_index >= 0) {
		if (drag_caret_index < (int)carets.size()) {
			remove_caret(drag_caret_index);
		}
		drag_caret_index = -1;
	}
}

void TextEdit::remove_secondary_carets() {
	if (carets.size() == 1) {
		return;
	}

	_caret_changed();
	carets.resize(1);

	if (drag_caret_index >= 0) {
		drag_caret_index = -1;
	}
	queue_accessibility_update();
}

int TextEdit::get_caret_count() const {
	// Don't include drag caret.
	if (drag_caret_index >= 0) {
		return carets.size() - 1;
	}
	return carets.size();
}

// Starts a multicaret edit operation. Call this before iterating over the carets and call [end_multicaret_edit] afterwards.
void TextEdit::begin_multicaret_edit() {
	if (!multi_carets_enabled) {
		return;
	}
	multicaret_edit_count++;
}

void TextEdit::end_multicaret_edit() {
	if (!multi_carets_enabled) {
		return;
	}
	if (multicaret_edit_count > 0) {
		multicaret_edit_count--;
	}
	if (multicaret_edit_count != 0) {
		return;
	}

	// This was the last multicaret edit operation.
	if (multicaret_edit_merge_queued) {
		merge_overlapping_carets();
	}
	multicaret_edit_ignore_carets.clear();
}

bool TextEdit::is_in_mulitcaret_edit() const {
	return multicaret_edit_count > 0;
}

bool TextEdit::multicaret_edit_ignore_caret(int in_caret) const {
	return multicaret_edit_ignore_carets.has(in_caret);
}

bool TextEdit::is_caret_visible(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), false);
	return carets[in_caret].visible;
}

Point2 TextEdit::get_caret_draw_pos(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), Point2(0, 0));
	return carets[in_caret].draw_pos;
}

void TextEdit::set_caret_line(int in_line, bool in_adjust_viewport, bool in_can_be_hidden, int in_wrap_index, int in_caret) {
	RETURN_IF_BAD_INDEX(in_caret, (int)carets.size());
	if (setting_caret_line) {
		return;
	}

	setting_caret_line = true;
	in_line = CLAMP(in_line, 0, text.size() - 1);

	if (!in_can_be_hidden) {
		if (_is_line_hidden(in_line)) {
			int move_down = get_next_visible_line_offset_from(in_line, 1) - 1;
			if (in_line + move_down <= text.size() - 1 && !_is_line_hidden(in_line + move_down)) {
				in_line += move_down;
			} else {
				int move_up = get_next_visible_line_offset_from(in_line, -1) - 1;
				if (in_line - move_up > 0 && !_is_line_hidden(in_line - move_up)) {
					in_line -= move_up;
				} else {
					PRINT_WARNING("Caret set to hidden line " + itos(in_line) + " and there are no nonhidden lines.");
				}
			}
		}
	}
	bool caret_moved = get_caret_line(in_caret) != in_line;
	carets[in_caret].line = in_line;

	int n_col;
	if (in_wrap_index >= 0) {
		// Keep caret in same visual x position it was at previously.
		n_col = _get_char_pos_for_line(carets[in_caret].last_fit_x, in_line, in_wrap_index);
		if (n_col != 0 && get_line_wrapping_mode() != LineWrappingMode::LINE_WRAPPING_NONE && in_wrap_index < get_line_wrap_count(in_line)) {
			// Offset by one to not go past the end of the wrapped line.
			if (n_col >= text.get_line_wrap_ranges(in_line)[in_wrap_index].y) {
				n_col -= 1;
			}
		}
	} else {
		// Clamp the column.
		n_col = MIN(get_caret_column(in_caret), get_line(in_line).length());
	}
	caret_moved = (caret_moved || get_caret_column(in_caret) != n_col);
	carets[in_caret].column = n_col;

	// Unselect if the caret moved to the selection origin.
	if (in_wrap_index >= 0 && has_selection(in_caret) && get_caret_line(in_caret) == get_selection_origin_line(in_caret) && get_caret_column(in_caret) == get_selection_origin_column(in_caret)) {
		deselect(in_caret);
	}

	if (is_inside_stage() && in_adjust_viewport) {
		adjust_viewport_to_caret(in_caret);
	}

	setting_caret_line = false;

	if (caret_moved) {
		_caret_changed(in_caret);
	}
	queue_accessibility_update();
}

int TextEdit::get_caret_line(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), 0);
	return carets[in_caret].line;
}

void TextEdit::set_caret_column(int in_column, bool in_adjust_viewport, int in_caret) {
	RETURN_IF_BAD_INDEX(in_caret, (int)carets.size());

	in_column = CLAMP(in_column, 0, get_line(get_caret_line(in_caret)).length());

	bool caret_moved = get_caret_column(in_caret) != in_column;
	carets[in_caret].column = in_column;

	carets[in_caret].last_fit_x = _get_column_x_offset_for_line(get_caret_column(in_caret), get_caret_line(in_caret), get_caret_column(in_caret));

	if (!has_selection(in_caret)) {
		// Set the selection origin last fit x to be the same, so we can tell if there was a selection.
		carets[in_caret].selection.origin_last_fit_x = carets[in_caret].last_fit_x;
	}

	// Unselect if the caret moved to the selection origin.
	if (has_selection(in_caret) && get_caret_line(in_caret) == get_selection_origin_line(in_caret) && get_caret_column(in_caret) == get_selection_origin_column(in_caret)) {
		deselect(in_caret);
	}

	if (is_inside_stage() && in_adjust_viewport) {
		adjust_viewport_to_caret(in_caret);
	}

	if (caret_moved) {
		_caret_changed(in_caret);
	}
	queue_accessibility_update();
}

int TextEdit::get_caret_column(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), 0);
	return carets[in_caret].column;
}

int TextEdit::get_caret_wrap_index(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), 0);
	return get_line_wrap_index_at_column(get_caret_line(in_caret), get_caret_column(in_caret));
}

/* Selection. */
void TextEdit::set_selecting_enabled(bool in_enabled) {
	if (selecting_enabled == in_enabled) {
		return;
	}

	selecting_enabled = in_enabled;

	if (!selecting_enabled) {
		deselect();
	}
}

bool TextEdit::is_selecting_enabled() const {
	return selecting_enabled;
}

void TextEdit::set_deselect_on_focus_loss_enabled(bool in_enabled) {
	if (deselect_on_focus_loss_enabled == in_enabled) {
		return;
	}

	deselect_on_focus_loss_enabled = in_enabled;
	if (in_enabled && has_selection() && !has_focus()) {
		deselect();
	}
}

bool TextEdit::is_deselect_on_focus_loss_enabled() const {
	return deselect_on_focus_loss_enabled;
}

void TextEdit::set_drag_and_drop_selection_enabled(bool in_enabled) {
	drag_and_drop_selection_enabled = in_enabled;
}

bool TextEdit::is_drag_and_drop_selection_enabled() const {
	return drag_and_drop_selection_enabled;
}

void TextEdit::set_selection_mode(SelectionMode in_mode) {
	selecting_mode = in_mode;
}

TextEdit::SelectionMode TextEdit::get_selection_mode() const {
	return selecting_mode;
}

void TextEdit::select_all() {
	_push_current_op();
	if (!selecting_enabled) {
		return;
	}

	if (_is_text_empty()) {
		return;
	}

	remove_secondary_carets();
	set_selection_mode(SelectionMode::SELECTION_MODE_SHIFT);
	select(0, 0, text.size() - 1, text[text.size() - 1].length());
}

void TextEdit::select(int in_origin_line, int in_origin_column, int in_caret_line, int in_caret_column, int in_caret) {
	RETURN_IF_BAD_INDEX(in_caret, get_caret_count());

	in_caret_line = CLAMP(in_caret_line, 0, text.size() - 1);
	in_caret_column = CLAMP(in_caret_column, 0, text[in_caret_line].length());
	set_caret_line(in_caret_line, false, true, -1, in_caret);
	set_caret_column(in_caret_column, false, in_caret);

	if (!selecting_enabled) {
		return;
	}

	in_origin_line = CLAMP(in_origin_line, 0, text.size() - 1);
	in_origin_column = CLAMP(in_origin_column, 0, text[in_origin_line].length());
	set_selection_origin_line(in_origin_line, true, -1, in_caret);
	set_selection_origin_column(in_origin_column, in_caret);

	bool had_selection = has_selection(in_caret);
	bool activate = in_origin_line != in_caret_line || in_origin_column != in_caret_column;
	carets[in_caret].selection.active = activate;
	if (had_selection != activate) {
		_selection_changed(in_caret);
	}
}

bool TextEdit::has_selection(int in_caret) const {
	RETURN_VALUE_IF(in_caret >= (int)carets.size() || in_caret < -1, false);
	if (in_caret >= 0) {
		return carets[in_caret].selection.active;
	}
	for (int i = 0; i < (int)carets.size(); i++) {
		if (carets[i].selection.active) {
			return true;
		}
	}
	return false;
}

int TextEdit::get_selection_at_line_column(int in_line, int in_column, bool in_include_edges, bool in_only_selections) const {
	// Return the caret index of the found selection, or -1.
	for (int i = 0; i < get_caret_count(); i++) {
		if (_selection_contains(i, in_line, in_column, in_include_edges, in_only_selections)) {
			return i;
		}
	}
	return -1;
}

TypedArray<Vector2i> TextEdit::get_line_ranges_from_carets_typed_array(bool in_only_selections, bool in_merge_adjacent) const {
	// Wrapper for `get_line_ranges_from_carets` to return a datatype that can be exposed.
	TypedArray<Vector2i> ret;
	Vector<Point2i> ranges = get_line_ranges_from_carets(in_only_selections, in_merge_adjacent);
	for (const Point2i &range : ranges) {
		ret.push_back(range);
	}
	return ret;
}

void TextEdit::set_selection_origin_line(int in_line, bool in_can_be_hidden, int in_wrap_index, int in_caret) {
	if (!selecting_enabled) {
		return;
	}
	RETURN_IF_BAD_INDEX(in_caret, (int)carets.size());
	in_line = CLAMP(in_line, 0, text.size() - 1);

	if (!in_can_be_hidden) {
		if (_is_line_hidden(in_line)) {
			int move_down = get_next_visible_line_offset_from(in_line, 1) - 1;
			if (in_line + move_down <= text.size() - 1 && !_is_line_hidden(in_line + move_down)) {
				in_line += move_down;
			} else {
				int move_up = get_next_visible_line_offset_from(in_line, -1) - 1;
				if (in_line - move_up > 0 && !_is_line_hidden(in_line - move_up)) {
					in_line -= move_up;
				} else {
					PRINT_WARNING("Selection origin set to hidden line " + itos(in_line) + " and there are no nonhidden lines.");
				}
			}
		}
	}

	bool selection_moved = get_selection_origin_line(in_caret) != in_line;
	carets[in_caret].selection.origin_line = in_line;

	int n_col;
	if (in_wrap_index >= 0) {
		// Keep selection origin in same visual x position it was at previously.
		n_col = _get_char_pos_for_line(carets[in_caret].selection.origin_last_fit_x, in_line, in_wrap_index);
		if (n_col != 0 && get_line_wrapping_mode() != LineWrappingMode::LINE_WRAPPING_NONE && in_wrap_index < get_line_wrap_count(in_line)) {
			// Offset by one to not go past the end of the wrapped line.
			if (n_col >= text.get_line_wrap_ranges(in_line)[in_wrap_index].y) {
				n_col -= 1;
			}
		}
	} else {
		// Clamp the column.
		n_col = MIN(get_selection_origin_column(in_caret), get_line(in_line).length());
	}
	selection_moved = (selection_moved || get_selection_origin_column(in_caret) != n_col);
	carets[in_caret].selection.origin_column = n_col;

	// Unselect if the selection origin moved to the caret.
	if (in_wrap_index >= 0 && has_selection(in_caret) && get_caret_line(in_caret) == get_selection_origin_line(in_caret) && get_caret_column(in_caret) == get_selection_origin_column(in_caret)) {
		deselect(in_caret);
	}

	if (selection_moved && has_selection(in_caret)) {
		_selection_changed(in_caret);
	}
}

void TextEdit::set_selection_origin_column(int in_column, int in_caret) {
	if (!selecting_enabled) {
		return;
	}
	RETURN_IF_BAD_INDEX(in_caret, (int)carets.size());

	in_column = CLAMP(in_column, 0, get_line(get_selection_origin_line(in_caret)).length());

	bool selection_moved = get_selection_origin_column(in_caret) != in_column;

	carets[in_caret].selection.origin_column = in_column;

	carets[in_caret].selection.origin_last_fit_x = _get_column_x_offset_for_line(get_selection_origin_column(in_caret), get_selection_origin_line(in_caret), get_selection_origin_column(in_caret));

	// Unselect if the selection origin moved to the caret.
	if (has_selection(in_caret) && get_caret_line(in_caret) == get_selection_origin_line(in_caret) && get_caret_column(in_caret) == get_selection_origin_column(in_caret)) {
		deselect(in_caret);
	}

	if (get_selection_mode() == SELECTION_MODE_NONE || get_selection_mode() == SELECTION_MODE_SHIFT) {
		carets[in_caret].selection.word_begin_column = in_column;
		carets[in_caret].selection.word_end_column = in_column;
	}

	if (selection_moved && has_selection(in_caret)) {
		_selection_changed(in_caret);
	}
}

int TextEdit::get_selection_origin_line(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), -1);
	return carets[in_caret].selection.origin_line;
}

int TextEdit::get_selection_origin_column(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), -1);
	return carets[in_caret].selection.origin_column;
}

int TextEdit::get_next_composite_character_column(int in_line, int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), -1);
	RETURN_VALUE_IF_BAD_INDEX(in_column, text[in_line].length() + 1, -1);
	if (in_column == text[in_line].length()) {
		return in_column;
	} else {
		return TS->shaped_text_next_character_pos(text.get_line_data(in_line)->get_rid(), (in_column));
	}
}

int TextEdit::get_previous_composite_character_column(int in_line, int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), -1);
	RETURN_VALUE_IF_BAD_INDEX(in_column, text[in_line].length() + 1, -1);
	if (in_column == 0) {
		return 0;
	} else {
		return TS->shaped_text_prev_character_pos(text.get_line_data(in_line)->get_rid(), in_column);
	}
}

int TextEdit::get_selection_from_line(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), -1);
	if (!has_selection(in_caret)) {
		return carets[in_caret].line;
	}
	return MIN(carets[in_caret].selection.origin_line, carets[in_caret].line);
}

int TextEdit::get_selection_from_column(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), -1);
	if (!has_selection(in_caret)) {
		return carets[in_caret].column;
	}
	if (carets[in_caret].selection.origin_line < carets[in_caret].line) {
		return carets[in_caret].selection.origin_column;
	} else if (carets[in_caret].selection.origin_line > carets[in_caret].line) {
		return carets[in_caret].column;
	} else {
		return MIN(carets[in_caret].selection.origin_column, carets[in_caret].column);
	}
}

int TextEdit::get_selection_to_line(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), -1);
	if (!has_selection(in_caret)) {
		return carets[in_caret].line;
	}
	return MAX(carets[in_caret].selection.origin_line, carets[in_caret].line);
}

int TextEdit::get_selection_to_column(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), -1);
	if (!has_selection(in_caret)) {
		return carets[in_caret].column;
	}
	if (carets[in_caret].selection.origin_line < carets[in_caret].line) {
		return carets[in_caret].column;
	} else if (carets[in_caret].selection.origin_line > carets[in_caret].line) {
		return carets[in_caret].selection.origin_column;
	} else {
		return MAX(carets[in_caret].selection.origin_column, carets[in_caret].column);
	}
}

bool TextEdit::is_caret_after_selection_origin(int in_caret) const {
	RETURN_VALUE_IF_BAD_INDEX(in_caret, (int)carets.size(), false);
	if (!has_selection(in_caret)) {
		return true;
	}
	return carets[in_caret].line > carets[in_caret].selection.origin_line || (carets[in_caret].line == carets[in_caret].selection.origin_line && carets[in_caret].column >= carets[in_caret].selection.origin_column);
}

void TextEdit::deselect(int in_caret) {
	RETURN_IF(in_caret >= (int)carets.size() || in_caret < -1);
	bool selection_changed = false;
	if (in_caret >= 0) {
		selection_changed = carets[in_caret].selection.active;
		carets[in_caret].selection.active = false;
	} else {
		for (int i = 0; i < (int)carets.size(); i++) {
			selection_changed |= carets[i].selection.active;
			carets[i].selection.active = false;
		}
	}
	if (selection_changed) {
		_selection_changed(in_caret);
	}

	queue_accessibility_update();
	queue_redraw();
}

void TextEdit::set_selection_handle_enabled(bool in_enabled) {
	selection_handle_enabled = in_enabled;
}

bool TextEdit::is_selection_handle_enabled() const {
	return selection_handle_enabled;
}

/* Line wrapping. */
void TextEdit::set_line_wrapping_mode(LineWrappingMode in_wrapping_mode) {
	if (line_wrapping_mode != in_wrapping_mode) {
		line_wrapping_mode = in_wrapping_mode;
		_update_wrap_at_column(true);
		queue_accessibility_update();
		queue_redraw();
	}
}

TextEdit::LineWrappingMode TextEdit::get_line_wrapping_mode() const {
	return line_wrapping_mode;
}

void TextEdit::set_autowrap_mode(TextSystem::AutowrapMode in_mode) {
	if (autowrap_mode == in_mode) {
		return;
	}

	autowrap_mode = in_mode;
	if (get_line_wrapping_mode() != LineWrappingMode::LINE_WRAPPING_NONE) {
		_update_wrap_at_column(true);
		queue_accessibility_update();
		queue_redraw();
	}
}

TextSystem::AutowrapMode TextEdit::get_autowrap_mode() const {
	return autowrap_mode;
}

bool TextEdit::is_line_wrapped(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), false);
	if (get_line_wrapping_mode() == LineWrappingMode::LINE_WRAPPING_NONE) {
		return false;
	}
	return text.get_line_wrap_amount(in_line) > 0;
}

int TextEdit::get_line_wrap_count(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), 0);

	if (!is_line_wrapped(in_line)) {
		return 0;
	}

	return text.get_line_wrap_amount(in_line);
}

int TextEdit::get_line_wrap_index_at_column(int in_line, int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), 0);
	RETURN_VALUE_IF(in_column < 0, 0);
	RETURN_VALUE_IF(in_column > text.get_text_with_ime(in_line).length(), 0);

	if (!is_line_wrapped(in_line)) {
		return 0;
	}

	// Loop through wraps in the line text until we get to the column.
	const Vector<Vector2i> line_ranges = text.get_line_wrap_ranges(in_line);
	for (int i = 0; i < line_ranges.size(); i++) {
		if (line_ranges[i].y > in_column) {
			return i;
		}
	}
	return line_ranges.is_empty() ? 0 : line_ranges.size() - 1;
}

Vector<String> TextEdit::get_line_wrapped_text(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), Vector<String>());

	Vector<String> lines;
	if (!is_line_wrapped(in_line)) {
		lines.push_back(text.get_text_with_ime(in_line));
		return lines;
	}

	const String &line_text = text.get_text_with_ime(in_line);
	const Vector<Vector2i> line_ranges = text.get_line_wrap_ranges(in_line);
	lines.reserve(line_ranges.size());
	for (int i = 0; i < line_ranges.size(); i++) {
		lines.push_back(line_text.substr(line_ranges[i].x, line_ranges[i].y - line_ranges[i].x));
	}

	return lines;
}

/* Viewport */
// Scrolling.
void TextEdit::set_smooth_scroll_enabled(bool in_enabled) {
	v_scroll->set_smooth_scroll_enabled(in_enabled);
	smooth_scroll_enabled = in_enabled;
}

bool TextEdit::is_smooth_scroll_enabled() const {
	return smooth_scroll_enabled;
}

void TextEdit::set_scroll_past_end_of_file_enabled(bool in_enabled) {
	if (scroll_past_end_of_file_enabled == in_enabled) {
		return;
	}

	scroll_past_end_of_file_enabled = in_enabled;
	// The scroll range depends on this flag, so the clamp has to run now.
	_update_scrollbars();
	queue_redraw();
}

bool TextEdit::is_scroll_past_end_of_file_enabled() const {
	return scroll_past_end_of_file_enabled;
}

RID TextEdit::get_text_canvas_item() const {
	return text_ci;
}

VScrollBar *TextEdit::get_v_scroll_bar() const {
	return v_scroll;
}

HScrollBar *TextEdit::get_h_scroll_bar() const {
	return h_scroll;
}

void TextEdit::set_v_scroll(double in_scroll) {
	v_scroll->set_value(in_scroll);
}

double TextEdit::get_v_scroll() const {
	return v_scroll->get_value();
}

void TextEdit::set_h_scroll(int in_scroll) {
	h_scroll->set_value(in_scroll);
}

int TextEdit::get_h_scroll() const {
	return h_scroll->get_value();
}

void TextEdit::set_v_scroll_speed(float in_speed) {
	// Prevent setting a vertical scroll speed value under 1.
	RETURN_IF(in_speed < 1.0);
	v_scroll_speed = in_speed;
}

float TextEdit::get_v_scroll_speed() const {
	return v_scroll_speed;
}

void TextEdit::set_fit_content_height_enabled(bool in_enabled) {
	if (fit_content_height == in_enabled) {
		return;
	}
	fit_content_height = in_enabled;
	update_minimum_size();
}

bool TextEdit::is_fit_content_height_enabled() const {
	return fit_content_height;
}

void TextEdit::set_fit_content_width_enabled(bool in_enabled) {
	if (fit_content_width == in_enabled) {
		return;
	}
	fit_content_width = in_enabled;
	update_minimum_size();
}

bool TextEdit::is_fit_content_width_enabled() const {
	return fit_content_width;
}

double TextEdit::get_scroll_pos_for_line(int in_line, int in_wrap_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), 0);
	RETURN_VALUE_IF(in_wrap_index < 0, 0);
	RETURN_VALUE_IF(in_wrap_index > get_line_wrap_count(in_line), 0);

	if (get_line_wrapping_mode() == LineWrappingMode::LINE_WRAPPING_NONE && !_is_hiding_enabled()) {
		return in_line;
	}

	double new_line_scroll_pos = 0.0;
	if (in_line > 0) {
		new_line_scroll_pos = get_visible_line_count_in_range(0, MIN(in_line - 1, text.size() - 1));
	}
	new_line_scroll_pos += in_wrap_index;
	return new_line_scroll_pos;
}

// Visible lines.
void TextEdit::set_line_as_first_visible(int in_line, int in_wrap_index) {
	RETURN_IF_BAD_INDEX(in_line, text.size());
	RETURN_IF(in_wrap_index < 0);
	RETURN_IF(in_wrap_index > get_line_wrap_count(in_line));
	set_v_scroll(get_scroll_pos_for_line(in_line, in_wrap_index));

	_stop_scrolling();
}

int TextEdit::get_first_visible_line() const {
	return CLAMP(first_visible_line, 0, text.size() - 1);
}

void TextEdit::set_line_as_center_visible(int in_line, int in_wrap_index) {
	RETURN_IF_BAD_INDEX(in_line, text.size());
	RETURN_IF(in_wrap_index < 0);
	RETURN_IF(in_wrap_index > get_line_wrap_count(in_line));

	_stop_scrolling();

	int visible_rows = get_visible_line_count();
	Point2i next_line = get_next_visible_line_index_offset_from(in_line, in_wrap_index, (-visible_rows / 2) - 1);
	int first_line = in_line - next_line.x + 1;

	if (first_line < 0) {
		set_v_scroll(0);
		return;
	}
	set_v_scroll(get_scroll_pos_for_line(first_line, next_line.y));
}

void TextEdit::set_line_as_last_visible(int in_line, int in_wrap_index) {
	RETURN_IF_BAD_INDEX(in_line, text.size());
	RETURN_IF(in_wrap_index < 0);
	RETURN_IF(in_wrap_index > get_line_wrap_count(in_line));

	_stop_scrolling();

	Point2i next_line = get_next_visible_line_index_offset_from(in_line, in_wrap_index, -get_visible_line_count() - 1);
	int first_line = in_line - next_line.x + 1;

	// Adding _get_visible_lines_offset is not 100% correct as we end up showing almost in_line + 1, however, it provides a
	// better user experience. Therefore we need to special case < visible line count, else showing line 0 is impossible.
	if (get_visible_line_count_in_range(0, in_line) < get_visible_line_count() + 1) {
		set_v_scroll(0);
		return;
	}
	set_v_scroll(get_scroll_pos_for_line(first_line, next_line.y) + _get_visible_lines_offset());
}

int TextEdit::get_last_full_visible_line() const {
	int first_vis_line = get_first_visible_line();
	int last_vis_line = 0;
	last_vis_line = first_vis_line + get_next_visible_line_index_offset_from(first_vis_line, first_visible_line_wrap_ofs, get_visible_line_count()).x - 1;
	last_vis_line = CLAMP(last_vis_line, 0, text.size() - 1);
	return last_vis_line;
}

int TextEdit::get_last_full_visible_line_wrap_index() const {
	int first_vis_line = get_first_visible_line();
	return get_next_visible_line_index_offset_from(first_vis_line, first_visible_line_wrap_ofs, get_visible_line_count()).y;
}

int TextEdit::get_visible_line_count() const {
	return _get_control_height() / get_line_height();
}

int TextEdit::get_visible_line_count_in_range(int in_from_line, int in_to_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_from_line, text.size(), 0);
	RETURN_VALUE_IF_BAD_INDEX(in_to_line, text.size(), 0);

	// So we can handle inputs in whatever order.
	if (in_from_line > in_to_line) {
		SWAP(in_from_line, in_to_line);
	}

	// Returns the total number of (lines + wrapped - hidden).
	if (!_is_hiding_enabled() && get_line_wrapping_mode() == LineWrappingMode::LINE_WRAPPING_NONE) {
		return (in_to_line - in_from_line) + 1;
	}

	int total_rows = 0;
	for (int i = in_from_line; i <= in_to_line; i++) {
		if (!text.is_hidden(i)) {
			total_rows++;
			total_rows += get_line_wrap_count(i);
		}
	}
	return total_rows;
}

int TextEdit::get_total_visible_line_count() const {
	return text.get_total_visible_line_count();
}

// Auto adjust.
bool TextEdit::is_line_in_viewport(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), false);

	int line_wrap = get_line_wrap_index_at_column(in_line, 0);

	int first_vis_line = get_first_visible_line();
	int first_vis_wrap = first_visible_line_wrap_ofs;
	int last_vis_line = get_last_full_visible_line();
	int last_vis_wrap = get_last_full_visible_line_wrap_index();

	if (in_line < first_vis_line || (in_line == first_vis_line && in_line < first_vis_wrap)) {
		// Caret is above screen.
		return false;
	} else if (in_line > last_vis_line || (in_line == last_vis_line && line_wrap > last_vis_wrap)) {
		// Caret is below screen.
		return false;
	}
	return true;
}

void TextEdit::center_viewport_to_caret(int in_caret) {
	RETURN_IF_BAD_INDEX(in_caret, (int)carets.size());

	// Move viewport so the caret is in the center of the screen vertically.
	_stop_scrolling();

	set_line_as_center_visible(get_caret_line(in_caret), get_caret_wrap_index(in_caret));

	_adjust_viewport_to_caret_horizontally(in_caret);
}

/* Minimap */
void TextEdit::set_draw_minimap(bool in_enabled) {
	if (draw_minimap == in_enabled) {
		return;
	}

	draw_minimap = in_enabled;
	_update_wrap_at_column();
	queue_redraw();
}

bool TextEdit::is_drawing_minimap() const {
	return draw_minimap;
}

void TextEdit::set_minimap_width(int in_minimap_width) {
	if (minimap_width == in_minimap_width) {
		return;
	}

	minimap_width = in_minimap_width;
	_update_wrap_at_column();
	queue_redraw();
}

int TextEdit::get_minimap_width() const {
	return minimap_width;
}

int TextEdit::get_minimap_visible_lines() const {
	return _get_control_height() / (minimap_char_size.y + minimap_line_spacing);
}

/* Gutters. */
void TextEdit::add_gutter(int in_at) {
	if (in_at < 0 || in_at > (int)gutters.size()) {
		gutters.push_back(GutterInfo());
	} else {
		gutters.insert(in_at, GutterInfo());
	}

	text.add_gutter(in_at);

	_update_gutter_width();

	emit_signal(CACHED_NAME("gutter_added"));
	queue_redraw();
}

void TextEdit::remove_gutter(int in_gutter) {
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());

	gutters.remove_at(in_gutter);

	text.remove_gutter(in_gutter);

	_update_gutter_width();

	emit_signal(CACHED_NAME("gutter_removed"));
	queue_redraw();
}

int TextEdit::get_gutter_count() const {
	return (int)gutters.size();
}

void TextEdit::set_gutter_name(int in_gutter, const String &in_name_arg) {
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());
	gutters[in_gutter].name = in_name_arg;
}

String TextEdit::get_gutter_name(int in_gutter) const {
	RETURN_VALUE_IF_BAD_INDEX(in_gutter, (int)gutters.size(), "");
	return gutters[in_gutter].name;
}

void TextEdit::set_gutter_type(int in_gutter, GutterType in_type_arg) {
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());

	if (gutters[in_gutter].type == in_type_arg) {
		return;
	}

	gutters[in_gutter].type = in_type_arg;
	queue_redraw();
}

TextEdit::GutterType TextEdit::get_gutter_type(int in_gutter) const {
	RETURN_VALUE_IF_BAD_INDEX(in_gutter, (int)gutters.size(), GUTTER_TYPE_STRING);
	return gutters[in_gutter].type;
}

void TextEdit::set_gutter_width(int in_gutter, int in_width_arg) {
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());
	if (gutters[in_gutter].width == in_width_arg) {
		return;
	}
	gutters[in_gutter].width = in_width_arg;
	_update_gutter_width();
}

int TextEdit::get_gutter_width(int in_gutter) const {
	RETURN_VALUE_IF_BAD_INDEX(in_gutter, (int)gutters.size(), -1);
	return gutters[in_gutter].width;
}

int TextEdit::get_total_gutter_width() const {
	return gutters_width + gutter_padding;
}

void TextEdit::set_gutter_draw(int in_gutter, bool in_draw) {
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());
	if (gutters[in_gutter].draw == in_draw) {
		return;
	}
	gutters[in_gutter].draw = in_draw;
	_update_gutter_width();
}

bool TextEdit::is_gutter_drawn(int in_gutter) const {
	RETURN_VALUE_IF_BAD_INDEX(in_gutter, (int)gutters.size(), false);
	return gutters[in_gutter].draw;
}

void TextEdit::set_gutter_clickable(int in_gutter, bool in_clickable) {
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());

	if (gutters[in_gutter].clickable == in_clickable) {
		return;
	}

	gutters[in_gutter].clickable = in_clickable;
	queue_redraw();
}

bool TextEdit::is_gutter_clickable(int in_gutter) const {
	RETURN_VALUE_IF_BAD_INDEX(in_gutter, (int)gutters.size(), false);
	return gutters[in_gutter].clickable;
}

void TextEdit::set_gutter_overwritable(int in_gutter, bool in_overwritable) {
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());
	gutters[in_gutter].overwritable = in_overwritable;
}

bool TextEdit::is_gutter_overwritable(int in_gutter) const {
	RETURN_VALUE_IF_BAD_INDEX(in_gutter, (int)gutters.size(), false);
	return gutters[in_gutter].overwritable;
}

void TextEdit::merge_gutters(int in_from_line, int in_to_line) {
	RETURN_IF_BAD_INDEX(in_from_line, text.size());
	RETURN_IF_BAD_INDEX(in_to_line, text.size());
	if (in_from_line == in_to_line) {
		return;
	}

	for (int i = 0; i < (int)gutters.size(); i++) {
		if (!gutters[i].overwritable) {
			continue;
		}

		if (text.get_line_gutter_text(in_from_line, i) != "") {
			text.set_line_gutter_text(in_to_line, i, text.get_line_gutter_text(in_from_line, i));
			text.set_line_gutter_item_color(in_to_line, i, text.get_line_gutter_item_color(in_from_line, i));
		}

		if (text.get_line_gutter_icon(in_from_line, i).is_valid()) {
			text.set_line_gutter_icon(in_to_line, i, text.get_line_gutter_icon(in_from_line, i));
			text.set_line_gutter_item_color(in_to_line, i, text.get_line_gutter_item_color(in_from_line, i));
		}

		if (text.get_line_gutter_metadata(in_from_line, i) != "") {
			text.set_line_gutter_metadata(in_to_line, i, text.get_line_gutter_metadata(in_from_line, i));
		}

		if (text.is_line_gutter_clickable(in_from_line, i)) {
			text.set_line_gutter_clickable(in_to_line, i, true);
		}
	}
	queue_redraw();
}

void TextEdit::set_gutter_custom_draw(int in_gutter, const Callable &in_draw_callback) {
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());

	if (gutters[in_gutter].custom_draw_callback == in_draw_callback) {
		return;
	}

	gutters[in_gutter].custom_draw_callback = in_draw_callback;
	queue_redraw();
}

// Line gutters.
void TextEdit::set_line_gutter_metadata(int in_line, int in_gutter, const Variant &in_metadata) {
	RETURN_IF_BAD_INDEX(in_line, text.size());
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());
	text.set_line_gutter_metadata(in_line, in_gutter, in_metadata);
}

Variant TextEdit::get_line_gutter_metadata(int in_line, int in_gutter) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), "");
	RETURN_VALUE_IF_BAD_INDEX(in_gutter, (int)gutters.size(), "");
	return text.get_line_gutter_metadata(in_line, in_gutter);
}

void TextEdit::set_line_gutter_text(int in_line, int in_gutter, const String &in_text) {
	RETURN_IF_BAD_INDEX(in_line, text.size());
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());

	if (text.get_line_gutter_text(in_line, in_gutter) == in_text) {
		return;
	}

	text.set_line_gutter_text(in_line, in_gutter, in_text);
	queue_redraw();
}

String TextEdit::get_line_gutter_text(int in_line, int in_gutter) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), "");
	RETURN_VALUE_IF_BAD_INDEX(in_gutter, (int)gutters.size(), "");
	return text.get_line_gutter_text(in_line, in_gutter);
}

void TextEdit::set_line_gutter_icon(int in_line, int in_gutter, const Ref<Texture2D> &in_icon) {
	RETURN_IF_BAD_INDEX(in_line, text.size());
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());

	if (text.get_line_gutter_icon(in_line, in_gutter) == in_icon) {
		return;
	}

	text.set_line_gutter_icon(in_line, in_gutter, in_icon);
	queue_redraw();
}

Ref<Texture2D> TextEdit::get_line_gutter_icon(int in_line, int in_gutter) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), Ref<Texture2D>());
	RETURN_VALUE_IF_BAD_INDEX(in_gutter, (int)gutters.size(), Ref<Texture2D>());
	return text.get_line_gutter_icon(in_line, in_gutter);
}

void TextEdit::set_line_gutter_item_color(int in_line, int in_gutter, const Color &in_color) {
	RETURN_IF_BAD_INDEX(in_line, text.size());
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());

	if (text.get_line_gutter_item_color(in_line, in_gutter) == in_color) {
		return;
	}

	text.set_line_gutter_item_color(in_line, in_gutter, in_color);
	queue_redraw();
}

Color TextEdit::get_line_gutter_item_color(int in_line, int in_gutter) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), Color());
	RETURN_VALUE_IF_BAD_INDEX(in_gutter, (int)gutters.size(), Color());
	return text.get_line_gutter_item_color(in_line, in_gutter);
}

void TextEdit::set_line_gutter_clickable(int in_line, int in_gutter, bool in_clickable) {
	RETURN_IF_BAD_INDEX(in_line, text.size());
	RETURN_IF_BAD_INDEX(in_gutter, (int)gutters.size());
	text.set_line_gutter_clickable(in_line, in_gutter, in_clickable);
}

bool TextEdit::is_line_gutter_clickable(int in_line, int in_gutter) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), false);
	RETURN_VALUE_IF_BAD_INDEX(in_gutter, (int)gutters.size(), false);
	return text.is_line_gutter_clickable(in_line, in_gutter);
}

// Line style
void TextEdit::set_line_background_color(int in_line, const Color &in_color) {
	RETURN_IF_BAD_INDEX(in_line, text.size());

	if (text.get_line_background_color(in_line) == in_color) {
		return;
	}

	text.set_line_background_color(in_line, in_color);
	queue_redraw();
}

Color TextEdit::get_line_background_color(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), Color());
	return text.get_line_background_color(in_line);
}

/* Syntax Highlighting. */
void TextEdit::set_syntax_highlighter(Ref<SyntaxHighlighter> in_syntax_highlighter) {
	if (syntax_highlighter == in_syntax_highlighter && syntax_highlighter.is_valid() == in_syntax_highlighter.is_valid()) {
		return;
	}

	if (syntax_highlighter.is_valid()) {
		syntax_highlighter->disconnect_changed(member_callable(this, &TextEdit::_syntax_highlighter_changed));
	}

	syntax_highlighter = in_syntax_highlighter;
	if (syntax_highlighter.is_valid()) {
		syntax_highlighter->set_text_edit(this);
		syntax_highlighter->connect_changed(member_callable(this, &TextEdit::_syntax_highlighter_changed));
	}
	_syntax_highlighter_changed();
}

Ref<SyntaxHighlighter> TextEdit::get_syntax_highlighter() const {
	return syntax_highlighter;
}

/* Visual. */
void TextEdit::set_highlight_current_line(bool in_enabled) {
	if (highlight_current_line == in_enabled) {
		return;
	}

	highlight_current_line = in_enabled;
	queue_redraw();
}

bool TextEdit::is_highlight_current_line_enabled() const {
	return highlight_current_line;
}

void TextEdit::set_highlight_all_occurrences(bool in_enabled) {
	if (highlight_all_occurrences == in_enabled) {
		return;
	}

	highlight_all_occurrences = in_enabled;
	queue_redraw();
}

bool TextEdit::is_highlight_all_occurrences_enabled() const {
	return highlight_all_occurrences;
}

void TextEdit::set_use_default_word_separators(bool in_enabled) {
	text.set_use_default_word_separators(in_enabled);
}

bool TextEdit::is_default_word_separators_enabled() const {
	return text.is_default_word_separators_enabled();
}

// Set word separators. Combine default separators with custom separators if those options are enabled.
void TextEdit::set_custom_word_separators(const String &in_separators) {
	text.set_custom_word_separators(in_separators);
}

void TextEdit::Text::set_custom_word_separators(const String &in_separators) {
	if (custom_word_separators == in_separators) {
		return;
	}
	custom_word_separators = in_separators;
	invalidate_all_lines();
}

bool TextEdit::is_custom_word_separators_enabled() const {
	return text.is_custom_word_separators_enabled();
}

String TextEdit::get_custom_word_separators() const {
	return text.get_custom_word_separators();
}

// Enable or disable custom word separators.
void TextEdit::set_use_custom_word_separators(bool in_enabled) {
	text.set_use_custom_word_separators(in_enabled);
}

String TextEdit::get_default_word_separators() const {
	return text.get_default_word_separators();
}

void TextEdit::set_draw_control_chars(bool in_enabled) {
	if (draw_control_chars != in_enabled) {
		draw_control_chars = in_enabled;
		if (menu) {
			menu->set_item_checked(menu->get_item_index(MENU_DISPLAY_UCC), draw_control_chars);
		}
		text.set_draw_control_chars(draw_control_chars);
		text.invalidate_font();
		_update_placeholder();
		queue_accessibility_update();
		queue_redraw();
	}
}

bool TextEdit::get_draw_control_chars() const {
	return draw_control_chars;
}

void TextEdit::set_draw_tabs(bool in_enabled) {
	if (draw_tabs == in_enabled) {
		return;
	}

	draw_tabs = in_enabled;
	queue_redraw();
}

bool TextEdit::is_drawing_tabs() const {
	return draw_tabs;
}

void TextEdit::set_draw_spaces(bool in_enabled) {
	if (draw_spaces == in_enabled) {
		return;
	}

	draw_spaces = in_enabled;
	queue_redraw();
}

bool TextEdit::is_drawing_spaces() const {
	return draw_spaces;
}

Color TextEdit::get_font_color() const {
	return theme_cache.font_color;
}

void TextEdit::register_members() {
	// Private API.
	ClassRegistry::bind_method(D_METHOD("_set_text", "text", "emit_signal"), &TextEdit::_set_text, DEFVAL(false));

	// Public API.

	/* Text */
	// Text properties
	ClassRegistry::bind_method(D_METHOD("has_ime_text"), &TextEdit::has_ime_text);
	ClassRegistry::bind_method(D_METHOD("cancel_ime"), &TextEdit::cancel_ime);
	ClassRegistry::bind_method(D_METHOD("apply_ime"), &TextEdit::apply_ime);

	ClassRegistry::bind_method(D_METHOD("set_editable", "enabled"), &TextEdit::set_editable);
	ClassRegistry::bind_method(D_METHOD("is_editable"), &TextEdit::is_editable);

	ClassRegistry::bind_method(D_METHOD("set_text_direction", "direction"), &TextEdit::set_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_text_direction"), &TextEdit::get_text_direction);

	ClassRegistry::bind_method(D_METHOD("set_language", "language"), &TextEdit::set_language);
	ClassRegistry::bind_method(D_METHOD("get_language"), &TextEdit::get_language);

	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override", "parser"), &TextEdit::set_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override"), &TextEdit::get_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override_options", "args"), &TextEdit::set_structured_text_bidi_override_options);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override_options"), &TextEdit::get_structured_text_bidi_override_options);

	ClassRegistry::bind_method(D_METHOD("set_tab_size", "size"), &TextEdit::set_tab_size);
	ClassRegistry::bind_method(D_METHOD("get_tab_size"), &TextEdit::get_tab_size);

	ClassRegistry::bind_method(D_METHOD("set_indent_wrapped_lines", "enabled"), &TextEdit::set_indent_wrapped_lines);
	ClassRegistry::bind_method(D_METHOD("is_indent_wrapped_lines"), &TextEdit::is_indent_wrapped_lines);

	ClassRegistry::bind_method(D_METHOD("set_tab_input_mode", "enabled"), &TextEdit::set_tab_input_mode);
	ClassRegistry::bind_method(D_METHOD("get_tab_input_mode"), &TextEdit::get_tab_input_mode);

	// User controls
	ClassRegistry::bind_method(D_METHOD("set_overtype_mode_enabled", "enabled"), &TextEdit::set_overtype_mode_enabled);
	ClassRegistry::bind_method(D_METHOD("is_overtype_mode_enabled"), &TextEdit::is_overtype_mode_enabled);

	ClassRegistry::bind_method(D_METHOD("set_context_menu_enabled", "enabled"), &TextEdit::set_context_menu_enabled);
	ClassRegistry::bind_method(D_METHOD("is_context_menu_enabled"), &TextEdit::is_context_menu_enabled);

	ClassRegistry::bind_method(D_METHOD("set_emoji_menu_enabled", "enable"), &TextEdit::set_emoji_menu_enabled);
	ClassRegistry::bind_method(D_METHOD("is_emoji_menu_enabled"), &TextEdit::is_emoji_menu_enabled);

	ClassRegistry::bind_method(D_METHOD("set_backspace_deletes_composite_character_enabled", "enable"), &TextEdit::set_backspace_deletes_composite_character_enabled);
	ClassRegistry::bind_method(D_METHOD("is_backspace_deletes_composite_character_enabled"), &TextEdit::is_backspace_deletes_composite_character_enabled);

	ClassRegistry::bind_method(D_METHOD("set_shortcut_keys_enabled", "enabled"), &TextEdit::set_shortcut_keys_enabled);
	ClassRegistry::bind_method(D_METHOD("is_shortcut_keys_enabled"), &TextEdit::is_shortcut_keys_enabled);

	ClassRegistry::bind_method(D_METHOD("set_virtual_keyboard_enabled", "enabled"), &TextEdit::set_virtual_keyboard_enabled);
	ClassRegistry::bind_method(D_METHOD("is_virtual_keyboard_enabled"), &TextEdit::is_virtual_keyboard_enabled);

	ClassRegistry::bind_method(D_METHOD("set_virtual_keyboard_show_on_focus", "show_on_focus"), &TextEdit::set_virtual_keyboard_show_on_focus);
	ClassRegistry::bind_method(D_METHOD("get_virtual_keyboard_show_on_focus"), &TextEdit::get_virtual_keyboard_show_on_focus);

	ClassRegistry::bind_method(D_METHOD("set_middle_mouse_paste_enabled", "enabled"), &TextEdit::set_middle_mouse_paste_enabled);
	ClassRegistry::bind_method(D_METHOD("is_middle_mouse_paste_enabled"), &TextEdit::is_middle_mouse_paste_enabled);

	ClassRegistry::bind_method(D_METHOD("set_empty_selection_clipboard_enabled", "enabled"), &TextEdit::set_empty_selection_clipboard_enabled);
	ClassRegistry::bind_method(D_METHOD("is_empty_selection_clipboard_enabled"), &TextEdit::is_empty_selection_clipboard_enabled);

	// Text manipulation
	ClassRegistry::bind_method(D_METHOD("clear"), &TextEdit::clear);

	ClassRegistry::bind_method(D_METHOD("set_text", "text"), &TextEdit::set_text);
	ClassRegistry::bind_method(D_METHOD("get_text"), &TextEdit::get_text);

	ClassRegistry::bind_method(D_METHOD("get_line_count"), &TextEdit::get_line_count);

	ClassRegistry::bind_method(D_METHOD("set_placeholder", "text"), &TextEdit::set_placeholder);
	ClassRegistry::bind_method(D_METHOD("get_placeholder"), &TextEdit::get_placeholder);

	ClassRegistry::bind_method(D_METHOD("set_line", "line", "new_text"), &TextEdit::set_line);
	ClassRegistry::bind_method(D_METHOD("get_line", "line"), &TextEdit::get_line);
	ClassRegistry::bind_method(D_METHOD("get_line_with_ime", "line"), &TextEdit::get_line_with_ime);

	ClassRegistry::bind_method(D_METHOD("get_line_width", "line", "wrap_index"), &TextEdit::get_line_width, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("get_line_height"), &TextEdit::get_line_height);

	ClassRegistry::bind_method(D_METHOD("get_indent_level", "line"), &TextEdit::get_indent_level);
	ClassRegistry::bind_method(D_METHOD("get_first_non_whitespace_column", "line"), &TextEdit::get_first_non_whitespace_column);

	ClassRegistry::bind_method(D_METHOD("swap_lines", "from_line", "to_line"), &TextEdit::swap_lines);

	ClassRegistry::bind_method(D_METHOD("insert_line_at", "line", "text"), &TextEdit::insert_line_at);
	ClassRegistry::bind_method(D_METHOD("remove_line_at", "line", "move_carets_down"), &TextEdit::remove_line_at, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("insert_text_at_caret", "text", "caret_index"), &TextEdit::insert_text_at_caret, DEFVAL(-1));

	ClassRegistry::bind_method(D_METHOD("insert_text", "text", "line", "column", "before_selection_begin", "before_selection_end"), &TextEdit::insert_text, DEFVAL(true), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("remove_text", "from_line", "from_column", "to_line", "to_column"), &TextEdit::remove_text);

	ClassRegistry::bind_method(D_METHOD("get_last_unhidden_line"), &TextEdit::get_last_unhidden_line);
	ClassRegistry::bind_method(D_METHOD("get_next_visible_line_offset_from", "line", "visible_amount"), &TextEdit::get_next_visible_line_offset_from);
	ClassRegistry::bind_method(D_METHOD("get_next_visible_line_index_offset_from", "line", "wrap_index", "visible_amount"), &TextEdit::get_next_visible_line_index_offset_from);

	// Overridable actions
	ClassRegistry::bind_method(D_METHOD("backspace", "caret_index"), &TextEdit::backspace, DEFVAL(-1));

	ClassRegistry::bind_method(D_METHOD("cut", "caret_index"), &TextEdit::cut, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("copy", "caret_index"), &TextEdit::copy, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("paste", "caret_index"), &TextEdit::paste, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("paste_primary_clipboard", "caret_index"), &TextEdit::paste_primary_clipboard, DEFVAL(-1));

	ORBLIT_VIRTUAL_BIND(_handle_unicode_input, "unicode_char", "caret_index")
	ORBLIT_VIRTUAL_BIND(_backspace, "caret_index")
	ORBLIT_VIRTUAL_BIND(_cut, "caret_index")
	ORBLIT_VIRTUAL_BIND(_copy, "caret_index")
	ORBLIT_VIRTUAL_BIND(_paste, "caret_index")
	ORBLIT_VIRTUAL_BIND(_paste_primary_clipboard, "caret_index")

	// Context Menu
	BIND_ENUM_VALUE(MENU_CUT);
	BIND_ENUM_VALUE(MENU_COPY);
	BIND_ENUM_VALUE(MENU_PASTE);
	BIND_ENUM_VALUE(MENU_CLEAR);
	BIND_ENUM_VALUE(MENU_SELECT_ALL);
	BIND_ENUM_VALUE(MENU_UNDO);
	BIND_ENUM_VALUE(MENU_REDO);
	BIND_ENUM_VALUE(MENU_SUBMENU_TEXT_DIR);
	BIND_ENUM_VALUE(MENU_DIR_INHERITED);
	BIND_ENUM_VALUE(MENU_DIR_AUTO);
	BIND_ENUM_VALUE(MENU_DIR_LTR);
	BIND_ENUM_VALUE(MENU_DIR_RTL);
	BIND_ENUM_VALUE(MENU_DISPLAY_UCC);
	BIND_ENUM_VALUE(MENU_SUBMENU_INSERT_UCC);
	BIND_ENUM_VALUE(MENU_INSERT_LRM);
	BIND_ENUM_VALUE(MENU_INSERT_RLM);
	BIND_ENUM_VALUE(MENU_INSERT_LRE);
	BIND_ENUM_VALUE(MENU_INSERT_RLE);
	BIND_ENUM_VALUE(MENU_INSERT_LRO);
	BIND_ENUM_VALUE(MENU_INSERT_RLO);
	BIND_ENUM_VALUE(MENU_INSERT_PDF);
	BIND_ENUM_VALUE(MENU_INSERT_ALM);
	BIND_ENUM_VALUE(MENU_INSERT_LRI);
	BIND_ENUM_VALUE(MENU_INSERT_RLI);
	BIND_ENUM_VALUE(MENU_INSERT_FSI);
	BIND_ENUM_VALUE(MENU_INSERT_PDI);
	BIND_ENUM_VALUE(MENU_INSERT_ZWJ);
	BIND_ENUM_VALUE(MENU_INSERT_ZWNJ);
	BIND_ENUM_VALUE(MENU_INSERT_WJ);
	BIND_ENUM_VALUE(MENU_INSERT_SHY);
	BIND_ENUM_VALUE(MENU_EMOJI_AND_SYMBOL);
	BIND_ENUM_VALUE(MENU_MAX);

	/* Versioning */
	BIND_ENUM_VALUE(ACTION_NONE);
	BIND_ENUM_VALUE(ACTION_TYPING);
	BIND_ENUM_VALUE(ACTION_BACKSPACE);
	BIND_ENUM_VALUE(ACTION_DELETE);

	ClassRegistry::bind_method(D_METHOD("start_action", "action"), &TextEdit::start_action);
	ClassRegistry::bind_method(D_METHOD("end_action"), &TextEdit::end_complex_operation);

	ClassRegistry::bind_method(D_METHOD("begin_complex_operation"), &TextEdit::begin_complex_operation);
	ClassRegistry::bind_method(D_METHOD("end_complex_operation"), &TextEdit::end_complex_operation);

	ClassRegistry::bind_method(D_METHOD("has_undo"), &TextEdit::has_undo);
	ClassRegistry::bind_method(D_METHOD("has_redo"), &TextEdit::has_redo);
	ClassRegistry::bind_method(D_METHOD("undo"), &TextEdit::undo);
	ClassRegistry::bind_method(D_METHOD("redo"), &TextEdit::redo);
	ClassRegistry::bind_method(D_METHOD("clear_undo_history"), &TextEdit::clear_undo_history);

	ClassRegistry::bind_method(D_METHOD("tag_saved_version"), &TextEdit::tag_saved_version);

	ClassRegistry::bind_method(D_METHOD("get_version"), &TextEdit::get_version);
	ClassRegistry::bind_method(D_METHOD("get_saved_version"), &TextEdit::get_saved_version);

	/* Search */
	BIND_ENUM_VALUE(SEARCH_MATCH_CASE);
	BIND_ENUM_VALUE(SEARCH_WHOLE_WORDS);
	BIND_ENUM_VALUE(SEARCH_BACKWARDS);

	ClassRegistry::bind_method(D_METHOD("set_search_text", "search_text"), &TextEdit::set_search_text);
	ClassRegistry::bind_method(D_METHOD("set_search_flags", "flags"), &TextEdit::set_search_flags);

	ClassRegistry::bind_method(D_METHOD("search", "text", "flags", "from_line", "from_column"), &TextEdit::search);

	/* Tooltip */
	ClassRegistry::bind_method(D_METHOD("set_tooltip_request_func", "callback"), &TextEdit::set_tooltip_request_func);

	/* Mouse */
	ClassRegistry::bind_method(D_METHOD("get_local_mouse_pos"), &TextEdit::get_local_mouse_pos);

	ClassRegistry::bind_method(D_METHOD("get_word_at_pos", "position"), &TextEdit::get_word_at_pos);

	ClassRegistry::bind_method(D_METHOD("get_line_column_at_pos", "position", "clamp_line", "clamp_column"), &TextEdit::get_line_column_at_pos, DEFVAL(true), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("get_pos_at_line_column", "line", "column"), &TextEdit::get_pos_at_line_column);
	ClassRegistry::bind_method(D_METHOD("get_rect_at_line_column", "line", "column"), &TextEdit::get_rect_at_line_column);

	ClassRegistry::bind_method(D_METHOD("get_minimap_line_at_pos", "position"), &TextEdit::get_minimap_line_at_pos);

	ClassRegistry::bind_method(D_METHOD("is_dragging_cursor"), &TextEdit::is_dragging_cursor);
	ClassRegistry::bind_method(D_METHOD("is_mouse_over_selection", "edges", "caret_index"), &TextEdit::is_mouse_over_selection, DEFVAL(-1));

	/* Caret. */
	BIND_ENUM_VALUE(CARET_TYPE_LINE);
	BIND_ENUM_VALUE(CARET_TYPE_BLOCK);

	ClassRegistry::bind_method(D_METHOD("set_caret_type", "type"), &TextEdit::set_caret_type);
	ClassRegistry::bind_method(D_METHOD("get_caret_type"), &TextEdit::get_caret_type);

	ClassRegistry::bind_method(D_METHOD("set_caret_blink_enabled", "enable"), &TextEdit::set_caret_blink_enabled);
	ClassRegistry::bind_method(D_METHOD("is_caret_blink_enabled"), &TextEdit::is_caret_blink_enabled);

	ClassRegistry::bind_method(D_METHOD("set_caret_blink_interval", "interval"), &TextEdit::set_caret_blink_interval);
	ClassRegistry::bind_method(D_METHOD("get_caret_blink_interval"), &TextEdit::get_caret_blink_interval);

	ClassRegistry::bind_method(D_METHOD("set_draw_caret_when_editable_disabled", "enable"), &TextEdit::set_draw_caret_when_editable_disabled);
	ClassRegistry::bind_method(D_METHOD("is_drawing_caret_when_editable_disabled"), &TextEdit::is_drawing_caret_when_editable_disabled);

	ClassRegistry::bind_method(D_METHOD("set_move_caret_on_right_click_enabled", "enable"), &TextEdit::set_move_caret_on_right_click_enabled);
	ClassRegistry::bind_method(D_METHOD("is_move_caret_on_right_click_enabled"), &TextEdit::is_move_caret_on_right_click_enabled);

	ClassRegistry::bind_method(D_METHOD("set_caret_mid_grapheme_enabled", "enabled"), &TextEdit::set_caret_mid_grapheme_enabled);
	ClassRegistry::bind_method(D_METHOD("is_caret_mid_grapheme_enabled"), &TextEdit::is_caret_mid_grapheme_enabled);

	ClassRegistry::bind_method(D_METHOD("set_multiple_carets_enabled", "enabled"), &TextEdit::set_multiple_carets_enabled);
	ClassRegistry::bind_method(D_METHOD("is_multiple_carets_enabled"), &TextEdit::is_multiple_carets_enabled);

	ClassRegistry::bind_method(D_METHOD("add_caret", "line", "column"), &TextEdit::add_caret);
	ClassRegistry::bind_method(D_METHOD("remove_caret", "caret"), &TextEdit::remove_caret);
	ClassRegistry::bind_method(D_METHOD("remove_secondary_carets"), &TextEdit::remove_secondary_carets);
	ClassRegistry::bind_method(D_METHOD("get_caret_count"), &TextEdit::get_caret_count);
	ClassRegistry::bind_method(D_METHOD("add_caret_at_carets", "below"), &TextEdit::add_caret_at_carets);

	ClassRegistry::bind_method(D_METHOD("get_sorted_carets", "include_ignored_carets"), &TextEdit::get_sorted_carets, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("collapse_carets", "from_line", "from_column", "to_line", "to_column", "inclusive"), &TextEdit::collapse_carets, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("merge_overlapping_carets"), &TextEdit::merge_overlapping_carets);
	ClassRegistry::bind_method(D_METHOD("begin_multicaret_edit"), &TextEdit::begin_multicaret_edit);
	ClassRegistry::bind_method(D_METHOD("end_multicaret_edit"), &TextEdit::end_multicaret_edit);
	ClassRegistry::bind_method(D_METHOD("is_in_mulitcaret_edit"), &TextEdit::is_in_mulitcaret_edit);
	ClassRegistry::bind_method(D_METHOD("multicaret_edit_ignore_caret", "caret_index"), &TextEdit::multicaret_edit_ignore_caret);

	ClassRegistry::bind_method(D_METHOD("is_caret_visible", "caret_index"), &TextEdit::is_caret_visible, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_caret_draw_pos", "caret_index"), &TextEdit::get_caret_draw_pos, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("set_caret_line", "line", "adjust_viewport", "can_be_hidden", "wrap_index", "caret_index"), &TextEdit::set_caret_line, DEFVAL(true), DEFVAL(true), DEFVAL(0), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_caret_line", "caret_index"), &TextEdit::get_caret_line, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("set_caret_column", "column", "adjust_viewport", "caret_index"), &TextEdit::set_caret_column, DEFVAL(true), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_caret_column", "caret_index"), &TextEdit::get_caret_column, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_next_composite_character_column", "line", "column"), &TextEdit::get_next_composite_character_column);
	ClassRegistry::bind_method(D_METHOD("get_previous_composite_character_column", "line", "column"), &TextEdit::get_previous_composite_character_column);

	ClassRegistry::bind_method(D_METHOD("get_caret_wrap_index", "caret_index"), &TextEdit::get_caret_wrap_index, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("get_word_under_caret", "caret_index"), &TextEdit::get_word_under_caret, DEFVAL(-1));

	ClassRegistry::bind_method(D_METHOD("set_use_default_word_separators", "enabled"), &TextEdit::set_use_default_word_separators);
	ClassRegistry::bind_method(D_METHOD("is_default_word_separators_enabled"), &TextEdit::is_default_word_separators_enabled);

	ClassRegistry::bind_method(D_METHOD("set_use_custom_word_separators", "enabled"), &TextEdit::set_use_custom_word_separators);
	ClassRegistry::bind_method(D_METHOD("is_custom_word_separators_enabled"), &TextEdit::is_custom_word_separators_enabled);
	ClassRegistry::bind_method(D_METHOD("set_custom_word_separators", "custom_word_separators"), &TextEdit::set_custom_word_separators);
	ClassRegistry::bind_method(D_METHOD("get_custom_word_separators"), &TextEdit::get_custom_word_separators);

	/* Selection. */
	BIND_ENUM_VALUE(SELECTION_MODE_NONE);
	BIND_ENUM_VALUE(SELECTION_MODE_SHIFT);
	BIND_ENUM_VALUE(SELECTION_MODE_POINTER);
	BIND_ENUM_VALUE(SELECTION_MODE_WORD);
	BIND_ENUM_VALUE(SELECTION_MODE_LINE);

	ClassRegistry::bind_method(D_METHOD("set_selecting_enabled", "enable"), &TextEdit::set_selecting_enabled);
	ClassRegistry::bind_method(D_METHOD("is_selecting_enabled"), &TextEdit::is_selecting_enabled);

	ClassRegistry::bind_method(D_METHOD("set_deselect_on_focus_loss_enabled", "enable"), &TextEdit::set_deselect_on_focus_loss_enabled);
	ClassRegistry::bind_method(D_METHOD("is_deselect_on_focus_loss_enabled"), &TextEdit::is_deselect_on_focus_loss_enabled);

	ClassRegistry::bind_method(D_METHOD("set_drag_and_drop_selection_enabled", "enable"), &TextEdit::set_drag_and_drop_selection_enabled);
	ClassRegistry::bind_method(D_METHOD("is_drag_and_drop_selection_enabled"), &TextEdit::is_drag_and_drop_selection_enabled);

	ClassRegistry::bind_method(D_METHOD("set_selection_mode", "mode"), &TextEdit::set_selection_mode);
	ClassRegistry::bind_method(D_METHOD("get_selection_mode"), &TextEdit::get_selection_mode);

	ClassRegistry::bind_method(D_METHOD("select_all"), &TextEdit::select_all);
	ClassRegistry::bind_method(D_METHOD("select_word_under_caret", "caret_index"), &TextEdit::select_word_under_caret, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("add_selection_for_next_occurrence"), &TextEdit::add_selection_for_next_occurrence);
	ClassRegistry::bind_method(D_METHOD("skip_selection_for_next_occurrence"), &TextEdit::skip_selection_for_next_occurrence);
	ClassRegistry::bind_method(D_METHOD("select", "origin_line", "origin_column", "caret_line", "caret_column", "caret_index"), &TextEdit::select, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("has_selection", "caret_index"), &TextEdit::has_selection, DEFVAL(-1));

	ClassRegistry::bind_method(D_METHOD("get_selected_text", "caret_index"), &TextEdit::get_selected_text, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("get_selection_at_line_column", "line", "column", "include_edges", "only_selections"), &TextEdit::get_selection_at_line_column, DEFVAL(true), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("get_line_ranges_from_carets", "only_selections", "merge_adjacent"), &TextEdit::get_line_ranges_from_carets_typed_array, DEFVAL(false), DEFVAL(true));

	ClassRegistry::bind_method(D_METHOD("get_selection_origin_line", "caret_index"), &TextEdit::get_selection_origin_line, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_selection_origin_column", "caret_index"), &TextEdit::get_selection_origin_column, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("set_selection_origin_line", "line", "can_be_hidden", "wrap_index", "caret_index"), &TextEdit::set_selection_origin_line, DEFVAL(true), DEFVAL(-1), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("set_selection_origin_column", "column", "caret_index"), &TextEdit::set_selection_origin_column, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("get_selection_from_line", "caret_index"), &TextEdit::get_selection_from_line, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_selection_from_column", "caret_index"), &TextEdit::get_selection_from_column, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_selection_to_line", "caret_index"), &TextEdit::get_selection_to_line, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_selection_to_column", "caret_index"), &TextEdit::get_selection_to_column, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("is_caret_after_selection_origin", "caret_index"), &TextEdit::is_caret_after_selection_origin, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("deselect", "caret_index"), &TextEdit::deselect, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("delete_selection", "caret_index"), &TextEdit::delete_selection, DEFVAL(-1));

	ClassRegistry::bind_method(D_METHOD("set_selection_handle_enabled", "enable"), &TextEdit::set_selection_handle_enabled);
	ClassRegistry::bind_method(D_METHOD("is_selection_handle_enabled"), &TextEdit::is_selection_handle_enabled);

	/* Line wrapping. */
	BIND_ENUM_VALUE(LINE_WRAPPING_NONE);
	BIND_ENUM_VALUE(LINE_WRAPPING_BOUNDARY);

	ClassRegistry::bind_method(D_METHOD("set_line_wrapping_mode", "mode"), &TextEdit::set_line_wrapping_mode);
	ClassRegistry::bind_method(D_METHOD("get_line_wrapping_mode"), &TextEdit::get_line_wrapping_mode);

	ClassRegistry::bind_method(D_METHOD("set_autowrap_mode", "autowrap_mode"), &TextEdit::set_autowrap_mode);
	ClassRegistry::bind_method(D_METHOD("get_autowrap_mode"), &TextEdit::get_autowrap_mode);

	ClassRegistry::bind_method(D_METHOD("is_line_wrapped", "line"), &TextEdit::is_line_wrapped);
	ClassRegistry::bind_method(D_METHOD("get_line_wrap_count", "line"), &TextEdit::get_line_wrap_count);
	ClassRegistry::bind_method(D_METHOD("get_line_wrap_index_at_column", "line", "column"), &TextEdit::get_line_wrap_index_at_column);

	ClassRegistry::bind_method(D_METHOD("get_line_wrapped_text", "line"), &TextEdit::get_line_wrapped_text);

	/* Viewport. */
	// Scrolling.
	ClassRegistry::bind_method(D_METHOD("set_smooth_scroll_enabled", "enable"), &TextEdit::set_smooth_scroll_enabled);
	ClassRegistry::bind_method(D_METHOD("is_smooth_scroll_enabled"), &TextEdit::is_smooth_scroll_enabled);

	ClassRegistry::bind_method(D_METHOD("get_v_scroll_bar"), &TextEdit::get_v_scroll_bar);
	ClassRegistry::bind_method(D_METHOD("get_h_scroll_bar"), &TextEdit::get_h_scroll_bar);

	ClassRegistry::bind_method(D_METHOD("set_v_scroll", "value"), &TextEdit::set_v_scroll);
	ClassRegistry::bind_method(D_METHOD("get_v_scroll"), &TextEdit::get_v_scroll);

	ClassRegistry::bind_method(D_METHOD("set_h_scroll", "value"), &TextEdit::set_h_scroll);
	ClassRegistry::bind_method(D_METHOD("get_h_scroll"), &TextEdit::get_h_scroll);

	ClassRegistry::bind_method(D_METHOD("set_scroll_past_end_of_file_enabled", "enable"), &TextEdit::set_scroll_past_end_of_file_enabled);
	ClassRegistry::bind_method(D_METHOD("is_scroll_past_end_of_file_enabled"), &TextEdit::is_scroll_past_end_of_file_enabled);

	ClassRegistry::bind_method(D_METHOD("set_v_scroll_speed", "speed"), &TextEdit::set_v_scroll_speed);
	ClassRegistry::bind_method(D_METHOD("get_v_scroll_speed"), &TextEdit::get_v_scroll_speed);

	ClassRegistry::bind_method(D_METHOD("set_fit_content_height_enabled", "enabled"), &TextEdit::set_fit_content_height_enabled);
	ClassRegistry::bind_method(D_METHOD("is_fit_content_height_enabled"), &TextEdit::is_fit_content_height_enabled);

	ClassRegistry::bind_method(D_METHOD("set_fit_content_width_enabled", "enabled"), &TextEdit::set_fit_content_width_enabled);
	ClassRegistry::bind_method(D_METHOD("is_fit_content_width_enabled"), &TextEdit::is_fit_content_width_enabled);

	ClassRegistry::bind_method(D_METHOD("get_scroll_pos_for_line", "line", "wrap_index"), &TextEdit::get_scroll_pos_for_line, DEFVAL(0));

	// Visible lines.
	ClassRegistry::bind_method(D_METHOD("set_line_as_first_visible", "line", "wrap_index"), &TextEdit::set_line_as_first_visible, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_first_visible_line"), &TextEdit::get_first_visible_line);
	ClassRegistry::bind_method(D_METHOD("is_line_in_viewport", "line"), &TextEdit::is_line_in_viewport);

	ClassRegistry::bind_method(D_METHOD("set_line_as_center_visible", "line", "wrap_index"), &TextEdit::set_line_as_center_visible, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("set_line_as_last_visible", "line", "wrap_index"), &TextEdit::set_line_as_last_visible, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_last_full_visible_line"), &TextEdit::get_last_full_visible_line);
	ClassRegistry::bind_method(D_METHOD("get_last_full_visible_line_wrap_index"), &TextEdit::get_last_full_visible_line_wrap_index);

	ClassRegistry::bind_method(D_METHOD("get_visible_line_count"), &TextEdit::get_visible_line_count);
	ClassRegistry::bind_method(D_METHOD("get_visible_line_count_in_range", "from_line", "to_line"), &TextEdit::get_visible_line_count_in_range);
	ClassRegistry::bind_method(D_METHOD("get_total_visible_line_count"), &TextEdit::get_total_visible_line_count);

	// Auto adjust
	ClassRegistry::bind_method(D_METHOD("adjust_viewport_to_caret", "caret_index"), &TextEdit::adjust_viewport_to_caret, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("center_viewport_to_caret", "caret_index"), &TextEdit::center_viewport_to_caret, DEFVAL(0));

	// Minimap
	ClassRegistry::bind_method(D_METHOD("set_draw_minimap", "enabled"), &TextEdit::set_draw_minimap);
	ClassRegistry::bind_method(D_METHOD("is_drawing_minimap"), &TextEdit::is_drawing_minimap);

	ClassRegistry::bind_method(D_METHOD("set_minimap_width", "width"), &TextEdit::set_minimap_width);
	ClassRegistry::bind_method(D_METHOD("get_minimap_width"), &TextEdit::get_minimap_width);

	ClassRegistry::bind_method(D_METHOD("get_minimap_visible_lines"), &TextEdit::get_minimap_visible_lines);

	/* Gutters. */
	BIND_ENUM_VALUE(GUTTER_TYPE_STRING);
	BIND_ENUM_VALUE(GUTTER_TYPE_ICON);
	BIND_ENUM_VALUE(GUTTER_TYPE_CUSTOM);

	ClassRegistry::bind_method(D_METHOD("add_gutter", "at"), &TextEdit::add_gutter, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("remove_gutter", "gutter"), &TextEdit::remove_gutter);
	ClassRegistry::bind_method(D_METHOD("get_gutter_count"), &TextEdit::get_gutter_count);
	ClassRegistry::bind_method(D_METHOD("set_gutter_name", "gutter", "name"), &TextEdit::set_gutter_name);
	ClassRegistry::bind_method(D_METHOD("get_gutter_name", "gutter"), &TextEdit::get_gutter_name);
	ClassRegistry::bind_method(D_METHOD("set_gutter_type", "gutter", "type"), &TextEdit::set_gutter_type);
	ClassRegistry::bind_method(D_METHOD("get_gutter_type", "gutter"), &TextEdit::get_gutter_type);
	ClassRegistry::bind_method(D_METHOD("set_gutter_width", "gutter", "width"), &TextEdit::set_gutter_width);
	ClassRegistry::bind_method(D_METHOD("get_gutter_width", "gutter"), &TextEdit::get_gutter_width);
	ClassRegistry::bind_method(D_METHOD("set_gutter_draw", "gutter", "draw"), &TextEdit::set_gutter_draw);
	ClassRegistry::bind_method(D_METHOD("is_gutter_drawn", "gutter"), &TextEdit::is_gutter_drawn);
	ClassRegistry::bind_method(D_METHOD("set_gutter_clickable", "gutter", "clickable"), &TextEdit::set_gutter_clickable);
	ClassRegistry::bind_method(D_METHOD("is_gutter_clickable", "gutter"), &TextEdit::is_gutter_clickable);
	ClassRegistry::bind_method(D_METHOD("set_gutter_overwritable", "gutter", "overwritable"), &TextEdit::set_gutter_overwritable);
	ClassRegistry::bind_method(D_METHOD("is_gutter_overwritable", "gutter"), &TextEdit::is_gutter_overwritable);
	ClassRegistry::bind_method(D_METHOD("merge_gutters", "from_line", "to_line"), &TextEdit::merge_gutters);
	ClassRegistry::bind_method(D_METHOD("set_gutter_custom_draw", "column", "draw_callback"), &TextEdit::set_gutter_custom_draw);
	ClassRegistry::bind_method(D_METHOD("get_total_gutter_width"), &TextEdit::get_total_gutter_width);

	// Line gutters.
	ClassRegistry::bind_method(D_METHOD("set_line_gutter_metadata", "line", "gutter", "metadata"), &TextEdit::set_line_gutter_metadata);
	ClassRegistry::bind_method(D_METHOD("get_line_gutter_metadata", "line", "gutter"), &TextEdit::get_line_gutter_metadata);
	ClassRegistry::bind_method(D_METHOD("set_line_gutter_text", "line", "gutter", "text"), &TextEdit::set_line_gutter_text);
	ClassRegistry::bind_method(D_METHOD("get_line_gutter_text", "line", "gutter"), &TextEdit::get_line_gutter_text);
	ClassRegistry::bind_method(D_METHOD("set_line_gutter_icon", "line", "gutter", "icon"), &TextEdit::set_line_gutter_icon);
	ClassRegistry::bind_method(D_METHOD("get_line_gutter_icon", "line", "gutter"), &TextEdit::get_line_gutter_icon);
	ClassRegistry::bind_method(D_METHOD("set_line_gutter_item_color", "line", "gutter", "color"), &TextEdit::set_line_gutter_item_color);
	ClassRegistry::bind_method(D_METHOD("get_line_gutter_item_color", "line", "gutter"), &TextEdit::get_line_gutter_item_color);
	ClassRegistry::bind_method(D_METHOD("set_line_gutter_clickable", "line", "gutter", "clickable"), &TextEdit::set_line_gutter_clickable);
	ClassRegistry::bind_method(D_METHOD("is_line_gutter_clickable", "line", "gutter"), &TextEdit::is_line_gutter_clickable);

	// Line style
	ClassRegistry::bind_method(D_METHOD("set_line_background_color", "line", "color"), &TextEdit::set_line_background_color);
	ClassRegistry::bind_method(D_METHOD("get_line_background_color", "line"), &TextEdit::get_line_background_color);

	/* Syntax Highlighting. */
	ClassRegistry::bind_method(D_METHOD("set_syntax_highlighter", "syntax_highlighter"), &TextEdit::set_syntax_highlighter);
	ClassRegistry::bind_method(D_METHOD("get_syntax_highlighter"), &TextEdit::get_syntax_highlighter);

	/* Visual. */
	ClassRegistry::bind_method(D_METHOD("set_highlight_current_line", "enabled"), &TextEdit::set_highlight_current_line);
	ClassRegistry::bind_method(D_METHOD("is_highlight_current_line_enabled"), &TextEdit::is_highlight_current_line_enabled);

	ClassRegistry::bind_method(D_METHOD("set_highlight_all_occurrences", "enabled"), &TextEdit::set_highlight_all_occurrences);
	ClassRegistry::bind_method(D_METHOD("is_highlight_all_occurrences_enabled"), &TextEdit::is_highlight_all_occurrences_enabled);

	ClassRegistry::bind_method(D_METHOD("get_draw_control_chars"), &TextEdit::get_draw_control_chars);
	ClassRegistry::bind_method(D_METHOD("set_draw_control_chars", "enabled"), &TextEdit::set_draw_control_chars);

	ClassRegistry::bind_method(D_METHOD("set_draw_tabs", "enabled"), &TextEdit::set_draw_tabs);
	ClassRegistry::bind_method(D_METHOD("is_drawing_tabs"), &TextEdit::is_drawing_tabs);

	ClassRegistry::bind_method(D_METHOD("set_draw_spaces", "enabled"), &TextEdit::set_draw_spaces);
	ClassRegistry::bind_method(D_METHOD("is_drawing_spaces"), &TextEdit::is_drawing_spaces);

	ClassRegistry::bind_method(D_METHOD("get_menu"), &TextEdit::get_menu);
	ClassRegistry::bind_method(D_METHOD("is_menu_visible"), &TextEdit::is_menu_visible);
	ClassRegistry::bind_method(D_METHOD("menu_option", "option"), &TextEdit::menu_option);

	/* Inspector */
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "text", PROPERTY_HINT_MULTILINE_TEXT), "set_text", "get_text");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "placeholder_text", PROPERTY_HINT_MULTILINE_TEXT), "set_placeholder", "get_placeholder");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editable"), "set_editable", "is_editable");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "context_menu_enabled"), "set_context_menu_enabled", "is_context_menu_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "emoji_menu_enabled"), "set_emoji_menu_enabled", "is_emoji_menu_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "backspace_deletes_composite_character_enabled"), "set_backspace_deletes_composite_character_enabled", "is_backspace_deletes_composite_character_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "shortcut_keys_enabled"), "set_shortcut_keys_enabled", "is_shortcut_keys_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "selecting_enabled"), "set_selecting_enabled", "is_selecting_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "deselect_on_focus_loss_enabled"), "set_deselect_on_focus_loss_enabled", "is_deselect_on_focus_loss_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "drag_and_drop_selection_enabled"), "set_drag_and_drop_selection_enabled", "is_drag_and_drop_selection_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "middle_mouse_paste_enabled"), "set_middle_mouse_paste_enabled", "is_middle_mouse_paste_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "empty_selection_clipboard_enabled"), "set_empty_selection_clipboard_enabled", "is_empty_selection_clipboard_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "wrap_mode", PROPERTY_HINT_ENUM, "None,Boundary"), "set_line_wrapping_mode", "get_line_wrapping_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "autowrap_mode", PROPERTY_HINT_ENUM, "Arbitrary:1,Word:2,Word (Smart):3"), "set_autowrap_mode", "get_autowrap_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "indent_wrapped_lines"), "set_indent_wrapped_lines", "is_indent_wrapped_lines");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "tab_input_mode"), "set_tab_input_mode", "get_tab_input_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "selection_handle_enabled"), "set_selection_handle_enabled", "is_selection_handle_enabled");

	ADD_GROUP("Virtual Keyboard", "virtual_keyboard_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "virtual_keyboard_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_virtual_keyboard_enabled", "is_virtual_keyboard_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "virtual_keyboard_show_on_focus"), "set_virtual_keyboard_show_on_focus", "get_virtual_keyboard_show_on_focus");

	ADD_GROUP("Scroll", "scroll_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_smooth"), "set_smooth_scroll_enabled", "is_smooth_scroll_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scroll_v_scroll_speed", PROPERTY_HINT_NONE, "suffix:lines/s"), "set_v_scroll_speed", "get_v_scroll_speed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_past_end_of_file"), "set_scroll_past_end_of_file_enabled", "is_scroll_past_end_of_file_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scroll_vertical", PROPERTY_HINT_NONE, "suffix:lines"), "set_v_scroll", "get_v_scroll");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scroll_horizontal", PROPERTY_HINT_NONE, "suffix:px"), "set_h_scroll", "get_h_scroll");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_fit_content_height"), "set_fit_content_height_enabled", "is_fit_content_height_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_fit_content_width"), "set_fit_content_width_enabled", "is_fit_content_width_enabled");

	ADD_GROUP("Minimap", "minimap_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "minimap_draw", PROPERTY_HINT_GROUP_ENABLE), "set_draw_minimap", "is_drawing_minimap");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "minimap_width", PROPERTY_HINT_NONE, "suffix:px"), "set_minimap_width", "get_minimap_width");

	ADD_GROUP("Caret", "caret_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "caret_type", PROPERTY_HINT_ENUM, "Line,Block"), "set_caret_type", "get_caret_type");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "caret_blink"), "set_caret_blink_enabled", "is_caret_blink_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "caret_blink_interval", PROPERTY_HINT_RANGE, "0.1,10,0.01,suffix:s"), "set_caret_blink_interval", "get_caret_blink_interval");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "caret_draw_when_editable_disabled"), "set_draw_caret_when_editable_disabled", "is_drawing_caret_when_editable_disabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "caret_move_on_right_click"), "set_move_caret_on_right_click_enabled", "is_move_caret_on_right_click_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "caret_mid_grapheme"), "set_caret_mid_grapheme_enabled", "is_caret_mid_grapheme_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "caret_multiple"), "set_multiple_carets_enabled", "is_multiple_carets_enabled");

	ADD_GROUP("Word Separators", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_default_word_separators"), "set_use_default_word_separators", "is_default_word_separators_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_custom_word_separators"), "set_use_custom_word_separators", "is_custom_word_separators_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "custom_word_separators"), "set_custom_word_separators", "get_custom_word_separators");

	ADD_GROUP("Highlighting", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "syntax_highlighter", PROPERTY_HINT_RESOURCE_TYPE, SyntaxHighlighter::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ALWAYS_DUPLICATE), "set_syntax_highlighter", "get_syntax_highlighter");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "highlight_all_occurrences"), "set_highlight_all_occurrences", "is_highlight_all_occurrences_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "highlight_current_line"), "set_highlight_current_line", "is_highlight_current_line_enabled");

	ADD_GROUP("Visual Whitespace", "draw_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "draw_control_chars"), "set_draw_control_chars", "get_draw_control_chars");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "draw_tabs"), "set_draw_tabs", "is_drawing_tabs");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "draw_spaces"), "set_draw_spaces", "is_drawing_spaces");

	ADD_GROUP("BiDi", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_direction", PROPERTY_HINT_ENUM, "Auto,Left-to-Right,Right-to-Left,Inherited"), "set_text_direction", "get_text_direction");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "language", PROPERTY_HINT_LOCALE_ID, ""), "set_language", "get_language");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "structured_text_bidi_override", PROPERTY_HINT_ENUM, "Default,URI,File,Email,List,None,Custom"), "set_structured_text_bidi_override", "get_structured_text_bidi_override");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "structured_text_bidi_override_options"), "set_structured_text_bidi_override_options", "get_structured_text_bidi_override_options");

	/* Signals */
	/* Core. */
	ADD_SIGNAL(MethodInfo("text_set"));
	ADD_SIGNAL(MethodInfo("text_changed"));
	ADD_SIGNAL(MethodInfo("lines_edited_from", PropertyInfo(Variant::INT, "from_line"), PropertyInfo(Variant::INT, "to_line")));

	/* Caret. */
	ADD_SIGNAL(MethodInfo("caret_changed"));

	/* Gutters. */
	ADD_SIGNAL(MethodInfo("gutter_clicked", PropertyInfo(Variant::INT, "line"), PropertyInfo(Variant::INT, "gutter")));
	ADD_SIGNAL(MethodInfo("gutter_added"));
	ADD_SIGNAL(MethodInfo("gutter_removed"));

	// Theme items
	/* Search */
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TextEdit, search_result_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TextEdit, search_result_border_color);

	/* Caret */
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TextEdit, caret_width);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TextEdit, caret_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TextEdit, caret_background_color);

	/* Selection */
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TextEdit, font_selected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TextEdit, selection_color);

	/* Other visuals */
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TextEdit, style_normal, "normal");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TextEdit, style_focus, "focus");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TextEdit, style_readonly, "read_only");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TextEdit, tab_icon, "tab");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TextEdit, space_icon, "space");

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, TextEdit, font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, TextEdit, font_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TextEdit, font_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TextEdit, font_readonly_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TextEdit, font_placeholder_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TextEdit, outline_size);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, TextEdit, outline_color, "font_outline_color");

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TextEdit, line_spacing);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TextEdit, wrap_offset);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TextEdit, current_line_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TextEdit, word_highlighted_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TextEdit, focus_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TextEdit, caret_moved_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TextEdit, caret_move_rejected_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TextEdit, text_changed_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TextEdit, text_change_rejected_sound);

	/* Settings. */
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "gui/timers/text_edit_idle_detect_sec", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), 3);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "gui/common/text_edit_undo_stack_max_size", PROPERTY_HINT_RANGE, "0,10000,1,or_greater"), 1024);

	/* Dependencies */
	ADD_CLASS_DEPENDENCY("HScrollBar");
	ADD_CLASS_DEPENDENCY("PopupMenu");
	ADD_CLASS_DEPENDENCY("Timer");
	ADD_CLASS_DEPENDENCY("VScrollBar");
}

/* Internal API for CodeEdit. */
// Line hiding.
void TextEdit::_set_hiding_enabled(bool in_enabled) {
	if (hiding_enabled == in_enabled) {
		return;
	}

	if (!in_enabled) {
		_unhide_all_lines();
	}
	hiding_enabled = in_enabled;
	queue_accessibility_update();
	queue_redraw();
}

bool TextEdit::_is_hiding_enabled() const {
	return hiding_enabled;
}

bool TextEdit::_is_line_hidden(int in_line) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), false);
	return text.is_hidden(in_line);
}

void TextEdit::_unhide_all_lines() {
	for (int i = 0; i < text.size(); i++) {
		text.set_hidden(i, false);
	}
	_update_scrollbars();
	queue_accessibility_update();
	queue_redraw();
}

void TextEdit::_unhide_carets() {
	// Override for functionality.
}

void TextEdit::_set_line_as_hidden(int in_line, bool in_hidden) {
	RETURN_IF_BAD_INDEX(in_line, text.size());

	if (text.is_hidden(in_line) == in_hidden) {
		return;
	}

	if (_is_hiding_enabled() || !in_hidden) {
		text.set_hidden(in_line, in_hidden);
	}
	queue_accessibility_update();
	queue_redraw();
}

// Symbol lookup.
void TextEdit::_set_symbol_lookup_word(const String &in_symbol) {
	if (lookup_symbol_word == in_symbol) {
		return;
	}

	lookup_symbol_word = in_symbol;
	queue_redraw();
}

/* Text manipulation */

// Overridable actions
// Context menu.

Key TextEdit::_get_menu_action_accelerator(const String &in_action_arg) {
	const List<Ref<InputEvent>> *events = InputMap::get_singleton()->action_get_events(in_action_arg);
	if (!events) {
		return Key::NONE;
	}

	// Use first event in the list for the accelerator.
	const List<Ref<InputEvent>>::Element *first_event = events->front();
	if (!first_event) {
		return Key::NONE;
	}

	const Ref<InputEventKey> event = first_event->get();
	if (event.is_null()) {
		return Key::NONE;
	}

	// Use physical keycode if non-zero.
	if (event->get_physical_keycode() != Key::NONE) {
		return event->get_physical_keycode_with_modifiers();
	} else {
		return event->get_keycode_with_modifiers();
	}
}

/* Search */
/* Mouse */
int TextEdit::_get_char_pos_for_line(int in_px, int in_line, int in_wrap_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), 0);
	in_wrap_index = MIN(in_wrap_index, text.get_line_data(in_line)->get_line_count() - 1);

	RID text_rid = text.get_line_data(in_line)->get_line_rid(in_wrap_index);
	const float wrap_indent = _get_wrap_indent_offset(in_line, in_wrap_index, is_layout_rtl());

	if (is_layout_rtl()) {
		in_px = TS->shaped_text_get_size(text_rid).x - in_px + wrap_indent;
	} else {
		in_px -= wrap_indent;
	}
	int ofs = TS->shaped_text_hit_test_position(text_rid, in_px);
	if (ofs == -1) {
		return 0;
	}
	if (!caret_mid_grapheme_enabled) {
		ofs = TS->shaped_text_closest_character_pos(text_rid, ofs);
	}
	return ofs;
}

/* Caret */
void TextEdit::_set_caret_pos_dirty(bool in_dirty) {
	caret_pos_dirty = in_dirty;
}

void TextEdit::_caret_changed(int in_caret) {
	queue_redraw();

	if (has_selection(in_caret)) {
		_selection_changed(in_caret);
	}

	if (caret_pos_dirty) {
		return;
	}

	if (is_inside_stage()) {
		member_callable(this, &TextEdit::_emit_caret_changed).call_deferred();
	}
	caret_pos_dirty = true;
}

void TextEdit::_emit_caret_changed() {
	emit_signal(CACHED_NAME("caret_changed"));
	caret_pos_dirty = false;
}

void TextEdit::_reset_caret_blink_timer() {
	if (!caret_blink_enabled) {
		return;
	}

	draw_caret = true;
	if (has_focus()) {
		caret_blink_timer->stop();
		caret_blink_timer->start();
		queue_redraw();
	}
}

void TextEdit::_toggle_draw_caret() {
	draw_caret = !draw_caret;
	if (is_visible_in_stage() && has_focus() && window_has_focus) {
		queue_redraw();
	}
}

int TextEdit::_get_column_x_offset_for_line(int in_char, int in_line, int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_line, text.size(), 0);

	int wrap_index = 0;
	const Vector<Vector2i> wrap_ranges = text.get_line_wrap_ranges(in_line);
	for (int i = 0; i < wrap_ranges.size(); i++) {
		if ((in_char >= wrap_ranges[i].x) && (in_char < wrap_ranges[i].y || (i == wrap_ranges.size() - 1 && in_char == wrap_ranges[i].y))) {
			wrap_index = i;
			break;
		}
	}

	RID text_rid = text.get_line_data(in_line)->get_line_rid(wrap_index);
	bool rtl = is_layout_rtl();
	const float wrap_indent = _get_wrap_indent_offset(in_line, wrap_index, rtl);

	CaretInfo ts_caret = TS->shaped_text_get_carets(text_rid, in_column);
	if ((ts_caret.l_caret != Rect2() && (ts_caret.l_dir == TextSystem::DIRECTION_AUTO || ts_caret.l_dir == (TextSystem::Direction)input_direction)) || (ts_caret.t_caret == Rect2())) {
		return ts_caret.l_caret.position.x + (rtl ? -wrap_indent : wrap_indent);
	} else {
		return ts_caret.t_caret.position.x + (rtl ? -wrap_indent : wrap_indent);
	}
}

bool TextEdit::_is_line_col_in_range(int in_line, int in_column, int in_from_line, int in_from_column, int in_to_line, int in_to_column, bool in_include_edges) const {
	if (in_line >= in_from_line && in_line <= in_to_line && (in_line > in_from_line || in_column > in_from_column) && (in_line < in_to_line || in_column < in_to_column)) {
		return true;
	}
	if (in_include_edges) {
		if ((in_line == in_from_line && in_column == in_from_column) || (in_line == in_to_line && in_column == in_to_column)) {
			return true;
		}
	}
	return false;
}

void TextEdit::_cancel_drag_and_drop_text() {
	// Cancel the drag operation if drag originated from here.
	if (selection_drag_attempt && get_viewport()) {
		get_viewport()->gui_cancel_drag();
	}
}

/* Selection */
void TextEdit::_selection_changed(int in_caret) {
	if (!selecting_enabled) {
		return;
	}

	_cancel_drag_and_drop_text();
	queue_accessibility_update();
	queue_redraw();
}

void TextEdit::_pre_shift_selection(int in_caret) {
	if (!selecting_enabled) {
		return;
	}

	set_selection_mode(SelectionMode::SELECTION_MODE_SHIFT);
	if (has_selection(in_caret)) {
		return;
	}
	// Prepare selection to start at current caret position.
	set_selection_origin_line(get_caret_line(in_caret), true, -1, in_caret);
	set_selection_origin_column(get_caret_column(in_caret), in_caret);
	carets[in_caret].selection.active = true;
}

bool TextEdit::_selection_contains(int in_caret, int in_line, int in_column, bool in_include_edges, bool in_only_selections) const {
	if (!has_selection(in_caret)) {
		return !in_only_selections && in_line == get_caret_line(in_caret) && in_column == get_caret_column(in_caret);
	}
	return _is_line_col_in_range(in_line, in_column, get_selection_from_line(in_caret), get_selection_from_column(in_caret), get_selection_to_line(in_caret), get_selection_to_column(in_caret), in_include_edges);
}

/* Line Wrapping */
/* Viewport. */
void TextEdit::_update_scrollbars() {
	const Size2 size = get_size();
	const Ref<StyleBox> style = _get_current_stylebox();
	_place_scrollbars(size, style);

	const bool draw_placeholder = _using_placeholder();
	const int visible_rows = get_visible_line_count();
	int total_rows = draw_placeholder ? placeholder_wrapped_rows.size() : get_total_visible_line_count();
	if ((scroll_past_end_of_file_enabled && !fit_content_height) || visible_rows == 0) {
		total_rows += visible_rows - 1;
	}

	const int visible_width = size.width - style->get_minimum_size().width;
	int total_width = (draw_placeholder ? placeholder_max_width : text.get_max_width()) + gutters_width + gutter_padding;
	if (draw_minimap) {
		total_width += minimap_width;
	}

	content_size_cache = Vector2i(total_width + 10, MAX(total_rows, 1) * get_line_height());
	if (fit_content_height || fit_content_width) {
		update_minimum_size();
	}

	// A control that fits its content scrolls again once the content outgrows its maximum size.
	const Size2 maximum_size = get_combined_maximum_size();
	const Size2 frame_size = style->get_minimum_size();
	const bool height_exceeds_maximum = fit_content_height && maximum_size.y >= 0 && frame_size.y + content_size_cache.y > maximum_size.y;
	const bool width_exceeds_maximum = fit_content_width && maximum_size.x >= 0 && frame_size.x + content_size_cache.x > maximum_size.x;

	updating_scrolls = true;
	if ((!fit_content_height || height_exceeds_maximum) && total_rows > visible_rows) {
		_show_v_scroll(total_rows, visible_rows);
	} else {
		_hide_v_scroll();
	}
	if ((!fit_content_width || width_exceeds_maximum) && total_width > visible_width) {
		_show_h_scroll(total_width, visible_width);
	} else {
		_hide_h_scroll();
	}
	updating_scrolls = false;
}

void TextEdit::_place_scrollbars(const Size2 &in_size, const Ref<StyleBox> &in_style) {
	const Size2 h_minimum = h_scroll->get_bound_minimum_size();
	const Size2 v_minimum = v_scroll->get_bound_minimum_size();

	v_scroll->set_begin(Point2(in_size.width - v_minimum.width, in_style->get_margin(SIDE_TOP)));
	v_scroll->set_end(Point2(in_size.width, in_size.height - in_style->get_margin(SIDE_TOP) - in_style->get_margin(SIDE_BOTTOM)));

	h_scroll->set_begin(Point2(0, in_size.height - h_minimum.height));
	h_scroll->set_end(Point2(in_size.width - v_minimum.width, in_size.height));
}

void TextEdit::_show_v_scroll(int in_total_rows, int in_visible_rows) {
	// A part of a row shows at the bottom, and the page counts it.
	const double visible_rows_exact = (double)_get_control_height() / (double)get_line_height();
	const double fractional_row = CLAMP(visible_rows_exact - (double)in_visible_rows, 0.0, 1.0);
	const double scroll_before = get_v_scroll();
	v_scroll->show();
	v_scroll->set_max(in_total_rows);
	v_scroll->set_page(in_visible_rows + fractional_row);
	set_v_scroll(get_v_scroll());
	if (get_v_scroll() != scroll_before) {
		// The range clamped the value while its signal was muted.
		_update_first_visible_from_scroll();
	}
}

void TextEdit::_hide_v_scroll() {
	first_visible_line = 0;
	first_visible_line_wrap_ofs = 0;
	v_scroll->set_value(0);
	v_scroll->set_max(0);
	v_scroll->hide();
}

void TextEdit::_show_h_scroll(int in_total_width, int in_visible_width) {
	h_scroll->show();
	h_scroll->set_max(in_total_width);
	h_scroll->set_page(in_visible_width);
	first_visible_col = MIN(first_visible_col, in_total_width - in_visible_width);
	if (std::fabs(h_scroll->get_value() - (double)first_visible_col) >= 1) {
		h_scroll->set_value(first_visible_col);
	}
}

void TextEdit::_hide_h_scroll() {
	first_visible_col = 0;
	h_scroll->set_value(0);
	h_scroll->set_max(0);
	h_scroll->hide();
}

int TextEdit::_get_control_height() const {
	int control_height = get_size().height - _get_current_stylebox()->get_minimum_size().height;
	if (h_scroll->is_visible_in_stage()) {
		control_height -= h_scroll->get_size().height;
	}
	return control_height;
}

void TextEdit::_scroll_moved(double in_to_val) {
	if (updating_scrolls) {
		return;
	}

	if (h_scroll->is_visible_in_stage()) {
		first_visible_col = h_scroll->get_value();
	}
	_update_first_visible_from_scroll();
	queue_accessibility_update();
	queue_redraw();
}

void TextEdit::_update_first_visible_from_scroll() {
	if (v_scroll->is_visible_in_stage()) {
		// Set line ofs and wrap ofs.
		bool draw_placeholder = _using_placeholder();

		int v_scroll_i = std::floor(get_v_scroll());
		int sc = 0;
		int n_line;
		for (n_line = 0; n_line < text.size(); n_line++) {
			if (!_is_line_hidden(n_line)) {
				sc++;
				sc += draw_placeholder ? placeholder_wrapped_rows.size() - 1 : get_line_wrap_count(n_line);
				if (sc > v_scroll_i) {
					break;
				}
			}
		}
		n_line = MIN(n_line, text.size() - 1);
		int line_wrap_amount = draw_placeholder ? placeholder_wrapped_rows.size() - 1 : get_line_wrap_count(n_line);
		int wi = line_wrap_amount - (sc - v_scroll_i - 1);
		wi = CLAMP(wi, 0, line_wrap_amount);

		first_visible_line = n_line;
		first_visible_line_wrap_ofs = wi;
	}
}

double TextEdit::_get_visible_lines_offset() const {
	double total = _get_control_height();
	total /= (double)get_line_height();
	total = total - std::floor(total);
	total = -CLAMP(total, 0.001, 1) + 1;
	return total;
}

double TextEdit::_get_v_scroll_offset() const {
	double val = get_v_scroll() - std::floor(get_v_scroll());
	return CLAMP(val, 0, 1);
}

// Minimap

/* Gutters. */
void TextEdit::_update_gutter_width() {
	int drawn_width = 0;
	for (const GutterInfo &gutter : gutters) {
		if (gutter.draw) {
			drawn_width += gutter.width;
		}
	}
	gutters_width = drawn_width;
	// The padding stays once a gutter has been shown.
	if (drawn_width > 0) {
		gutter_padding = 2;
	}

	if (get_viewport()) {
		hovered_gutter = _get_hovered_gutter(get_local_mouse_position());
	}
	queue_accessibility_update();
	queue_redraw();
}

Vector2i TextEdit::_get_hovered_gutter(const Point2 &in_mouse_pos) const {
	const Vector2i no_gutter = Vector2i(-1, -1);
	int gutter_left = get_line_start_margin();
	if (in_mouse_pos.x > gutter_left + gutters_width + gutter_padding) {
		return no_gutter;
	}
	const int row = get_line_column_at_pos(in_mouse_pos, false).y;
	if (row == -1) {
		return no_gutter;
	}

	for (int i = 0; i < (int)gutters.size(); i++) {
		if (!gutters[i].draw || gutters[i].width <= 0) {
			continue;
		}
		const int gutter_right = gutter_left + gutters[i].width;
		if (in_mouse_pos.x >= gutter_left && in_mouse_pos.x < gutter_right) {
			return Vector2i(i, row);
		}
		gutter_left = gutter_right;
	}
	return no_gutter;
}

/* Syntax highlighting. */
bool TextEdit::_update_line_syntax_highlighting(int in_line) {
	if (syntax_highlighter.is_null() || setting_text) {
		return false;
	}

	if (syntax_highlighting_cache.has(in_line)) {
		return true;
	}

	Dictionary color_map = syntax_highlighter->get_line_syntax_highlighting(in_line);
	LocalVector<Pair<int64_t, Color>> result;
	result.resize(color_map.size());
	int i = 0;
	for (const Variant *key = color_map.next(nullptr); key; key = color_map.next(key), i++) {
		int64_t key_data = *key;
		const Variant *color_data = color_map.getptr(*key);
		Color color_value = editable ? theme_cache.font_color : theme_cache.font_readonly_color;
		if (color_data != nullptr) {
			color_value = (color_data->operator Dictionary()).get("color", color_value);
		}
		result[i] = Pair<int64_t, Color>(key_data, color_value);
	}
	syntax_highlighting_cache.insert(in_line, result);

	return true;
}

void TextEdit::_clear_syntax_highlighting_cache() {
	syntax_highlighting_cache.clear();
}

void TextEdit::_syntax_highlighter_changed() {
	_clear_syntax_highlighting_cache();
	queue_redraw();
}

/*** Super internal Core API. Everything builds on it. ***/

void TextEdit::_text_changed() {
	_clear_syntax_highlighting_cache();
	_cancel_drag_and_drop_text();
	queue_redraw();

	if (text_changed_dirty || setting_text) {
		return;
	}

	if (is_inside_stage()) {
		member_callable(this, &TextEdit::_emit_text_changed).call_deferred();
	}
	text_changed_dirty = true;
}

void TextEdit::_emit_text_changed() {
	play_theme_sound(theme_cache.text_changed_sound);

	emit_signal(SCENE_NAME(text_changed));
	text_changed_dirty = false;
}

void TextEdit::_insert_text(int in_line, int in_char, const String &in_text, int *out_end_line, int *out_end_char) {
	if (!setting_text && idle_detect->is_inside_stage()) {
		idle_detect->start();
	}

	if (undo_enabled) {
		_clear_redo();
	}

	// The base insert leaves these untouched when the position is invalid.
	int retline = -1;
	int retchar = -1;
	_base_insert_text(in_line, in_char, in_text, retline, retchar);
	if (out_end_line) {
		*out_end_line = retline;
	}
	if (out_end_char) {
		*out_end_char = retchar;
	}

	if (!undo_enabled || retline < 0) {
		return;
	}

	TextOperation entry;
	entry.type = TextOperation::TYPE_INSERT;
	entry.from_line = in_line;
	entry.from_column = in_char;
	entry.to_line = retline;
	entry.to_column = retchar;
	entry.text = in_text;
	_record_edit(entry);
}

void TextEdit::_remove_text(int in_from_line, int in_from_column, int in_to_line, int in_to_column) {
	if (!setting_text && idle_detect->is_inside_stage()) {
		idle_detect->start();
	}

	String txt;
	if (undo_enabled) {
		_clear_redo();
		txt = _base_get_text(in_from_line, in_from_column, in_to_line, in_to_column);
	}

	_base_remove_text(in_from_line, in_from_column, in_to_line, in_to_column);

	if (!undo_enabled) {
		return;
	}

	TextOperation entry;
	entry.type = TextOperation::TYPE_REMOVE;
	entry.from_line = in_from_line;
	entry.from_column = in_from_column;
	entry.to_line = in_to_line;
	entry.to_column = in_to_column;
	entry.text = txt;
	_record_edit(entry);
}

void TextEdit::_base_insert_text(int in_line, int in_char, const String &in_text, int &out_end_line, int &out_end_column) {
	// Save for undo.
	RETURN_IF_BAD_INDEX(in_line, text.size());
	RETURN_IF_BAD_INDEX(in_char, text[in_line].length() + 1);

	// Remove \r from source text and separate in substrings.
	const String text_to_insert = in_text.remove_char('\r');

	const String replace_text = text[in_line].insert(in_char, text_to_insert);
	const Vector<String> substrings = replace_text.split("\n");

	const int move_length = text[in_line].length() - in_char;

	Vector<Array> bidi_override;
	bidi_override.resize(substrings.size());
	for (int i = 0; i < substrings.size(); i++) {
		bidi_override.write[i] = structured_text_parser(st_parser, st_args, substrings[i]);
	}

	text.insert(in_line, substrings, bidi_override);

	// Treat inserting a new line at the start of a line as the same as inserting at the end of the previous line.
	if (in_char == 0 && substrings.size() == 2 && text_to_insert == "\n") {
		// Swap the new additional line data with the old line, so gutters move correctly.
		text.swap_additional_data(in_line, in_line + 1);
	}

	out_end_line = in_line + substrings.size() - 1;
	out_end_column = text[out_end_line].length() - move_length;

	TextSystem::Direction dir = TS->shaped_text_get_dominant_direction_in_range(text.get_line_data(out_end_line)->get_rid(), (out_end_line == in_line) ? carets[0].column : 0, out_end_column);
	if (dir != TextSystem::DIRECTION_AUTO) {
		input_direction = (TextDirection)dir;
	}

	_text_changed();
	emit_signal(CACHED_NAME("lines_edited_from"), in_line, out_end_line);
}

String TextEdit::_base_get_text(int in_from_line, int in_from_column, int in_to_line, int in_to_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_from_line, text.size(), String());
	RETURN_VALUE_IF_BAD_INDEX(in_from_column, text[in_from_line].length() + 1, String());
	RETURN_VALUE_IF_BAD_INDEX(in_to_line, text.size(), String());
	RETURN_VALUE_IF_BAD_INDEX(in_to_column, text[in_to_line].length() + 1, String());
	RETURN_VALUE_IF(in_to_line < in_from_line, String()); // 'from > to'.
	RETURN_VALUE_IF(in_to_line == in_from_line && in_to_column < in_from_column, String()); // 'from > to'.

	StringBuilder ret;

	for (int i = in_from_line; i <= in_to_line; i++) {
		int begin = (i == in_from_line) ? in_from_column : 0;
		int end = (i == in_to_line) ? in_to_column : text[i].length();

		if (i > in_from_line) {
			ret += "\n";
		}
		ret += text[i].substr(begin, end - begin);
	}

	return ret.as_string();
}

void TextEdit::_base_remove_text(int in_from_line, int in_from_column, int in_to_line, int in_to_column) {
	RETURN_IF_BAD_INDEX(in_from_line, text.size());
	RETURN_IF_BAD_INDEX(in_from_column, text[in_from_line].length() + 1);
	RETURN_IF_BAD_INDEX(in_to_line, text.size());
	RETURN_IF_BAD_INDEX(in_to_column, text[in_to_line].length() + 1);
	RETURN_IF(in_to_line < in_from_line); // 'from > to'.
	RETURN_IF(in_to_line == in_from_line && in_to_column < in_from_column); // 'from > to'.

	String pre_text = text[in_from_line].substr(0, in_from_column);
	String post_text = text[in_to_line].substr(in_to_column);

	text.remove_range(in_from_line, in_to_line);
	text.set(in_from_line, pre_text + post_text, structured_text_parser(st_parser, st_args, pre_text + post_text));

	_text_changed();
	emit_signal(CACHED_NAME("lines_edited_from"), in_to_line, in_from_line);
}

void TextEdit::_draw_rect_unfilled(RID in_canvas_item, const Rect2 &in_rect_arg, const Color &in_color, real_t in_width_arg, bool in_antialiased) const {
	Rect2 rect = in_rect_arg.abs();

	if (in_width_arg >= rect.size.width || in_width_arg >= rect.size.height) {
		RS::get_singleton()->canvas_item_add_rect(in_canvas_item, rect.grow(0.5f * in_width_arg), in_color, in_antialiased);
	} else {
		Vector<Vector2> points;
		points.resize(5);
		points.write[0] = rect.position;
		points.write[1] = rect.position + Vector2(rect.size.x, 0);
		points.write[2] = rect.position + rect.size;
		points.write[3] = rect.position + Vector2(0, rect.size.y);
		points.write[4] = rect.position;

		Vector<Color> colors = { in_color };

		RS::get_singleton()->canvas_item_add_polyline(in_canvas_item, points, colors, in_width_arg, in_antialiased);
	}
}

TextEdit::TextEdit(const String &in_placeholder) {
	placeholder_data_buf.instantiate();
	carets.push_back(Caret());

	clear();
	set_focus_mode(FOCUS_ALL);
	set_default_cursor_shape(CURSOR_IBEAM);
	set_unhandled_key_input_enabled(true);

	text.set_tab_size(text.get_tab_size());

	text_ci = RS::get_singleton()->canvas_item_create();
	RS::get_singleton()->canvas_item_set_parent(text_ci, get_canvas_item());
	RS::get_singleton()->canvas_item_set_use_parent_material(text_ci, true);

	h_scroll = heap_new(HScrollBar);
	v_scroll = heap_new(VScrollBar);

	h_scroll->set_use_parent_material(true);
	v_scroll->set_use_parent_material(true);

	add_child(h_scroll, false, INTERNAL_MODE_FRONT);
	add_child(v_scroll, false, INTERNAL_MODE_FRONT);

	h_scroll->connect(SCENE_NAME(value_changed), member_callable(this, &TextEdit::_scroll_moved));
	v_scroll->connect(SCENE_NAME(value_changed), member_callable(this, &TextEdit::_scroll_moved));

	h_scroll->connect(CoreStringName(changed), member_callable(this, &TextEdit::_selection_mode_update));
	v_scroll->connect(CoreStringName(changed), member_callable(this, &TextEdit::_selection_mode_update));

	v_scroll->connect("scrolling", member_callable(this, &TextEdit::_stop_scrolling));

	/* Caret. */
	caret_blink_timer = heap_new(Timer);
	add_child(caret_blink_timer, false, INTERNAL_MODE_FRONT);
	caret_blink_timer->set_wait_time(0.65);
	caret_blink_timer->connect("timeout", member_callable(this, &TextEdit::_toggle_draw_caret));
	set_caret_blink_enabled(false);

	/* Selection. */
	click_select_held = heap_new(Timer);
	add_child(click_select_held, false, INTERNAL_MODE_FRONT);
	click_select_held->set_wait_time(0.05);
	click_select_held->connect("timeout", member_callable(this, &TextEdit::_click_selection_held));

	idle_detect = heap_new(Timer);
	add_child(idle_detect, false, INTERNAL_MODE_FRONT);
	idle_detect->set_one_shot(true);
	idle_detect->set_wait_time(GET_PROJECT_SETTING_CACHED(double, "gui/timers/text_edit_idle_detect_sec"));
	idle_detect->connect("timeout", member_callable(this, &TextEdit::_push_current_op));

	undo_stack_max_size = GET_PROJECT_SETTING_CACHED(int, "gui/common/text_edit_undo_stack_max_size");

	set_placeholder(in_placeholder);

	set_editable(true);
}

TextEdit::~TextEdit() {
	RS::get_singleton()->free_rid(text_ci);
}
