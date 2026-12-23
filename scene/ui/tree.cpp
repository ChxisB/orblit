/**************************************************************************/
/*  tree.cpp                                                              */

#include "tree.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "scene/stage/timer.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/box_container.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/slider.h"
#include "scene/ui/text_edit.h"
#include "systems/rendering/rendering_system.h"

#include <climits>

Size2 TreeItem::Cell::get_icon_size() const {
	if (icon.is_null()) {
		return Size2();
	}
	if (icon_region == Rect2i()) {
		return icon->get_size();
	} else {
		return icon_region.size;
	}
}

void TreeItem::Cell::draw_icon(const RID &in_where, const Point2 &in_pos_arg, const Size2 &in_size_arg, const Rect2i &in_region_arg, const Color &in_color) const {
	if (icon.is_null()) {
		return;
	}

	Size2i dsize = (in_size_arg == Size2()) ? icon->get_size() : in_size_arg;

	if (in_region_arg == Rect2i()) {
		icon->draw_rect_region(in_where, Rect2(in_pos_arg, dsize), Rect2(Point2(), icon->get_size()), in_color);
		if (icon_overlay.is_valid()) {
			Vector2 offset = icon->get_size() - icon_overlay->get_size();
			icon_overlay->draw_rect_region(in_where, Rect2(in_pos_arg + offset, dsize), Rect2(Point2(), icon_overlay->get_size()), in_color);
		}
	} else {
		icon->draw_rect_region(in_where, Rect2(in_pos_arg, dsize), in_region_arg, in_color);
		if (icon_overlay.is_valid()) {
			icon_overlay->draw_rect_region(in_where, Rect2(in_pos_arg, dsize), in_region_arg, in_color);
		}
	}
}

void TreeItem::_changed_notify(int in_cell) {
	if (tree) {
		tree->item_changed(in_cell, this);
	}
}

void TreeItem::_changed_notify() {
	if (tree) {
		tree->item_changed(-1, this);
	}
}

void TreeItem::_cell_selected(int in_cell, bool in_set_as_cursor) {
	if (tree) {
		tree->item_selected(in_cell, this, in_set_as_cursor);
	}
}

void TreeItem::_cell_deselected(int in_cell) {
	if (tree) {
		tree->item_deselected(in_cell, this);
	}
}

void TreeItem::Cell::reset_content() {
	// Colors, buttons, tooltips and metadata describe the cell rather than the mode, so they stay.
	text = String();
	icon = Ref<Texture2D>();
	icon_max_w = 0;
	checked = false;
	val = 0.0;
	min = 0.0;
	max = 100.0;
	step = 1.0;
	dirty = true;
	cached_minimum_size_dirty = true;
}

void TreeItem::Cell::Button::free_accessibility_element() const {
	if (accessibility_button_element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(accessibility_button_element);
	}
}

void TreeItem::set_cell_mode(int in_column, TreeCellMode in_mode) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].mode != in_mode) {
		Cell &cell = cells.write[in_column];
		cell.mode = in_mode;
		cell.reset_content();
		_changed_notify(in_column);
	}
}

TreeItem::TreeCellMode TreeItem::get_cell_mode(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), TreeItem::CELL_MODE_STRING);
	return cells[in_column].mode;
}

void TreeItem::set_auto_translate_mode(int in_column, Entity::AutoTranslateMode in_mode) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].auto_translate_mode == in_mode) {
		return;
	}

	cells.write[in_column].auto_translate_mode = in_mode;
	cells.write[in_column].dirty = true;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

Entity::AutoTranslateMode TreeItem::get_auto_translate_mode(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Entity::AUTO_TRANSLATE_MODE_INHERIT);
	return cells[in_column].auto_translate_mode;
}

void TreeItem::set_edit_multiline(int in_column, bool in_multiline) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	cells.write[in_column].edit_multiline = in_multiline;
	_changed_notify(in_column);
}

bool TreeItem::is_edit_multiline(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), false);
	return cells[in_column].edit_multiline;
}

void TreeItem::set_checked(int in_column, bool in_checked) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].checked == in_checked) {
		return;
	}

	cells.write[in_column].checked = in_checked;
	cells.write[in_column].indeterminate = false;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

void TreeItem::set_indeterminate(int in_column, bool in_indeterminate) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	// Prevent uncheck if indeterminate set to false twice.
	if (in_indeterminate == cells[in_column].indeterminate) {
		return;
	}

	cells.write[in_column].indeterminate = in_indeterminate;
	cells.write[in_column].checked = false;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

bool TreeItem::is_checked(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), false);
	return cells[in_column].checked;
}

bool TreeItem::is_indeterminate(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), false);
	return cells[in_column].indeterminate;
}

void TreeItem::propagate_check(int in_column, bool in_emit_signal) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	const bool checked = cells[in_column].checked;

	if (in_emit_signal) {
		_emit_check_propagated(in_column);
	}
	_propagate_check_through_children(in_column, checked, in_emit_signal);
	_propagate_check_through_parents(in_column, in_emit_signal);
}

// A detached item has nobody to tell.
void TreeItem::_emit_check_propagated(int in_column) {
	if (tree) {
		tree->emit_signal(CACHED_NAME("check_propagated_to_item"), this, in_column);
	}
}

String TreeItem::atr(int in_column, const String &in_text) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), tree->atr(in_text));

	switch (cells[in_column].auto_translate_mode) {
		case Entity::AUTO_TRANSLATE_MODE_INHERIT: {
			return tree->atr(in_text);
		} break;
		case Entity::AUTO_TRANSLATE_MODE_ALWAYS: {
			return tree->tr(in_text);
		} break;
		case Entity::AUTO_TRANSLATE_MODE_DISABLED: {
			return in_text;
		} break;
	}

	RETURN_VALUE_AFTER_ERROR_MSG(tree->atr(in_text), "Unexpected auto translate mode: " + itos(cells[in_column].auto_translate_mode));
}

void TreeItem::_propagate_check_through_children(int in_column, bool in_checked, bool in_emit_signal) {
	for (TreeItem *child = first_child; child; child = child->next) {
		child->set_checked(in_column, in_checked);
		if (in_emit_signal) {
			child->_emit_check_propagated(in_column);
		}
		child->_propagate_check_through_children(in_column, in_checked, in_emit_signal);
	}
}

void TreeItem::_propagate_check_through_parents(int in_column, bool in_emit_signal) {
	TreeItem *above = parent; // Kept, since a signal handler may move this item.
	if (!above) {
		return;
	}

	above->_take_check_state_of_children(in_column);
	if (in_emit_signal) {
		above->_emit_check_propagated(in_column);
	}
	above->_propagate_check_through_parents(in_column, in_emit_signal);
}

// Checked when a child is and none is left unchecked, indeterminate when the children disagree.
void TreeItem::_take_check_state_of_children(int in_column) {
	bool any_checked = false;
	bool any_unchecked = false;
	bool any_indeterminate = false;

	for (TreeItem *child = first_child; child && !any_indeterminate; child = child->next) {
		const bool child_checked = child->is_checked(in_column);
		any_checked = any_checked || child_checked;
		any_unchecked = any_unchecked || !child_checked;
		any_indeterminate = !child_checked && child->is_indeterminate(in_column);
	}

	if (any_indeterminate || (any_checked && any_unchecked)) {
		set_indeterminate(in_column, true);
	} else if (is_indeterminate(in_column) && !any_checked) {
		set_indeterminate(in_column, false);
	} else {
		set_checked(in_column, any_checked);
	}
}

// A choice is "label" or "label:value". Without a value it stands for its position in the list.
static int tree_choice_value(const String &in_choice, int in_position) {
	const String value = in_choice.get_slicec(':', 1);
	return value.is_empty() ? in_position : value.to_int();
}

void TreeItem::set_text(int in_column, String in_text) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].text == in_text) {
		return;
	}

	cells.write[in_column].text = in_text;
	cells.write[in_column].dirty = true;

	if (cells[in_column].mode == TreeItem::CELL_MODE_RANGE) {
		const Vector<String> choices = in_text.split(",");
		int lowest = INT_MAX;
		int highest = INT_MIN;
		for (int i = 0; i < choices.size(); i++) {
			const int value = tree_choice_value(choices[i], i);
			lowest = MIN(lowest, value);
			highest = MAX(highest, value);
		}
		Cell &cell = cells.write[in_column];
		cell.min = lowest;
		cell.max = highest;
		cell.step = 0;
	} else {
		// Don't auto translate if it's in string mode and editable, as the text can be changed to anything by the user.
		if (tree && (!cells[in_column].editable || cells[in_column].mode != TreeItem::CELL_MODE_STRING)) {
			cells.write[in_column].xl_text = atr(in_column, in_text);
		} else {
			cells.write[in_column].xl_text = in_text;
		}
	}

	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
	if (get_tree()) {
		get_tree()->update_configuration_warnings();
	}
}

String TreeItem::get_text(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), "");
	return cells[in_column].text;
}

Ref<TextParagraph> TreeItem::_get_text_buf(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), nullptr);
	return cells[in_column].text_buf;
}

void TreeItem::set_description(int in_column, String in_text) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].description == in_text) {
		return;
	}

	cells.write[in_column].description = in_text;

	_changed_notify(in_column);
	if (get_tree()) {
		get_tree()->update_configuration_warnings();
	}
}

String TreeItem::get_description(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), "");
	return cells[in_column].description;
}

void TreeItem::set_text_direction(int in_column, Control::TextDirection in_text_direction) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);

	if (cells[in_column].text_direction == in_text_direction) {
		return;
	}

	cells.write[in_column].text_direction = in_text_direction;
	cells.write[in_column].dirty = true;
	_changed_notify(in_column);
	cells.write[in_column].cached_minimum_size_dirty = true;
}

Control::TextDirection TreeItem::get_text_direction(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Control::TEXT_DIRECTION_INHERITED);
	return cells[in_column].text_direction;
}

void TreeItem::set_autowrap_mode(int in_column, TextSystem::AutowrapMode in_mode) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	RETURN_IF(in_mode < TextSystem::AUTOWRAP_OFF || in_mode > TextSystem::AUTOWRAP_WORD_SMART);

	if (cells[in_column].autowrap_mode == in_mode) {
		return;
	}

	cells.write[in_column].autowrap_mode = in_mode;
	cells.write[in_column].dirty = true;
	_changed_notify(in_column);
	cells.write[in_column].cached_minimum_size_dirty = true;
}

TextSystem::AutowrapMode TreeItem::get_autowrap_mode(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), TextSystem::AUTOWRAP_OFF);
	return cells[in_column].autowrap_mode;
}

void TreeItem::set_autowrap_trim_flags(int in_column, BitField<TextSystem::LineBreakFlag> in_flags_arg) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	// Only trim-related flags are valid for this property.
	BitField<TextSystem::LineBreakFlag> masked_flags = in_flags_arg & TextSystem::BREAK_TRIM_MASK;
	if (cells[in_column].autowrap_trim_flags == masked_flags) {
		return;
	}

	cells.write[in_column].autowrap_trim_flags = masked_flags;
	cells.write[in_column].dirty = true;
	_changed_notify(in_column);
	cells.write[in_column].cached_minimum_size_dirty = true;
}

BitField<TextSystem::LineBreakFlag> TreeItem::get_autowrap_trim_flags(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), TextSystem::BREAK_TRIM_START_EDGE_SPACES | TextSystem::BREAK_TRIM_END_EDGE_SPACES);
	return cells[in_column].autowrap_trim_flags;
}

void TreeItem::set_text_overrun_behavior(int in_column, TextSystem::OverrunBehavior in_behavior) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].text_buf->get_text_overrun_behavior() == in_behavior) {
		return;
	}

	cells.write[in_column].text_buf->set_text_overrun_behavior(in_behavior);
	cells.write[in_column].dirty = true;
	cells.write[in_column].cached_minimum_size_dirty = true;
	_changed_notify(in_column);
}

TextSystem::OverrunBehavior TreeItem::get_text_overrun_behavior(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), TextSystem::OVERRUN_TRIM_ELLIPSIS);
	return cells[in_column].text_buf->get_text_overrun_behavior();
}

void TreeItem::set_structured_text_bidi_override(int in_column, TextSystem::StructuredTextParser in_parser) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].st_parser != in_parser) {
		cells.write[in_column].st_parser = in_parser;
		cells.write[in_column].dirty = true;
		cells.write[in_column].cached_minimum_size_dirty = true;

		_changed_notify(in_column);
	}
}

TextSystem::StructuredTextParser TreeItem::get_structured_text_bidi_override(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), TextSystem::STRUCTURED_TEXT_DEFAULT);
	return cells[in_column].st_parser;
}

void TreeItem::set_structured_text_bidi_override_options(int in_column, const Array &in_args) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].st_args == in_args) {
		return;
	}

	cells.write[in_column].st_args = Array(in_args);
	cells.write[in_column].dirty = true;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

Array TreeItem::get_structured_text_bidi_override_options(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Array());
	return Array(cells[in_column].st_args);
}

void TreeItem::set_language(int in_column, const String &in_language) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].language != in_language) {
		cells.write[in_column].language = in_language;
		cells.write[in_column].dirty = true;
		cells.write[in_column].cached_minimum_size_dirty = true;

		_changed_notify(in_column);
	}
}

String TreeItem::get_language(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), "");
	return cells[in_column].language;
}

void TreeItem::set_suffix(int in_column, String in_suffix) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].suffix == in_suffix) {
		return;
	}

	cells.write[in_column].suffix = in_suffix;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

String TreeItem::get_suffix(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), "");
	return cells[in_column].suffix;
}

void TreeItem::set_icon(int in_column, const Ref<Texture2D> &in_icon) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].icon == in_icon) {
		return;
	}

	cells.write[in_column].icon = in_icon;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

Ref<Texture2D> TreeItem::get_icon(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Ref<Texture2D>());
	return cells[in_column].icon;
}

void TreeItem::set_icon_overlay(int in_column, const Ref<Texture2D> &in_icon_overlay) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].icon_overlay == in_icon_overlay) {
		return;
	}

	cells.write[in_column].icon_overlay = in_icon_overlay;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

Ref<Texture2D> TreeItem::get_icon_overlay(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Ref<Texture2D>());
	return cells[in_column].icon_overlay;
}

void TreeItem::set_icon_region(int in_column, const Rect2 &in_icon_region) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].icon_region == in_icon_region) {
		return;
	}

	cells.write[in_column].icon_region = in_icon_region;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

Rect2 TreeItem::get_icon_region(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Rect2());
	return cells[in_column].icon_region;
}

void TreeItem::set_icon_modulate(int in_column, const Color &in_modulate) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].icon_color == in_modulate) {
		return;
	}

	cells.write[in_column].icon_color = in_modulate;
	_changed_notify(in_column);
}

Color TreeItem::get_icon_modulate(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Color());
	return cells[in_column].icon_color;
}

void TreeItem::set_icon_max_width(int in_column, int in_max) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].icon_max_w == in_max) {
		return;
	}

	cells.write[in_column].icon_max_w = in_max;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

int TreeItem::get_icon_max_width(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), 0);
	return cells[in_column].icon_max_w;
}

void TreeItem::set_range(int in_column, double in_value) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	if (cells[in_column].step > 0) {
		in_value = Math::snapped(in_value, cells[in_column].step);
	}
	if (in_value < cells[in_column].min) {
		in_value = cells[in_column].min;
	}
	if (in_value > cells[in_column].max) {
		in_value = cells[in_column].max;
	}

	if (cells[in_column].val == in_value) {
		return;
	}

	cells.write[in_column].val = in_value;
	cells.write[in_column].dirty = true;
	_changed_notify(in_column);
}

double TreeItem::get_range(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), 0);
	return cells[in_column].val;
}

bool TreeItem::is_range_exponential(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), false);
	return cells[in_column].expr;
}

void TreeItem::set_range_config(int in_column, double in_min, double in_max, double in_step_arg, bool in_exp) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].min == in_min && cells[in_column].max == in_max && cells[in_column].step == in_step_arg && cells[in_column].expr == in_exp) {
		return;
	}

	cells.write[in_column].min = in_min;
	cells.write[in_column].max = in_max;
	cells.write[in_column].step = in_step_arg;
	cells.write[in_column].expr = in_exp;
	_changed_notify(in_column);
}

void TreeItem::get_range_config(int in_column, double &out_min, double &out_max_arg, double &out_step) const {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	out_min = cells[in_column].min;
	out_max_arg = cells[in_column].max;
	out_step = cells[in_column].step;
}

void TreeItem::set_metadata(int in_column, const Variant &in_meta) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	cells.write[in_column].meta = in_meta;
}

Variant TreeItem::get_metadata(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Variant());

	return cells[in_column].meta;
}

void TreeItem::set_custom_draw_callback(int in_column, const Callable &in_callback) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	cells.write[in_column].custom_draw_callback = in_callback;

	_changed_notify(in_column);
}

Callable TreeItem::get_custom_draw_callback(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Callable());

	return cells[in_column].custom_draw_callback;
}

void TreeItem::set_collapsed(bool in_collapsed) {
	if (collapsed == in_collapsed || !tree) {
		return;
	}
	collapsed = in_collapsed;
	if (tree->selected_item && _contains(tree->selected_item)) {
		_pull_cursor_here();
	}

	_changed_notify();
	tree->emit_signal(CACHED_NAME("item_collapsed"), this);
}

// Whether `in_item` is this item or one under it.
bool TreeItem::_contains(const TreeItem *in_item) const {
	while (in_item && in_item != this) {
		in_item = in_item->parent;
	}
	return in_item != nullptr;
}

// The cursor cannot stay inside a branch that folds or unfolds, so it moves to the branch itself.
void TreeItem::_pull_cursor_here() {
	if (tree->select_mode == Tree::SELECT_MULTI) {
		tree->selected_item = this;
		emit_signal(CACHED_NAME("cell_selected"));
	} else {
		select(tree->selected_col);
	}
	tree->_queue_refresh();
}

void TreeItem::set_collapsed_recursive(bool in_collapsed) {
	if (!tree) {
		return;
	}

	set_collapsed(in_collapsed);
	for (TreeItem *child = first_child; child; child = child->next) {
		child->set_collapsed_recursive(in_collapsed);
	}
}

// Whether there are children for a fold to hide. With `in_only_visible`, hidden rows do not count.
bool TreeItem::_can_show_fold(bool in_only_visible) {
	return first_child && (!in_only_visible || (visible && get_visible_child_count()));
}

bool TreeItem::_is_any_collapsed(bool in_only_visible) {
	// The direct children go first, so a fold near the top is found without walking deep.
	for (TreeItem *child = first_child; child; child = child->next) {
		if (child->collapsed && child->_can_show_fold(in_only_visible)) {
			return true;
		}
	}
	for (TreeItem *child = first_child; child; child = child->next) {
		if (child->_can_show_fold(in_only_visible) && child->_is_any_collapsed(in_only_visible)) {
			return true;
		}
	}
	return false;
}

bool TreeItem::is_any_collapsed(bool in_only_visible) {
	if (in_only_visible && !is_visible_in_tree()) {
		return false;
	}
	return (collapsed && _can_show_fold(in_only_visible)) || _is_any_collapsed(in_only_visible);
}

void TreeItem::set_visible(bool in_visible) {
	if (visible == in_visible) {
		return;
	}
	visible = in_visible;

	if (tree) {
		// A hidden row cannot hold a selection.
		for (int column = 0; column < cells.size(); column++) {
			if (!visible && cells[column].selected) {
				deselect(column);
			}
		}
		tree->_queue_refresh();
		_changed_notify();
	}

	_handle_visibility_changed(in_visible);
}

void TreeItem::_handle_visibility_changed(bool in_visible) {
	for (TreeItem *child = first_child; child; child = child->next) {
		child->_propagate_visibility_changed(in_visible);
	}
}

void TreeItem::_propagate_visibility_changed(bool in_parent_visible_in_tree) {
	parent_visible_in_tree = in_parent_visible_in_tree;
	_handle_visibility_changed(in_parent_visible_in_tree);
}

void TreeItem::uncollapse_tree() {
	for (TreeItem *item = this; item; item = item->parent) {
		item->set_collapsed(false);
	}
}

void TreeItem::_invalidate_cell_sizes() {
	for (Cell &cell : cells) {
		cell.cached_minimum_size_dirty = true;
	}
}

void TreeItem::set_custom_minimum_height(int in_height_arg) {
	if (custom_min_height != in_height_arg) {
		custom_min_height = in_height_arg;
		_invalidate_cell_sizes();
		_changed_notify();
	}
}

void TreeItem::set_custom_stylebox(int in_column, const Ref<StyleBox> &in_stylebox) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	cells.write[in_column].custom_stylebox = in_stylebox;
	_changed_notify(in_column);
}

Ref<StyleBox> TreeItem::get_custom_stylebox(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Ref<StyleBox>());
	return cells[in_column].custom_stylebox;
}

void TreeItem::add_child(TreeItem *in_item) {
	RETURN_IF_NULL(in_item);
	RETURN_IF(in_item->tree);
	RETURN_IF(in_item->parent);

	in_item->_change_tree(tree);
	in_item->parent = this;
	in_item->parent_visible_in_tree = is_visible_in_tree();
	in_item->_handle_visibility_changed(in_item->parent_visible_in_tree);

	if (last_child) {
		last_child->next = in_item;
		in_item->prev = last_child;
	} else {
		first_child = in_item;
	}
	last_child = in_item;

	if (!children_cache.is_empty()) {
		children_cache.push_back(in_item);
	}

	validate_cache();
}

void TreeItem::remove_child(TreeItem *in_item) {
	RETURN_IF_NULL(in_item);
	RETURN_IF(in_item->parent != this);

	in_item->_unlink_from_tree();
	in_item->_change_tree(nullptr);
	in_item->prev = nullptr;
	in_item->next = nullptr;
	in_item->parent = nullptr;

	validate_cache();
}

TreeItem *TreeItem::get_prev() {
	// The back link is filled in the first time it is asked for.
	if (!prev && parent && parent->first_child != this) {
		prev = parent->first_child;
		while (prev && prev->next != this) {
			prev = prev->next;
		}
	}
	return prev;
}

// The row drawn just above the next sibling: the bottom of this item's open branches.
TreeItem *TreeItem::_get_deepest_last(bool in_include_invisible) {
	TreeItem *item = this;
	while (item->last_child && (in_include_invisible || !item->collapsed)) {
		item = item->last_child;
	}
	return item;
}

TreeItem *TreeItem::_get_prev_in_tree(bool in_wrap, bool in_include_invisible) {
	TreeItem *sibling = get_prev();
	if (sibling) {
		return sibling->_get_deepest_last(in_include_invisible);
	}
	// A detached item has no tree, and a hidden root is not a row to step to.
	const bool at_top = !parent || (tree && parent == tree->root && tree->hide_root);
	if (!at_top) {
		return parent;
	}
	if (!in_wrap) {
		return nullptr;
	}

	// Wrap around to the last visible item.
	TreeItem *last = this;
	for (TreeItem *item = get_next_visible(); item; item = item->get_next_visible()) {
		last = item;
	}
	return last;
}

// Steps until an item shows. A wrapping walk can circle a tree with nothing to show, and passing the top twice says so.
template <typename Step>
static TreeItem *tree_find_visible(TreeItem *in_from, Step in_step) {
	TreeItem *item = in_step(in_from);
	int tops_seen = 0;
	while (item && !item->is_visible_in_tree()) {
		tops_seen += item->get_parent() == nullptr;
		TreeItem *stepped_from = item;
		item = in_step(item);
		// Back at the start, round the tree twice, or stuck on one item: nothing is visible.
		if (item == in_from || item == stepped_from || tops_seen == 2) {
			return nullptr;
		}
	}
	return item;
}

TreeItem *TreeItem::get_prev_visible(bool in_wrap) {
	return tree_find_visible(this, [in_wrap](TreeItem *from) { return from->_get_prev_in_tree(in_wrap); });
}

TreeItem *TreeItem::_get_next_in_tree(bool in_wrap, bool in_include_invisible) {
	if (first_child && (in_include_invisible || !collapsed)) {
		return first_child;
	}
	// The next sibling of the nearest item that has one.
	for (TreeItem *item = this; item; item = item->parent) {
		if (item->next) {
			return item->next;
		}
	}
	return in_wrap && tree ? tree->root : nullptr;
}

TreeItem *TreeItem::get_next_visible(bool in_wrap) {
	return tree_find_visible(this, [in_wrap](TreeItem *from) { return from->_get_next_in_tree(in_wrap); });
}

TreeItem *TreeItem::get_prev_in_tree(bool in_wrap) {
	return _get_prev_in_tree(in_wrap, true);
}

TreeItem *TreeItem::get_next_in_tree(bool in_wrap) {
	return _get_next_in_tree(in_wrap, true);
}

TreeItem *TreeItem::get_child(int in_index) {
	_create_children_cache();

	if (in_index < 0) {
		in_index += children_cache.size();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)children_cache.size(), nullptr);

	return children_cache[in_index];
}

int TreeItem::get_visible_child_count() {
	_create_children_cache();
	int count = 0;
	for (const TreeItem *child : children_cache) {
		count += child->visible;
	}
	return count;
}

int TreeItem::get_child_count() {
	_create_children_cache();
	return children_cache.size();
}

TypedArray<TreeItem> TreeItem::get_children() {
	_create_children_cache();
	TypedArray<TreeItem> children;
	children.resize(children_cache.size());
	for (uint32_t i = 0; i < children_cache.size(); i++) {
		children[i] = children_cache[i];
	}
	return children;
}

void TreeItem::clear_children() {
	for (TreeItem *child = first_child; child;) {
		TreeItem *doomed = child;
		child = child->next;
		doomed->parent = nullptr; // Otherwise its destructor unlinks it from the list being torn down.
		heap_delete(doomed);
	}

	first_child = nullptr;
	last_child = nullptr;
	children_cache.clear();
}

int TreeItem::get_index() {
	int index = 0;
	for (TreeItem *sibling = get_prev(); sibling; sibling = sibling->get_prev()) {
		index++;
	}
	return index;
}

#ifdef DEV_ENABLED
void TreeItem::validate_cache() const {
	if (!parent || parent->children_cache.is_empty()) {
		return;
	}
	uint32_t index = 0;
	for (const TreeItem *sibling = parent->first_child; sibling; sibling = sibling->next) {
		ASSERT_IN_DEV_BUILD(parent->children_cache[index] == sibling);
		index++;
	}
	ASSERT_IN_DEV_BUILD(index == parent->children_cache.size());
}
#endif

// Fills the gap between two neighbors, one of which is missing at an end of the list.
void TreeItem::_link_between(TreeItem *in_parent, TreeItem *in_prev, TreeItem *in_next) {
	parent = in_parent;
	prev = in_prev;
	next = in_next;
	if (in_prev) {
		in_prev->next = this;
	} else {
		in_parent->first_child = this;
	}
	if (in_next) {
		in_next->prev = this;
	} else {
		in_parent->last_child = this;
	}

	// An empty cache is unbuilt and stays so. A built one is only cheap to patch at its two ends.
	if (in_prev && in_next) {
		in_parent->children_cache.clear();
	} else if (!in_parent->children_cache.is_empty()) {
		in_parent->children_cache.insert(in_prev ? in_parent->children_cache.size() : 0, this);
	}
}

// The two moves differ only in which gap beside the sibling they fill.
void TreeItem::_move_beside(TreeItem *in_item, bool in_after) {
	RETURN_IF_NULL(in_item);
	RETURN_IF(is_root);
	RETURN_IF_NULL(in_item->parent);
	if (in_item == this) {
		return;
	}
	RETURN_IF_MSG(_contains(in_item->parent), "Can't move to a descendant");

	const Tree *old_tree = tree;
	_unlink_from_tree();
	_change_tree(in_item->tree);
	// The neighbors are read only now, since leaving may have changed them.
	if (in_after) {
		_link_between(in_item->parent, in_item, in_item->next);
	} else {
		_link_between(in_item->parent, in_item->get_prev(), in_item);
	}

	// Changing tree already queues a redraw.
	if (tree && old_tree == tree) {
		tree->_queue_refresh();
	}
	validate_cache();
}

void TreeItem::move_before(TreeItem *in_item) {
	_move_beside(in_item, false);
}

void TreeItem::move_after(TreeItem *in_item) {
	_move_beside(in_item, true);
}

void TreeItem::set_selectable(int in_column, bool in_selectable) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	cells.write[in_column].selectable = in_selectable;
}

bool TreeItem::is_selectable(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), false);
	return cells[in_column].selectable;
}

bool TreeItem::is_selected(int in_column) {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), false);
	return cells[in_column].selectable && cells[in_column].selected;
}

bool TreeItem::is_any_column_selected() const {
	for (const Cell &cell : cells) {
		if (cell.selectable && cell.selected) {
			return true;
		}
	}
	return false;
}

void TreeItem::set_as_cursor(int in_column) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	// Only multi select has a cursor apart from the selection.
	if (!tree || tree->select_mode != Tree::SELECT_MULTI || (tree->selected_item == this && tree->selected_col == in_column)) {
		return;
	}
	tree->_set_cursor(this, in_column);
	tree->_queue_refresh();
}

void TreeItem::select(int in_column, bool in_set_as_cursor) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	_cell_selected(in_column, in_set_as_cursor);
}

void TreeItem::deselect(int in_column) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	_cell_deselected(in_column);
}

void TreeItem::clear_buttons() {
	for (int column = 0; column < cells.size(); column++) {
		if (cells[column].buttons.is_empty()) {
			continue;
		}
		Cell &cell = cells.write[column];
		for (const Cell::Button &button : cell.buttons) {
			button.free_accessibility_element();
		}
		cell.buttons.clear();
		cell.cached_minimum_size_dirty = true;
		_changed_notify(column);
	}
}

void TreeItem::add_button(int in_column, const Ref<Texture2D> &in_button, int in_id_arg, bool in_disabled, const String &in_tooltip, const String &in_description) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	RETURN_IF(in_button.is_null());
	TreeItem::Cell::Button button;
	button.texture = in_button;
	if (in_id_arg < 0) {
		in_id_arg = cells[in_column].buttons.size();
	}
	button.id = in_id_arg;
	button.disabled = in_disabled;
	button.tooltip = in_tooltip;
	button.description = in_description;
	cells.write[in_column].buttons.push_back(button);
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
	if (get_tree()) {
		get_tree()->update_configuration_warnings();
	}
}

int TreeItem::get_button_count(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), -1);
	return cells[in_column].buttons.size();
}

Ref<Texture2D> TreeItem::get_button(int in_column, int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Ref<Texture2D>());
	RETURN_VALUE_IF_BAD_INDEX(in_index, cells[in_column].buttons.size(), Ref<Texture2D>());
	return cells[in_column].buttons[in_index].texture;
}

String TreeItem::get_button_tooltip_text(int in_column, int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), String());
	RETURN_VALUE_IF_BAD_INDEX(in_index, cells[in_column].buttons.size(), String());
	return cells[in_column].buttons[in_index].tooltip;
}

int TreeItem::get_button_id(int in_column, int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), -1);
	RETURN_VALUE_IF_BAD_INDEX(in_index, cells[in_column].buttons.size(), -1);
	return cells[in_column].buttons[in_index].id;
}

void TreeItem::erase_button(int in_column, int in_index) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	RETURN_IF_BAD_INDEX(in_index, cells[in_column].buttons.size());
	cells[in_column].buttons[in_index].free_accessibility_element();
	cells.write[in_column].buttons.remove_at(in_index);
	_changed_notify(in_column);
	if (get_tree()) {
		get_tree()->update_configuration_warnings();
	}
}

int TreeItem::get_button_by_id(int in_column, int in_id_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), -1);
	for (int i = 0; i < cells[in_column].buttons.size(); i++) {
		if (cells[in_column].buttons[i].id == in_id_arg) {
			return i;
		}
	}

	return -1;
}

Color TreeItem::get_button_color(int in_column, int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Color());
	RETURN_VALUE_IF_BAD_INDEX(in_index, cells[in_column].buttons.size(), Color());
	return cells[in_column].buttons[in_index].color;
}

void TreeItem::set_button_tooltip_text(int in_column, int in_index, const String &in_tooltip) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	if (in_index < 0) {
		in_index += cells[in_column].buttons.size();
	}

	RETURN_IF_BAD_INDEX(in_index, cells[in_column].buttons.size());
	cells.write[in_column].buttons.write[in_index].tooltip = in_tooltip;

	_changed_notify(in_column);
}

void TreeItem::set_button(int in_column, int in_index, const Ref<Texture2D> &in_button) {
	RETURN_IF(in_button.is_null());
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	if (in_index < 0) {
		in_index += cells[in_column].buttons.size();
	}
	RETURN_IF_BAD_INDEX(in_index, cells[in_column].buttons.size());

	if (cells[in_column].buttons[in_index].texture == in_button) {
		return;
	}

	cells.write[in_column].buttons.write[in_index].texture = in_button;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

void TreeItem::set_button_description(int in_column, int in_index, const String &in_description) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	if (in_index < 0) {
		in_index += cells[in_column].buttons.size();
	}
	RETURN_IF_BAD_INDEX(in_index, cells[in_column].buttons.size());

	if (cells[in_column].buttons[in_index].description == in_description) {
		return;
	}

	cells.write[in_column].buttons.write[in_index].description = in_description;
	_changed_notify(in_column);
	if (get_tree()) {
		get_tree()->update_configuration_warnings();
	}
}

void TreeItem::set_button_color(int in_column, int in_index, const Color &in_color) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	if (in_index < 0) {
		in_index += cells[in_column].buttons.size();
	}
	RETURN_IF_BAD_INDEX(in_index, cells[in_column].buttons.size());

	if (cells[in_column].buttons[in_index].color == in_color) {
		return;
	}

	cells.write[in_column].buttons.write[in_index].color = in_color;
	_changed_notify(in_column);
}

void TreeItem::set_button_disabled(int in_column, int in_index, bool in_disabled) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	if (in_index < 0) {
		in_index += cells[in_column].buttons.size();
	}
	RETURN_IF_BAD_INDEX(in_index, cells[in_column].buttons.size());

	if (cells[in_column].buttons[in_index].disabled == in_disabled) {
		return;
	}

	cells.write[in_column].buttons.write[in_index].disabled = in_disabled;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

bool TreeItem::is_button_disabled(int in_column, int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), false);
	RETURN_VALUE_IF_BAD_INDEX(in_index, cells[in_column].buttons.size(), false);

	return cells[in_column].buttons[in_index].disabled;
}

void TreeItem::set_editable(int in_column, bool in_editable) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].editable == in_editable) {
		return;
	}

	cells.write[in_column].editable = in_editable;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

bool TreeItem::is_editable(int in_column) {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), false);
	return cells[in_column].editable;
}

void TreeItem::set_custom_color(int in_column, const Color &in_color) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].custom_color && cells[in_column].color == in_color) {
		return;
	}

	cells.write[in_column].custom_color = true;
	cells.write[in_column].color = in_color;
	_changed_notify(in_column);
}

Color TreeItem::get_custom_color(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Color());
	if (!cells[in_column].custom_color) {
		return Color();
	}
	return cells[in_column].color;
}

void TreeItem::clear_custom_color(int in_column) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	cells.write[in_column].custom_color = false;
	cells.write[in_column].color = Color();
	_changed_notify(in_column);
}

void TreeItem::set_custom_font(int in_column, const Ref<Font> &in_font) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].custom_font == in_font) {
		return;
	}

	cells.write[in_column].custom_font = in_font;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

Ref<Font> TreeItem::get_custom_font(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Ref<Font>());
	return cells[in_column].custom_font;
}

void TreeItem::set_custom_font_size(int in_column, int in_font_size) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].custom_font_size == in_font_size) {
		return;
	}

	cells.write[in_column].custom_font_size = in_font_size;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

int TreeItem::get_custom_font_size(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), -1);
	return cells[in_column].custom_font_size;
}

void TreeItem::set_tooltip_text(int in_column, const String &in_tooltip) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	cells.write[in_column].tooltip = in_tooltip;
}

String TreeItem::get_tooltip_text(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), "");
	return cells[in_column].tooltip;
}

void TreeItem::set_custom_bg_color(int in_column, const Color &in_color, bool in_bg_outline) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].custom_bg_color && cells[in_column].custom_bg_outline == in_bg_outline && cells[in_column].bg_color == in_color) {
		return;
	}

	cells.write[in_column].custom_bg_color = true;
	cells.write[in_column].custom_bg_outline = in_bg_outline;
	cells.write[in_column].bg_color = in_color;
	_changed_notify(in_column);
}

void TreeItem::clear_custom_bg_color(int in_column) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());
	cells.write[in_column].custom_bg_color = false;
	cells.write[in_column].bg_color = Color();
	_changed_notify(in_column);
}

Color TreeItem::get_custom_bg_color(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Color());
	if (!cells[in_column].custom_bg_color) {
		return Color();
	}
	return cells[in_column].bg_color;
}

void TreeItem::set_custom_as_button(int in_column, bool in_button) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].custom_button == in_button) {
		return;
	}

	cells.write[in_column].custom_button = in_button;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

bool TreeItem::is_custom_set_as_button(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), false);
	return cells[in_column].custom_button;
}

void TreeItem::set_text_alignment(int in_column, HorizontalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].text_alignment == in_alignment) {
		return;
	}

	cells.write[in_column].text_alignment = in_alignment;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

HorizontalAlignment TreeItem::get_text_alignment(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), HORIZONTAL_ALIGNMENT_LEFT);
	return cells[in_column].text_alignment;
}

void TreeItem::set_expand_right(int in_column, bool in_enable) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].expand_right == in_enable) {
		return;
	}

	cells.write[in_column].expand_right = in_enable;
	cells.write[in_column].cached_minimum_size_dirty = true;

	_changed_notify(in_column);
}

bool TreeItem::get_expand_right(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), false);
	return cells[in_column].expand_right;
}

void TreeItem::set_disable_folding(bool in_disable) {
	if (disable_folding != in_disable) {
		disable_folding = in_disable;
		_invalidate_cell_sizes();
		_changed_notify(0);
	}
}

void TreeItem::set_accept_children(bool in_allowed) {
	accepts_children = in_allowed;
}

bool TreeItem::is_accepting_children() const {
	return accepts_children;
}

void TreeItem::_call_recursive_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (in_argcount < 1) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 1;
		return;
	}

	if (!in_args[0]->is_string()) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 0;
		out_error_arg.expected = Variant::STRING_NAME;
		return;
	}

	StringName method = *in_args[0];

	call_recursive(method, &in_args[1], in_argcount - 1, out_error_arg);
}

// Calls this item before its children. The error left behind is the last call's.
void TreeItem::call_recursive(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	callp(in_method, in_args, in_argcount, out_error_arg);
	for (TreeItem *child = first_child; child; child = child->next) {
		child->call_recursive(in_method, in_args, in_argcount, out_error_arg);
	}
}

void TreeItem::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_cell_mode", "column", "mode"), &TreeItem::set_cell_mode);
	ClassRegistry::bind_method(D_METHOD("get_cell_mode", "column"), &TreeItem::get_cell_mode);

	ClassRegistry::bind_method(D_METHOD("set_auto_translate_mode", "column", "mode"), &TreeItem::set_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("get_auto_translate_mode", "column"), &TreeItem::get_auto_translate_mode);

	ClassRegistry::bind_method(D_METHOD("set_edit_multiline", "column", "multiline"), &TreeItem::set_edit_multiline);
	ClassRegistry::bind_method(D_METHOD("is_edit_multiline", "column"), &TreeItem::is_edit_multiline);

	ClassRegistry::bind_method(D_METHOD("set_checked", "column", "checked"), &TreeItem::set_checked);
	ClassRegistry::bind_method(D_METHOD("set_indeterminate", "column", "indeterminate"), &TreeItem::set_indeterminate);
	ClassRegistry::bind_method(D_METHOD("is_checked", "column"), &TreeItem::is_checked);
	ClassRegistry::bind_method(D_METHOD("is_indeterminate", "column"), &TreeItem::is_indeterminate);

	ClassRegistry::bind_method(D_METHOD("propagate_check", "column", "emit_signal"), &TreeItem::propagate_check, DEFVAL(true));

	ClassRegistry::bind_method(D_METHOD("set_text", "column", "text"), &TreeItem::set_text);
	ClassRegistry::bind_method(D_METHOD("get_text", "column"), &TreeItem::get_text);

	ClassRegistry::bind_method(D_METHOD("set_description", "column", "description"), &TreeItem::set_description);
	ClassRegistry::bind_method(D_METHOD("get_description", "column"), &TreeItem::get_description);

	ClassRegistry::bind_method(D_METHOD("set_text_direction", "column", "direction"), &TreeItem::set_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_text_direction", "column"), &TreeItem::get_text_direction);

	ClassRegistry::bind_method(D_METHOD("set_autowrap_mode", "column", "autowrap_mode"), &TreeItem::set_autowrap_mode);
	ClassRegistry::bind_method(D_METHOD("get_autowrap_mode", "column"), &TreeItem::get_autowrap_mode);

	ClassRegistry::bind_method(D_METHOD("set_autowrap_trim_flags", "column", "flags"), &TreeItem::set_autowrap_trim_flags);
	ClassRegistry::bind_method(D_METHOD("get_autowrap_trim_flags", "column"), &TreeItem::get_autowrap_trim_flags);

	ClassRegistry::bind_method(D_METHOD("set_text_overrun_behavior", "column", "overrun_behavior"), &TreeItem::set_text_overrun_behavior);
	ClassRegistry::bind_method(D_METHOD("get_text_overrun_behavior", "column"), &TreeItem::get_text_overrun_behavior);

	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override", "column", "parser"), &TreeItem::set_structured_text_bidi_override);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override", "column"), &TreeItem::get_structured_text_bidi_override);

	ClassRegistry::bind_method(D_METHOD("set_structured_text_bidi_override_options", "column", "args"), &TreeItem::set_structured_text_bidi_override_options);
	ClassRegistry::bind_method(D_METHOD("get_structured_text_bidi_override_options", "column"), &TreeItem::get_structured_text_bidi_override_options);

	ClassRegistry::bind_method(D_METHOD("set_language", "column", "language"), &TreeItem::set_language);
	ClassRegistry::bind_method(D_METHOD("get_language", "column"), &TreeItem::get_language);

	ClassRegistry::bind_method(D_METHOD("set_suffix", "column", "text"), &TreeItem::set_suffix);
	ClassRegistry::bind_method(D_METHOD("get_suffix", "column"), &TreeItem::get_suffix);

	ClassRegistry::bind_method(D_METHOD("set_icon", "column", "texture"), &TreeItem::set_icon);
	ClassRegistry::bind_method(D_METHOD("get_icon", "column"), &TreeItem::get_icon);

	ClassRegistry::bind_method(D_METHOD("set_icon_overlay", "column", "texture"), &TreeItem::set_icon_overlay);
	ClassRegistry::bind_method(D_METHOD("get_icon_overlay", "column"), &TreeItem::get_icon_overlay);

	ClassRegistry::bind_method(D_METHOD("set_icon_region", "column", "region"), &TreeItem::set_icon_region);
	ClassRegistry::bind_method(D_METHOD("get_icon_region", "column"), &TreeItem::get_icon_region);

	ClassRegistry::bind_method(D_METHOD("set_icon_max_width", "column", "width"), &TreeItem::set_icon_max_width);
	ClassRegistry::bind_method(D_METHOD("get_icon_max_width", "column"), &TreeItem::get_icon_max_width);

	ClassRegistry::bind_method(D_METHOD("set_icon_modulate", "column", "modulate"), &TreeItem::set_icon_modulate);
	ClassRegistry::bind_method(D_METHOD("get_icon_modulate", "column"), &TreeItem::get_icon_modulate);

	ClassRegistry::bind_method(D_METHOD("set_range", "column", "value"), &TreeItem::set_range);
	ClassRegistry::bind_method(D_METHOD("get_range", "column"), &TreeItem::get_range);
	ClassRegistry::bind_method(D_METHOD("set_range_config", "column", "min", "max", "step", "expr"), &TreeItem::set_range_config, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_range_config", "column"), &TreeItem::_get_range_config);

	ClassRegistry::bind_method(D_METHOD("set_metadata", "column", "meta"), &TreeItem::set_metadata);
	ClassRegistry::bind_method(D_METHOD("get_metadata", "column"), &TreeItem::get_metadata);

	ClassRegistry::bind_method(D_METHOD("set_custom_draw_callback", "column", "callback"), &TreeItem::set_custom_draw_callback);
	ClassRegistry::bind_method(D_METHOD("get_custom_draw_callback", "column"), &TreeItem::get_custom_draw_callback);

	ClassRegistry::bind_method(D_METHOD("set_custom_stylebox", "column", "stylebox"), &TreeItem::set_custom_stylebox);
	ClassRegistry::bind_method(D_METHOD("get_custom_stylebox", "column"), &TreeItem::get_custom_stylebox);

	ClassRegistry::bind_method(D_METHOD("set_collapsed", "enable"), &TreeItem::set_collapsed);
	ClassRegistry::bind_method(D_METHOD("is_collapsed"), &TreeItem::is_collapsed);

	ClassRegistry::bind_method(D_METHOD("set_collapsed_recursive", "enable"), &TreeItem::set_collapsed_recursive);
	ClassRegistry::bind_method(D_METHOD("is_any_collapsed", "only_visible"), &TreeItem::is_any_collapsed, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("set_visible", "enable"), &TreeItem::set_visible);
	ClassRegistry::bind_method(D_METHOD("is_visible"), &TreeItem::is_visible);
	ClassRegistry::bind_method(D_METHOD("is_visible_in_tree"), &TreeItem::is_visible_in_tree);

	ClassRegistry::bind_method(D_METHOD("uncollapse_tree"), &TreeItem::uncollapse_tree);

	ClassRegistry::bind_method(D_METHOD("set_custom_minimum_height", "height"), &TreeItem::set_custom_minimum_height);
	ClassRegistry::bind_method(D_METHOD("get_custom_minimum_height"), &TreeItem::get_custom_minimum_height);

	ClassRegistry::bind_method(D_METHOD("set_selectable", "column", "selectable"), &TreeItem::set_selectable);
	ClassRegistry::bind_method(D_METHOD("is_selectable", "column"), &TreeItem::is_selectable);

	ClassRegistry::bind_method(D_METHOD("is_selected", "column"), &TreeItem::is_selected);
	ClassRegistry::bind_method(D_METHOD("select", "column", "set_as_cursor"), &TreeItem::select, DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("deselect", "column"), &TreeItem::deselect);

	ClassRegistry::bind_method(D_METHOD("set_editable", "column", "enabled"), &TreeItem::set_editable);
	ClassRegistry::bind_method(D_METHOD("is_editable", "column"), &TreeItem::is_editable);

	ClassRegistry::bind_method(D_METHOD("set_custom_color", "column", "color"), &TreeItem::set_custom_color);
	ClassRegistry::bind_method(D_METHOD("get_custom_color", "column"), &TreeItem::get_custom_color);
	ClassRegistry::bind_method(D_METHOD("clear_custom_color", "column"), &TreeItem::clear_custom_color);

	ClassRegistry::bind_method(D_METHOD("set_custom_font", "column", "font"), &TreeItem::set_custom_font);
	ClassRegistry::bind_method(D_METHOD("get_custom_font", "column"), &TreeItem::get_custom_font);

	ClassRegistry::bind_method(D_METHOD("set_custom_font_size", "column", "font_size"), &TreeItem::set_custom_font_size);
	ClassRegistry::bind_method(D_METHOD("get_custom_font_size", "column"), &TreeItem::get_custom_font_size);

	ClassRegistry::bind_method(D_METHOD("set_custom_bg_color", "column", "color", "just_outline"), &TreeItem::set_custom_bg_color, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("clear_custom_bg_color", "column"), &TreeItem::clear_custom_bg_color);
	ClassRegistry::bind_method(D_METHOD("get_custom_bg_color", "column"), &TreeItem::get_custom_bg_color);

	ClassRegistry::bind_method(D_METHOD("set_custom_as_button", "column", "enable"), &TreeItem::set_custom_as_button);
	ClassRegistry::bind_method(D_METHOD("is_custom_set_as_button", "column"), &TreeItem::is_custom_set_as_button);

	ClassRegistry::bind_method(D_METHOD("clear_buttons"), &TreeItem::clear_buttons);
	ClassRegistry::bind_method(D_METHOD("add_button", "column", "button", "id", "disabled", "tooltip_text", "description"), &TreeItem::add_button, DEFVAL(-1), DEFVAL(false), DEFVAL(""), DEFVAL(""));
	ClassRegistry::bind_method(D_METHOD("get_button_count", "column"), &TreeItem::get_button_count);
	ClassRegistry::bind_method(D_METHOD("get_button_tooltip_text", "column", "button_index"), &TreeItem::get_button_tooltip_text);
	ClassRegistry::bind_method(D_METHOD("get_button_id", "column", "button_index"), &TreeItem::get_button_id);
	ClassRegistry::bind_method(D_METHOD("get_button_by_id", "column", "id"), &TreeItem::get_button_by_id);
	ClassRegistry::bind_method(D_METHOD("get_button_color", "column", "id"), &TreeItem::get_button_color);
	ClassRegistry::bind_method(D_METHOD("get_button", "column", "button_index"), &TreeItem::get_button);
	ClassRegistry::bind_method(D_METHOD("set_button_tooltip_text", "column", "button_index", "tooltip"), &TreeItem::set_button_tooltip_text);
	ClassRegistry::bind_method(D_METHOD("set_button", "column", "button_index", "button"), &TreeItem::set_button);
	ClassRegistry::bind_method(D_METHOD("erase_button", "column", "button_index"), &TreeItem::erase_button);
	ClassRegistry::bind_method(D_METHOD("set_button_description", "column", "button_index", "description"), &TreeItem::set_button_description);
	ClassRegistry::bind_method(D_METHOD("set_button_disabled", "column", "button_index", "disabled"), &TreeItem::set_button_disabled);
	ClassRegistry::bind_method(D_METHOD("set_button_color", "column", "button_index", "color"), &TreeItem::set_button_color);
	ClassRegistry::bind_method(D_METHOD("is_button_disabled", "column", "button_index"), &TreeItem::is_button_disabled);

	ClassRegistry::bind_method(D_METHOD("set_tooltip_text", "column", "tooltip"), &TreeItem::set_tooltip_text);
	ClassRegistry::bind_method(D_METHOD("get_tooltip_text", "column"), &TreeItem::get_tooltip_text);
	ClassRegistry::bind_method(D_METHOD("set_text_alignment", "column", "text_alignment"), &TreeItem::set_text_alignment);
	ClassRegistry::bind_method(D_METHOD("get_text_alignment", "column"), &TreeItem::get_text_alignment);

	ClassRegistry::bind_method(D_METHOD("set_expand_right", "column", "enable"), &TreeItem::set_expand_right);
	ClassRegistry::bind_method(D_METHOD("get_expand_right", "column"), &TreeItem::get_expand_right);

	ClassRegistry::bind_method(D_METHOD("set_disable_folding", "disable"), &TreeItem::set_disable_folding);
	ClassRegistry::bind_method(D_METHOD("is_folding_disabled"), &TreeItem::is_folding_disabled);

	ClassRegistry::bind_method(D_METHOD("set_accept_children", "allowed"), &TreeItem::set_accept_children);
	ClassRegistry::bind_method(D_METHOD("is_accepting_children"), &TreeItem::is_accepting_children);

	ClassRegistry::bind_method(D_METHOD("create_child", "index"), &TreeItem::create_child, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("add_child", "child"), &TreeItem::add_child);
	ClassRegistry::bind_method(D_METHOD("remove_child", "child"), &TreeItem::remove_child);

	ClassRegistry::bind_method(D_METHOD("get_tree"), &TreeItem::get_tree);

	ClassRegistry::bind_method(D_METHOD("get_next"), &TreeItem::get_next);
	ClassRegistry::bind_method(D_METHOD("get_prev"), &TreeItem::get_prev);
	ClassRegistry::bind_method(D_METHOD("get_parent"), &TreeItem::get_parent);
	ClassRegistry::bind_method(D_METHOD("get_first_child"), &TreeItem::get_first_child);

	ClassRegistry::bind_method(D_METHOD("get_next_in_tree", "wrap"), &TreeItem::get_next_in_tree, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_prev_in_tree", "wrap"), &TreeItem::get_prev_in_tree, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("get_next_visible", "wrap"), &TreeItem::get_next_visible, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_prev_visible", "wrap"), &TreeItem::get_prev_visible, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("get_child", "index"), &TreeItem::get_child);
	ClassRegistry::bind_method(D_METHOD("get_child_count"), &TreeItem::get_child_count);
	ClassRegistry::bind_method(D_METHOD("get_children"), &TreeItem::get_children);
	ClassRegistry::bind_method(D_METHOD("get_index"), &TreeItem::get_index);

	ClassRegistry::bind_method(D_METHOD("move_before", "item"), &TreeItem::move_before);
	ClassRegistry::bind_method(D_METHOD("move_after", "item"), &TreeItem::move_after);

	{
		MethodInfo mi;
		mi.name = "call_recursive";
		mi.arguments.push_back(PropertyInfo(Variant::STRING_NAME, "method"));

		ClassRegistry::bind_vararg_method(METHOD_FLAGS_DEFAULT, "call_recursive", &TreeItem::_call_recursive_bind, mi);
	}

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collapsed"), "set_collapsed", "is_collapsed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "visible"), "set_visible", "is_visible");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "disable_folding"), "set_disable_folding", "is_folding_disabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "custom_minimum_height", PROPERTY_HINT_RANGE, "0,1000,1"), "set_custom_minimum_height", "get_custom_minimum_height");

	BIND_ENUM_VALUE(CELL_MODE_STRING);
	BIND_ENUM_VALUE(CELL_MODE_CHECK);
	BIND_ENUM_VALUE(CELL_MODE_RANGE);
	BIND_ENUM_VALUE(CELL_MODE_ICON);
	BIND_ENUM_VALUE(CELL_MODE_CUSTOM);
}

TreeItem::TreeItem(Tree *in_tree_arg) {
	tree = in_tree_arg;
}

TreeItem::~TreeItem() {
	_unlink_from_tree();
	_change_tree(nullptr);

	validate_cache();
	prev = nullptr;
	clear_children();
}

void Tree::_update_theme_item_cache() {
	Control::_update_theme_item_cache();

	theme_cache.base_scale = get_theme_default_base_scale();
}

Size2 Tree::_get_cell_icon_size(const TreeItem::Cell &in_cell) const {
	Size2i size = in_cell.get_icon_size();

	// The theme and the cell can both cap the width. The tighter cap wins, and zero means no cap.
	int cap = MAX(theme_cache.icon_max_width, 0);
	if (in_cell.icon_max_w > 0) {
		cap = cap > 0 ? MIN(cap, in_cell.icon_max_w) : in_cell.icon_max_w;
	}
	if (cap > 0 && size.width > cap) {
		size.height = size.height * cap / size.width;
		size.width = cap;
	}
	return size;
}

int Tree::compute_item_height(TreeItem *in_item) const {
	if ((in_item == root && hide_root) || !in_item->is_visible_in_tree()) {
		return 0;
	}
	RETURN_VALUE_IF(theme_cache.font.is_null(), 0);

	// A row is at least a line of text tall, and at least what its owner asked for.
	const int font_height = cache.font_height != -1 ? cache.font_height : theme_cache.font->get_height(theme_cache.font_size);
	int height = MAX(font_height, in_item->get_custom_minimum_height());
	for (int i = 0; i < columns.size(); i++) {
		height = MAX(height, in_item->get_minimum_size(i).y);
	}
	return height + theme_cache.v_separation;
}

int Tree::get_item_height(TreeItem *in_item) const {
	if (!in_item->is_visible_in_tree()) {
		return 0;
	}
	int height = compute_item_height(in_item);
	height += theme_cache.v_separation;

	if (!in_item->collapsed) { // If not collapsed, check the children.

		TreeItem *c = in_item->first_child;

		while (c) {
			height += get_item_height(c);

			c = c->next;
		}
	}

	return height;
}

Point2i Tree::convert_rtl_position(const Point2i &in_pos_arg, int in_width_arg) const {
	if (cache.rtl) {
		return Point2i(get_size().width - in_pos_arg.x - in_width_arg, in_pos_arg.y);
	}
	return in_pos_arg;
}

Point2 Tree::convert_rtl_position(const Point2 &in_pos_arg, int in_width_arg) const {
	if (cache.rtl) {
		return Point2(get_size().width - in_pos_arg.x - in_width_arg, in_pos_arg.y);
	}
	return in_pos_arg;
}

Rect2i Tree::convert_rtl_rect(const Rect2i &in_rect_arg) const {
	if (cache.rtl) {
		return Rect2i(Point2i(get_size().width - in_rect_arg.position.x - in_rect_arg.size.x, in_rect_arg.position.y), in_rect_arg.size);
	}
	return in_rect_arg;
}

static TextSystem::Direction tree_text_direction(const Control *in_control, Control::TextDirection in_direction) {
	if (in_direction == Control::TEXT_DIRECTION_INHERITED) {
		return in_control->is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR;
	}
	return (TextSystem::Direction)in_direction;
}

void Tree::update_column(int in_col) {
	ColumnInfo &column = columns.write[in_col];
	column.text_buf->clear();
	column.text_buf->set_direction(tree_text_direction(this, column.text_direction));

	column.xl_title = atr(column.title);
	const String &lang = column.language.is_empty() ? _get_locale() : column.language;
	column.text_buf->add_string(column.xl_title, theme_cache.tb_font, theme_cache.tb_font_size, lang);
	column.cached_minimum_width_dirty = true;
}

// The string a cell shows, before its suffix. String and label cells also keep it as `xl_text`.
String Tree::_get_cell_display_text(TreeItem *in_item, int in_col) const {
	const TreeItem::Cell &cell = in_item->cells[in_col];
	if (cell.mode == TreeItem::CELL_MODE_RANGE) {
		const String value_text = _get_range_cell_text(cell);
		return cell.text.is_empty() ? value_text : in_item->atr(in_col, value_text);
	}

	// An editable string is whatever the user typed, so it is never translated.
	const bool keep_as_typed = cell.editable && cell.mode == TreeItem::CELL_MODE_STRING;
	const String shown = keep_as_typed ? cell.text : in_item->atr(in_col, cell.text);
	in_item->cells.write[in_col].xl_text = shown;
	return shown;
}

static BitField<TextSystem::LineBreakFlag> tree_break_flags(TextSystem::AutowrapMode in_mode, BitField<TextSystem::LineBreakFlag> in_trim_flags) {
	BitField<TextSystem::LineBreakFlag> flags = TextSystem::BREAK_MANDATORY | in_trim_flags;
	if (in_mode == TextSystem::AUTOWRAP_ARBITRARY) {
		flags.set_flag(TextSystem::BREAK_GRAPHEME_BOUND);
	}
	if (in_mode == TextSystem::AUTOWRAP_WORD || in_mode == TextSystem::AUTOWRAP_WORD_SMART) {
		flags.set_flag(TextSystem::BREAK_WORD_BOUND);
	}
	if (in_mode == TextSystem::AUTOWRAP_WORD_SMART) {
		flags.set_flag(TextSystem::BREAK_ADAPTIVE);
	}
	return flags;
}

void Tree::update_item_cell(TreeItem *in_item, int in_col) const {
	const TreeItem::Cell &cell = in_item->cells[in_col];
	const Ref<TextParagraph> paragraph = cell.text_buf;
	paragraph->clear();

	// A fixed list shows nothing here. It is shaped where it is drawn.
	if (cell.mode == TreeItem::CELL_MODE_RANGE && !cell.text.is_empty() && !cell.editable) {
		return;
	}

	String shown = _get_cell_display_text(in_item, in_col);
	const TreeItem::Cell &current = in_item->cells[in_col];
	if (!current.suffix.is_empty()) {
		if (!shown.is_empty()) {
			shown += " ";
		}
		shown += current.suffix;
	}

	const Ref<Font> font = current.custom_font.is_valid() ? current.custom_font : theme_cache.font;
	const int font_size = current.custom_font_size > 0 ? current.custom_font_size : theme_cache.font_size;
	const String &lang = current.language.is_empty() ? _get_locale() : current.language;
	paragraph->set_direction(tree_text_direction(this, current.text_direction));
	paragraph->add_string(shown, font, font_size, lang);
	paragraph->set_break_flags(tree_break_flags(current.autowrap_mode, current.autowrap_trim_flags));

	TS->shaped_text_set_bidi_override(paragraph->get_rid(), structured_text_parser(current.st_parser, current.st_args, shown));
	in_item->cells.write[in_col].dirty = false;
}

void Tree::update_item_cache(TreeItem *in_item) const {
	for (int i = 0; i < in_item->cells.size(); i++) {
		update_item_cell(in_item, i);
	}

	TreeItem *c = in_item->first_child;
	while (c) {
		update_item_cache(c);
		c = c->next;
	}
}

int Tree::_count_selected_items(TreeItem *in_from) const {
	int count = 0;
	for (int i = 0; i < columns.size(); i++) {
		if (in_from->is_selected(i)) {
			count++;
		}
	}

	for (TreeItem *c = in_from->get_first_child(); c; c = c->get_next()) {
		count += _count_selected_items(c);
	}

	return count;
}

bool Tree::_is_branch_selected(TreeItem *in_from) const {
	if (in_from->is_any_column_selected()) {
		return true;
	}
	for (TreeItem *child = in_from->get_first_child(); child; child = child->get_next()) {
		if (_is_branch_selected(child)) {
			return true;
		}
	}
	return false;
}

bool Tree::_is_sibling_branch_selected(TreeItem *in_from) const {
	for (TreeItem *sibling = in_from->get_next(); sibling; sibling = sibling->get_next()) {
		if (_is_branch_selected(sibling)) {
			return true;
		}
	}
	return false;
}

void Tree::_range_click_timeout() {
	const bool held = range_item_last && !range_drag_enabled && Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT);
	if (!held) {
		range_click_timer->stop();
		return;
	}

	Point2 pos = get_local_mouse_position() - theme_cache.panel_style->get_offset();
	if (show_column_titles) {
		pos.y -= _get_title_button_height();
		if (pos.y < 0) {
			range_click_timer->stop();
			return;
		}
	}
	if (root) {
		_repeat_range_click(pos);
	}
}

// Clicks again where the mouse rests, so that a held arrow keeps stepping.
void Tree::_repeat_range_click(const Point2 &in_pos) {
	click_handled = false;

	Ref<InputEventMouseButton> modifiers;
	modifiers.instantiate();
	ClickContext click;
	click.limit = _get_content_rect().size;
	click.limit.width += theme_cache.offset.width;
	click.button = MouseButton::LEFT;
	click.mods = modifiers;
	cache.rtl = is_layout_rtl();

	// Activation is emitted after the click, so a handler cannot clear the tree while it is still being walked.
	propagate_mouse_activated = false;
	blocked++;
	_click_tree(click, in_pos + theme_cache.offset);
	blocked--;

	// The first wait is long and the repeats after it are short.
	if (range_click_timer->is_one_shot()) {
		range_click_timer->set_wait_time(0.05);
		range_click_timer->set_one_shot(false);
		range_click_timer->start();
	}
	if (!click_handled) {
		range_click_timer->stop();
	}
	if (propagate_mouse_activated) {
		emit_signal(CACHED_NAME("item_activated"));
		propagate_mouse_activated = false;
	}
}

void Tree::value_editor_changed(double in_value) {
	if (updating_value_editor || !popup_edited_item) {
		return;
	}

	const double step = popup_edited_item->cells[popup_edited_item_col].step;
	line_editor->set_text(String::num(in_value, Math::range_step_decimals(step)));
	queue_redraw();
}

// Built on first use, since most trees never open a choice list.
void Tree::_create_popup_menu() {
	popup_menu = heap_new(PopupMenu);
	popup_menu->set_shrink_width(false);
	popup_menu->hide();
	add_child(popup_menu, false, INTERNAL_MODE_FRONT);
	popup_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &Tree::popup_select));
}

void Tree::_update_popup_menu(const TreeItem::Cell &in_cell) {
	if (!popup_menu) {
		_create_popup_menu();
	}

	popup_menu->clear();
	const int choice_count = in_cell.text.get_slice_count(",");
	for (int position = 0; position < choice_count; position++) {
		const String choice = in_cell.text.get_slicec(',', position);
		popup_menu->add_item(choice.get_slicec(':', 0), tree_choice_value(choice, position));
	}
}

void Tree::_create_value_editor() {
	value_editor = heap_new(HSlider);
	value_editor->set_v_size_flags(SIZE_EXPAND_FILL);
	value_editor->hide();
	popup_editor_vb->add_child(value_editor);
	value_editor->connect(SCENE_NAME(value_changed), member_callable(this, &Tree::value_editor_changed));
}

void Tree::_update_value_editor(const TreeItem::Cell &in_cell) {
	if (!value_editor) {
		_create_value_editor();
	}

	// Loading the slider is not the user changing it.
	updating_value_editor = true;
	value_editor->set_min(in_cell.min);
	value_editor->set_max(in_cell.max);
	value_editor->set_step(in_cell.step);
	value_editor->set_value(in_cell.val);
	value_editor->set_exp_ratio(in_cell.expr);
	updating_value_editor = false;
}

String Tree::_get_range_cell_text(const TreeItem::Cell &in_cell) const {
	if (in_cell.text.is_empty()) {
		return String::num(in_cell.val, Math::range_step_decimals(in_cell.step));
	}

	const Vector<String> choices = in_cell.text.split(",");
	const int picked = (int)in_cell.val;
	for (int i = 0; i < choices.size(); i++) {
		if (tree_choice_value(choices[i], i) == picked) {
			return choices[i].get_slicec(':', 0);
		}
	}
	return ETR("(Other)");
}

void Tree::popup_select(int in_option) {
	if (!popup_edited_item || popup_edited_item_col < 0 || popup_edited_item_col >= columns.size()) {
		return;
	}

	popup_edited_item->cells.write[popup_edited_item_col].val = in_option;
	queue_redraw();
	item_edited(popup_edited_item_col, popup_edited_item);
}

void Tree::_incr_search_as_needed(const Ref<InputEventKey> &in_event_key) {
	if (!get_viewport()->is_input_handled()) {
		_do_incr_search(String::chr(in_event_key->get_unicode()));
	}
}

void Tree::_on_dropping_unfold_timer_timeout() {
	if (enable_drag_unfolding && drop_mode_over && (drop_mode_section == 0 || drop_mode_section == 2)) {
		drop_mode_over->set_collapsed(false);
	}
}

void Tree::_reset_drop_mode_over() {
	drop_mode_over = nullptr;
	if (!dropping_unfold_timer->is_stopped()) {
		dropping_unfold_timer->stop();
	}
}

void Tree::_queue_update_hovered_item() {
	if (hovered_update_queued) {
		return;
	}
	hovered_update_queued = true;
	member_callable(this, &Tree::_determine_hovered_item).call_deferred();
}

bool Tree::is_editing() {
	return popup_editor->is_visible();
}

void Tree::set_editor_selection(int in_from_line, int in_to_line, int in_from_column, int in_to_column, int in_caret) {
	if (in_from_column == -1 || in_to_column == -1) {
		line_editor->select(in_from_line, in_to_line);
	} else {
		text_editor->select(in_from_line, in_from_column, in_to_line, in_to_column, in_caret);
	}
}

Size2 Tree::get_internal_min_size() const {
	Size2i size;
	if (root) {
		size.height += get_item_height(root);
	}
	for (int i = 0; i < columns.size(); i++) {
		size.width += get_column_minimum_width(i);
	}

	return size;
}

int Tree::_get_title_button_height() const {
	RETURN_VALUE_IF(theme_cache.tb_font.is_null() || theme_cache.title_button.is_null(), 0);
	if (!show_column_titles) {
		return 0;
	}

	const real_t padding = theme_cache.title_button->get_minimum_size().height;
	int tallest = 0;
	for (const ColumnInfo &column : columns) {
		tallest = MAX(tallest, column.text_buf->get_size().y + padding);
	}
	return tallest;
}

void Tree::_on_mouse_exit() {
	hovered_pos = Vector2(-1.0, -1.0);
	is_mouse_hovering = false;
	if (enable_drag_unfolding && drop_mode_over) {
		_reset_drop_mode_over();
	}

	if (!cache.hover_header_row && !cache.hover_item) {
		return;
	}
	cache.hover_header_row = false;
	cache.hover_header_column = -1;
	cache.hover_item = nullptr;
	cache.hover_column = -1;
	cache.hover_button_index_in_column = -1;
	queue_redraw();
}

// Dragging near an edge scrolls the rows, except while a tab is dragged past on its way elsewhere.
void Tree::_on_drag_begin() {
	single_select_defer = nullptr;
	if (theme_cache.scroll_speed <= 0) {
		return;
	}
	const Dictionary drag_data = get_viewport()->gui_get_drag_data();
	if (drag_data.get("type", "").operator String() != "tab") {
		scrolling = true;
		set_internal_frame_enabled(true);
	}
}

void Tree::_on_drag_end() {
	drop_mode_flags = 0;
	dragging_within_self = false;
	_reset_drop_mode_over();
	scrolling = false;
	set_internal_frame_enabled(false);
	queue_redraw();
}

void Tree::_follow_with_popup_editor() {
	if (!popup_edited_item || !popup_editor->is_visible()) {
		return;
	}
	const Rect2 rect = _get_focus_rect(popup_edited_item, selected_col);
	popup_editor->set_position(get_screen_position() + rect.position);
	popup_editor->set_size(rect.size);
	popup_editor->child_controls_changed();
}

void Tree::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_EXIT_STAGE:
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE: {
			_forget_accessibility_elements();
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			_update_accessibility();
		} break;

		case NOTIFICATION_FOCUS_ENTER: {
			if (get_viewport()) {
				focus_in_id = get_viewport()->get_processed_events_count();
			}
		} break;

		case NOTIFICATION_MOUSE_ENTER: {
			is_mouse_hovering = true;
			_determine_hovered_item();
		} break;

		case NOTIFICATION_MOUSE_EXIT: {
			_on_mouse_exit();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible()) {
				drag_touching = false;
				popup_editor->hide();
			}
		} break;

		case NOTIFICATION_DRAG_END: {
			_on_drag_end();
		} break;

		case NOTIFICATION_DRAG_BEGIN: {
			_on_drag_begin();
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			_scroll_on_frame();
		} break;

		case NOTIFICATION_DRAW: {
			_draw_frame();
		} break;

		case NOTIFICATION_THEME_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED: {
			_update_all();
		} break;

		case NOTIFICATION_RESIZED:
		case NOTIFICATION_TRANSFORM_CHANGED: {
			_follow_with_popup_editor();
		} break;
	}
}

void Tree::set_self_modulate(const Color &in_self_modulate) {
	if (get_self_modulate() == in_self_modulate) {
		return;
	}

	CanvasItem::set_self_modulate(in_self_modulate);
	RS::get_singleton()->canvas_item_set_self_modulate(header_ci, in_self_modulate);
	RS::get_singleton()->canvas_item_set_self_modulate(last_sticky_ci, in_self_modulate);
	RS::get_singleton()->canvas_item_set_self_modulate(content_ci, in_self_modulate);
	RS::get_singleton()->canvas_item_set_self_modulate(custom_ci, in_self_modulate);
	RS::get_singleton()->canvas_item_set_self_modulate(stylebox_ci, in_self_modulate);
	RS::get_singleton()->canvas_item_set_self_modulate(drop_indicator_ci, in_self_modulate);
}

void Tree::_update_all() {
	cache.font_height = theme_cache.font->get_height(theme_cache.font_size);
	for (int i = 0; i < columns.size(); i++) {
		update_column(i);
	}
	if (root) {
		update_item_cache(root);
	}
}

Size2 Tree::get_minimum_size() const {
	Size2 frame(0, _get_title_button_height());
	if (theme_cache.panel_style.is_valid()) {
		frame += theme_cache.panel_style->get_minimum_size();
	}

	// A direction that scrolls asks for no room for the rows, only for the bar that moves them.
	Size2 rows = get_internal_min_size();
	if (h_scroll_enabled) {
		rows.x = 0;
		frame.y += h_scroll->get_bound_minimum_size().height;
	}
	if (v_scroll_enabled) {
		rows.y = 0;
		frame.x += v_scroll->get_bound_minimum_size().width;
	}
	return frame + rows;
}

TreeItem *Tree::_create_root() {
	TreeItem *item = heap_new(TreeItem(this));
	RETURN_VALUE_IF_NULL(item, nullptr);
	item->cells.resize(columns.size());
	item->is_root = true;
	root = item;
	return item;
}

TreeItem *Tree::create_item(TreeItem *in_parent, int in_index) {
	RETURN_VALUE_IF_MSG(blocked > 0, nullptr, "The tree cannot create items during mouse selection events.");
	if (in_parent) {
		RETURN_VALUE_IF_MSG(in_parent->tree != this, nullptr, "A different tree owns the given parent");
	}

	// Without a parent the item goes under the root, or becomes it.
	TreeItem *parent = in_parent ? in_parent : root;
	TreeItem *item = parent ? parent->create_child(in_index) : _create_root();
	_queue_update_hovered_item();
	queue_accessibility_update();
	return item;
}

TreeItem *Tree::get_last_item() const {
	return root ? root->_get_deepest_last(false) : nullptr;
}

void Tree::item_edited(int in_column, TreeItem *in_item, MouseButton in_custom_mouse_index) {
	edited_item = in_item;
	edited_col = in_column;
	if (in_item != nullptr && in_column >= 0 && in_column < in_item->cells.size()) {
		edited_item->cells.write[in_column].dirty = true;
		edited_item->cells.write[in_column].cached_minimum_size_dirty = true;
	}
	emit_signal(CACHED_NAME("item_edited"));
	if (in_custom_mouse_index != MouseButton::NONE) {
		emit_signal(CACHED_NAME("custom_item_clicked"), in_custom_mouse_index);
	}
	queue_accessibility_update();
}

void Tree::item_changed(int in_column, TreeItem *in_item) {
	if (in_item != nullptr) {
		if (in_column >= 0 && in_column < in_item->cells.size()) {
			in_item->cells.write[in_column].dirty = true;
			columns.write[in_column].cached_minimum_width_dirty = true;
		} else if (in_column == -1) {
			for (int i = 0; i < in_item->cells.size(); i++) {
				in_item->cells.write[i].dirty = true;
				columns.write[i].cached_minimum_width_dirty = true;
			}
		}
		in_item->accessibility_row_dirty = true;
	}
	update_min_size_for_item_change();
	queue_accessibility_update();
	queue_redraw();
}

void Tree::_set_cursor(TreeItem *in_item, int in_column) {
	selected_item = in_item;
	selected_col = in_column;
	selected_button = -1;
}

// One row's selection moved, so its picture and its accessibility node are stale.
void Tree::_row_changed(TreeItem *in_item) {
	in_item->accessibility_row_dirty = true;
	_queue_refresh();
}

void Tree::item_selected(int in_column, TreeItem *in_item, bool in_set_as_cursor) {
	if (select_mode != SELECT_MULTI) {
		select_single_item(in_item, root, in_column);
		_row_changed(in_item);
		return;
	}
	if (!in_item->cells[in_column].selectable) {
		return;
	}

	in_item->cells.write[in_column].selected = true;
	if (in_set_as_cursor) {
		_set_cursor(in_item, in_column);
	}
	_row_changed(in_item);
}

void Tree::item_deselected(int in_column, TreeItem *in_item) {
	// Multi select leaves the cursor on the cell. The other modes drop the selection they were holding.
	if (select_mode == SELECT_MULTI) {
		selected_item = in_item;
		selected_col = in_column;
	} else if (selected_item == in_item && (select_mode == SELECT_ROW || (select_mode == SELECT_SINGLE && selected_col == in_column))) {
		selected_item = nullptr;
		selected_col = -1;
	}
	selected_button = -1;

	if (select_mode == SELECT_MULTI || select_mode == SELECT_SINGLE) {
		in_item->cells.write[in_column].selected = false;
	} else if (select_mode == SELECT_ROW) {
		for (TreeItem::Cell &cell : in_item->cells) {
			cell.selected = false;
		}
	}
	_row_changed(in_item);
}

void Tree::update_min_size_for_item_change() {
	// Only need to update when any scroll bar is disabled because that's the only time item size
	// affects tree size.
	if (!h_scroll_enabled || !v_scroll_enabled) {
		update_minimum_size();
	}
}

// The picture and the accessibility tree are rebuilt together.
void Tree::_queue_refresh() {
	queue_accessibility_update();
	queue_redraw();
}

void Tree::set_select_mode(SelectMode in_mode) {
	select_mode = in_mode;
	if (selected_item) {
		queue_redraw();
	}
}

Tree::SelectMode Tree::get_select_mode() const {
	return select_mode;
}

void Tree::deselect_all() {
	TreeItem *item = root;
	while (item) {
		const int columns_to_clear = select_mode == SELECT_ROW ? 1 : columns.size();
		for (int column = 0; column < columns_to_clear; column++) {
			item->deselect(column);
		}
		TreeItem *prev_item = item;
		item = get_next_selected(root);
		RETURN_IF(item == prev_item); // A cell that will not clear would loop forever.
	}

	_set_cursor(nullptr, -1);
	_queue_refresh();
}

bool Tree::is_anything_selected() {
	return (selected_item != nullptr);
}

void Tree::clear() {
	RETURN_IF_MSG(blocked > 0, "The tree cannot be cleared during mouse selection events.");

	// A press that was going to open an editor has no item left to edit.
	if (pressing_for_editor && range_drag_enabled) {
		range_drag_enabled = false;
		Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);
		warp_mouse(range_drag_capture_pos);
	}
	pressing_for_editor = false;

	if (root) {
		heap_delete(root);
		root = nullptr;
	}
	selected_item = nullptr;
	edited_item = nullptr;
	popup_edited_item = nullptr;
	popup_pressing_edited_item = nullptr;

	_determine_hovered_item();
	_queue_refresh();
}

void Tree::set_hide_root(bool in_enabled) {
	if (hide_root != in_enabled) {
		hide_root = in_enabled;
		_queue_refresh();
		update_minimum_size();
	}
}

bool Tree::is_root_hidden() const {
	return hide_root;
}

// A column's width is cached, so anything that changes how it is sized drops the cache.
void Tree::_column_sizing_changed(int in_column) {
	columns.write[in_column].cached_minimum_width_dirty = true;
	_queue_refresh();
}

void Tree::set_column_custom_minimum_width(int in_column, int in_min_width) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());
	if (in_min_width >= 0 && columns[in_column].custom_min_width != in_min_width) {
		columns.write[in_column].custom_min_width = in_min_width;
		_column_sizing_changed(in_column);
	}
}

void Tree::set_column_expand(int in_column, bool in_expand) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());
	if (columns[in_column].expand != in_expand) {
		columns.write[in_column].expand = in_expand;
		_column_sizing_changed(in_column);
	}
}

void Tree::set_column_expand_ratio(int in_column, int in_ratio) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());
	if (columns[in_column].expand_ratio != in_ratio) {
		columns.write[in_column].expand_ratio = in_ratio;
		_column_sizing_changed(in_column);
	}
}

void Tree::set_column_clip_content(int in_column, bool in_fit) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());
	if (columns[in_column].clip_content != in_fit) {
		columns.write[in_column].clip_content = in_fit;
		_column_sizing_changed(in_column);
	}
}

bool Tree::is_column_expanding(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), false);

	return columns[in_column].expand;
}

int Tree::get_column_expand_ratio(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), 1);

	return columns[in_column].expand_ratio;
}

bool Tree::is_column_clipping_content(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), false);

	return columns[in_column].clip_content;
}

void Tree::set_selected(TreeItem *in_item, int in_column) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());
	RETURN_IF_NULL(in_item);
	RETURN_IF_MSG(in_item->get_tree() != this, "The provided TreeItem does not belong to this Tree. Ensure that the TreeItem is a part of the Tree before setting it as selected.");

	select_single_item(in_item, get_root(), in_column);
}

TreeItem *Tree::get_next_selected(TreeItem *in_item) {
	if (!root) {
		return nullptr;
	}

	// Rows under a fold are searched too.
	TreeItem *item = in_item ? in_item->_get_next_in_tree(false, true) : root;
	for (; item; item = item->_get_next_in_tree(false, true)) {
		for (const TreeItem::Cell &cell : item->cells) {
			if (cell.selected) {
				return item;
			}
		}
	}
	return nullptr;
}

int Tree::_widen_for_title(int in_column, int in_width) const {
	const float padding = theme_cache.title_button->get_margin(SIDE_LEFT) + theme_cache.title_button->get_margin(SIDE_RIGHT);
	const real_t title_width = theme_cache.font->get_string_size(columns[in_column].xl_title, HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size).width;
	return MAX(title_width + padding, in_width);
}

// The first column also holds each row's indent. Ancestors are only counted when the walk climbs out of a branch.
int Tree::_widen_for_rows(int in_column, int in_width) const {
	int width = in_width;
	int depth = 1;
	TreeItem *last = nullptr;
	for (TreeItem *item = hide_root ? root->get_next_visible() : root; item; last = item, item = item->get_next_visible()) {
		if (in_column == 0 && last && item->parent != last->parent) {
			depth = item->parent == last ? depth + 1 : _get_item_depth(item) + 1;
		}
		const int indent = in_column == 0 ? theme_cache.item_margin * depth : theme_cache.h_separation;
		width = MAX(width, item->get_minimum_size(in_column).width + indent);
	}
	return width;
}

int Tree::get_column_minimum_width(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), -1);

	if (columns[in_column].cached_minimum_width_dirty) {
		int width = columns[in_column].custom_min_width;
		if (show_column_titles) {
			width = _widen_for_title(in_column, width);
		}
		if (root && !columns[in_column].clip_content) {
			width = _widen_for_rows(in_column, width);
		}
		columns.get(in_column).cached_minimum_width = width;
		columns.get(in_column).cached_minimum_width_dirty = false;
	}

	return columns[in_column].cached_minimum_width;
}

int Tree::get_column_width(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), -1);

	int width = get_column_minimum_width(in_column);
	if (!columns[in_column].expand) {
		return width;
	}

	// Expanding columns split the room no column needs, in proportion to their ratios.
	int spare = _get_content_rect().size.width;
	int ratio_total = 0;
	for (int i = 0; i < columns.size(); i++) {
		spare -= get_column_minimum_width(i);
		ratio_total += columns[i].expand ? columns[i].expand_ratio : 0;
	}
	if (spare >= ratio_total && ratio_total > 0) {
		width += spare * columns[in_column].expand_ratio / ratio_total;
	}
	return width;
}

void Tree::propagate_set_columns(TreeItem *in_item) {
	in_item->cells.resize(columns.size());
	in_item->accessibility_row_dirty = true;
	in_item->_free_cell_elements();

	for (TreeItem *child = in_item->first_child; child; child = child->next) {
		propagate_set_columns(child);
	}
}

void Tree::set_columns(int in_columns) {
	RETURN_IF(in_columns < 1);
	RETURN_IF_MSG(blocked > 0, "The number of columns cannot be changed during mouse selection events.");

	// The columns about to go own accessibility elements.
	for (int i = in_columns; i < columns.size(); i++) {
		const RID element = columns[i].accessibility_col_element;
		if (element.is_valid()) {
			AccessibilitySystem::get_singleton()->free_element(element);
			columns.write[i].accessibility_col_element = RID();
		}
	}
	columns.resize(in_columns);

	if (root) {
		propagate_set_columns(root);
	}
	if (selected_col >= in_columns) {
		selected_col = in_columns - 1;
		selected_button = -1;
	}
	update_min_size_for_item_change();
	_queue_refresh();
}

Rect2 Tree::get_custom_popup_rect() const {
	return custom_popup_rect;
}

int Tree::get_item_offset(TreeItem *in_item) const {
	TreeItem *item = root;
	int offset = _get_title_button_height();
	for (; item; item = item->_get_next_in_tree()) {
		if (item == in_item) {
			return offset;
		}
		if ((item != root || !hide_root) && item->is_visible_in_tree()) {
			offset += compute_item_height(item) + theme_cache.v_separation;
		}
	}
	return 0;
}

void Tree::set_column_titles_visible(bool in_show) {
	if (show_column_titles != in_show) {
		show_column_titles = in_show;
		_queue_refresh();
		update_minimum_size();
	}
}

bool Tree::are_column_titles_visible() const {
	return show_column_titles;
}

void Tree::_reshape_column_title(int in_column) {
	update_column(in_column);
	_queue_refresh();
}

void Tree::set_column_title(int in_column, const String &in_title) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());
	if (columns[in_column].title != in_title) {
		columns.write[in_column].title = in_title;
		_reshape_column_title(in_column);
	}
}

String Tree::get_column_title(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), "");
	return columns[in_column].title;
}

void Tree::set_column_title_tooltip_text(int in_column, const String &in_tooltip) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());
	columns.write[in_column].title_tooltip = in_tooltip;
}

String Tree::get_column_title_tooltip_text(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), "");
	return columns[in_column].title_tooltip;
}

void Tree::set_column_title_alignment(int in_column, HorizontalAlignment in_alignment) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());

	if (in_alignment == HORIZONTAL_ALIGNMENT_FILL) {
		PRINT_WARNING("HORIZONTAL_ALIGNMENT_FILL is not supported for column titles.");
	}
	if (columns[in_column].title_alignment != in_alignment) {
		columns.write[in_column].title_alignment = in_alignment;
		_reshape_column_title(in_column);
	}
}

HorizontalAlignment Tree::get_column_title_alignment(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), HorizontalAlignment::HORIZONTAL_ALIGNMENT_CENTER);
	return columns[in_column].title_alignment;
}

void Tree::set_column_title_direction(int in_column, Control::TextDirection in_text_direction) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);
	if (columns[in_column].text_direction != in_text_direction) {
		columns.write[in_column].text_direction = in_text_direction;
		_reshape_column_title(in_column);
	}
}

Control::TextDirection Tree::get_column_title_direction(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), TEXT_DIRECTION_INHERITED);
	return columns[in_column].text_direction;
}

void Tree::set_column_title_language(int in_column, const String &in_language) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());
	if (columns[in_column].language != in_language) {
		columns.write[in_column].language = in_language;
		_reshape_column_title(in_column);
	}
}

String Tree::get_column_title_language(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), "");
	return columns[in_column].language;
}

Point2 Tree::get_scroll() const {
	Point2 ofs;
	if (h_scroll->is_visible_in_stage()) {
		ofs.x = h_scroll->get_value();
	}
	if (v_scroll->is_visible_in_stage()) {
		ofs.y = v_scroll->get_value();
	}
	return ofs;
}

void Tree::set_h_scroll_enabled(bool in_enable) {
	if (h_scroll_enabled == in_enable) {
		return;
	}

	h_scroll_enabled = in_enable;
	update_minimum_size();
}

bool Tree::is_h_scroll_enabled() const {
	return h_scroll_enabled;
}

void Tree::set_v_scroll_enabled(bool in_enable) {
	if (v_scroll_enabled == in_enable) {
		return;
	}

	v_scroll_enabled = in_enable;
	update_minimum_size();
}

bool Tree::is_v_scroll_enabled() const {
	return v_scroll_enabled;
}

void Tree::set_scroll_hint_mode(ScrollHintMode in_mode) {
	if (scroll_hint_mode == in_mode) {
		return;
	}

	scroll_hint_mode = in_mode;
	queue_redraw();
}

Tree::ScrollHintMode Tree::get_scroll_hint_mode() const {
	return scroll_hint_mode;
}

void Tree::set_tile_scroll_hint(bool in_enable) {
	if (tile_scroll_hint == in_enable) {
		return;
	}

	tile_scroll_hint = in_enable;
	queue_redraw();
}

bool Tree::is_scroll_hint_tiled() {
	return tile_scroll_hint;
}

TreeItem *Tree::_search_item_text(TreeItem *in_at, const String &in_find, int *out_col, bool in_selectable, bool in_backwards) {
	TreeItem *from = in_at;
	TreeItem *loop = nullptr; // Safe-guard against infinite loop.

	while (in_at) {
		for (int i = 0; i < columns.size(); i++) {
			if (in_at->get_text(i).findn(in_find) == 0 && (!in_selectable || in_at->is_selectable(i))) {
				if (out_col) {
					*out_col = i;
				}
				return in_at;
			}
		}

		if (in_backwards) {
			in_at = in_at->get_prev_visible(true);
		} else {
			in_at = in_at->get_next_visible(true);
		}

		if ((in_at) == from) {
			break;
		}

		if (!loop) {
			loop = in_at;
		} else if (loop == in_at) {
			break;
		}
	}

	return nullptr;
}

TreeItem *Tree::search_item_text(const String &in_find, int *out_col, bool in_selectable) {
	TreeItem *from = get_selected();

	if (!from) {
		from = root;
	}
	if (!from) {
		return nullptr;
	}

	return _search_item_text(from->get_next_visible(true), in_find, out_col, in_selectable);
}

TreeItem *Tree::get_item_with_text(const String &in_find) const {
	for (TreeItem *current = root; current; current = current->get_next_visible()) {
		for (int i = 0; i < columns.size(); i++) {
			if (current->get_text(i) == in_find) {
				return current;
			}
		}
	}
	return nullptr;
}

TreeItem *Tree::get_item_with_metadata(const Variant &in_find, int in_column) const {
	// A negative column means any column.
	const int first_column = in_column < 0 ? 0 : in_column;
	const int last_column = in_column < 0 ? columns.size() - 1 : in_column;
	for (TreeItem *item = root; item; item = item->get_next_in_tree()) {
		for (int column = first_column; column <= last_column; column++) {
			if (item->get_metadata(column) == in_find) {
				return item;
			}
		}
	}
	return nullptr;
}

void Tree::_do_incr_search(const String &in_add) {
	const uint64_t now = OS::get_singleton()->get_ticks_usec() / 1000;
	const uint64_t search_window_msec = uint64_t(GET_PROJECT_SETTING_CACHED(uint64_t, "gui/timers/incremental_search_max_interval_msec"));
	// A pause starts over. Repeating the one letter typed so far keeps it, which steps through the matches.
	if (now - last_keypress > search_window_msec) {
		incr_search = in_add;
	} else if (incr_search != in_add) {
		incr_search += in_add;
	}
	last_keypress = now;

	int column;
	TreeItem *match = search_item_text(incr_search, &column, true);
	if (!match) {
		return;
	}
	if (select_mode == SELECT_MULTI) {
		match->set_as_cursor(column);
	} else {
		match->select(column);
	}
	ensure_cursor_is_visible();
}

bool Tree::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	if (drag_touching) {
		// Disable data drag & drop when touch dragging.
		return false;
	}

	return Control::can_drop_data(in_point, in_data_arg);
}

Variant Tree::get_drag_data(const Point2 &in_point) {
	if (drag_touching) {
		// Disable data drag & drop when touch dragging.
		return Variant();
	}
	dragging_within_self = true;
	return Control::get_drag_data(in_point);
}

void Tree::set_cursor_can_exit_tree(bool in_enable) {
	cursor_can_exit_tree = in_enable;
}

void Tree::set_hide_folding(bool in_hide) {
	if (hide_folding == in_hide) {
		return;
	}

	hide_folding = in_hide;
	queue_redraw();
}

bool Tree::is_folding_hidden() const {
	return hide_folding;
}

void Tree::set_enable_recursive_folding(bool in_enable) {
	enable_recursive_folding = in_enable;
}

bool Tree::is_recursive_folding_enabled() const {
	return enable_recursive_folding;
}

void Tree::set_enable_drag_unfolding(bool in_enable) {
	if (enable_drag_unfolding == in_enable) {
		return;
	}

	enable_drag_unfolding = in_enable;
	if (!enable_drag_unfolding && !dropping_unfold_timer->is_stopped()) {
		dropping_unfold_timer->stop();
	}
}

bool Tree::is_drag_unfolding_enabled() const {
	return enable_drag_unfolding;
}

void Tree::set_drop_mode_flags(int in_flags_arg) {
	if (drop_mode_flags == in_flags_arg) {
		return;
	}
	drop_mode_flags = in_flags_arg;
	if (drop_mode_flags == 0) {
		_reset_drop_mode_over();
	}

	queue_redraw();
}

int Tree::get_drop_mode_flags() const {
	return drop_mode_flags;
}

void Tree::set_edit_checkbox_cell_only_when_checkbox_is_pressed(bool in_enable) {
	force_edit_checkbox_only_on_checkbox = in_enable;
}

bool Tree::get_edit_checkbox_cell_only_when_checkbox_is_pressed() const {
	return force_edit_checkbox_only_on_checkbox;
}

void Tree::set_allow_rmb_select(bool in_allow) {
	allow_rmb_select = in_allow;
}

bool Tree::get_allow_rmb_select() const {
	return allow_rmb_select;
}

void Tree::set_allow_reselect(bool in_allow) {
	allow_reselect = in_allow;
}

bool Tree::get_allow_reselect() const {
	return allow_reselect;
}

void Tree::set_allow_search(bool in_allow) {
	allow_search = in_allow;
}

bool Tree::get_allow_search() const {
	return allow_search;
}

void Tree::set_auto_tooltip(bool in_enable) {
	enable_auto_tooltip = in_enable;
}

bool Tree::is_auto_tooltip_enabled() const {
	return enable_auto_tooltip;
}

void Tree::register_members() {
	ClassRegistry::bind_method(D_METHOD("clear"), &Tree::clear);
	ClassRegistry::bind_method(D_METHOD("create_item", "parent", "index"), &Tree::create_item, DEFVAL(Variant()), DEFVAL(-1));

	ClassRegistry::bind_method(D_METHOD("get_root"), &Tree::get_root);
	ClassRegistry::bind_method(D_METHOD("set_column_custom_minimum_width", "column", "min_width"), &Tree::set_column_custom_minimum_width);
	ClassRegistry::bind_method(D_METHOD("set_column_expand", "column", "expand"), &Tree::set_column_expand);
	ClassRegistry::bind_method(D_METHOD("set_column_expand_ratio", "column", "ratio"), &Tree::set_column_expand_ratio);
	ClassRegistry::bind_method(D_METHOD("set_column_clip_content", "column", "enable"), &Tree::set_column_clip_content);
	ClassRegistry::bind_method(D_METHOD("is_column_expanding", "column"), &Tree::is_column_expanding);
	ClassRegistry::bind_method(D_METHOD("is_column_clipping_content", "column"), &Tree::is_column_clipping_content);
	ClassRegistry::bind_method(D_METHOD("get_column_expand_ratio", "column"), &Tree::get_column_expand_ratio);

	ClassRegistry::bind_method(D_METHOD("get_column_width", "column"), &Tree::get_column_width);

	ClassRegistry::bind_method(D_METHOD("get_custom_drawing_canvas_item"), &Tree::get_custom_drawing_canvas_item);

	ClassRegistry::bind_method(D_METHOD("set_hide_root", "enable"), &Tree::set_hide_root);
	ClassRegistry::bind_method(D_METHOD("is_root_hidden"), &Tree::is_root_hidden);
	ClassRegistry::bind_method(D_METHOD("get_next_selected", "from"), &Tree::get_next_selected);
	ClassRegistry::bind_method(D_METHOD("get_selected"), &Tree::get_selected);
	ClassRegistry::bind_method(D_METHOD("set_selected", "item", "column"), &Tree::set_selected);
	ClassRegistry::bind_method(D_METHOD("get_selected_column"), &Tree::get_selected_column);
	ClassRegistry::bind_method(D_METHOD("get_pressed_button"), &Tree::get_pressed_button);
	ClassRegistry::bind_method(D_METHOD("set_select_mode", "mode"), &Tree::set_select_mode);
	ClassRegistry::bind_method(D_METHOD("get_select_mode"), &Tree::get_select_mode);
	ClassRegistry::bind_method(D_METHOD("deselect_all"), &Tree::deselect_all);

	ClassRegistry::bind_method(D_METHOD("set_columns", "amount"), &Tree::set_columns);
	ClassRegistry::bind_method(D_METHOD("get_columns"), &Tree::get_columns);

	ClassRegistry::bind_method(D_METHOD("get_edited"), &Tree::get_edited);
	ClassRegistry::bind_method(D_METHOD("get_edited_column"), &Tree::get_edited_column);
	ClassRegistry::bind_method(D_METHOD("edit_selected", "force_edit"), &Tree::edit_selected, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_custom_popup_rect"), &Tree::get_custom_popup_rect);
	ClassRegistry::bind_method(D_METHOD("get_item_area_rect", "item", "column", "button_index"), &Tree::get_item_rect, DEFVAL(-1), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("get_item_at_position", "position"), &Tree::get_item_at_position);
	ClassRegistry::bind_method(D_METHOD("get_column_at_position", "position"), &Tree::get_column_at_position);
	ClassRegistry::bind_method(D_METHOD("get_drop_section_at_position", "position"), &Tree::get_drop_section_at_position);
	ClassRegistry::bind_method(D_METHOD("get_button_id_at_position", "position"), &Tree::get_button_id_at_position);

	ClassRegistry::bind_method(D_METHOD("ensure_cursor_is_visible"), &Tree::ensure_cursor_is_visible);

	ClassRegistry::bind_method(D_METHOD("set_column_titles_visible", "visible"), &Tree::set_column_titles_visible);
	ClassRegistry::bind_method(D_METHOD("are_column_titles_visible"), &Tree::are_column_titles_visible);

	ClassRegistry::bind_method(D_METHOD("set_column_title", "column", "title"), &Tree::set_column_title);
	ClassRegistry::bind_method(D_METHOD("get_column_title", "column"), &Tree::get_column_title);

	ClassRegistry::bind_method(D_METHOD("set_column_title_tooltip_text", "column", "tooltip_text"), &Tree::set_column_title_tooltip_text);
	ClassRegistry::bind_method(D_METHOD("get_column_title_tooltip_text", "column"), &Tree::get_column_title_tooltip_text);

	ClassRegistry::bind_method(D_METHOD("set_column_title_alignment", "column", "title_alignment"), &Tree::set_column_title_alignment);
	ClassRegistry::bind_method(D_METHOD("get_column_title_alignment", "column"), &Tree::get_column_title_alignment);

	ClassRegistry::bind_method(D_METHOD("set_column_title_direction", "column", "direction"), &Tree::set_column_title_direction);
	ClassRegistry::bind_method(D_METHOD("get_column_title_direction", "column"), &Tree::get_column_title_direction);

	ClassRegistry::bind_method(D_METHOD("set_column_title_language", "column", "language"), &Tree::set_column_title_language);
	ClassRegistry::bind_method(D_METHOD("get_column_title_language", "column"), &Tree::get_column_title_language);

	ClassRegistry::bind_method(D_METHOD("get_scroll"), &Tree::get_scroll);
	ClassRegistry::bind_method(D_METHOD("scroll_to_item", "item", "center_on_item"), &Tree::scroll_to_item, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("set_h_scroll_enabled", "h_scroll"), &Tree::set_h_scroll_enabled);
	ClassRegistry::bind_method(D_METHOD("is_h_scroll_enabled"), &Tree::is_h_scroll_enabled);

	ClassRegistry::bind_method(D_METHOD("set_v_scroll_enabled", "h_scroll"), &Tree::set_v_scroll_enabled);
	ClassRegistry::bind_method(D_METHOD("is_v_scroll_enabled"), &Tree::is_v_scroll_enabled);

	ClassRegistry::bind_method(D_METHOD("set_scroll_hint_mode", "scroll_hint_mode"), &Tree::set_scroll_hint_mode);
	ClassRegistry::bind_method(D_METHOD("get_scroll_hint_mode"), &Tree::get_scroll_hint_mode);

	ClassRegistry::bind_method(D_METHOD("set_tile_scroll_hint", "tile_scroll_hint"), &Tree::set_tile_scroll_hint);
	ClassRegistry::bind_method(D_METHOD("is_scroll_hint_tiled"), &Tree::is_scroll_hint_tiled);

	ClassRegistry::bind_method(D_METHOD("set_hide_folding", "hide"), &Tree::set_hide_folding);
	ClassRegistry::bind_method(D_METHOD("is_folding_hidden"), &Tree::is_folding_hidden);

	ClassRegistry::bind_method(D_METHOD("set_enable_recursive_folding", "enable"), &Tree::set_enable_recursive_folding);
	ClassRegistry::bind_method(D_METHOD("is_recursive_folding_enabled"), &Tree::is_recursive_folding_enabled);

	ClassRegistry::bind_method(D_METHOD("set_enable_drag_unfolding", "enable"), &Tree::set_enable_drag_unfolding);
	ClassRegistry::bind_method(D_METHOD("is_drag_unfolding_enabled"), &Tree::is_drag_unfolding_enabled);

	ClassRegistry::bind_method(D_METHOD("set_drop_mode_flags", "flags"), &Tree::set_drop_mode_flags);
	ClassRegistry::bind_method(D_METHOD("get_drop_mode_flags"), &Tree::get_drop_mode_flags);

	ClassRegistry::bind_method(D_METHOD("set_allow_rmb_select", "allow"), &Tree::set_allow_rmb_select);
	ClassRegistry::bind_method(D_METHOD("get_allow_rmb_select"), &Tree::get_allow_rmb_select);

	ClassRegistry::bind_method(D_METHOD("set_allow_reselect", "allow"), &Tree::set_allow_reselect);
	ClassRegistry::bind_method(D_METHOD("get_allow_reselect"), &Tree::get_allow_reselect);

	ClassRegistry::bind_method(D_METHOD("set_allow_search", "allow"), &Tree::set_allow_search);
	ClassRegistry::bind_method(D_METHOD("get_allow_search"), &Tree::get_allow_search);

	ClassRegistry::bind_method(D_METHOD("set_auto_tooltip", "enable"), &Tree::set_auto_tooltip);
	ClassRegistry::bind_method(D_METHOD("is_auto_tooltip_enabled"), &Tree::is_auto_tooltip_enabled);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "columns"), "set_columns", "get_columns");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "column_titles_visible"), "set_column_titles_visible", "are_column_titles_visible");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_reselect"), "set_allow_reselect", "get_allow_reselect");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_rmb_select"), "set_allow_rmb_select", "get_allow_rmb_select");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_search"), "set_allow_search", "get_allow_search");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hide_folding"), "set_hide_folding", "is_folding_hidden");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enable_recursive_folding"), "set_enable_recursive_folding", "is_recursive_folding_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enable_drag_unfolding"), "set_enable_drag_unfolding", "is_drag_unfolding_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hide_root"), "set_hide_root", "is_root_hidden");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "drop_mode_flags", PROPERTY_HINT_FLAGS, "On Item,In Between"), "set_drop_mode_flags", "get_drop_mode_flags");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "select_mode", PROPERTY_HINT_ENUM, "Single,Row,Multi"), "set_select_mode", "get_select_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_tooltip"), "set_auto_tooltip", "is_auto_tooltip_enabled");
	ADD_GROUP("Scroll", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_horizontal_enabled"), "set_h_scroll_enabled", "is_h_scroll_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_vertical_enabled"), "set_v_scroll_enabled", "is_v_scroll_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scroll_hint_mode", PROPERTY_HINT_ENUM, "Disabled,Both,Top,Bottom"), "set_scroll_hint_mode", "get_scroll_hint_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "tile_scroll_hint"), "set_tile_scroll_hint", "is_scroll_hint_tiled");

	ADD_SIGNAL(MethodInfo("item_selected"));
	ADD_SIGNAL(MethodInfo("cell_selected"));
	ADD_SIGNAL(MethodInfo("multi_selected", PropertyInfo(Variant::OBJECT, "item", PROPERTY_HINT_RESOURCE_TYPE, TreeItem::get_static_class_name()), PropertyInfo(Variant::INT, "column"), PropertyInfo(Variant::BOOL, "selected")));
	ADD_SIGNAL(MethodInfo("item_mouse_selected", PropertyInfo(Variant::VECTOR2, "mouse_position"), PropertyInfo(Variant::INT, "mouse_button_index")));
	ADD_SIGNAL(MethodInfo("empty_clicked", PropertyInfo(Variant::VECTOR2, "click_position"), PropertyInfo(Variant::INT, "mouse_button_index")));
	ADD_SIGNAL(MethodInfo("item_edited"));
	ADD_SIGNAL(MethodInfo("custom_item_clicked", PropertyInfo(Variant::INT, "mouse_button_index")));
	ADD_SIGNAL(MethodInfo("item_icon_double_clicked"));
	ADD_SIGNAL(MethodInfo("item_collapsed", PropertyInfo(Variant::OBJECT, "item", PROPERTY_HINT_RESOURCE_TYPE, TreeItem::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("check_propagated_to_item", PropertyInfo(Variant::OBJECT, "item", PROPERTY_HINT_RESOURCE_TYPE, TreeItem::get_static_class_name()), PropertyInfo(Variant::INT, "column")));
	ADD_SIGNAL(MethodInfo("button_clicked", PropertyInfo(Variant::OBJECT, "item", PROPERTY_HINT_RESOURCE_TYPE, TreeItem::get_static_class_name()), PropertyInfo(Variant::INT, "column"), PropertyInfo(Variant::INT, "id"), PropertyInfo(Variant::INT, "mouse_button_index")));
	ADD_SIGNAL(MethodInfo("custom_popup_edited", PropertyInfo(Variant::BOOL, "arrow_clicked")));
	ADD_SIGNAL(MethodInfo("item_activated"));
	ADD_SIGNAL(MethodInfo("column_title_clicked", PropertyInfo(Variant::INT, "column"), PropertyInfo(Variant::INT, "mouse_button_index")));
	ADD_SIGNAL(MethodInfo("nothing_selected"));

	BIND_ENUM_VALUE(SELECT_SINGLE);
	BIND_ENUM_VALUE(SELECT_ROW);
	BIND_ENUM_VALUE(SELECT_MULTI);

	BIND_ENUM_VALUE(DROP_MODE_DISABLED);
	BIND_ENUM_VALUE(DROP_MODE_ON_ITEM);
	BIND_ENUM_VALUE(DROP_MODE_INBETWEEN);

	BIND_ENUM_VALUE(SCROLL_HINT_MODE_DISABLED);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_BOTH);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_TOP);
	BIND_ENUM_VALUE(SCROLL_HINT_MODE_BOTTOM);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, Tree, panel_style, "panel");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, Tree, focus_style, "focus");

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, Tree, font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, Tree, font_size);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_FONT, Tree, tb_font, "title_button_font");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_FONT_SIZE, Tree, tb_font_size, "title_button_font_size");

	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, hovered);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, hovered_dimmed);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, hovered_selected);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, hovered_selected_focus);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, selected);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, selected_focus);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, cursor);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, Tree, cursor_unfocus, "cursor_unfocused");
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, button_hover);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, button_pressed);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, icon_chip);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, icon_chip_selected);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, icon_chip_selected_modulate);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, checked);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, unchecked);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, checked_disabled);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, unchecked_disabled);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, indeterminate);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, indeterminate_disabled);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, arrow);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, arrow_collapsed);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, arrow_collapsed_mirrored);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, select_arrow);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, updown);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, Tree, scroll_hint);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, scroll_hint_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, custom_button);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, custom_button_hover);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, custom_button_pressed);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, custom_button_font_highlight);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, font_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, font_hovered_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, font_hovered_dimmed_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, font_hovered_selected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, font_selected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, font_disabled_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, drop_on_item_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, drop_position_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, h_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, v_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, inner_item_margin_bottom);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, inner_item_margin_left);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, inner_item_margin_right);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, inner_item_margin_top);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, item_margin);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, check_h_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, icon_h_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, button_margin);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, icon_max_width);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, font_outline_color);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, Tree, font_outline_size, "outline_size");

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, draw_guides);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, guide_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, draw_relationship_lines);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, relationship_line_width);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, parent_hl_line_width);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, children_hl_line_width);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, parent_hl_line_margin);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, relationship_line_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, parent_hl_line_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, children_hl_line_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, dragging_unfold_wait_msec);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, scroll_border);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, scroll_speed);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, scroll_max_sticky_items);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, scrollbar_margin_top);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, scrollbar_margin_right);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, scrollbar_margin_bottom);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, scrollbar_margin_left);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, scrollbar_h_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, Tree, scrollbar_v_separation);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, Tree, title_button, "title_button_normal");
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, title_button_pressed);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, Tree, title_button_hover);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, Tree, title_button_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, Tree, focus_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, Tree, item_hovered_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, Tree, item_selected_sound);

	ADD_CLASS_DEPENDENCY("HScrollBar");
	ADD_CLASS_DEPENDENCY("HSlider");
	ADD_CLASS_DEPENDENCY("LineEdit");
	ADD_CLASS_DEPENDENCY("Popup");
	ADD_CLASS_DEPENDENCY("TextEdit");
	ADD_CLASS_DEPENDENCY("Timer");
	ADD_CLASS_DEPENDENCY("VScrollBar");
}

RID Tree::_create_draw_layer() {
	RenderingSystem *rs = RenderingSystem::get_singleton();
	const RID layer = rs->canvas_item_create();
	rs->canvas_item_set_parent(layer, get_canvas_item());
	rs->canvas_item_set_use_parent_material(layer, true);
	return layer;
}

void Tree::_create_edit_popup() {
	popup_editor = heap_new(Popup);
	add_child(popup_editor, false, INTERNAL_MODE_FRONT);
	popup_editor->connect("popup_hide", member_callable(this, &Tree::_text_editor_popup_modal_close));

	popup_editor_vb = heap_new(VBoxContainer);
	popup_editor_vb->add_theme_constant_override("separation", 0);
	popup_editor_vb->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	popup_editor->add_child(popup_editor_vb);

	line_editor = heap_new(LineEdit);
	line_editor->set_theme_type_variation("TreeLineEdit");
	line_editor->connect(SCENE_NAME(text_submitted), member_callable(this, &Tree::_line_editor_submit));
	text_editor = heap_new(TextEdit);
	text_editor->connect(SCENE_NAME(gui_input), member_callable(this, &Tree::_text_editor_gui_input));

	// Both wait hidden until a cell asks for one.
	for (Control *editor : { static_cast<Control *>(line_editor), static_cast<Control *>(text_editor) }) {
		editor->set_v_size_flags(SIZE_EXPAND_FILL);
		editor->hide();
		popup_editor_vb->add_child(editor);
	}
}

void Tree::_create_scroll_bars() {
	h_scroll = heap_new(HScrollBar);
	v_scroll = heap_new(VScrollBar);
	for (ScrollBar *bar : { static_cast<ScrollBar *>(h_scroll), static_cast<ScrollBar *>(v_scroll) }) {
		bar->set_use_parent_material(true);
		add_child(bar, false, INTERNAL_MODE_FRONT);
		bar->connect(SCENE_NAME(value_changed), member_callable(this, &Tree::_scroll_moved));
	}
}

void Tree::_create_timers() {
	range_click_timer = heap_new(Timer);
	range_click_timer->connect("timeout", member_callable(this, &Tree::_range_click_timeout));
	add_child(range_click_timer, false, INTERNAL_MODE_FRONT);

	dropping_unfold_timer = heap_new(Timer);
	dropping_unfold_timer->set_one_shot(true);
	dropping_unfold_timer->connect("timeout", member_callable(this, &Tree::_on_dropping_unfold_timer_timeout));
	add_child(dropping_unfold_timer);
}

Tree::Tree() {
	columns.resize(1);

	set_focus_mode(FOCUS_ALL);

	// The layers draw in the order they are created.
	stylebox_ci = _create_draw_layer();
	custom_ci = _create_draw_layer();
	content_ci = _create_draw_layer();
	header_ci = _create_draw_layer();
	drop_indicator_ci = _create_draw_layer();
	last_sticky_ci = _create_draw_layer();

	// The children are added in this order, which is the order they keep.
	_create_edit_popup();
	_create_scroll_bars();
	_create_timers();

	set_notify_transform(true);
	set_mouse_filter(MOUSE_FILTER_STOP);
	set_clip_contents(true);
}

Tree::~Tree() {
	heap_delete(root);
	for (const RID &layer : { drop_indicator_ci, content_ci, custom_ci, header_ci, stylebox_ci, last_sticky_ci }) {
		RenderingSystem::get_singleton()->free_rid(layer);
	}
}
