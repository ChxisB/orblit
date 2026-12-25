/**************************************************************************/
/*  item_list.cpp                                                         */

#include "item_list.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/theme/theme_db.h"
#include "systems/display/accessibility_system.h"
#include "systems/rendering/rendering_system.h"

// Icons on top leave room under them for a label that wraps at spaces.
static const BitField<TextSystem::LineBreakFlag> WRAPPED_ITEM_BREAKS = TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND | TextSystem::BREAK_GRAPHEME_BOUND | TextSystem::BREAK_TRIM_START_EDGE_SPACES | TextSystem::BREAK_TRIM_END_EDGE_SPACES;

bool ItemList::_wraps_text() const {
	return icon_mode == ICON_MODE_TOP && max_text_lines > 0;
}

void ItemList::_apply_break_flags(const Item &in_item) const {
	if (_wraps_text()) {
		in_item.text_buf->set_break_flags(WRAPPED_ITEM_BREAKS);
	} else {
		in_item.text_buf->set_break_flags(TextSystem::BREAK_NONE);
	}
}

void ItemList::_shape_text(int in_idx_arg) {
	Item &item = items.write[in_idx_arg];

	item.text_buf->clear();
	if (item.text_direction == Control::TEXT_DIRECTION_INHERITED) {
		item.text_buf->set_direction(is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR);
	} else {
		item.text_buf->set_direction((TextSystem::Direction)item.text_direction);
	}
	const String &locale = item.language.is_empty() ? _get_locale() : item.language;
	item.text_buf->add_string(item.xl_text, theme_cache.font, theme_cache.font_size, locale);
	_apply_break_flags(item);
	item.text_buf->set_text_overrun_behavior(text_overrun_behavior);
	item.text_buf->set_max_lines_visible(max_text_lines);
}

void ItemList::_request_layout() {
	queue_accessibility_update();
	queue_redraw();
	shape_changed = true;
}

// For changes that add, remove or reorder items, which also renames the
// per item properties.
void ItemList::_items_changed() {
	_request_layout();
	notify_property_list_changed();
}

int ItemList::add_item(const String &in_item, const Ref<Texture2D> &in_texture, bool in_selectable) {
	Item item;
	item.icon = in_texture;
	item.text = in_item;
	item.selectable = in_selectable;
	items.push_back(item);
	const int added = items.size() - 1;

	items.write[added].xl_text = _atr(added, in_item);
	_shape_text(added);
	_items_changed();
	return added;
}

int ItemList::add_icon_item(const Ref<Texture2D> &in_item, bool in_selectable) {
	Item item;
	item.icon = in_item;
	item.selectable = in_selectable;
	items.push_back(item);
	_items_changed();
	return items.size() - 1;
}

void ItemList::set_item_text(int in_idx_arg, const String &in_text) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].text == in_text) {
		return;
	}

	items.write[in_idx_arg].text = in_text;
	items.write[in_idx_arg].xl_text = _atr(in_idx_arg, in_text);
	_shape_text(in_idx_arg);
	queue_accessibility_update();
	queue_redraw();
	shape_changed = true;
}

String ItemList::get_item_text(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), String());
	return items[in_idx_arg].text;
}

void ItemList::set_item_text_direction(int in_idx_arg, Control::TextDirection in_text_direction) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);
	if (items[in_idx_arg].text_direction != in_text_direction) {
		items.write[in_idx_arg].text_direction = in_text_direction;
		_shape_text(in_idx_arg);
		queue_accessibility_update();
		queue_redraw();
	}
}

Control::TextDirection ItemList::get_item_text_direction(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), TEXT_DIRECTION_INHERITED);
	return items[in_idx_arg].text_direction;
}

void ItemList::set_item_language(int in_idx_arg, const String &in_language) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	if (items[in_idx_arg].language != in_language) {
		items.write[in_idx_arg].language = in_language;
		_shape_text(in_idx_arg);
		queue_accessibility_update();
		queue_redraw();
	}
}

String ItemList::get_item_language(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), "");
	return items[in_idx_arg].language;
}

void ItemList::set_item_auto_translate_mode(int in_idx_arg, AutoTranslateMode in_mode) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	if (items[in_idx_arg].auto_translate_mode != in_mode) {
		items.write[in_idx_arg].auto_translate_mode = in_mode;
		items.write[in_idx_arg].xl_text = _atr(in_idx_arg, items[in_idx_arg].text);
		_shape_text(in_idx_arg);
		queue_accessibility_update();
		queue_redraw();
	}
}

Entity::AutoTranslateMode ItemList::get_item_auto_translate_mode(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), AUTO_TRANSLATE_MODE_INHERIT);
	return items[in_idx_arg].auto_translate_mode;
}

void ItemList::set_item_tooltip_enabled(int in_idx_arg, const bool in_enabled) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	if (items[in_idx_arg].tooltip_enabled != in_enabled) {
		items.write[in_idx_arg].tooltip_enabled = in_enabled;
		items.write[in_idx_arg].accessibility_item_dirty = true;
		queue_accessibility_update();
	}
}

bool ItemList::is_item_tooltip_enabled(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);
	return items[in_idx_arg].tooltip_enabled;
}

void ItemList::set_item_tooltip(int in_idx_arg, const String &in_tooltip) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].tooltip == in_tooltip) {
		return;
	}

	items.write[in_idx_arg].tooltip = in_tooltip;
	queue_accessibility_update();
	queue_redraw();
	shape_changed = true;
}

String ItemList::get_item_tooltip(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), String());
	return items[in_idx_arg].tooltip;
}

void ItemList::set_item_icon(int in_idx_arg, const Ref<Texture2D> &in_icon) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	Item &item = items.write[in_idx_arg];
	if (item.icon == in_icon) {
		return;
	}

	const Callable redraw_callback = member_callable((CanvasItem *)this, &CanvasItem::queue_redraw);
	if (item.icon.is_valid()) {
		item.icon->disconnect_changed(redraw_callback);
	}
	item.icon = in_icon;
	if (in_icon.is_valid()) {
		in_icon->connect_changed(redraw_callback);
	}

	queue_redraw();
	shape_changed = true;
}

Ref<Texture2D> ItemList::get_item_icon(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Ref<Texture2D>());

	return items[in_idx_arg].icon;
}

void ItemList::set_item_icon_transposed(int in_idx_arg, const bool in_transposed) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].icon_transposed == in_transposed) {
		return;
	}

	items.write[in_idx_arg].icon_transposed = in_transposed;
	queue_redraw();
	shape_changed = true;
}

bool ItemList::is_item_icon_transposed(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);

	return items[in_idx_arg].icon_transposed;
}

void ItemList::set_item_icon_region(int in_idx_arg, const Rect2 &in_region_arg) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].icon_region == in_region_arg) {
		return;
	}

	items.write[in_idx_arg].icon_region = in_region_arg;
	queue_redraw();
	shape_changed = true;
}

Rect2 ItemList::get_item_icon_region(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Rect2());

	return items[in_idx_arg].icon_region;
}

void ItemList::set_item_icon_modulate(int in_idx_arg, const Color &in_modulate) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].icon_modulate == in_modulate) {
		return;
	}

	items.write[in_idx_arg].icon_modulate = in_modulate;
	queue_redraw();
}

Color ItemList::get_item_icon_modulate(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Color());

	return items[in_idx_arg].icon_modulate;
}

void ItemList::set_item_custom_bg_color(int in_idx_arg, const Color &in_custom_bg_color) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].custom_bg == in_custom_bg_color) {
		return;
	}

	items.write[in_idx_arg].custom_bg = in_custom_bg_color;
	queue_redraw();
}

Color ItemList::get_item_custom_bg_color(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Color());

	return items[in_idx_arg].custom_bg;
}

void ItemList::set_item_custom_fg_color(int in_idx_arg, const Color &in_custom_fg_color) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].custom_fg == in_custom_fg_color) {
		return;
	}

	items.write[in_idx_arg].custom_fg = in_custom_fg_color;
	queue_redraw();
}

Color ItemList::get_item_custom_fg_color(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Color());

	return items[in_idx_arg].custom_fg;
}

Rect2 ItemList::get_item_rect(int in_idx_arg, bool in_expand) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Rect2());

	Rect2 ret = items[in_idx_arg].rect_cache;
	if (in_expand && in_idx_arg % current_columns == current_columns - 1) {
		ret.size.width = _get_available_item_width() - ret.position.x;
	}

	ret.position += theme_cache.panel_style->get_offset();
	return ret;
}

void ItemList::set_item_tag_icon(int in_idx_arg, const Ref<Texture2D> &in_tag_icon) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].tag_icon == in_tag_icon) {
		return;
	}

	items.write[in_idx_arg].tag_icon = in_tag_icon;
	queue_redraw();
	shape_changed = true;
}

void ItemList::set_item_selectable(int in_idx_arg, bool in_selectable) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	items.write[in_idx_arg].selectable = in_selectable;
	items.write[in_idx_arg].accessibility_item_dirty = true;
	queue_accessibility_update();
}

bool ItemList::is_item_selectable(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);
	return items[in_idx_arg].selectable;
}

void ItemList::set_item_disabled(int in_idx_arg, bool in_disabled) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].disabled == in_disabled) {
		return;
	}

	items.write[in_idx_arg].disabled = in_disabled;
	items.write[in_idx_arg].accessibility_item_dirty = true;
	queue_accessibility_update();
	queue_redraw();
}

bool ItemList::is_item_disabled(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);
	return items[in_idx_arg].disabled;
}

void ItemList::set_item_metadata(int in_idx_arg, const Variant &in_metadata) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].metadata == in_metadata) {
		return;
	}

	items.write[in_idx_arg].metadata = in_metadata;
	queue_redraw();
	shape_changed = true;
}

Variant ItemList::get_item_metadata(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Variant());
	return items[in_idx_arg].metadata;
}

void ItemList::_set_selected(int in_idx_arg, bool in_selected) {
	if (items.write[in_idx_arg].selected != in_selected) {
		items.write[in_idx_arg].selected = in_selected;
		items.write[in_idx_arg].accessibility_item_dirty = true;
	}
}

bool ItemList::_can_select(int in_idx_arg) const {
	return items[in_idx_arg].selectable && !items[in_idx_arg].disabled;
}

void ItemList::select(int in_idx_arg, bool in_single) {
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (in_single || select_mode == SELECT_SINGLE) {
		if (!_can_select(in_idx_arg)) {
			return;
		}
		for (int i = 0; i < items.size(); i++) {
			_set_selected(i, i == in_idx_arg);
		}
		current = in_idx_arg;
		ensure_selected_visible = false;
	} else if (_can_select(in_idx_arg)) {
		items.write[in_idx_arg].selected = true;
		items.write[in_idx_arg].accessibility_item_dirty = true;
	}
	queue_accessibility_update();
	queue_redraw();
}

void ItemList::deselect(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	items.write[in_idx_arg].selected = false;
	items.write[in_idx_arg].accessibility_item_dirty = true;
	// With one selection, nothing selected means no current item either.
	if (select_mode == SELECT_SINGLE) {
		current = -1;
	}
	queue_accessibility_update();
	queue_redraw();
}

void ItemList::deselect_all() {
	if (items.is_empty()) {
		return;
	}
	for (int i = 0; i < items.size(); i++) {
		_set_selected(i, false);
	}
	current = -1;
	queue_accessibility_update();
	queue_redraw();
}

bool ItemList::is_selected(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);

	return items[in_idx_arg].selected;
}

void ItemList::set_current(int in_current) {
	RETURN_IF_BAD_INDEX(in_current, items.size());

	if (current == in_current) {
		return;
	}

	if (select_mode == SELECT_SINGLE) {
		select(in_current, true);
	} else {
		current = in_current;
		queue_accessibility_update();
		queue_redraw();
	}
}

int ItemList::get_current() const {
	return current;
}

void ItemList::move_item(int in_from_idx, int in_to_idx) {
	RETURN_IF_BAD_INDEX(in_from_idx, items.size());
	RETURN_IF_BAD_INDEX(in_to_idx, items.size());

	const Vector<int> selected = get_selected_items();
	if (!selected.is_empty() && selected[0] == in_from_idx) {
		current = in_to_idx;
	}

	const Item moved = items[in_from_idx];
	items.remove_at(in_from_idx);
	items.insert(in_to_idx, moved);
	_items_changed();
}

void ItemList::_free_accessibility_element(int in_idx_arg) {
	if (items[in_idx_arg].accessibility_item_element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(items.write[in_idx_arg].accessibility_item_element);
		items.write[in_idx_arg].accessibility_item_element = RID();
	}
}

void ItemList::set_item_count(int in_count) {
	RETURN_IF(in_count < 0);

	if (items.size() == in_count) {
		return;
	}
	for (int i = in_count; i < items.size(); i++) {
		_free_accessibility_element(i);
	}
	items.resize(in_count);
	_items_changed();
}

int ItemList::get_item_count() const {
	return items.size();
}

void ItemList::remove_item(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	_free_accessibility_element(in_idx_arg);
	items.remove_at(in_idx_arg);
	if (current == in_idx_arg) {
		current = -1;
	}
	defer_select_single = -1;
	_items_changed();
}

void ItemList::clear() {
	for (int i = 0; i < items.size(); i++) {
		_free_accessibility_element(i);
	}
	items.clear();
	current = -1;
	ensure_selected_visible = false;
	defer_select_single = -1;
	_items_changed();
}

void ItemList::set_fixed_column_width(int in_size_arg) {
	RETURN_IF(in_size_arg < 0);

	if (fixed_column_width == in_size_arg) {
		return;
	}

	fixed_column_width = in_size_arg;
	queue_redraw();
	shape_changed = true;
}

int ItemList::get_fixed_column_width() const {
	return fixed_column_width;
}

void ItemList::set_same_column_width(bool in_enable) {
	if (same_column_width == in_enable) {
		return;
	}

	same_column_width = in_enable;
	queue_redraw();
	shape_changed = true;
}

bool ItemList::is_same_column_width() const {
	return same_column_width;
}

void ItemList::set_max_text_lines(int in_lines) {
	RETURN_IF(in_lines < 1);
	if (max_text_lines == in_lines) {
		return;
	}
	max_text_lines = in_lines;
	for (int i = 0; i < items.size(); i++) {
		_apply_break_flags(items[i]);
		if (_wraps_text()) {
			items[i].text_buf->set_max_lines_visible(in_lines);
		}
	}
	_request_layout();
}

int ItemList::get_max_text_lines() const {
	return max_text_lines;
}

void ItemList::set_max_columns(int in_amount) {
	RETURN_IF(in_amount < 0);

	if (max_columns == in_amount) {
		return;
	}

	max_columns = in_amount;
	queue_accessibility_update();
	queue_redraw();
	shape_changed = true;
}

int ItemList::get_max_columns() const {
	return max_columns;
}

void ItemList::set_select_mode(SelectMode in_mode) {
	if (select_mode == in_mode) {
		return;
	}

	select_mode = in_mode;
	queue_accessibility_update();
	queue_redraw();
}

ItemList::SelectMode ItemList::get_select_mode() const {
	return select_mode;
}

void ItemList::set_icon_mode(IconMode in_mode) {
	RETURN_IF_BAD_INDEX((int)in_mode, 2);
	if (icon_mode == in_mode) {
		return;
	}
	icon_mode = in_mode;
	for (int i = 0; i < items.size(); i++) {
		_apply_break_flags(items[i]);
	}
	shape_changed = true;
	queue_redraw();
}

ItemList::IconMode ItemList::get_icon_mode() const {
	return icon_mode;
}

void ItemList::set_fixed_icon_size(const Size2i &in_size_arg) {
	if (fixed_icon_size == in_size_arg) {
		return;
	}

	fixed_icon_size = in_size_arg;
	queue_redraw();
	shape_changed = true;
}

Size2i ItemList::get_fixed_icon_size() const {
	return fixed_icon_size;
}

Size2 ItemList::Item::get_icon_size() const {
	if (icon.is_null()) {
		return Size2();
	}
	const bool whole_texture = icon_region.size.x == 0 || icon_region.size.y == 0;
	const Size2 size = whole_texture ? icon->get_size() : Size2(Size2(icon_region.size).abs());
	return icon_transposed ? Size2(size.y, size.x) : size;
}

void ItemList::set_fixed_tag_icon_size(const Size2i &in_size_arg) {
	if (fixed_tag_icon_size == in_size_arg) {
		return;
	}

	fixed_tag_icon_size = in_size_arg;
	queue_redraw();
	shape_changed = true;
}

void ItemList::_play_select_sound(int in_idx_arg) {
	play_theme_sound(items[in_idx_arg].disabled ? theme_cache.item_selected_disabled_sound : theme_cache.item_selected_sound);
}

void ItemList::_emit_item_clicked(int in_idx_arg, const Ref<InputEventMouseButton> &in_button) {
	emit_signal(CACHED_NAME("item_clicked"), in_idx_arg, get_local_mouse_position(), in_button->get_button_index());
}

bool ItemList::_try_finish_deferred_select(const Ref<InputEventMouseButton> &in_button) {
	if (defer_select_single < 0 || in_button.is_null() || in_button->get_button_index() != MouseButton::LEFT || in_button->is_pressed()) {
		return false;
	}
	select(defer_select_single, true);
	emit_signal(CACHED_NAME("multi_selected"), defer_select_single, true);
	defer_select_single = -1;
	return true;
}

void ItemList::_hover_item_at(const Point2 &in_pos_arg) {
	const int under = get_item_at_position(in_pos_arg, true);
	if (under == hovered) {
		return;
	}
	prev_hovered = hovered;
	hovered = under;
	if (hovered != -1 && !items[hovered].disabled) {
		play_theme_sound(theme_cache.item_hovered_sound);
	}
	queue_accessibility_update();
	queue_redraw();
}

// True when the press selected, or started to select, an item.
bool ItemList::_try_press_item(const Ref<InputEventMouseButton> &in_button) {
	search_string = ""; // A press ends the typed search.

	const int under = get_item_at_position(in_button->get_position(), true);
	const bool selects = in_button->get_button_index() == MouseButton::LEFT || (allow_rmb_select && in_button->get_button_index() == MouseButton::RIGHT);
	if (under == -1) {
		emit_signal(CACHED_NAME("empty_clicked"), get_local_mouse_position(), in_button->get_button_index());
		return false;
	}
	if (!selects) {
		if (!items[under].disabled) {
			_emit_item_clicked(under, in_button);
		}
		return false;
	}
	_press_item(under, in_button);
	return true;
}

void ItemList::_press_item(int in_idx_arg, const Ref<InputEventMouseButton> &in_button) {
	const bool multi = select_mode == SELECT_MULTI;
	const bool extends = multi && in_button->is_shift_pressed() && current >= 0 && current < items.size() && current != in_idx_arg;
	if (items[in_idx_arg].disabled) {
		// A disabled item only answers with a sound.
		if (extends || (items[in_idx_arg].selectable && (select_mode == SELECT_TOGGLE || !items[in_idx_arg].selected || allow_reselect))) {
			_play_select_sound(in_idx_arg);
		}
		return;
	}
	if (multi && items[in_idx_arg].selected && in_button->is_command_or_control_pressed()) {
		deselect(in_idx_arg);
		emit_signal(CACHED_NAME("multi_selected"), in_idx_arg, false);
		_emit_item_clicked(in_idx_arg, in_button);
	} else if (extends) {
		_select_range_to(in_idx_arg, in_button);
	} else {
		_press_one_item(in_idx_arg, in_button);
	}
}

void ItemList::_select_range_to(int in_idx_arg, const Ref<InputEventMouseButton> &in_button) {
	const int first = MIN(current, in_idx_arg);
	const int last = MAX(current, in_idx_arg);
	for (int i = first; i <= last; i++) {
		if (!_can_select(i)) {
			continue;
		}
		const bool was_unselected = !items[i].selected;
		select(i, false);
		if (was_unselected) {
			emit_signal(CACHED_NAME("multi_selected"), i, true);
		}
	}
	_emit_item_clicked(in_idx_arg, in_button);
	_play_select_sound(in_idx_arg);
}

void ItemList::_press_one_item(int in_idx_arg, const Ref<InputEventMouseButton> &in_button) {
	const bool left = in_button->get_button_index() == MouseButton::LEFT;
	// A plain press inside a multiple selection waits for the release, so
	// that the whole selection can still be dragged.
	if (select_mode == SELECT_MULTI && left && !in_button->is_double_click() && !in_button->is_command_or_control_pressed() && items[in_idx_arg].selectable && items[in_idx_arg].selected) {
		defer_select_single = in_idx_arg;
		return;
	}

	if (select_mode == SELECT_TOGGLE) {
		_toggle_pressed_item(in_idx_arg);
	} else {
		_click_item(in_idx_arg, in_button);
	}

	_emit_item_clicked(in_idx_arg, in_button);
	if (left && in_button->is_double_click()) {
		emit_signal(CACHED_NAME("item_activated"), in_idx_arg);
	}
}

void ItemList::_toggle_pressed_item(int in_idx_arg) {
	if (!items[in_idx_arg].selectable) {
		return;
	}
	if (items[in_idx_arg].selected) {
		deselect(in_idx_arg);
		current = in_idx_arg;
		emit_signal(CACHED_NAME("multi_selected"), in_idx_arg, false);
	} else {
		select(in_idx_arg, false);
		current = in_idx_arg;
		emit_signal(CACHED_NAME("multi_selected"), in_idx_arg, true);
	}
	_play_select_sound(in_idx_arg);
}

void ItemList::_click_item(int in_idx_arg, const Ref<InputEventMouseButton> &in_button) {
	if (!items[in_idx_arg].selectable || (items[in_idx_arg].selected && !allow_reselect)) {
		return;
	}
	select(in_idx_arg, select_mode == SELECT_SINGLE || !in_button->is_command_or_control_pressed());
	_play_select_sound(in_idx_arg);
	if (select_mode == SELECT_SINGLE) {
		emit_signal(SCENE_NAME(item_selected), in_idx_arg);
	} else {
		emit_signal(CACHED_NAME("multi_selected"), in_idx_arg, true);
	}
}

// True for a wheel button, whether or not there was room left to scroll.
bool ItemList::_try_scroll_with_wheel(const Ref<InputEventMouseButton> &in_button) {
	const MouseButton wheel = in_button->get_button_index();
	const bool vertical = wheel == MouseButton::WHEEL_UP || wheel == MouseButton::WHEEL_DOWN;
	if (!vertical && wheel != MouseButton::WHEEL_LEFT && wheel != MouseButton::WHEEL_RIGHT) {
		return false;
	}
	const bool backwards = wheel == MouseButton::WHEEL_UP || wheel == MouseButton::WHEEL_LEFT;
	ScrollBar *own = vertical ? static_cast<ScrollBar *>(scroll_bar_v) : scroll_bar_h;
	ScrollBar *other = vertical ? static_cast<ScrollBar *>(scroll_bar_h) : scroll_bar_v;
	// Shift swaps the axes, and so does a missing scroll bar.
	ScrollBar *bar = (in_button->is_shift_pressed() || !own->is_visible()) ? other : own;
	const double step = bar->get_page() / 8 * in_button->get_factor();
	bar->scroll(backwards ? -step : step);
	return true;
}

// Moves the current item and tells listeners, as a click would.
void ItemList::_go_to_item(int in_idx_arg) {
	set_current(in_idx_arg);
	ensure_current_is_visible();
	if (select_mode == SELECT_SINGLE) {
		emit_signal(SCENE_NAME(item_selected), current);
	}
}

// -1 when the walk leaves the list first.
int ItemList::_next_selectable(int in_from, int in_step) const {
	for (int i = in_from; i >= 0 && i < items.size(); i += in_step) {
		if (_can_select(i)) {
			return i;
		}
	}
	return -1;
}

int ItemList::_next_in_row(int in_from, int in_step) const {
	const int found = _next_selectable(in_from, in_step);
	return found >= 0 && found / current_columns == current / current_columns ? found : -1;
}

// An arrow key is used up even when there is nowhere to go.
void ItemList::_step_to(int in_idx_arg) {
	if (in_idx_arg >= 0) {
		play_theme_sound(theme_cache.focus_sound);
		_go_to_item(in_idx_arg);
	}
	accept_event();
}

static uint64_t _search_interval_msec() {
	return uint64_t(GET_PROJECT_SETTING_CACHED(uint64_t, "gui/timers/incremental_search_max_interval_msec"));
}

// While a typed search is fresh, up and down move between its matches.
bool ItemList::_try_jump_to_match(int in_from, int in_step) {
	if (OS::get_singleton()->get_ticks_msec() - search_time_msec >= _search_interval_msec() * 2) {
		return false;
	}
	const String prefix = search_string.to_lower();
	for (int i = in_from; i >= 0 && i < items.size(); i += in_step) {
		if (_can_select(i) && items[i].text.to_lower().begins_with(prefix)) {
			_go_to_item(i);
			accept_event();
			return true;
		}
	}
	return false;
}

void ItemList::_move_up() {
	if (!search_string.is_empty()) {
		if (_try_jump_to_match(current - 1, -1)) {
			return;
		}
		search_string = "";
	}
	if (current >= current_columns) {
		_step_to(_next_selectable(current - current_columns, -current_columns));
	}
}

void ItemList::_move_down() {
	if (!search_string.is_empty()) {
		if (_try_jump_to_match(current + 1, 1)) {
			return;
		}
		search_string = "";
	}
	if (current < items.size() - current_columns) {
		_step_to(_next_selectable(current + current_columns, current_columns));
	}
}

void ItemList::_move_left() {
	search_string = "";
	if (current % current_columns != 0) {
		_step_to(_next_in_row(current - 1, -1));
	}
}

void ItemList::_move_right() {
	search_string = "";
	if (current % current_columns != (current_columns - 1) && current + 1 < items.size()) {
		_step_to(_next_in_row(current + 1, 1));
	}
}

// Goes four rows, or as far short of that as there is a selectable item.
void ItemList::_jump_page(int in_direction) {
	search_string = "";
	for (int rows = 4; rows > 0; rows--) {
		// Unlimited columns is INT32_MAX, so the sum needs 64 bits.
		const int64_t index = current + int64_t(current_columns) * rows * in_direction;
		if (index >= 0 && index < items.size() && _can_select(index)) {
			_go_to_item(index);
			accept_event();
			return;
		}
	}
}

bool ItemList::_try_extend_selection(const Ref<InputEvent> &in_event, const StringName &in_action, int in_to) {
	const Ref<InputEventKey> key = in_event;
	if (select_mode != SELECT_MULTI || !in_event->is_action(in_action, false) || key.is_null() || !key->is_shift_pressed()) {
		return false;
	}
	_shift_range_select(current, in_to);
	accept_event();
	return true;
}

bool ItemList::_try_open_item_menu(const Ref<InputEvent> &in_event) {
	if (!in_event->is_action("ui_menu", true) || current == -1 || !allow_rmb_select) {
		return false;
	}
	if (!items[current].disabled) {
		emit_signal(CACHED_NAME("item_clicked"), current, get_item_rect(current).position, MouseButton::RIGHT);
		accept_event();
	}
	return true;
}

bool ItemList::_try_vertical_action(const Ref<InputEvent> &in_event) {
	if (_try_extend_selection(in_event, "ui_up", MAX(current - max_columns, 0))) {
		return true;
	}
	if (in_event->is_action_just_pressed_or_echo("ui_up", true)) {
		_move_up();
		return true;
	}
	if (_try_extend_selection(in_event, "ui_down", MIN(current + max_columns, items.size() - 1))) {
		return true;
	}
	if (in_event->is_action_just_pressed_or_echo("ui_down", true)) {
		_move_down();
		return true;
	}
	if (in_event->is_action("ui_page_up", true)) {
		_jump_page(-1);
		return true;
	}
	if (in_event->is_action("ui_page_down", true)) {
		_jump_page(1);
		return true;
	}
	return false;
}

bool ItemList::_try_horizontal_action(const Ref<InputEvent> &in_event) {
	if (_try_extend_selection(in_event, "ui_left", MAX(current - 1, 0))) {
		return true;
	}
	if (in_event->is_action_just_pressed_or_echo("ui_left", true)) {
		_move_left();
		return true;
	}
	if (_try_extend_selection(in_event, "ui_right", MIN(current + 1, items.size() - 1))) {
		return true;
	}
	if (in_event->is_action_just_pressed_or_echo("ui_right", true)) {
		_move_right();
		return true;
	}
	return false;
}

void ItemList::_toggle_current() {
	if (current < 0 || current >= items.size()) {
		return;
	}
	if (_can_select(current) && !items[current].selected) {
		select(current, false);
		_play_select_sound(current);
		emit_signal(CACHED_NAME("multi_selected"), current, true);
	} else if (items[current].selected) {
		deselect(current);
		_play_select_sound(current);
		emit_signal(CACHED_NAME("multi_selected"), current, false);
	}
}

void ItemList::_activate_current() {
	search_string = "";
	if (current >= 0 && current < items.size() && !items[current].disabled) {
		_play_select_sound(current);
		emit_signal(CACHED_NAME("item_activated"), current);
	}
}

// Searches on from the current item, wrapping round to the one before it.
int ItemList::_find_typed_match() const {
	const int count = items.size();
	if (current >= count) {
		return -1;
	}
	for (int step = 1; step <= count; step++) {
		int index = current + step;
		if (index >= count) {
			if (current <= 0) {
				break;
			}
			index -= count;
		}
		if (index == current) {
			break;
		}
		if (items[index].text.findn(search_string) == 0) {
			return index;
		}
	}
	return -1;
}

void ItemList::_search_by_typing(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> key = in_event;
	if (!allow_search || key.is_null() || !key->get_unicode()) {
		return;
	}
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	if (now - search_time_msec > _search_interval_msec()) {
		search_string = "";
	}
	search_time_msec = now;

	// Repeating one letter keeps the search, so it steps through matches.
	const String typed = String::chr(key->get_unicode());
	if (typed != search_string) {
		search_string += typed;
	}

	const int found = _find_typed_match();
	if (found >= 0) {
		play_theme_sound(theme_cache.focus_sound);
		_go_to_item(found);
	}
}

void ItemList::_handle_action(const Ref<InputEvent> &in_event) {
	if (_try_open_item_menu(in_event) || _try_vertical_action(in_event) || _try_horizontal_action(in_event)) {
		return;
	}
	if (in_event->is_action("ui_cancel", true)) {
		search_string = "";
	} else if (in_event->is_action("ui_select", true) && (select_mode == SELECT_MULTI || select_mode == SELECT_TOGGLE)) {
		_toggle_current();
	} else if (in_event->is_action("ui_accept", true)) {
		_activate_current();
	} else {
		_search_by_typing(in_event);
	}
}

void ItemList::_pan_by_gesture(const Ref<InputEvent> &in_event) {
	const Ref<InputEventPanGesture> pan = in_event;
	if (pan.is_null()) {
		return;
	}
	scroll_bar_v->set_value(scroll_bar_v->get_value() + pan->get_delta().y);
	scroll_bar_h->set_value(scroll_bar_h->get_value() + pan->get_delta().x);
}

void ItemList::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	const double start_v = scroll_bar_v->get_value();
	const double start_h = scroll_bar_h->get_value();
	const Ref<InputEventMouseMotion> motion = in_event;
	const Ref<InputEventMouseButton> button = in_event;
	const Ref<InputEventKey> key = in_event;

	// A drag after a press inside a selection keeps the selection.
	if (defer_select_single >= 0 && motion.is_valid()) {
		defer_select_single = -1;
		return;
	}
	if (key.is_valid() && key->get_keycode() == Key::SHIFT && !key->is_pressed()) {
		shift_anchor = -1;
	}
	if (_try_finish_deferred_select(button)) {
		return;
	}
	if (motion.is_valid()) {
		_hover_item_at(motion->get_position());
	}

	const bool pressed_button = button.is_valid() && button->is_pressed();
	if (pressed_button && _try_press_item(button)) {
		return;
	}
	const bool wheeled = pressed_button && _try_scroll_with_wheel(button);

	if (in_event->is_pressed() && items.size() > 0) {
		_handle_action(in_event);
	}
	_pan_by_gesture(in_event);

	// The wheel is only used up if it scrolled this list.
	if (wheeled && (scroll_bar_v->get_value() != start_v || scroll_bar_h->get_value() != start_h)) {
		accept_event();
	}
}

void ItemList::ensure_current_is_visible() {
	ensure_selected_visible = true;
	queue_redraw();
}

static void _center_bar_on(ScrollBar *in_bar, real_t in_start, real_t in_length) {
	const int view_from = in_bar->get_value();
	const int view_to = view_from + in_bar->get_page();
	const int item_center = in_start + in_length / 2;
	const int offset = item_center - (view_from + view_to) / 2;
	in_bar->set_value(in_bar->get_value() + offset);
}

void ItemList::center_on_current(bool in_center_verically, bool in_center_horizontally) {
	if (current < 0 || current >= items.size()) {
		return;
	}
	RETURN_IF_MSG(!in_center_verically && !in_center_horizontally, "At least one of the parameters must be true.");

	const Rect2 area = items[current].rect_cache;
	if (in_center_verically) {
		_center_bar_on(scroll_bar_v, area.position.y, area.size.y);
	}
	if (in_center_horizontally) {
		_center_bar_on(scroll_bar_h, area.position.x, area.size.x);
	}
}

// The largest rect of the same shape that fits, centered, in whole pixels.
static Rect2 _fit_inside(Size2 in_shape, Size2 in_box) {
	int width = in_shape.width * in_box.height / in_shape.height;
	int height = in_box.height;
	if (width > in_box.width) {
		width = in_box.width;
		height = in_shape.height * width / in_shape.width;
	}
	const int left = (in_box.width - width) / 2;
	const int top = (in_box.height - height) / 2;
	return Rect2(left, top, width, height);
}

// Scrolls only as far as it takes to show the span.
static void _scroll_to_show(ScrollBar *in_bar, real_t in_start, real_t in_length) {
	const int view_from = in_bar->get_value();
	const int view_to = view_from + in_bar->get_page();
	if (in_start < view_from) {
		in_bar->set_value(in_start);
	} else if (in_start + in_length > view_to) {
		in_bar->set_value(in_start + in_length - (view_to - view_from));
	}
}

static void _scroll_by_unit(ScrollBar *in_bar, const Variant &in_unit, double in_direction) {
	const bool one_item = (AccessibilitySystemEnums::AccessibilityScrollUnit)in_unit == AccessibilitySystemEnums::SCROLL_UNIT_ITEM;
	const double step = one_item ? in_bar->get_page() / 4 : in_bar->get_page();
	in_bar->set_value(in_bar->get_value() + in_direction * step);
}

RID ItemList::get_focused_accessibility_element() const {
	return current == -1 ? get_accessibility_element() : items[current].accessibility_item_element;
}

void ItemList::_accessibility_action_scroll_set(const Variant &in_data_arg) {
	const Point2 &pos = in_data_arg;
	scroll_bar_h->set_value(pos.x);
	scroll_bar_v->set_value(pos.y);
}

void ItemList::_accessibility_action_scroll_up(const Variant &in_data_arg) {
	_scroll_by_unit(scroll_bar_v, in_data_arg, -1);
}

void ItemList::_accessibility_action_scroll_down(const Variant &in_data_arg) {
	_scroll_by_unit(scroll_bar_v, in_data_arg, 1);
}

void ItemList::_accessibility_action_scroll_left(const Variant &in_data_arg) {
	_scroll_by_unit(scroll_bar_h, in_data_arg, -1);
}

void ItemList::_accessibility_action_scroll_right(const Variant &in_data_arg) {
	_scroll_by_unit(scroll_bar_h, in_data_arg, 1);
}

void ItemList::_accessibility_action_scroll_into_view(const Variant &in_data_arg, int in_index) {
	RETURN_IF_BAD_INDEX(in_index, items.size());

	const Rect2 area = items[in_index].rect_cache;
	_scroll_to_show(scroll_bar_v, area.position.y, area.size.y);
	_scroll_to_show(scroll_bar_h, area.position.x, area.size.x);
}

void ItemList::_accessibility_action_focus(const Variant &in_data_arg, int in_index) {
	select(in_index);
}

void ItemList::_accessibility_action_blur(const Variant &in_data_arg, int in_index) {
	deselect(in_index);
}

void ItemList::_forget_accessibility_elements() {
	for (int i = 0; i < items.size(); i++) {
		items.write[i].accessibility_item_element = RID();
	}
	accessibility_scroll_element = RID();
}

void ItemList::_update_accessibility() {
	const RID list = get_accessibility_element();
	RETURN_IF(list.is_null());

	force_update_list_size();
	_describe_accessibility_list(list);
	_place_accessibility_scroller(list);
	for (int i = 0; i < items.size(); i++) {
		_update_accessibility_item(i);
	}
	prev_hovered = -1;
}

void ItemList::_describe_accessibility_list(const RID &in_list) {
	AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
	accessibility->update_set_role(in_list, AccessibilitySystemEnums::AccessibilityRole::ROLE_LIST_BOX);
	accessibility->update_set_list_item_count(in_list, items.size());
	accessibility->update_set_flag(in_list, AccessibilitySystemEnums::AccessibilityFlags::FLAG_MULTISELECTABLE, select_mode == SELECT_MULTI);
	accessibility->update_add_action(in_list, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_DOWN, member_callable(this, &ItemList::_accessibility_action_scroll_down));
	accessibility->update_add_action(in_list, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_UP, member_callable(this, &ItemList::_accessibility_action_scroll_up));
	accessibility->update_add_action(in_list, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_LEFT, member_callable(this, &ItemList::_accessibility_action_scroll_left));
	accessibility->update_add_action(in_list, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_RIGHT, member_callable(this, &ItemList::_accessibility_action_scroll_right));
	accessibility->update_add_action(in_list, AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_SCROLL_OFFSET, member_callable(this, &ItemList::_accessibility_action_scroll_set));
}

// The items sit under one child element that moves with the scroll bars.
void ItemList::_place_accessibility_scroller(const RID &in_list) {
	AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
	if (accessibility_scroll_element.is_null()) {
		accessibility_scroll_element = accessibility->create_sub_element(in_list, AccessibilitySystemEnums::AccessibilityRole::ROLE_CONTAINER);
	}
	Transform2D scrolled;
	scrolled.set_origin(Vector2i(-scroll_bar_h->get_value(), -scroll_bar_v->get_value()));
	accessibility->update_set_transform(accessibility_scroll_element, scrolled);
	accessibility->update_set_bounds(accessibility_scroll_element, Rect2(0, 0, scroll_bar_h->get_max(), scroll_bar_v->get_max()));
}

void ItemList::_update_accessibility_item(int in_idx_arg) {
	AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
	const Item &item = items.write[in_idx_arg];

	if (item.accessibility_item_element.is_null()) {
		item.accessibility_item_element = accessibility->create_sub_element(accessibility_scroll_element, AccessibilitySystemEnums::AccessibilityRole::ROLE_LIST_BOX_OPTION);
		item.accessibility_item_dirty = true;
	}
	if (!item.accessibility_item_dirty && in_idx_arg != hovered && in_idx_arg != prev_hovered) {
		return;
	}
	const RID element = item.accessibility_item_element;
	accessibility->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_INTO_VIEW, member_callable(this, &ItemList::_accessibility_action_scroll_into_view).bind(in_idx_arg));
	accessibility->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_FOCUS, member_callable(this, &ItemList::_accessibility_action_focus).bind(in_idx_arg));
	accessibility->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_BLUR, member_callable(this, &ItemList::_accessibility_action_blur).bind(in_idx_arg));

	accessibility->update_set_list_item_index(element, in_idx_arg);
	accessibility->update_set_list_item_level(element, 0);
	accessibility->update_set_list_item_selected(element, item.selected);
	accessibility->update_set_name(element, item.xl_text);
	accessibility->update_set_flag(element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_DISABLED, item.disabled);
	if (item.tooltip_enabled) {
		accessibility->update_set_tooltip(element, item.tooltip);
	}
	const Rect2 area = get_item_rect(in_idx_arg);
	accessibility->update_set_bounds(element, Rect2(area.position, area.size));
	item.accessibility_item_dirty = false;
}

void ItemList::_retranslate_items() {
	for (int i = 0; i < items.size(); i++) {
		items.write[i].xl_text = _atr(i, items[i].text);
	}
}

void ItemList::_reshape_items() {
	for (int i = 0; i < items.size(); i++) {
		_shape_text(i);
	}
	_request_layout();
}

// A themed margin below zero means the panel's own margin.
int ItemList::_scroll_bar_margin(int in_themed, Side in_side) const {
	return in_themed < 0 ? int(theme_cache.panel_style->get_margin(in_side)) : in_themed;
}

void ItemList::_place_scroll_bars() {
	const Size2 below = scroll_bar_h->is_visible() ? scroll_bar_h->get_bound_minimum_size() : Size2();
	const Size2 beside = scroll_bar_v->is_visible() ? scroll_bar_v->get_bound_minimum_size() : Size2();
	const int left = _scroll_bar_margin(theme_cache.scrollbar_margin_left, SIDE_LEFT);
	const int right = _scroll_bar_margin(theme_cache.scrollbar_margin_right, SIDE_RIGHT);
	const int top = _scroll_bar_margin(theme_cache.scrollbar_margin_top, SIDE_TOP);
	const int bottom = _scroll_bar_margin(theme_cache.scrollbar_margin_bottom, SIDE_BOTTOM);

	scroll_bar_v->set_anchor_and_offset(SIDE_LEFT, ANCHOR_END, -beside.width - right);
	scroll_bar_v->set_anchor_and_offset(SIDE_RIGHT, ANCHOR_END, -right);
	scroll_bar_v->set_anchor_and_offset(SIDE_TOP, ANCHOR_BEGIN, top);
	scroll_bar_v->set_anchor_and_offset(SIDE_BOTTOM, ANCHOR_END, -below.height - bottom);

	scroll_bar_h->set_anchor_and_offset(SIDE_LEFT, ANCHOR_BEGIN, left);
	scroll_bar_h->set_anchor_and_offset(SIDE_RIGHT, ANCHOR_END, -right - beside.width);
	scroll_bar_h->set_anchor_and_offset(SIDE_TOP, ANCHOR_END, -below.height - bottom);
	scroll_bar_h->set_anchor_and_offset(SIDE_BOTTOM, ANCHOR_END, -bottom);
}

// Done before drawing, so the frame shows the scrolled position.
void ItemList::_reveal_current_item() {
	if (ensure_selected_visible && current >= 0 && current < items.size()) {
		const Rect2 area = items[current].rect_cache;
		_scroll_to_show(scroll_bar_v, area.position.y, area.size.y);
		_scroll_to_show(scroll_bar_h, area.position.x, area.size.x);
	}
	ensure_selected_visible = false;
}

ItemList::DrawFrame ItemList::_draw_frame() const {
	DrawFrame frame;
	frame.rtl = is_layout_rtl();
	frame.size = get_size();
	frame.origin = theme_cache.panel_style->get_offset();
	frame.origin.y -= int(scroll_bar_v->get_value());
	if (frame.rtl) {
		frame.origin.x += int(scroll_bar_h->get_value());
	} else {
		frame.origin.x -= int(scroll_bar_h->get_value());
	}
	// Without wrapping, rows run past the control by the scrollable width.
	if (!wraparound_items) {
		frame.size.width += (scroll_bar_h->get_max() - scroll_bar_h->get_page());
	}
	frame.clip = Rect2(-frame.origin, frame.size);
	frame.item_width = _get_available_item_width();
	return frame;
}

void ItemList::_draw_separators(const DrawFrame &in_frame) {
	// Icons on top read as a grid, which takes no lines.
	if (icon_mode == ICON_MODE_TOP) {
		return;
	}
	const real_t margin = theme_cache.panel_style->get_margin(SIDE_LEFT);
	for (int i = separators.span().bisect(in_frame.clip.position.y, true); i < separators.size(); i++) {
		if (separators[i] > in_frame.clip.position.y + in_frame.clip.size.y) {
			break;
		}
		const int y = in_frame.origin.y + separators[i];
		if (in_frame.rtl) {
			draw_line(Vector2(in_frame.size.width - margin - in_frame.item_width, y), Vector2(in_frame.size.width - margin, y), theme_cache.guide_color);
		} else {
			draw_line(Vector2(margin, y), Vector2(in_frame.item_width + margin, y), theme_cache.guide_color);
		}
	}
}

// The first item of the first row that reaches below the given height.
int ItemList::_first_item_below(real_t in_top) const {
	int low = 0;
	int high = items.size();
	while (low < high) {
		const int middle = (low + high) / 2;
		const Rect2 &area = items[middle].rect_cache;
		if (area.position.y + area.size.y < in_top) {
			low = middle + 1;
		} else {
			high = middle;
		}
	}
	return low;
}

void ItemList::_draw_items(const DrawFrame &in_frame) {
	Rect2 cursor_area;
	for (int i = _first_item_below(in_frame.clip.position.y); i < items.size(); i++) {
		Rect2 area = items[i].rect_cache;
		if (area.position.y > in_frame.clip.position.y + in_frame.clip.size.y) {
			break;
		}
		if (!in_frame.clip.intersects(area)) {
			continue;
		}
		if (current_columns == 1) {
			area.size.width = in_frame.item_width - area.position.x;
		}
		_draw_item(in_frame, i, area);
		if (i == current && select_mode != SELECT_SINGLE) {
			cursor_area = area;
		}
	}
	// Drawn last, so that no later item covers its border.
	if (cursor_area.size != Size2()) {
		_draw_cursor(in_frame, cursor_area);
	}
}

void ItemList::_draw_cursor(const DrawFrame &in_frame, Rect2 in_area) {
	in_area.position += in_frame.origin;
	if (in_frame.rtl) {
		in_area.position.x = in_frame.size.width - in_area.position.x - in_area.size.x;
	}
	draw_style_box(has_focus(true) ? theme_cache.cursor_focus_style : theme_cache.cursor_style, in_area);
}

void ItemList::_draw_item(const DrawFrame &in_frame, int in_idx_arg, const Rect2 &in_area) {
	const Item &item = items[in_idx_arg];
	Rect2 background = in_area;
	background.position += in_frame.origin;
	if (in_frame.rtl) {
		background.position.x = in_frame.size.width - in_area.position.x - background.size.x - theme_cache.panel_style->get_margin(SIDE_LEFT) - int(scroll_bar_h->get_value());
	}
	if (item.custom_bg.a > 0.001f) {
		draw_rect(background, item.custom_bg);
	}
	const Ref<StyleBox> style = _item_style(in_idx_arg);
	if (style.is_valid()) {
		draw_style_box(style, background);
	}

	const Size2 icon_size = item.icon.is_valid() ? _shown_icon_size(item) : Size2();
	_draw_item_art(in_frame, in_idx_arg, icon_size);
	if (!item.text.is_empty()) {
		_draw_item_text(in_frame, in_idx_arg, icon_size);
	}
}

// Empty when the item takes no background of its own.
Ref<StyleBox> ItemList::_item_style(int in_idx_arg) const {
	const bool under_pointer = hovered == in_idx_arg;
	const bool selected = items[in_idx_arg].selected;
	if (items[in_idx_arg].disabled) {
		return under_pointer ? theme_cache.disabled_hovered_style : theme_cache.disabled_style;
	}
	const bool focused = has_focus(true);
	if (under_pointer && selected) {
		return focused ? theme_cache.hovered_selected_focus_style : theme_cache.hovered_selected_style;
	}
	if (under_pointer) {
		return theme_cache.hovered_style;
	}
	if (selected) {
		return focused ? theme_cache.selected_focus_style : theme_cache.selected_style;
	}
	return Ref<StyleBox>();
}

Color ItemList::_item_text_color(int in_idx_arg) const {
	const Item &item = items[in_idx_arg];
	const bool under_pointer = hovered == in_idx_arg;
	if (item.custom_fg != Color()) {
		return item.custom_fg;
	}
	if (item.disabled) {
		return under_pointer ? theme_cache.font_disabled_hovered_color : theme_cache.font_disabled_color;
	}
	if (item.selected) {
		return under_pointer ? theme_cache.font_hovered_selected_color : theme_cache.font_selected_color;
	}
	return under_pointer ? theme_cache.font_hovered_color : theme_cache.font_color;
}

Size2 ItemList::_shown_icon_size(const Item &in_item) const {
	if (fixed_icon_size.x > 0 && fixed_icon_size.y > 0) {
		return fixed_icon_size * icon_scale;
	}
	return in_item.get_icon_size() * icon_scale;
}

// The icon and its tag. A grid lets a subclass draw around them.
void ItemList::_draw_item_art(const DrawFrame &in_frame, int in_idx_arg, const Size2 &in_icon_size) {
	const Item &item = items[in_idx_arg];
	const bool grid = icon_mode == ICON_MODE_TOP;
	const ItemTile tile = grid ? _item_tile(in_frame, in_idx_arg, in_icon_size) : ItemTile();
	if (grid) {
		_draw_tile_backdrop(tile);
	}
	if (item.icon.is_valid()) {
		_draw_item_icon(in_frame, item, in_icon_size);
	}
	if (!item.tag_icon.is_valid()) {
		return;
	}
	if (grid) {
		_draw_tile_badge(tile, item.tag_icon, _tag_target(in_frame, item));
	} else {
		draw_texture_rect(item.tag_icon, _tag_target(in_frame, item));
	}
}

ItemList::ItemTile ItemList::_item_tile(const DrawFrame &in_frame, int in_idx_arg, const Size2 &in_icon_size) const {
	const Item &item = items[in_idx_arg];
	ItemTile tile;
	tile.index = in_idx_arg;
	tile.icon_box = _icon_box(in_frame, item, in_icon_size);
	tile.label_box = _label_box_below(in_frame, item, _label_offset(item, in_icon_size));
	if (in_frame.rtl) {
		tile.icon_box = _mirrored(in_frame, tile.icon_box);
		tile.label_box = _mirrored(in_frame, tile.label_box);
	}
	return tile;
}

Rect2 ItemList::_mirrored(const DrawFrame &in_frame, Rect2 in_rect) const {
	in_rect.position.x = in_frame.size.width - in_rect.position.x - in_rect.size.x;
	return in_rect;
}

// The space an icon has, before the texture is fitted into it.
Rect2 ItemList::_icon_box(const DrawFrame &in_frame, const Item &in_item, const Size2 &in_icon_size) const {
	Point2 position = in_item.rect_cache.position + in_frame.origin;
	if (icon_mode == ICON_MODE_TOP) {
		position.y += MAX(theme_cache.v_separation, 0) / 2;
		position.x += Math::floor((in_item.rect_cache.size.width - in_icon_size.width) / 2);
	} else {
		position.x += MAX(theme_cache.h_separation, 0) / 2;
		position.y += Math::floor((in_item.rect_cache.size.height - in_icon_size.height) / 2);
	}
	return Rect2(position, in_icon_size);
}

Rect2 ItemList::_icon_target(const DrawFrame &in_frame, const Item &in_item, const Size2 &in_icon_size) const {
	Rect2 target = _icon_box(in_frame, in_item, in_icon_size);
	// A fixed size is a box, and the texture keeps its shape inside it.
	if (fixed_icon_size.x > 0 && fixed_icon_size.y > 0) {
		const Rect2 fitted = _fit_inside(in_item.get_icon_size() * icon_scale, in_icon_size);
		target.position += fitted.position;
		target.size = fitted.size;
	}
	// The texture is turned as it is drawn, so the rect is turned first.
	if (in_item.icon_transposed) {
		target.size = Size2(target.size.y, target.size.x);
	}
	return in_frame.rtl ? _mirrored(in_frame, target) : target;
}

void ItemList::_draw_item_icon(const DrawFrame &in_frame, const Item &in_item, const Size2 &in_icon_size) {
	Color tint = in_item.icon_modulate;
	if (in_item.disabled) {
		tint.a *= 0.5;
	}
	const bool whole_texture = in_item.icon_region.size.x == 0 || in_item.icon_region.size.y == 0;
	const Rect2 source = whole_texture ? Rect2(Vector2(), in_item.icon->get_size()) : Rect2(in_item.icon_region);
	draw_texture_rect_region(in_item.icon, _icon_target(in_frame, in_item, in_icon_size), source, tint, in_item.icon_transposed);
}

Rect2 ItemList::_tag_target(const DrawFrame &in_frame, const Item &in_item) const {
	const bool fixed = fixed_tag_icon_size.x > 0 && fixed_tag_icon_size.y > 0;
	const Size2 size = fixed ? fixed_tag_icon_size : in_item.tag_icon->get_size();
	Point2 position = in_item.rect_cache.position + in_frame.origin;
	position.x += MAX(theme_cache.h_separation, 0) / 2;
	position.y += MAX(theme_cache.v_separation, 0) / 2;
	const Rect2 target(position, size);
	return in_frame.rtl ? _mirrored(in_frame, target) : target;
}

void ItemList::_draw_item_text(const DrawFrame &in_frame, int in_idx_arg, const Size2 &in_icon_size) {
	const Item &item = items[in_idx_arg];
	const Vector2 offset = _label_offset(item, in_icon_size);
	if (_wraps_text()) {
		_draw_text_below_icon(in_frame, item, offset, _item_text_color(in_idx_arg));
	} else {
		_draw_text_beside_icon(in_frame, item, offset, in_icon_size, _item_text_color(in_idx_arg));
	}
}

// The label starts past the icon: under it, or beside it.
Vector2 ItemList::_label_offset(const Item &in_item, const Size2 &in_icon_size) const {
	if (!in_item.icon.is_valid()) {
		return Vector2();
	}
	if (icon_mode == ICON_MODE_TOP) {
		return Vector2(0, in_icon_size.height + theme_cache.icon_margin);
	}
	return Vector2(in_icon_size.width + theme_cache.icon_margin, 0);
}

Rect2 ItemList::_label_box_below(const DrawFrame &in_frame, const Item &in_item, Vector2 in_offset) const {
	in_offset.y += MAX(theme_cache.v_separation, 0) / 2;
	in_offset.x += MAX(theme_cache.h_separation, 0) / 2;

	float width = in_item.rect_cache.size.width - in_offset.x * 2;
	if (wraparound_items && width + in_offset.x > in_frame.item_width) {
		width = in_frame.item_width - in_offset.x;
		width = MAX(1, width);
	}
	in_item.text_buf->set_width(width);

	in_offset += in_frame.origin;
	in_offset += in_item.rect_cache.position;
	return Rect2(in_offset, Size2(width, in_item.text_buf->get_size().y));
}

void ItemList::_draw_text_below_icon(const DrawFrame &in_frame, const Item &in_item, Vector2 in_offset, const Color &in_color) {
	in_item.text_buf->set_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	Rect2 box = _label_box_below(in_frame, in_item, in_offset);
	if (in_frame.rtl) {
		box = _mirrored(in_frame, box);
	}
	_draw_text_outline(in_item, box.position);
	in_item.text_buf->draw(get_canvas_item(), box.position, in_color);
}

void ItemList::_draw_text_beside_icon(const DrawFrame &in_frame, const Item &in_item, Vector2 in_offset, const Size2 &in_icon_size, const Color &in_color) {
	in_offset.y += (in_item.rect_cache.size.height - in_item.text_buf->get_size().y) / 2;
	in_offset.x += MAX(theme_cache.h_separation, 0) / 2;
	const real_t inset = in_offset.x;
	in_offset += in_frame.origin;
	in_offset += in_item.rect_cache.position;

	float width = in_item.rect_cache.size.width - inset;
	if (wraparound_items && in_item.rect_cache.size.width > in_frame.item_width) {
		width -= in_item.rect_cache.size.width - in_frame.item_width;
		width = MAX(1, width);
	}
	in_item.text_buf->set_width(width);

	if (in_frame.rtl) {
		in_offset.x = in_frame.size.width - in_item.rect_cache.size.width + in_icon_size.x - in_offset.x + (MAX(theme_cache.h_separation, 0) / 2);
		if (in_item.icon.is_valid()) {
			in_offset.x += theme_cache.icon_margin;
		}
		if (wraparound_items) {
			in_offset.x += MAX(in_item.rect_cache.size.width - in_frame.item_width, 0);
		}
		in_item.text_buf->set_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	} else {
		in_item.text_buf->set_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	}

	_draw_text_outline(in_item, in_offset);
	if (_has_text_room(in_frame, in_item, in_icon_size)) {
		in_item.text_buf->draw(get_canvas_item(), in_offset, in_color);
	}
}

// False when the icon leaves a column or the control no width for the label.
bool ItemList::_has_text_room(const DrawFrame &in_frame, const Item &in_item, const Size2 &in_icon_size) const {
	if (fixed_column_width > 0) {
		return in_item.rect_cache.size.width - in_icon_size.x - MAX(theme_cache.h_separation, 0) > 0;
	}
	if (wraparound_items) {
		return in_frame.item_width - in_icon_size.x - MAX(theme_cache.h_separation, 0) - int(scroll_bar_h->get_value()) > 0;
	}
	return true;
}

void ItemList::_draw_text_outline(const Item &in_item, const Vector2 &in_position) {
	if (theme_cache.font_outline_size > 0 && theme_cache.font_outline_color.a > 0) {
		in_item.text_buf->draw_outline(get_canvas_item(), in_position, theme_cache.font_outline_size, theme_cache.font_outline_color);
	}
}

// Shades the edges that have more of the list beyond them.
void ItemList::_draw_scroll_hints() {
	if (scroll_hint_mode == SCROLL_HINT_MODE_DISABLED) {
		return;
	}
	const Size2 size = get_size();
	const float value = scroll_bar_v->get_value();
	const bool more_above = value > 1;
	const bool more_below = value < (scroll_bar_v->get_max() - scroll_bar_v->get_page() - 1);
	if (!more_above && !more_below) {
		return;
	}
	const int height = theme_cache.scroll_hint->get_height();
	if (scroll_hint_mode != SCROLL_HINT_MODE_BOTTOM && more_above) {
		draw_texture_rect(theme_cache.scroll_hint, Rect2(Point2(), Size2(size.width, height)), tile_scroll_hint, theme_cache.scroll_hint_color);
	}
	if (scroll_hint_mode != SCROLL_HINT_MODE_TOP && more_below) {
		draw_texture_rect(theme_cache.scroll_hint, Rect2(Point2(0, size.height - height), Size2(size.width, -height)), tile_scroll_hint, theme_cache.scroll_hint_color);
	}
}

void ItemList::_draw_focus_outline(Size2 in_size) {
	if (!has_focus(true)) {
		return;
	}
	RenderingSystem::get_singleton()->canvas_item_add_clip_ignore(get_canvas_item(), true);
	in_size.x -= (scroll_bar_h->get_max() - scroll_bar_h->get_page());
	draw_style_box(theme_cache.focus_style, Rect2(Point2(), in_size));
	RenderingSystem::get_singleton()->canvas_item_add_clip_ignore(get_canvas_item(), false);
}

void ItemList::_draw_list() {
	force_update_list_size();
	_place_scroll_bars();
	draw_style_box(theme_cache.panel_style, Rect2(Point2(), get_size()));
	_reveal_current_item();

	const DrawFrame frame = _draw_frame();
	_draw_separators(frame);
	_draw_items(frame);
	_draw_scroll_hints();
	_draw_focus_outline(frame.size);
}

void ItemList::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_EXIT_STAGE:
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE:
			_forget_accessibility_elements();
			break;
		case NOTIFICATION_ACCESSIBILITY_UPDATE:
			_update_accessibility();
			break;
		case NOTIFICATION_RESIZED:
			shape_changed = true;
			queue_redraw();
			break;
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_THEME_CHANGED:
			_reshape_items();
			break;
		case NOTIFICATION_TRANSLATION_CHANGED:
			_retranslate_items();
			_reshape_items();
			break;
		case NOTIFICATION_DRAW:
			_draw_list();
			break;
	}
}

// The size an item's icon and label ask for. Wraps the label to a fixed
// column before measuring it.
Size2 ItemList::_measure_item(const Item &in_item) const {
	Size2 content;
	if (in_item.icon.is_valid()) {
		content = _shown_icon_size(in_item);
		if (!in_item.text.is_empty()) {
			if (icon_mode == ICON_MODE_TOP) {
				content.y += theme_cache.icon_margin;
			} else {
				content.x += theme_cache.icon_margin;
			}
		}
	}
	if (!in_item.text.is_empty()) {
		_add_label_size(in_item, content);
	}
	if (fixed_column_width > 0) {
		content.x = fixed_column_width;
	}
	return content;
}

void ItemList::_add_label_size(const Item &in_item, Size2 &io_content) const {
	in_item.text_buf->set_width(fixed_column_width ? fixed_column_width : -1);
	const Size2 label = in_item.text_buf->get_size();
	if (icon_mode != ICON_MODE_TOP) {
		io_content.y = MAX(io_content.y, label.height);
		io_content.x += label.width;
		return;
	}
	io_content.x = MAX(io_content.x, label.width);
	if (max_text_lines > 0) {
		io_content.y += label.height + theme_cache.line_separation * max_text_lines;
	} else {
		io_content.y += label.height;
	}
}

// Sizes every item and returns the widest content, before separation.
float ItemList::_size_items() {
	float widest = 0.0;
	for (int i = 0; i < items.size(); i++) {
		Size2 area = _measure_item(items[i]);
		widest = MAX(widest, area.x);
		area.y += MAX(theme_cache.v_separation, 0);
		area.x += MAX(theme_cache.h_separation, 0);

		Item &item = items.write[i];
		item.rect_cache.size = area;
		item.min_rect_cache.size = area;
		item.accessibility_item_dirty = true;
	}
	return widest;
}

void ItemList::_set_row_height(int in_last, int in_count, int in_height) {
	for (int i = in_last; i >= 0 && in_count > 0; i--, in_count--) {
		items.write[i].rect_cache.size.y = in_height;
	}
}

// Places items row by row. A pass that meets a row too wide stops there and
// lowers the column count for the next one.
ItemList::RowPass ItemList::_place_rows(int in_fit_width, float in_widest) {
	RowPass pass;
	Vector2 offset;
	separators.clear();

	for (int i = 0; i < items.size(); i++) {
		if (current_columns > 1 && items[i].rect_cache.size.width + offset.x > in_fit_width && !auto_width && wraparound_items) {
			current_columns = MAX(pass.open_columns, 1);
			pass.fits = false;
			break;
		}
		Item &item = items.write[i];
		if (same_column_width) {
			item.rect_cache.size.x = in_widest + MAX(theme_cache.h_separation, 0);
		}
		item.rect_cache.position = offset;
		item.column = pass.open_columns++;

		pass.row_height = MAX(pass.row_height, item.rect_cache.size.y);
		offset.x += item.rect_cache.size.x;
		pass.width = MAX(pass.width, offset.x);

		if (pass.open_columns == current_columns) {
			if (i < items.size() - 1) {
				separators.push_back(offset.y + pass.row_height);
			}
			_set_row_height(i, pass.open_columns, pass.row_height);
			offset = Vector2(0, offset.y + pass.row_height);
			pass.open_columns = 0;
			pass.row_height = 0;
		}
	}
	pass.row_top = offset.y;
	return pass;
}

ItemList::ScrollRange ItemList::_scroll_range(const Size2 &in_size, const RowPass &in_pass) const {
	const Size2 panel = theme_cache.panel_style->get_minimum_size();
	ScrollRange range;
	range.h_page = MAX(0, in_size.width - panel.width);
	if (!wraparound_items) {
		range.h_max = MAX(range.h_page, in_pass.width);
	}
	// The horizontal bar covers the bottom of the view, so the last row
	// would sit under it at full scroll if the page ignored the bar.
	range.v_page = MAX(0, in_size.height - panel.height);
	if (range.h_max > range.h_page) {
		range.v_page = MAX(0, range.v_page - scroll_bar_h->get_bound_minimum_size().height);
	}
	range.v_max = MAX(range.v_page, in_pass.row_top + in_pass.row_height);
	return range;
}

void ItemList::_apply_vertical_range(const ScrollRange &in_range, int in_bar_width) {
	scroll_bar_v->set_max(in_range.v_max);
	scroll_bar_v->set_page(in_range.v_page);
	if (in_range.v_max <= in_range.v_page) {
		scroll_bar_v->set_value(0);
		scroll_bar_v->hide();
		return;
	}
	auto_width_value += in_bar_width;
	scroll_bar_v->show();
	if (do_autoscroll_to_bottom) {
		scroll_bar_v->set_value(in_range.v_max);
	}
}

void ItemList::_apply_horizontal_range(const ScrollRange &in_range) {
	if (is_layout_rtl() && !wraparound_items) {
		scroll_bar_h->set_max(in_range.h_page);
		scroll_bar_h->set_min(-(in_range.h_max - in_range.h_page));
	} else {
		scroll_bar_h->set_max(in_range.h_max);
		scroll_bar_h->set_min(0);
	}
	scroll_bar_h->set_page(in_range.h_page);
	if (in_range.h_max <= in_range.h_page) {
		scroll_bar_h->set_value(0);
		scroll_bar_h->hide();
		return;
	}
	auto_height_value += scroll_bar_h->get_minimum_size().y;
	scroll_bar_h->show();
}

void ItemList::_apply_row_pass(const RowPass &in_pass) {
	_set_row_height(items.size() - 1, in_pass.open_columns, in_pass.row_height);
	const Size2 panel = theme_cache.panel_style->get_minimum_size();
	if (auto_height) {
		auto_height_value = in_pass.row_top + in_pass.row_height + panel.height;
	}
	if (auto_width) {
		auto_width_value = in_pass.width + panel.width;
	}
}

void ItemList::force_update_list_size() {
	if (!shape_changed) {
		return;
	}
	const int bar_width = scroll_bar_v->get_minimum_size().x;
	const Size2 size = get_size();
	const float widest = _size_items();

	int fit_width = size.x - theme_cache.panel_style->get_minimum_size().width;
	if (!wraparound_items) {
		fit_width += (scroll_bar_h->get_max() - scroll_bar_h->get_page());
	}
	current_columns = max_columns > 0 ? max_columns : 0x7FFFFFFF;

	while (true) {
		const RowPass pass = _place_rows(fit_width, widest);
		const ScrollRange range = _scroll_range(size, pass);
		if (range.v_page >= range.v_max || is_layout_rtl()) {
			fit_width -= bar_width;
		}
		if (pass.fits) {
			_apply_row_pass(pass);
			_apply_vertical_range(range, bar_width);
			_apply_horizontal_range(range);
			break;
		}
	}

	update_minimum_size();
	shape_changed = false;
}

void ItemList::_scroll_changed(double) {
	queue_redraw();
}

void ItemList::_mouse_exited() {
	if (hovered > -1) {
		prev_hovered = hovered;
		hovered = -1;
		queue_accessibility_update();
		queue_redraw();
	}
}

void ItemList::_shift_range_select(int in_from, int in_to) {
	RETURN_IF_BAD_INDEX(in_from, items.size());
	RETURN_IF_BAD_INDEX(in_to, items.size());

	if (shift_anchor == -1) {
		shift_anchor = in_from;
	}

	for (int i = 0; i < items.size(); i++) {
		if (i >= MIN(shift_anchor, in_to) && i <= MAX(shift_anchor, in_to)) {
			if (!is_selected(i)) {
				select(i, false);
				play_theme_sound(theme_cache.focus_sound);
				emit_signal(CACHED_NAME("multi_selected"), i, true);
			}
		} else if (is_selected(i)) {
			deselect(i);
			emit_signal(CACHED_NAME("multi_selected"), i, false);
		}
	}

	current = in_to;
	queue_redraw();
	ensure_current_is_visible();
}

int ItemList::_get_available_item_width() const {
	int width = get_size().width - theme_cache.panel_style->get_minimum_size().width;
	const int themed = theme_cache.scrollbar_margin_right;
	const real_t panel_margin = theme_cache.panel_style->get_margin(SIDE_RIGHT);
	if (!scroll_bar_v->is_visible()) {
		width -= MAX(0, themed - panel_margin);
		return width;
	}
	const int bar = scroll_bar_v->get_bound_minimum_size().width + theme_cache.scrollbar_h_separation;
	if (themed < 0) {
		return width - bar;
	}
	// The panel already keeps its own margin clear.
	const int taken = themed + bar;
	if (taken > panel_margin) {
		width -= taken - panel_margin;
	}
	return width;
}

String ItemList::_atr(int in_idx_arg, const String &in_text) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), atr(in_text));
	switch (items[in_idx_arg].auto_translate_mode) {
		case AUTO_TRANSLATE_MODE_INHERIT: {
			return atr(in_text);
		} break;
		case AUTO_TRANSLATE_MODE_ALWAYS: {
			return tr(in_text);
		} break;
		case AUTO_TRANSLATE_MODE_DISABLED: {
			return in_text;
		} break;
	}

	RETURN_VALUE_AFTER_ERROR_MSG(atr(in_text), "Unexpected auto translate mode: " + itos(items[in_idx_arg].auto_translate_mode));
}

// The area that answers to the pointer. The last column runs to the edge.
Rect2 ItemList::_hit_rect(int in_idx_arg) const {
	Rect2 area = items[in_idx_arg].rect_cache;
	if (in_idx_arg % current_columns == current_columns - 1) {
		if (is_layout_rtl()) {
			area.size.width = get_size().width - scroll_bar_h->get_value() + area.position.x;
		} else {
			area.size.width = get_size().width + scroll_bar_h->get_value() - area.position.x;
		}
	}
	return area;
}

int ItemList::get_item_at_position(const Point2 &in_pos_arg, bool in_exact) const {
	Vector2 point = in_pos_arg;
	point -= theme_cache.panel_style->get_offset();
	point.y += scroll_bar_v->get_value();
	point.x += scroll_bar_h->get_value();
	if (is_layout_rtl()) {
		point.x = get_size().width - in_pos_arg.x - scroll_bar_h->get_value() - theme_cache.panel_style->get_margin(SIDE_LEFT);
	}

	int closest = -1;
	float closest_distance = Math::INF;
	for (int i = 0; i < items.size(); i++) {
		const Rect2 area = _hit_rect(i);
		if (area.size.width < 0) {
			continue; // Off screen.
		}
		if (area.has_point(point)) {
			return i;
		}
		const float distance = area.distance_to(point);
		if (!in_exact && distance < closest_distance) {
			closest = i;
			closest_distance = distance;
		}
	}
	return closest;
}

bool ItemList::is_pos_at_end_of_items(const Point2 &in_pos_arg) const {
	if (items.is_empty()) {
		return true;
	}
	Vector2 point = in_pos_arg;
	point -= theme_cache.panel_style->get_offset();
	point.y += scroll_bar_v->get_value();

	const Rect2 last = items[items.size() - 1].rect_cache;
	return point.y > last.position.y + last.size.y;
}

String ItemList::get_tooltip(const Point2 &in_pos_arg) const {
	const int under = get_item_at_position(in_pos_arg, true);
	if (under != -1) {
		const Item &item = items[under];
		if (!item.tooltip_enabled) {
			return "";
		}
		if (!item.tooltip.is_empty()) {
			return item.tooltip;
		}
		if (!item.text.is_empty()) {
			return item.text;
		}
	}
	return Control::get_tooltip(in_pos_arg);
}

Entity::AutoTranslateMode ItemList::get_tooltip_auto_translate_mode_at(const Point2 &in_at) const {
	int closest = get_item_at_position(in_at, true);
	if (closest != -1) {
		return items[closest].auto_translate_mode;
	}
	return Control::get_tooltip_auto_translate_mode_at(in_at);
}

void ItemList::sort_items_by_text() {
	items.sort();
	_request_layout();

	// The current item follows the one selection to its new place.
	const Vector<int> selected = get_selected_items();
	if (select_mode == SELECT_SINGLE && !selected.is_empty()) {
		select(selected[0]);
	}
}

int ItemList::find_metadata(const Variant &in_metadata) const {
	for (int i = 0; i < items.size(); i++) {
		if (items[i].metadata == in_metadata) {
			return i;
		}
	}

	return -1;
}

void ItemList::set_allow_rmb_select(bool in_allow) {
	allow_rmb_select = in_allow;
}

bool ItemList::get_allow_rmb_select() const {
	return allow_rmb_select;
}

void ItemList::set_allow_reselect(bool in_allow) {
	allow_reselect = in_allow;
}

bool ItemList::get_allow_reselect() const {
	return allow_reselect;
}

void ItemList::set_allow_search(bool in_allow) {
	allow_search = in_allow;
}

bool ItemList::get_allow_search() const {
	return allow_search;
}

void ItemList::set_icon_scale(real_t in_scale) {
	RETURN_IF(!Math::is_finite(in_scale));

	if (icon_scale == in_scale) {
		return;
	}

	icon_scale = in_scale;
	queue_redraw();
	shape_changed = true;
}

real_t ItemList::get_icon_scale() const {
	return icon_scale;
}

Vector<int> ItemList::get_selected_items() {
	Vector<int> selected;
	for (int i = 0; i < items.size(); i++) {
		if (!items[i].selected) {
			continue;
		}
		selected.push_back(i);
		if (select_mode == SELECT_SINGLE) {
			break;
		}
	}
	return selected;
}

bool ItemList::is_anything_selected() {
	return !get_selected_items().is_empty();
}

Size2 ItemList::get_minimum_size() const {
	return Size2(auto_width ? auto_width_value : 0, auto_height ? auto_height_value : 0);
}

void ItemList::set_autoscroll_to_bottom(const bool in_enable) {
	do_autoscroll_to_bottom = in_enable;
}

void ItemList::set_auto_width(bool in_enable) {
	if (auto_width == in_enable) {
		return;
	}

	auto_width = in_enable;
	shape_changed = true;
	queue_accessibility_update();
	queue_redraw();
}

bool ItemList::has_auto_width() const {
	return auto_width;
}

void ItemList::set_auto_height(bool in_enable) {
	if (auto_height == in_enable) {
		return;
	}

	auto_height = in_enable;
	shape_changed = true;
	queue_accessibility_update();
	queue_redraw();
}

bool ItemList::has_auto_height() const {
	return auto_height;
}

void ItemList::set_text_overrun_behavior(TextSystem::OverrunBehavior in_behavior) {
	if (text_overrun_behavior != in_behavior) {
		text_overrun_behavior = in_behavior;
		for (int i = 0; i < items.size(); i++) {
			items.write[i].text_buf->set_text_overrun_behavior(in_behavior);
		}
		shape_changed = true;
		queue_redraw();
	}
}

TextSystem::OverrunBehavior ItemList::get_text_overrun_behavior() const {
	return text_overrun_behavior;
}

void ItemList::set_wraparound_items(bool in_enable) {
	if (wraparound_items == in_enable) {
		return;
	}

	wraparound_items = in_enable;
	shape_changed = true;
	queue_redraw();
}

bool ItemList::has_wraparound_items() const {
	return wraparound_items;
}

void ItemList::set_scroll_hint_mode(ScrollHintMode in_mode) {
	if (scroll_hint_mode == in_mode) {
		return;
	}

	scroll_hint_mode = in_mode;
	queue_redraw();
}

ItemList::ScrollHintMode ItemList::get_scroll_hint_mode() const {
	return scroll_hint_mode;
}

void ItemList::set_tile_scroll_hint(bool in_enable) {
	if (tile_scroll_hint == in_enable) {
		return;
	}

	tile_scroll_hint = in_enable;
	queue_redraw();
}

bool ItemList::is_scroll_hint_tiled() {
	return tile_scroll_hint;
}

bool ItemList::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (property_helper.property_set_value(in_name_arg, in_value)) {
		return true;
	}

	return false;
}

void ItemList::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_item", "text", "icon", "selectable"), &ItemList::add_item, DEFVAL(Variant()), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("add_icon_item", "icon", "selectable"), &ItemList::add_icon_item, DEFVAL(true));

	ClassRegistry::bind_method(D_METHOD("set_item_text", "idx", "text"), &ItemList::set_item_text);
	ClassRegistry::bind_method(D_METHOD("get_item_text", "idx"), &ItemList::get_item_text);

	ClassRegistry::bind_method(D_METHOD("set_item_icon", "idx", "icon"), &ItemList::set_item_icon);
	ClassRegistry::bind_method(D_METHOD("get_item_icon", "idx"), &ItemList::get_item_icon);

	ClassRegistry::bind_method(D_METHOD("set_item_text_direction", "idx", "direction"), &ItemList::set_item_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_item_text_direction", "idx"), &ItemList::get_item_text_direction);

	ClassRegistry::bind_method(D_METHOD("set_item_language", "idx", "language"), &ItemList::set_item_language);
	ClassRegistry::bind_method(D_METHOD("get_item_language", "idx"), &ItemList::get_item_language);

	ClassRegistry::bind_method(D_METHOD("set_item_auto_translate_mode", "idx", "mode"), &ItemList::set_item_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("get_item_auto_translate_mode", "idx"), &ItemList::get_item_auto_translate_mode);

	ClassRegistry::bind_method(D_METHOD("set_item_icon_transposed", "idx", "transposed"), &ItemList::set_item_icon_transposed);
	ClassRegistry::bind_method(D_METHOD("is_item_icon_transposed", "idx"), &ItemList::is_item_icon_transposed);

	ClassRegistry::bind_method(D_METHOD("set_item_icon_region", "idx", "rect"), &ItemList::set_item_icon_region);
	ClassRegistry::bind_method(D_METHOD("get_item_icon_region", "idx"), &ItemList::get_item_icon_region);

	ClassRegistry::bind_method(D_METHOD("set_item_icon_modulate", "idx", "modulate"), &ItemList::set_item_icon_modulate);
	ClassRegistry::bind_method(D_METHOD("get_item_icon_modulate", "idx"), &ItemList::get_item_icon_modulate);

	ClassRegistry::bind_method(D_METHOD("set_item_selectable", "idx", "selectable"), &ItemList::set_item_selectable);
	ClassRegistry::bind_method(D_METHOD("is_item_selectable", "idx"), &ItemList::is_item_selectable);

	ClassRegistry::bind_method(D_METHOD("set_item_disabled", "idx", "disabled"), &ItemList::set_item_disabled);
	ClassRegistry::bind_method(D_METHOD("is_item_disabled", "idx"), &ItemList::is_item_disabled);

	ClassRegistry::bind_method(D_METHOD("set_item_metadata", "idx", "metadata"), &ItemList::set_item_metadata);
	ClassRegistry::bind_method(D_METHOD("get_item_metadata", "idx"), &ItemList::get_item_metadata);

	ClassRegistry::bind_method(D_METHOD("set_item_custom_bg_color", "idx", "custom_bg_color"), &ItemList::set_item_custom_bg_color);
	ClassRegistry::bind_method(D_METHOD("get_item_custom_bg_color", "idx"), &ItemList::get_item_custom_bg_color);

	ClassRegistry::bind_method(D_METHOD("set_item_custom_fg_color", "idx", "custom_fg_color"), &ItemList::set_item_custom_fg_color);
	ClassRegistry::bind_method(D_METHOD("get_item_custom_fg_color", "idx"), &ItemList::get_item_custom_fg_color);

	ClassRegistry::bind_method(D_METHOD("get_item_rect", "idx", "expand"), &ItemList::get_item_rect, DEFVAL(true));

	ClassRegistry::bind_method(D_METHOD("set_item_tooltip_enabled", "idx", "enable"), &ItemList::set_item_tooltip_enabled);
	ClassRegistry::bind_method(D_METHOD("is_item_tooltip_enabled", "idx"), &ItemList::is_item_tooltip_enabled);

	ClassRegistry::bind_method(D_METHOD("set_item_tooltip", "idx", "tooltip"), &ItemList::set_item_tooltip);
	ClassRegistry::bind_method(D_METHOD("get_item_tooltip", "idx"), &ItemList::get_item_tooltip);

	ClassRegistry::bind_method(D_METHOD("select", "idx", "single"), &ItemList::select, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("deselect", "idx"), &ItemList::deselect);
	ClassRegistry::bind_method(D_METHOD("deselect_all"), &ItemList::deselect_all);

	ClassRegistry::bind_method(D_METHOD("is_selected", "idx"), &ItemList::is_selected);
	ClassRegistry::bind_method(D_METHOD("get_selected_items"), &ItemList::get_selected_items);

	ClassRegistry::bind_method(D_METHOD("move_item", "from_idx", "to_idx"), &ItemList::move_item);

	ClassRegistry::bind_method(D_METHOD("set_item_count", "count"), &ItemList::set_item_count);
	ClassRegistry::bind_method(D_METHOD("get_item_count"), &ItemList::get_item_count);
	ClassRegistry::bind_method(D_METHOD("remove_item", "idx"), &ItemList::remove_item);

	ClassRegistry::bind_method(D_METHOD("clear"), &ItemList::clear);
	ClassRegistry::bind_method(D_METHOD("sort_items_by_text"), &ItemList::sort_items_by_text);

	ClassRegistry::bind_method(D_METHOD("set_fixed_column_width", "width"), &ItemList::set_fixed_column_width);
	ClassRegistry::bind_method(D_METHOD("get_fixed_column_width"), &ItemList::get_fixed_column_width);

	ClassRegistry::bind_method(D_METHOD("set_same_column_width", "enable"), &ItemList::set_same_column_width);
	ClassRegistry::bind_method(D_METHOD("is_same_column_width"), &ItemList::is_same_column_width);

	ClassRegistry::bind_method(D_METHOD("set_max_text_lines", "lines"), &ItemList::set_max_text_lines);
	ClassRegistry::bind_method(D_METHOD("get_max_text_lines"), &ItemList::get_max_text_lines);

	ClassRegistry::bind_method(D_METHOD("set_max_columns", "amount"), &ItemList::set_max_columns);
	ClassRegistry::bind_method(D_METHOD("get_max_columns"), &ItemList::get_max_columns);

	ClassRegistry::bind_method(D_METHOD("set_select_mode", "mode"), &ItemList::set_select_mode);
	ClassRegistry::bind_method(D_METHOD("get_select_mode"), &ItemList::get_select_mode);

	ClassRegistry::bind_method(D_METHOD("set_icon_mode", "mode"), &ItemList::set_icon_mode);
	ClassRegistry::bind_method(D_METHOD("get_icon_mode"), &ItemList::get_icon_mode);

	ClassRegistry::bind_method(D_METHOD("set_fixed_icon_size", "size"), &ItemList::set_fixed_icon_size);
	ClassRegistry::bind_method(D_METHOD("get_fixed_icon_size"), &ItemList::get_fixed_icon_size);

	ClassRegistry::bind_method(D_METHOD("set_icon_scale", "scale"), &ItemList::set_icon_scale);
	ClassRegistry::bind_method(D_METHOD("get_icon_scale"), &ItemList::get_icon_scale);

	ClassRegistry::bind_method(D_METHOD("set_allow_rmb_select", "allow"), &ItemList::set_allow_rmb_select);
	ClassRegistry::bind_method(D_METHOD("get_allow_rmb_select"), &ItemList::get_allow_rmb_select);

	ClassRegistry::bind_method(D_METHOD("set_allow_reselect", "allow"), &ItemList::set_allow_reselect);
	ClassRegistry::bind_method(D_METHOD("get_allow_reselect"), &ItemList::get_allow_reselect);

	ClassRegistry::bind_method(D_METHOD("set_allow_search", "allow"), &ItemList::set_allow_search);
	ClassRegistry::bind_method(D_METHOD("get_allow_search"), &ItemList::get_allow_search);

	ClassRegistry::bind_method(D_METHOD("set_auto_width", "enable"), &ItemList::set_auto_width);
	ClassRegistry::bind_method(D_METHOD("has_auto_width"), &ItemList::has_auto_width);

	ClassRegistry::bind_method(D_METHOD("set_auto_height", "enable"), &ItemList::set_auto_height);
	ClassRegistry::bind_method(D_METHOD("has_auto_height"), &ItemList::has_auto_height);

	ClassRegistry::bind_method(D_METHOD("is_anything_selected"), &ItemList::is_anything_selected);

	ClassRegistry::bind_method(D_METHOD("get_item_at_position", "position", "exact"), &ItemList::get_item_at_position, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("ensure_current_is_visible"), &ItemList::ensure_current_is_visible);
	ClassRegistry::bind_method(D_METHOD("center_on_current", "center_verically", "center_horizontally"), &ItemList::center_on_current, DEFVAL(true), DEFVAL(true));

	ClassRegistry::bind_method(D_METHOD("get_v_scroll_bar"), &ItemList::get_v_scroll_bar);
	ClassRegistry::bind_method(D_METHOD("get_h_scroll_bar"), &ItemList::get_h_scroll_bar);

	ClassRegistry::bind_method(D_METHOD("set_scroll_hint_mode", "scroll_hint_mode"), &ItemList::set_scroll_hint_mode);
	ClassRegistry::bind_method(D_METHOD("get_scroll_hint_mode"), &ItemList::get_scroll_hint_mode);

	ClassRegistry::bind_method(D_METHOD("set_tile_scroll_hint", "tile_scroll_hint"), &ItemList::set_tile_scroll_hint);
	ClassRegistry::bind_method(D_METHOD("is_scroll_hint_tiled"), &ItemList::is_scroll_hint_tiled);

	ClassRegistry::bind_method(D_METHOD("set_text_overrun_behavior", "overrun_behavior"), &ItemList::set_text_overrun_behavior);
	ClassRegistry::bind_method(D_METHOD("get_text_overrun_behavior"), &ItemList::get_text_overrun_behavior);

	ClassRegistry::bind_method(D_METHOD("set_wraparound_items", "enable"), &ItemList::set_wraparound_items);
	ClassRegistry::bind_method(D_METHOD("has_wraparound_items"), &ItemList::has_wraparound_items);

	ClassRegistry::bind_method(D_METHOD("force_update_list_size"), &ItemList::force_update_list_size);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "select_mode", PROPERTY_HINT_ENUM, "Single,Multi,Toggle"), "set_select_mode", "get_select_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_reselect"), "set_allow_reselect", "get_allow_reselect");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_rmb_select"), "set_allow_rmb_select", "get_allow_rmb_select");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_search"), "set_allow_search", "get_allow_search");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_text_lines", PROPERTY_HINT_RANGE, "1,10,1,or_greater"), "set_max_text_lines", "get_max_text_lines");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_width"), "set_auto_width", "has_auto_width");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_height"), "set_auto_height", "has_auto_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_overrun_behavior", PROPERTY_HINT_ENUM, "Trim Nothing,Trim Characters,Trim Words,Ellipsis (6+ Characters),Word Ellipsis (6+ Characters),Ellipsis (Always),Word Ellipsis (Always)"), "set_text_overrun_behavior", "get_text_overrun_behavior");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "wraparound_items"), "set_wraparound_items", "has_wraparound_items");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scroll_hint_mode", PROPERTY_HINT_ENUM, "Disabled,Both,Top,Bottom"), "set_scroll_hint_mode", "get_scroll_hint_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "tile_scroll_hint"), "set_tile_scroll_hint", "is_scroll_hint_tiled");
	ADD_ARRAY_COUNT("Items", "item_count", "set_item_count", "get_item_count", "item_");
	ADD_GROUP("Columns", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_columns", PROPERTY_HINT_RANGE, "0,10,1,or_greater"), "set_max_columns", "get_max_columns");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "same_column_width"), "set_same_column_width", "is_same_column_width");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "fixed_column_width", PROPERTY_HINT_RANGE, "0,100,1,or_greater,suffix:px"), "set_fixed_column_width", "get_fixed_column_width");
	ADD_GROUP("Icon", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "icon_mode", PROPERTY_HINT_ENUM, "Top,Left"), "set_icon_mode", "get_icon_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "icon_scale"), "set_icon_scale", "get_icon_scale");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "fixed_icon_size", PROPERTY_HINT_NONE, "suffix:px"), "set_fixed_icon_size", "get_fixed_icon_size");

	BIND_ENUM_VALUE(ICON_MODE_TOP);
	BIND_ENUM_VALUE(ICON_MODE_LEFT);

	BIND_ENUM_VALUE(SELECT_SINGLE);
	BIND_ENUM_VALUE(SELECT_MULTI);
	BIND_ENUM_VALUE(SELECT_TOGGLE);

	BIND_ENUM_VALUE(SCROLL_HINT_MODE_DISABLED);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_BOTH);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_TOP);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_BOTTOM);

	ADD_SIGNAL(MethodInfo("item_selected", PropertyInfo(Variant::INT, "index")));
	ADD_SIGNAL(MethodInfo("empty_clicked", PropertyInfo(Variant::VECTOR2, "at_position"), PropertyInfo(Variant::INT, "mouse_button_index")));
	ADD_SIGNAL(MethodInfo("item_clicked", PropertyInfo(Variant::INT, "index"), PropertyInfo(Variant::VECTOR2, "at_position"), PropertyInfo(Variant::INT, "mouse_button_index")));
	ADD_SIGNAL(MethodInfo("multi_selected", PropertyInfo(Variant::INT, "index"), PropertyInfo(Variant::BOOL, "selected")));
	ADD_SIGNAL(MethodInfo("item_activated", PropertyInfo(Variant::INT, "index")));

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ItemList, h_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ItemList, v_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ItemList, scrollbar_margin_left);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ItemList, scrollbar_margin_top);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ItemList, scrollbar_margin_right);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ItemList, scrollbar_margin_bottom);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ItemList, scrollbar_h_separation);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ItemList, panel_style, "panel");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ItemList, focus_style, "focus");

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, ItemList, font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, ItemList, font_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ItemList, font_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ItemList, font_hovered_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ItemList, font_hovered_selected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ItemList, font_selected_color);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, ItemList, font_outline_size, "outline_size");
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ItemList, font_outline_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ItemList, font_disabled_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ItemList, font_disabled_hovered_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ItemList, scroll_hint);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ItemList, scroll_hint_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ItemList, line_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ItemList, icon_margin);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ItemList, hovered_style, "hovered");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ItemList, hovered_selected_style, "hovered_selected");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ItemList, hovered_selected_focus_style, "hovered_selected_focus");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ItemList, selected_style, "selected");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ItemList, selected_focus_style, "selected_focus");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ItemList, cursor_style, "cursor_unfocused");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ItemList, cursor_focus_style, "cursor");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ItemList, disabled_style, "disabled");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ItemList, disabled_hovered_style, "disabled_hovered");
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ItemList, guide_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, ItemList, focus_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, ItemList, item_hovered_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, ItemList, item_selected_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, ItemList, item_selected_disabled_sound);

	Item defaults(true);

	base_property_helper.set_prefix("item_");
	base_property_helper.set_array_length_getter(&ItemList::get_item_count);
	base_property_helper.register_property(PropertyInfo(Variant::STRING, "text"), defaults.text, &ItemList::set_item_text, &ItemList::get_item_text);
	base_property_helper.register_property(PropertyInfo(Variant::OBJECT, "icon", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), defaults.icon, &ItemList::set_item_icon, &ItemList::get_item_icon);
	base_property_helper.register_property(PropertyInfo(Variant::BOOL, "selectable"), defaults.selectable, &ItemList::set_item_selectable, &ItemList::is_item_selectable);
	base_property_helper.register_property(PropertyInfo(Variant::BOOL, "disabled"), defaults.disabled, &ItemList::set_item_disabled, &ItemList::is_item_disabled);
	PropertyListHelper::register_base_helper(get_static_class_name(), &base_property_helper);
}

ItemList::ItemList() {
	scroll_bar_v = heap_new(VScrollBar);
	scroll_bar_v->set_use_parent_material(true);
	add_child(scroll_bar_v, false, INTERNAL_MODE_FRONT);
	scroll_bar_v->connect(SCENE_NAME(value_changed), member_callable(this, &ItemList::_scroll_changed));

	scroll_bar_h = heap_new(HScrollBar);
	scroll_bar_h->set_use_parent_material(true);
	add_child(scroll_bar_h, false, INTERNAL_MODE_FRONT);
	scroll_bar_h->connect(SCENE_NAME(value_changed), member_callable(this, &ItemList::_scroll_changed));

	connect(SCENE_NAME(mouse_exited), member_callable(this, &ItemList::_mouse_exited));

	set_focus_mode(FOCUS_ALL);
	set_clip_contents(true);

	property_helper.setup_for_instance(base_property_helper, this);
}

ItemList::~ItemList() {
}
