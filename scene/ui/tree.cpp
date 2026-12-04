/**************************************************************************/
/*  tree.cpp                                                              */

#include "tree.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "scene/stage/stage.h"
#include "scene/stage/timer.h"
#include "scene/stage/window.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/box_container.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/slider.h"
#include "scene/ui/text_edit.h"
#include "systems/display/display_system.h"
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

void TreeItem::_change_tree(Tree *in_tree_arg) {
	if (in_tree_arg == tree) {
		return;
	}
	accessibility_row_dirty = true;

	TreeItem *c = first_child;
	while (c) {
		c->_change_tree(in_tree_arg);
		c = c->next;
	}

	if (tree) {
		tree->sticky_list.clear();
		if (tree->root == this) {
			tree->root = nullptr;
		}

		if (tree->popup_edited_item == this) {
			tree->popup_edited_item = nullptr;
			tree->popup_pressing_edited_item = nullptr;
			tree->pressing_for_editor = false;
		}

		if (tree->cache.hover_item == this) {
			tree->cache.hover_item = nullptr;
		}

		if (tree->selected_item == this) {
			for (int i = 0; i < tree->selected_item->cells.size(); i++) {
				tree->selected_item->cells.write[i].selected = false;
			}

			tree->selected_item = nullptr;
		}

		if (tree->drop_mode_over == this) {
			tree->_reset_drop_mode_over();
		}

		if (tree->single_select_defer == this) {
			tree->single_select_defer = nullptr;
		}

		if (tree->edited_item == this) {
			tree->edited_item = nullptr;
			tree->pressing_for_editor = false;
		}
		tree->update_min_size_for_item_change();
		tree->queue_accessibility_update();
		tree->queue_redraw();
	}

	tree = in_tree_arg;

	if (accessibility_row_element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(accessibility_row_element);
		accessibility_row_element = RID();
	}
	for (Cell &cell : cells) {
		if (cell.accessibility_cell_element.is_valid()) {
			AccessibilitySystem::get_singleton()->free_element(cell.accessibility_cell_element);
			cell.accessibility_cell_element = RID();
		}
		for (Cell::Button &btn : cell.buttons) {
			if (btn.accessibility_button_element.is_valid()) {
				AccessibilitySystem::get_singleton()->free_element(btn.accessibility_button_element);
				btn.accessibility_button_element = RID();
			}
		}
	}

	if (tree) {
		tree->queue_accessibility_update();
		tree->queue_redraw();
		cells.resize(tree->columns.size());
	}
}

void TreeItem::set_cell_mode(int in_column, TreeCellMode in_mode) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].mode == in_mode) {
		return;
	}

	Cell &c = cells.write[in_column];
	c.mode = in_mode;
	c.min = 0;
	c.max = 100;
	c.step = 1;
	c.val = 0;
	c.checked = false;
	c.icon = Ref<Texture2D>();
	c.text = "";
	c.dirty = true;
	c.icon_max_w = 0;
	c.cached_minimum_size_dirty = true;

	_changed_notify(in_column);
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
	bool ch = cells[in_column].checked;

	if (in_emit_signal) {
		tree->emit_signal(CACHED_NAME("check_propagated_to_item"), this, in_column);
	}
	_propagate_check_through_children(in_column, ch, in_emit_signal);
	_propagate_check_through_parents(in_column, in_emit_signal);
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
	TreeItem *current = get_first_child();
	while (current) {
		current->set_checked(in_column, in_checked);
		if (in_emit_signal) {
			current->tree->emit_signal(CACHED_NAME("check_propagated_to_item"), current, in_column);
		}
		current->_propagate_check_through_children(in_column, in_checked, in_emit_signal);
		current = current->get_next();
	}
}

void TreeItem::_propagate_check_through_parents(int in_column, bool in_emit_signal) {
	TreeItem *current = get_parent();
	if (!current) {
		return;
	}

	bool any_checked = false;
	bool any_unchecked = false;
	bool any_indeterminate = false;

	TreeItem *child_item = current->get_first_child();
	while (child_item) {
		if (!child_item->is_checked(in_column)) {
			any_unchecked = true;
			if (child_item->is_indeterminate(in_column)) {
				any_indeterminate = true;
				break;
			}
		} else {
			any_checked = true;
		}
		child_item = child_item->get_next();
	}

	if (any_indeterminate || (any_checked && any_unchecked)) {
		current->set_indeterminate(in_column, true);
	} else if (current->is_indeterminate(in_column) && !any_checked) {
		current->set_indeterminate(in_column, false);
	} else {
		current->set_checked(in_column, any_checked);
	}

	if (in_emit_signal) {
		current->tree->emit_signal(CACHED_NAME("check_propagated_to_item"), current, in_column);
	}
	current->_propagate_check_through_parents(in_column, in_emit_signal);
}

void TreeItem::set_text(int in_column, String in_text) {
	RETURN_IF_BAD_INDEX(in_column, cells.size());

	if (cells[in_column].text == in_text) {
		return;
	}

	cells.write[in_column].text = in_text;
	cells.write[in_column].dirty = true;

	if (cells[in_column].mode == TreeItem::CELL_MODE_RANGE) {
		Vector<String> strings = in_text.split(",");
		cells.write[in_column].min = INT_MAX;
		cells.write[in_column].max = INT_MIN;
		for (int i = 0; i < strings.size(); i++) {
			int value = i;
			if (!strings[i].get_slicec(':', 1).is_empty()) {
				value = strings[i].get_slicec(':', 1).to_int();
			}
			cells.write[in_column].min = MIN(cells[in_column].min, value);
			cells.write[in_column].max = MAX(cells[in_column].max, value);
		}
		cells.write[in_column].step = 0;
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
	TreeItem *ci = tree->selected_item;
	if (ci) {
		while (ci && ci != this) {
			ci = ci->parent;
		}
		if (ci) { // Collapsing cursor/selected, move it!

			if (tree->select_mode == Tree::SELECT_MULTI) {
				tree->selected_item = this;
				emit_signal(CACHED_NAME("cell_selected"));
			} else {
				select(tree->selected_col);
			}

			tree->queue_accessibility_update();
			tree->queue_redraw();
		}
	}

	_changed_notify();
	tree->emit_signal(CACHED_NAME("item_collapsed"), this);
}

bool TreeItem::is_collapsed() {
	return collapsed;
}

void TreeItem::set_collapsed_recursive(bool in_collapsed) {
	if (!tree) {
		return;
	}

	set_collapsed(in_collapsed);

	TreeItem *child = get_first_child();
	while (child) {
		child->set_collapsed_recursive(in_collapsed);
		child = child->get_next();
	}
}

bool TreeItem::_is_any_collapsed(bool in_only_visible) {
	TreeItem *child = get_first_child();

	// Check on children directly first (avoid recursing if possible).
	while (child) {
		if (child->get_first_child() && child->is_collapsed() && (!in_only_visible || (child->is_visible() && child->get_visible_child_count()))) {
			return true;
		}
		child = child->get_next();
	}

	child = get_first_child();

	// Otherwise recurse on children.
	while (child) {
		if (child->get_first_child() && (!in_only_visible || (child->is_visible() && child->get_visible_child_count())) && child->_is_any_collapsed(in_only_visible)) {
			return true;
		}
		child = child->get_next();
	}

	return false;
}

bool TreeItem::is_any_collapsed(bool in_only_visible) {
	if (in_only_visible && !is_visible_in_tree()) {
		return false;
	}

	// Collapsed if this is collapsed and it has children (only considers visible if only visible is set).
	if (is_collapsed() && get_first_child() && (!in_only_visible || get_visible_child_count())) {
		return true;
	}

	return _is_any_collapsed(in_only_visible);
}

void TreeItem::set_visible(bool in_visible) {
	if (visible == in_visible) {
		return;
	}
	visible = in_visible;
	if (tree) {
		if (!visible) {
			for (int i = 0; i < tree->columns.size(); i++) {
				if (cells[i].selected) {
					deselect(i);
				}
			}
		}

		tree->queue_accessibility_update();
		tree->queue_redraw();
		_changed_notify();
	}

	_handle_visibility_changed(in_visible);
}

bool TreeItem::is_visible() {
	return visible;
}

bool TreeItem::is_visible_in_tree() const {
	return visible && parent_visible_in_tree;
}

void TreeItem::_handle_visibility_changed(bool in_visible) {
	TreeItem *child = get_first_child();
	while (child) {
		child->_propagate_visibility_changed(in_visible);
		child = child->get_next();
	}
}

void TreeItem::_propagate_visibility_changed(bool in_parent_visible_in_tree) {
	parent_visible_in_tree = in_parent_visible_in_tree;
	_handle_visibility_changed(in_parent_visible_in_tree);
}

void TreeItem::uncollapse_tree() {
	TreeItem *t = this;
	while (t) {
		t->set_collapsed(false);
		t = t->parent;
	}
}

void TreeItem::set_custom_minimum_height(int in_height_arg) {
	if (custom_min_height == in_height_arg) {
		return;
	}

	custom_min_height = in_height_arg;

	for (Cell &c : cells) {
		c.cached_minimum_size_dirty = true;
	}

	_changed_notify();
}

int TreeItem::get_custom_minimum_height() const {
	return custom_min_height;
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

TreeItem *TreeItem::create_child(int in_index) {
	TreeItem *ti = heap_new(TreeItem(tree));
	if (tree) {
		ti->cells.resize(tree->columns.size());
		tree->update_min_size_for_item_change();
		tree->queue_accessibility_update();
		tree->queue_redraw();
	}

	TreeItem *item_prev = nullptr;
	TreeItem *item_next = first_child;

	if (in_index < 0 && last_child) {
		item_prev = last_child;
	} else {
		int idx = 0;
		if (!children_cache.is_empty()) {
			idx = MIN(int(children_cache.size()) - 1, in_index);
			item_next = children_cache[idx];
			item_prev = item_next->prev;
		}
		while (item_next) {
			if (idx == in_index) {
				item_next->prev = ti;
				ti->next = item_next;
				break;
			}

			item_prev = item_next;
			item_next = item_next->next;
			idx++;
		}
	}

	if (item_prev) {
		item_prev->next = ti;
		ti->prev = item_prev;

		if (!children_cache.is_empty()) {
			if (ti->next) {
				children_cache.insert(in_index, ti);
			} else {
				children_cache.push_back(ti);
			}
		}
	} else {
		first_child = ti;
		// If the cache is empty but there are other children, it has not been built, so we cannot update it.
		if (!children_cache.is_empty() || !ti->next) {
			children_cache.insert(0, ti);
		}
	}

	if (item_prev == last_child) {
		last_child = ti;
	}

	ti->parent = this;
	ti->parent_visible_in_tree = is_visible_in_tree();

	return ti;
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

Tree *TreeItem::get_tree() const {
	return tree;
}

TreeItem *TreeItem::get_next() const {
	return next;
}

TreeItem *TreeItem::get_prev() {
	if (prev) {
		return prev;
	}

	if (!parent || parent->first_child == this) {
		return nullptr;
	}
	// This is an edge case.
	TreeItem *l_prev = parent->first_child;
	while (l_prev && l_prev->next != this) {
		l_prev = l_prev->next;
	}

	prev = l_prev;

	return prev;
}

TreeItem *TreeItem::get_parent() const {
	return parent;
}

TreeItem *TreeItem::get_first_child() const {
	return first_child;
}

TreeItem *TreeItem::get_last_child() const {
	return last_child;
}

TreeItem *TreeItem::_get_prev_in_tree(bool in_wrap, bool in_include_invisible) {
	TreeItem *current = this;

	TreeItem *prev_item = current->get_prev();

	if (!prev_item) {
		current = current->parent;
		if (!current || (current == tree->root && tree->hide_root)) {
			if (!in_wrap) {
				return nullptr;
			}
			// Wrap around to the last visible item.
			current = this;
			TreeItem *temp = get_next_visible();
			while (temp) {
				current = temp;
				temp = temp->get_next_visible();
			}
		}
	} else {
		current = prev_item;
		while ((!current->collapsed || in_include_invisible) && current->last_child) {
			current = current->last_child;
		}
	}

	return current;
}

TreeItem *TreeItem::get_prev_visible(bool in_wrap) {
	TreeItem *loop = this;
	TreeItem *prev_item = _get_prev_in_tree(in_wrap);
	while (prev_item && !prev_item->is_visible_in_tree()) {
		prev_item = prev_item->_get_prev_in_tree(in_wrap);
		if (prev_item == loop) {
			// Check that we haven't looped all the way around to the start.
			prev_item = nullptr;
			break;
		}
	}
	return prev_item;
}

TreeItem *TreeItem::_get_next_in_tree(bool in_wrap, bool in_include_invisible) {
	TreeItem *current = this;

	if ((!current->collapsed || in_include_invisible) && current->first_child) {
		current = current->first_child;

	} else if (current->next) {
		current = current->next;
	} else {
		while (current && !current->next) {
			current = current->parent;
		}

		if (!current) {
			if (in_wrap) {
				return tree->root;
			} else {
				return nullptr;
			}
		} else {
			current = current->next;
		}
	}

	return current;
}

TreeItem *TreeItem::get_next_visible(bool in_wrap) {
	TreeItem *loop = this;
	TreeItem *next_item = _get_next_in_tree(in_wrap);
	while (next_item && !next_item->is_visible_in_tree()) {
		next_item = next_item->_get_next_in_tree(in_wrap);
		if (next_item == loop) {
			// Check that we haven't looped all the way around to the start.
			next_item = nullptr;
			break;
		}
	}
	return next_item;
}

TreeItem *TreeItem::get_prev_in_tree(bool in_wrap) {
	TreeItem *prev_item = _get_prev_in_tree(in_wrap, true);
	return prev_item;
}

TreeItem *TreeItem::get_next_in_tree(bool in_wrap) {
	TreeItem *next_item = _get_next_in_tree(in_wrap, true);
	return next_item;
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
	int visible_count = 0;
	for (uint32_t i = 0; i < children_cache.size(); i++) {
		if (children_cache[i]->is_visible()) {
			visible_count += 1;
		}
	}
	return visible_count;
}

int TreeItem::get_child_count() {
	_create_children_cache();
	return children_cache.size();
}

TypedArray<TreeItem> TreeItem::get_children() {
	// Don't need to explicitly create children cache, because get_child_count creates it.
	int size = get_child_count();
	TypedArray<TreeItem> arr;
	arr.resize(size);
	for (int i = 0; i < size; i++) {
		arr[i] = children_cache[i];
	}

	return arr;
}

void TreeItem::clear_children() {
	TreeItem *c = first_child;
	while (c) {
		TreeItem *aux = c;
		c = c->get_next();
		aux->parent = nullptr; // So it won't try to recursively auto-remove from me in here.
		heap_delete(aux);
	}

	first_child = nullptr;
	last_child = nullptr;
	children_cache.clear();
}

int TreeItem::get_index() {
	int idx = 0;
	TreeItem *c = this;

	while (c) {
		c = c->get_prev();
		idx++;
	}
	return idx - 1;
}

#ifdef DEV_ENABLED
void TreeItem::validate_cache() const {
	if (!parent || parent->children_cache.is_empty()) {
		return;
	}
	TreeItem *scan = parent->first_child;
	uint32_t index = 0;
	while (scan) {
		ASSERT_IN_DEV_BUILD(parent->children_cache[index] == scan);
		++index;
		scan = scan->get_next();
	}
	ASSERT_IN_DEV_BUILD(index == parent->children_cache.size());
}
#endif

void TreeItem::move_before(TreeItem *in_item) {
	RETURN_IF_NULL(in_item);
	RETURN_IF(is_root);
	RETURN_IF_NULL(in_item->parent);

	if (in_item == this) {
		return;
	}

	TreeItem *p = in_item->parent;
	while (p) {
		RETURN_IF_MSG(p == this, "Can't move to a descendant");
		p = p->parent;
	}

	Tree *old_tree = tree;
	_unlink_from_tree();
	_change_tree(in_item->tree);

	parent = in_item->parent;

	TreeItem *item_prev = in_item->get_prev();
	if (item_prev) {
		item_prev->next = this;
		parent->children_cache.clear();
	} else {
		parent->first_child = this;
		// If the cache is empty, it has not been built but there
		// are items in the tree (note in_item != nullptr) so we cannot update it.
		if (!parent->children_cache.is_empty()) {
			parent->children_cache.insert(0, this);
		}
	}

	prev = item_prev;
	next = in_item;
	in_item->prev = this;

	if (tree && old_tree == tree) {
		tree->queue_accessibility_update();
		tree->queue_redraw();
	}

	validate_cache();
}

void TreeItem::move_after(TreeItem *in_item) {
	RETURN_IF_NULL(in_item);
	RETURN_IF(is_root);
	RETURN_IF_NULL(in_item->parent);

	if (in_item == this) {
		return;
	}

	TreeItem *p = in_item->parent;
	while (p) {
		RETURN_IF_MSG(p == this, "Can't move to a descendant");
		p = p->parent;
	}

	Tree *old_tree = tree;
	_unlink_from_tree();
	_change_tree(in_item->tree);

	if (in_item->next) {
		in_item->next->prev = this;
	}
	parent = in_item->parent;
	prev = in_item;
	next = in_item->next;
	in_item->next = this;

	if (next) {
		parent->children_cache.clear();
	} else {
		parent->last_child = this;
		// If the cache is empty, it has not been built but there
		// are items in the tree (note in_item != nullptr,) so we cannot update it.
		if (!parent->children_cache.is_empty()) {
			parent->children_cache.push_back(this);
		}
	}

	if (tree && old_tree == tree) {
		tree->queue_accessibility_update();
		tree->queue_redraw();
	}
	validate_cache();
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
	if (!tree) {
		return;
	}
	if (tree->select_mode != Tree::SELECT_MULTI) {
		return;
	}
	if (tree->selected_item == this && tree->selected_col == in_column) {
		return;
	}
	tree->selected_item = this;
	tree->selected_col = in_column;
	tree->selected_button = -1;
	tree->queue_accessibility_update();
	tree->queue_redraw();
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
	int i = 0;
	for (Cell &cell : cells) {
		if (!cell.buttons.is_empty()) {
			for (Cell::Button &btn : cell.buttons) {
				if (btn.accessibility_button_element.is_valid()) {
					AccessibilitySystem::get_singleton()->free_element(btn.accessibility_button_element);
				}
			}
			cell.buttons.clear();
			cell.cached_minimum_size_dirty = true;
			_changed_notify(i);
		}
		++i;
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
	if (cells[in_column].buttons[in_index].accessibility_button_element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(cells.write[in_column].buttons.write[in_index].accessibility_button_element);
	}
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
	if (disable_folding == in_disable) {
		return;
	}

	disable_folding = in_disable;

	for (Cell &c : cells) {
		c.cached_minimum_size_dirty = true;
	}

	_changed_notify(0);
}

bool TreeItem::is_folding_disabled() const {
	return disable_folding;
}

void TreeItem::set_accept_children(bool in_allowed) {
	accepts_children = in_allowed;
}

bool TreeItem::is_accepting_children() const {
	return accepts_children;
}

Size2 TreeItem::get_minimum_size(int in_column) {
	RETURN_VALUE_IF_BAD_INDEX(in_column, cells.size(), Size2());
	Tree *parent_tree = get_tree();
	RETURN_VALUE_IF_NULL(parent_tree, Size2());

	const TreeItem::Cell &cell = cells[in_column];

	if (cell.cached_minimum_size_dirty || cell.text_buf->is_dirty() || cell.dirty) {
		Size2 size = Size2(
				parent_tree->theme_cache.inner_item_margin_left + parent_tree->theme_cache.inner_item_margin_right,
				parent_tree->theme_cache.inner_item_margin_top + parent_tree->theme_cache.inner_item_margin_bottom);
		int content_height = size.height;

		// Text.
		if (!cell.text.is_empty()) {
			if (cell.dirty) {
				parent_tree->update_item_cell(this, in_column);
			}
			Size2 text_size = cell.text_buf->get_size();
			if (get_text_overrun_behavior(in_column) == TextSystem::OVERRUN_NO_TRIMMING) {
				size.width += text_size.width;
			}
			content_height = MAX(content_height, text_size.height);
		}

		// Icon.
		if (cell.mode == CELL_MODE_CHECK) {
			Size2i check_size = parent_tree->theme_cache.checked->get_size();
			size.width += check_size.width + parent_tree->theme_cache.h_separation;
			content_height = MAX(content_height, check_size.height);
		} else if (cell.mode == CELL_MODE_RANGE) {
			Ref<Texture2D> icon = cell.text.is_empty() ? parent_tree->theme_cache.updown : parent_tree->theme_cache.select_arrow;
			Size2i icon_size = icon->get_size();
			size.width += icon_size.width + parent_tree->theme_cache.h_separation;
			content_height = MAX(content_height, icon_size.height);
		}
		if (cell.icon.is_valid()) {
			Size2i icon_size = parent_tree->_get_cell_icon_size(cell);
			size.width += icon_size.width + parent_tree->theme_cache.icon_h_separation;
			content_height = MAX(content_height, icon_size.height);
		}

		// Buttons.
		for (int i = 0; i < cell.buttons.size(); i++) {
			Ref<Texture2D> texture = cell.buttons[i].texture;
			if (texture.is_valid()) {
				Size2 button_size = texture->get_size();
				button_size.width += parent_tree->theme_cache.button_pressed->get_minimum_size().width;
				size.width += button_size.width + parent_tree->theme_cache.button_margin;
				content_height = MAX(content_height, button_size.height);
			}
		}

		size.height += content_height;
		cells.write[in_column].cached_minimum_size = size;
		cells.write[in_column].cached_minimum_size_dirty = false;
	}

	return cell.cached_minimum_size;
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

void recursive_call_aux(TreeItem *in_item, const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (!in_item) {
		return;
	}
	in_item->callp(in_method, in_args, in_argcount, out_error_arg);
	TreeItem *c = in_item->get_first_child();
	while (c) {
		recursive_call_aux(c, in_method, in_args, in_argcount, out_error_arg);
		c = c->get_next();
	}
}

void TreeItem::call_recursive(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	recursive_call_aux(this, in_method, in_args, in_argcount, out_error_arg);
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

/*************************** END of TreeItem ***************************/

void Tree::_update_theme_item_cache() {
	Control::_update_theme_item_cache();

	theme_cache.base_scale = get_theme_default_base_scale();
}

Size2 Tree::_get_cell_icon_size(const TreeItem::Cell &in_cell) const {
	Size2i icon_size = in_cell.get_icon_size();

	int max_width = 0;
	if (theme_cache.icon_max_width > 0) {
		max_width = theme_cache.icon_max_width;
	}
	if (in_cell.icon_max_w > 0 && (max_width == 0 || in_cell.icon_max_w < max_width)) {
		max_width = in_cell.icon_max_w;
	}

	if (max_width > 0 && icon_size.width > max_width) {
		icon_size.height = icon_size.height * max_width / icon_size.width;
		icon_size.width = max_width;
	}

	return icon_size;
}

int Tree::compute_item_height(TreeItem *in_item) const {
	if ((in_item == root && hide_root) || !in_item->is_visible_in_tree()) {
		return 0;
	}

	RETURN_VALUE_IF(theme_cache.font.is_null(), 0);
	int height = 0;

	for (int i = 0; i < columns.size(); i++) {
		height = MAX(height, in_item->get_minimum_size(i).y);
	}
	int font_height = cache.font_height != -1 ? cache.font_height : theme_cache.font->get_height(theme_cache.font_size);
	int item_min_height = MAX(font_height, in_item->get_custom_minimum_height());
	if (height < item_min_height) {
		height = item_min_height;
	}

	height += theme_cache.v_separation;

	return height;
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

void Tree::draw_item_rect(const TreeItem::Cell &in_cell, const Rect2i &in_rect_arg, const Color &in_color, const Color &in_icon_color, int in_ol_size, const Color &in_ol_color, const RID &in_ci) const {
	RETURN_IF(theme_cache.font.is_null());

	Rect2i rect = in_rect_arg;
	Size2 ts = in_cell.text_buf->get_size();
	bool rtl = is_layout_rtl();

	Size2i icon_size;
	if (in_cell.icon.is_valid()) {
		icon_size = _get_cell_icon_size(in_cell);
	}

	int displayed_width = 0;
	if (in_cell.icon.is_valid()) {
		displayed_width = MIN(displayed_width + icon_size.width + theme_cache.icon_h_separation, rect.size.width);
	}
	if (displayed_width + ts.width > rect.size.width) {
		ts.width = rect.size.width - displayed_width;
	}
	displayed_width += ts.width;

	int empty_width = rect.size.width - displayed_width;

	switch (in_cell.text_alignment) {
		case HORIZONTAL_ALIGNMENT_FILL:
		case HORIZONTAL_ALIGNMENT_LEFT: {
			if (rtl) {
				rect.position.x += empty_width;
			}
		} break;
		case HORIZONTAL_ALIGNMENT_CENTER:
			rect.position.x += empty_width / 2;
			break;
		case HORIZONTAL_ALIGNMENT_RIGHT:
			if (!rtl) {
				rect.position.x += empty_width;
			}
			break;
	}

	RID ci = in_ci;

	if (rtl) {
		if (ts.width > 0) {
			Point2 draw_pos = rect.position;
			draw_pos.y += Math::floor((rect.size.y - in_cell.text_buf->get_size().y) * 0.5);
			if (in_ol_size > 0 && in_ol_color.a > 0) {
				in_cell.text_buf->draw_outline(ci, draw_pos, in_ol_size, in_ol_color);
			}
			in_cell.text_buf->draw(ci, draw_pos, in_color);
		}
		rect.position.x += ts.width + theme_cache.icon_h_separation;
	}

	if (in_cell.icon.is_valid()) {
		Point2 icon_pos = rect.position + Size2i(0, Math::floor((real_t)(rect.size.y - icon_size.y) / 2));
		Rect2i icon_region = (in_cell.icon_region == Rect2i()) ? Rect2i(Point2(), in_cell.icon->get_size()) : in_cell.icon_region;
		if (icon_size.width > rect.size.width) {
			icon_region.size.width = icon_region.size.width * rect.size.width / icon_size.width;
			icon_size.width = rect.size.width;
		}
		in_cell.draw_icon(ci, icon_pos, icon_size, icon_region, in_icon_color);
		rect.position.x += icon_size.x + theme_cache.icon_h_separation;
	}

	if (!rtl && ts.width > 0) {
		Point2 draw_pos = rect.position;
		draw_pos.y += Math::floor((rect.size.y - in_cell.text_buf->get_size().y) * 0.5);
		if (in_ol_size > 0 && in_ol_color.a > 0) {
			in_cell.text_buf->draw_outline(ci, draw_pos, in_ol_size, in_ol_color);
		}
		in_cell.text_buf->draw(ci, draw_pos, in_color);
	}
}

void Tree::update_column(int in_col) {
	columns.write[in_col].text_buf->clear();
	if (columns[in_col].text_direction == Control::TEXT_DIRECTION_INHERITED) {
		columns.write[in_col].text_buf->set_direction(is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR);
	} else {
		columns.write[in_col].text_buf->set_direction((TextSystem::Direction)columns[in_col].text_direction);
	}

	columns.write[in_col].xl_title = atr(columns[in_col].title);
	const String &lang = columns[in_col].language.is_empty() ? _get_locale() : columns[in_col].language;
	columns.write[in_col].text_buf->add_string(columns[in_col].xl_title, theme_cache.tb_font, theme_cache.tb_font_size, lang);
	columns.write[in_col].cached_minimum_width_dirty = true;
}

void Tree::update_item_cell(TreeItem *in_item, int in_col) const {
	String valtext;

	in_item->cells.write[in_col].text_buf->clear();
	if (in_item->cells[in_col].mode == TreeItem::CELL_MODE_RANGE) {
		if (!in_item->cells[in_col].text.is_empty() && !in_item->cells[in_col].editable) {
			return;
		}
		valtext = _get_range_cell_text(in_item->cells[in_col]);
		if (!in_item->cells[in_col].text.is_empty()) {
			valtext = in_item->atr(in_col, valtext);
		}
	} else {
		// Don't auto translate if it's in string mode and editable, as the text can be changed to anything by the user.
		if (!in_item->cells[in_col].editable || in_item->cells[in_col].mode != TreeItem::CELL_MODE_STRING) {
			in_item->cells.write[in_col].xl_text = in_item->atr(in_col, in_item->cells[in_col].text);
		} else {
			in_item->cells.write[in_col].xl_text = in_item->cells[in_col].text;
		}

		valtext = in_item->cells[in_col].xl_text;
	}

	if (!in_item->cells[in_col].suffix.is_empty()) {
		if (!valtext.is_empty()) {
			valtext += " ";
		}
		valtext += in_item->cells[in_col].suffix;
	}

	if (in_item->cells[in_col].text_direction == Control::TEXT_DIRECTION_INHERITED) {
		in_item->cells.write[in_col].text_buf->set_direction(is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR);
	} else {
		in_item->cells.write[in_col].text_buf->set_direction((TextSystem::Direction)in_item->cells[in_col].text_direction);
	}

	Ref<Font> font;
	if (in_item->cells[in_col].custom_font.is_valid()) {
		font = in_item->cells[in_col].custom_font;
	} else {
		font = theme_cache.font;
	}

	int font_size;
	if (in_item->cells[in_col].custom_font_size > 0) {
		font_size = in_item->cells[in_col].custom_font_size;
	} else {
		font_size = theme_cache.font_size;
	}
	const String &lang = in_item->cells[in_col].language.is_empty() ? _get_locale() : in_item->cells[in_col].language;
	in_item->cells.write[in_col].text_buf->add_string(valtext, font, font_size, lang);

	BitField<TextSystem::LineBreakFlag> break_flags = TextSystem::BREAK_MANDATORY | in_item->cells[in_col].autowrap_trim_flags;
	switch (in_item->cells.write[in_col].autowrap_mode) {
		case TextSystem::AUTOWRAP_OFF:
			break;
		case TextSystem::AUTOWRAP_ARBITRARY:
			break_flags.set_flag(TextSystem::BREAK_GRAPHEME_BOUND);
			break;
		case TextSystem::AUTOWRAP_WORD:
			break_flags.set_flag(TextSystem::BREAK_WORD_BOUND);
			break;
		case TextSystem::AUTOWRAP_WORD_SMART:
			break_flags.set_flag(TextSystem::BREAK_WORD_BOUND);
			break_flags.set_flag(TextSystem::BREAK_ADAPTIVE);
			break;
	}
	in_item->cells.write[in_col].text_buf->set_break_flags(break_flags);

	TS->shaped_text_set_bidi_override(in_item->cells[in_col].text_buf->get_rid(), structured_text_parser(in_item->cells[in_col].st_parser, in_item->cells[in_col].st_args, valtext));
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

int Tree::draw_item(const Point2i &in_pos_arg, const Point2 &in_draw_ofs, const Size2 &in_draw_size, TreeItem *in_item, int &out_self_height, const RID &in_ci) {
	// The space below the scrolling content is also valid drawing area.
	real_t draw_height = in_draw_size.height + theme_cache.panel_style->get_margin(SIDE_BOTTOM);
	draw_height += h_scroll->is_visible() ? h_scroll->get_bound_minimum_size().height : 0;

	// Cull item if it's beyond the bottom of the visible area.
	if (in_pos_arg.y - theme_cache.offset.y > draw_height) {
		return -1;
	}

	if (!in_item->is_visible_in_tree()) {
		return 0;
	}

	RID ci = in_ci;
	RID sb_ci = ci == content_ci ? stylebox_ci : ci;

	int htotal = 0;
	int htotal_raw = 0;

	int label_h = 0;
	bool rtl = cache.rtl;

	// Draw label, if height fits.
	bool skip = (in_item == root && hide_root);

	if (!skip) {
		// Draw separation.

		RETURN_VALUE_IF(theme_cache.font.is_null(), -1);

		int ofs = in_pos_arg.x + ((in_item->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin);
		int skip2 = 0;

		bool is_row_hovered = (!cache.hover_header_row && cache.hover_item == in_item);
		bool should_draw_row_rect = select_mode == SELECT_ROW;

		for (int i = 0; i < columns.size(); i++) {
			if (skip2) {
				skip2--;
				continue;
			}

			bool is_col_hovered = cache.hover_column == i;
			bool is_cell_hovered = is_row_hovered && is_col_hovered;
			bool is_cell_button_hovered = is_cell_hovered && cache.hover_button_index_in_column != -1;
			int item_width = get_column_width(i);

			if (i == 0) {
				item_width -= ofs;

				if (item_width <= 0) {
					ofs = get_column_width(0);
					out_self_height = compute_item_height(in_item);
					label_h = out_self_height + theme_cache.v_separation;
					continue;
				}
			} else {
				ofs += theme_cache.h_separation;
				item_width -= theme_cache.h_separation;
			}

			if (in_item->cells[i].expand_right) {
				int plus = 1;
				while (i + plus < columns.size() && !in_item->cells[i + plus].editable && in_item->cells[i + plus].mode == TreeItem::CELL_MODE_STRING && in_item->cells[i + plus].xl_text.is_empty() && in_item->cells[i + plus].icon.is_null()) {
					item_width += get_column_width(i + plus);
					plus++;
					skip2++;
				}
			}

			if (!in_item->cells[i].buttons.is_empty()) {
				int buttons_width = 0;
				for (int j = in_item->cells[i].buttons.size() - 1; j >= 0; j--) {
					Ref<Texture2D> button_texture = in_item->cells[i].buttons[j].texture;
					buttons_width += button_texture->get_size().width + theme_cache.button_pressed->get_minimum_size().width + theme_cache.button_margin;
				}

				double total_ofs = ofs - theme_cache.offset.x;

				// If part of the column is beyond the right side of the control due to scrolling, clamp the label width
				// so that all buttons attached to the cell remain within view.
				if (total_ofs + item_width > in_draw_size.width) {
					item_width = MAX(buttons_width, in_draw_size.width - total_ofs);
				}
			}

			int item_width_with_buttons = item_width; // Used later for drawing buttons.
			int buttons_width = 0;
			for (int j = in_item->cells[i].buttons.size() - 1; j >= 0; j--) {
				Ref<Texture2D> button_texture = in_item->cells[i].buttons[j].texture;
				Size2 button_size = button_texture->get_size() + theme_cache.button_pressed->get_minimum_size();

				item_width -= button_size.width + theme_cache.button_margin;
				buttons_width += button_size.width + theme_cache.button_margin;
			}

			int text_width = item_width - theme_cache.inner_item_margin_left - theme_cache.inner_item_margin_right;
			if (in_item->cells[i].mode == TreeItem::CELL_MODE_CHECK) {
				text_width -= theme_cache.checked->get_width() + theme_cache.check_h_separation;
			}
			if (in_item->cells[i].icon.is_valid()) {
				text_width -= _get_cell_icon_size(in_item->cells[i]).x + theme_cache.icon_h_separation;
			}

			in_item->cells.write[i].text_buf->set_width(text_width);

			out_self_height = compute_item_height(in_item);
			label_h = out_self_height + theme_cache.v_separation;

			// Bottom edge for top-culling
			const real_t item_bottom = in_pos_arg.y + label_h - theme_cache.offset.y + in_draw_ofs.y;
			if (item_bottom < 0.0f) {
				continue; // No need to draw.
			}

			Rect2i item_rect = Rect2i(Point2i(ofs, in_pos_arg.y) - theme_cache.offset + in_draw_ofs, Size2i(item_width, label_h));
			Rect2i cell_rect = item_rect;
			if (i != 0) {
				cell_rect.position.x -= theme_cache.h_separation;
				cell_rect.size.x += theme_cache.h_separation;
			}

			if (should_draw_row_rect) {
				if (in_item->cells[0].selected || is_row_hovered) {
					const Rect2 content_rect = _get_content_rect();
					Rect2i row_rect = Rect2i(Point2i(content_rect.position.x, item_rect.position.y), Size2i(content_rect.size.x, item_rect.size.y));
					row_rect = convert_rtl_rect(row_rect);

					if (in_item->cells[0].selected) {
						if (is_row_hovered) {
							if (has_focus(true)) {
								theme_cache.hovered_selected_focus->draw(sb_ci, row_rect);
							} else {
								theme_cache.hovered_selected->draw(sb_ci, row_rect);
							}
						} else {
							if (has_focus(true)) {
								theme_cache.selected_focus->draw(sb_ci, row_rect);
							} else {
								theme_cache.selected->draw(sb_ci, row_rect);
							}
						}
					} else if (!drop_mode_flags) {
						if (is_cell_button_hovered) {
							theme_cache.hovered_dimmed->draw(sb_ci, row_rect);
						} else {
							theme_cache.hovered->draw(sb_ci, row_rect);
						}
					}
				}
				should_draw_row_rect = false;
			}

			if (select_mode != SELECT_ROW) {
				Rect2i r = convert_rtl_rect(cell_rect);

				// Cell hover.
				if (is_cell_hovered && !in_item->cells[i].selected && !drop_mode_flags) {
					if (is_cell_button_hovered) {
						theme_cache.hovered_dimmed->draw(sb_ci, r);
					} else {
						theme_cache.hovered->draw(sb_ci, r);
					}
				}
			}

			if ((select_mode == SELECT_ROW && selected_item == in_item) || (select_mode == SELECT_MULTI && selected_item == in_item && selected_col == i) || in_item->cells[i].selected || !in_item->focus_rect.has_area()) {
				Rect2i r = cell_rect;

				if (select_mode != SELECT_ROW) {
					in_item->focus_rect = Rect2(r.position, r.size);
					r = convert_rtl_rect(r);
					if (in_item->cells[i].selected) {
						if (is_cell_hovered) {
							if (has_focus(true)) {
								theme_cache.hovered_selected_focus->draw(sb_ci, r);
							} else {
								theme_cache.hovered_selected->draw(sb_ci, r);
							}
						} else {
							if (has_focus(true)) {
								theme_cache.selected_focus->draw(sb_ci, r);
							} else {
								theme_cache.selected->draw(sb_ci, r);
							}
						}
					}
				} else {
					in_item->cells.write[i].focus_rect = Rect2(r.position, r.size);
				}
			}

			if (theme_cache.draw_guides) {
				Rect2 r = convert_rtl_rect(cell_rect);
				RenderingSystem::get_singleton()->canvas_item_add_line(ci, Point2i(r.position.x, r.position.y + r.size.height), r.position + r.size, theme_cache.guide_color, 1);
			}

			if (in_item->cells[i].custom_bg_color) {
				Rect2 r = cell_rect;
				if (i == 0) {
					r.position.x = in_draw_ofs.x;
					r.size.x = item_width + ofs;
				}
				r = convert_rtl_rect(r);
				if (in_item->cells[i].custom_bg_outline) {
					RenderingSystem::get_singleton()->canvas_item_add_rect(ci, Rect2(r.position.x, r.position.y, r.size.x, 1), in_item->cells[i].bg_color);
					RenderingSystem::get_singleton()->canvas_item_add_rect(ci, Rect2(r.position.x, r.position.y + r.size.y - 1, r.size.x, 1), in_item->cells[i].bg_color);
					RenderingSystem::get_singleton()->canvas_item_add_rect(ci, Rect2(r.position.x, r.position.y, 1, r.size.y), in_item->cells[i].bg_color);
					RenderingSystem::get_singleton()->canvas_item_add_rect(ci, Rect2(r.position.x + r.size.x - 1, r.position.y, 1, r.size.y), in_item->cells[i].bg_color);
				} else {
					RenderingSystem::get_singleton()->canvas_item_add_rect(ci, r, in_item->cells[i].bg_color);
				}
			}

			if (in_item->cells[i].custom_stylebox.is_valid()) {
				Rect2 r = cell_rect;
				if (i == 0) {
					r.position.x = in_draw_ofs.x;
					r.size.x = item_width + ofs;
				}
				r = convert_rtl_rect(r);
				in_item->cells[i].custom_stylebox->draw(ci, r);
			}

			Color cell_color;
			if (in_item->cells[i].custom_color) {
				cell_color = in_item->cells[i].color;
			} else {
				bool draw_as_hover = !drop_mode_flags && (select_mode == SELECT_ROW ? is_row_hovered : is_cell_hovered);
				bool draw_as_hover_dim = draw_as_hover && is_cell_button_hovered;
				cell_color = in_item->cells[i].selected && draw_as_hover ? theme_cache.font_hovered_selected_color : (in_item->cells[i].selected ? theme_cache.font_selected_color : (draw_as_hover_dim ? theme_cache.font_hovered_dimmed_color : (draw_as_hover ? theme_cache.font_hovered_color : theme_cache.font_color)));
			}

			Color font_outline_color = theme_cache.font_outline_color;
			int outline_size = theme_cache.font_outline_size;
			Color icon_col = in_item->cells[i].icon_color;

			if (in_item->cells[i].dirty) {
				update_item_cell(in_item, i);
			}

			item_rect = convert_rtl_rect(item_rect);
			item_rect = item_rect.grow_individual(-theme_cache.inner_item_margin_left, -theme_cache.inner_item_margin_top, -theme_cache.inner_item_margin_right, -theme_cache.inner_item_margin_bottom);

			Point2i text_pos = item_rect.position;
			text_pos.y += Math::floor((item_rect.size.y - in_item->cells[i].text_buf->get_size().y) * 0.5);

			switch (in_item->cells[i].mode) {
				case TreeItem::CELL_MODE_STRING: {
					draw_item_rect(in_item->cells[i], item_rect, cell_color, icon_col, outline_size, font_outline_color, ci);
				} break;
				case TreeItem::CELL_MODE_CHECK: {
					Point2i check_ofs = item_rect.position;
					check_ofs.y += Math::floor((real_t)(item_rect.size.y - theme_cache.checked->get_height()) / 2);

					if (in_item->cells[i].editable) {
						if (in_item->cells[i].indeterminate) {
							theme_cache.indeterminate->draw(ci, check_ofs);
						} else if (in_item->cells[i].checked) {
							theme_cache.checked->draw(ci, check_ofs);
						} else {
							theme_cache.unchecked->draw(ci, check_ofs);
						}
					} else {
						if (in_item->cells[i].indeterminate) {
							theme_cache.indeterminate_disabled->draw(ci, check_ofs);
						} else if (in_item->cells[i].checked) {
							theme_cache.checked_disabled->draw(ci, check_ofs);
						} else {
							theme_cache.unchecked_disabled->draw(ci, check_ofs);
						}
					}

					int check_w = theme_cache.checked->get_width() + theme_cache.check_h_separation;

					text_pos.x += check_w;

					item_rect.size.x -= check_w;
					item_rect.position.x += check_w;

					if (!in_item->cells[i].editable) {
						cell_color = theme_cache.font_disabled_color;
					}

					draw_item_rect(in_item->cells[i], item_rect, cell_color, icon_col, outline_size, font_outline_color, ci);

				} break;
				case TreeItem::CELL_MODE_RANGE: {
					if (!in_item->cells[i].text.is_empty()) {
						if (!in_item->cells[i].editable) {
							break;
						}

						Ref<Texture2D> downarrow = theme_cache.select_arrow;
						int cell_width = item_rect.size.x - downarrow->get_width();

						if (rtl) {
							if (outline_size > 0 && font_outline_color.a > 0) {
								in_item->cells[i].text_buf->draw_outline(ci, text_pos + Vector2(cell_width - text_width, 0), outline_size, font_outline_color);
							}
							in_item->cells[i].text_buf->draw(ci, text_pos + Vector2(cell_width - text_width, 0), cell_color);
						} else {
							if (outline_size > 0 && font_outline_color.a > 0) {
								in_item->cells[i].text_buf->draw_outline(ci, text_pos, outline_size, font_outline_color);
							}
							in_item->cells[i].text_buf->draw(ci, text_pos, cell_color);
						}

						Point2i arrow_pos = item_rect.position;
						arrow_pos.x += item_rect.size.x - downarrow->get_width();
						arrow_pos.y += Math::floor(((item_rect.size.y - downarrow->get_height())) / 2.0);

						downarrow->draw(ci, arrow_pos);
					} else {
						Ref<Texture2D> updown = theme_cache.updown;

						int cell_width = item_rect.size.x - updown->get_width();

						if (rtl) {
							if (outline_size > 0 && font_outline_color.a > 0) {
								in_item->cells[i].text_buf->draw_outline(ci, text_pos + Vector2(cell_width - text_width, 0), outline_size, font_outline_color);
							}
							in_item->cells[i].text_buf->draw(ci, text_pos + Vector2(cell_width - text_width, 0), cell_color);
						} else {
							if (outline_size > 0 && font_outline_color.a > 0) {
								in_item->cells[i].text_buf->draw_outline(ci, text_pos, outline_size, font_outline_color);
							}
							in_item->cells[i].text_buf->draw(ci, text_pos, cell_color);
						}

						if (!in_item->cells[i].editable) {
							break;
						}

						Point2i updown_pos = item_rect.position;
						updown_pos.x += item_rect.size.x - updown->get_width();
						updown_pos.y += Math::floor(((item_rect.size.y - updown->get_height())) / 2.0);

						updown->draw(ci, updown_pos);
					}

				} break;
				case TreeItem::CELL_MODE_ICON: {
					if (in_item->cells[i].icon.is_null()) {
						break;
					}
					Size2i icon_size = _get_cell_icon_size(in_item->cells[i]);
					Point2i icon_ofs = (item_rect.size - icon_size) / 2;
					icon_ofs += item_rect.position;

					in_item->cells[i].icon->draw_rect(ci, Rect2(icon_ofs, icon_size), false, icon_col);

				} break;
				case TreeItem::CELL_MODE_CUSTOM: {
					if (in_item->cells[i].custom_draw_callback.is_valid()) {
						Variant args[] = { in_item, Rect2(item_rect) };
						const Variant *argptrs[] = { &args[0], &args[1] };

						Callable::CallError ce;
						Variant ret;
						in_item->cells[i].custom_draw_callback.callp(argptrs, 2, ret, ce);
						if (ce.error != Callable::CallError::CALL_OK) {
							PRINT_ERROR("Error calling custom draw method: " + Variant::get_callable_error_text(in_item->cells[i].custom_draw_callback, argptrs, 2, ce) + ".");
						}
					}

					if (!in_item->cells[i].editable) {
						draw_item_rect(in_item->cells[i], item_rect, cell_color, icon_col, outline_size, font_outline_color, ci);
						break;
					}

					Ref<Texture2D> downarrow = theme_cache.select_arrow;

					Rect2i ir = item_rect;

					Point2i arrow_pos = item_rect.position;
					arrow_pos.x += item_rect.size.x - downarrow->get_width();
					arrow_pos.y += Math::floor(((item_rect.size.y - downarrow->get_height())) / 2.0);
					ir.size.width -= downarrow->get_width();

					if (in_item->cells[i].custom_button) {
						if (cache.hover_item == in_item && cache.hover_column == i) {
							if (Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT)) {
								theme_cache.custom_button_pressed->draw(ci, ir);
							} else {
								theme_cache.custom_button_hover->draw(ci, ir);
								cell_color = theme_cache.custom_button_font_highlight;
							}
						} else {
							theme_cache.custom_button->draw(ci, ir);
						}
						ir.size -= theme_cache.custom_button->get_minimum_size();
						ir.position += theme_cache.custom_button->get_offset();
					}

					draw_item_rect(in_item->cells[i], ir, cell_color, icon_col, outline_size, font_outline_color, ci);

					downarrow->draw(ci, arrow_pos);

				} break;
			}

			// Draw the buttons inside the cell.
			for (int j = in_item->cells[i].buttons.size() - 1; j >= 0; j--) {
				Ref<Texture2D> button_texture = in_item->cells[i].buttons[j].texture;
				Size2 button_size = button_texture->get_size() + theme_cache.button_pressed->get_minimum_size();

				Point2i button_ofs = Point2i(ofs + item_width_with_buttons - button_size.width, in_pos_arg.y) - theme_cache.offset + in_draw_ofs;

				bool should_draw_pressed = cache.click_type == Cache::CLICK_BUTTON && cache.click_item == in_item && cache.click_column == i && cache.click_index == j && !in_item->cells[i].buttons[j].disabled;
				bool should_draw_hovered = !drop_mode_flags && cache.hover_item == in_item && cache.hover_column == i && cache.hover_button_index_in_column == j && !in_item->cells[i].buttons[j].disabled;

				if (should_draw_pressed || should_draw_hovered) {
					Point2 od = convert_rtl_position(button_ofs, button_size.x);
					if (should_draw_pressed && should_draw_hovered) {
						theme_cache.button_pressed->draw(ci, Rect2(od.x, od.y, button_size.width, MAX(button_size.height, label_h)));
					} else {
						theme_cache.button_hover->draw(ci, Rect2(od.x, od.y, button_size.width, MAX(button_size.height, label_h)));
					}
				}
				if (selected_item == in_item && selected_col == i && selected_button == j) {
					Point2 od = convert_rtl_position(button_ofs, button_size.x);
					theme_cache.button_hover->draw(ci, Rect2(od.x, od.y, button_size.width, MAX(button_size.height, label_h)));
				}

				button_ofs.y += (label_h - button_size.height) / 2;
				button_ofs += theme_cache.button_pressed->get_offset();

				button_ofs = convert_rtl_position(button_ofs, button_texture->get_width());
				button_texture->draw(ci, button_ofs, in_item->cells[i].buttons[j].disabled ? Color(1, 1, 1, 0.5) : in_item->cells[i].buttons[j].color);
				item_width_with_buttons -= button_size.width + theme_cache.button_margin;
			}

			if (i == 0) {
				ofs = get_column_width(0);
			} else {
				ofs += item_width + buttons_width;
			}

			if (select_mode == SELECT_MULTI && selected_item == in_item && selected_col == i) {
				cell_rect = convert_rtl_rect(cell_rect);
				if (has_focus(true)) {
					theme_cache.cursor->draw(ci, cell_rect);
				} else {
					theme_cache.cursor_unfocus->draw(ci, cell_rect);
				}
			}
		}

		// Bottom edge for arrow visibility
		const real_t item_bottom = in_pos_arg.y + label_h - theme_cache.offset.y + in_draw_ofs.y;
		if (item_bottom >= 0.0f) {
			// Draw the folding arrow.
			if (!in_item->disable_folding && !hide_folding && in_item->first_child && in_item->get_visible_child_count() != 0) { // Has visible children, draw the guide box.
				Ref<Texture2D> arrow;

				if (in_item->collapsed) {
					if (rtl) {
						arrow = theme_cache.arrow_collapsed_mirrored;
					} else {
						arrow = theme_cache.arrow_collapsed;
					}
				} else {
					arrow = theme_cache.arrow;
				}

				Size2 arrow_full_size = arrow->get_size();

				Point2 apos = in_pos_arg + Point2i(0, (label_h - arrow_full_size.height) / 2) - theme_cache.offset + in_draw_ofs;
				apos.x += theme_cache.item_margin - arrow_full_size.width;

				Size2 arrow_draw_size = arrow_full_size;
				int out_width = in_pos_arg.x + theme_cache.item_margin - get_column_width(0);
				if (out_width > 0) {
					arrow_draw_size.width -= out_width;
				}

				if (arrow_draw_size.width > 0) {
					apos = convert_rtl_position(apos, arrow_draw_size.width);
					Point2 src_pos = Point2();
					if (rtl) {
						src_pos = Point2(arrow_full_size.width - arrow_draw_size.width, 0);
					}
					Rect2 arrow_rect = Rect2(apos, arrow_draw_size);
					Rect2 arrow_src_rect = Rect2(src_pos, arrow_draw_size);
					arrow->draw_rect_region(ci, arrow_rect, arrow_src_rect);
				}
			}
		}
	}

	Point2 children_pos = in_pos_arg;

	if (!skip) {
		children_pos.x += theme_cache.item_margin;
		htotal += label_h;
		htotal_raw += label_h;
		children_pos.y += htotal_raw;
	}

	if (!in_item->collapsed && in_ci == content_ci) { // If not collapsed, check the children.
		TreeItem *c = in_item->first_child;

		int base_ofs = children_pos.y - theme_cache.offset.y + in_draw_ofs.y;
		float prev_ofs = base_ofs;
		float prev_hl_ofs = base_ofs;
		bool has_sibling_selection = c && _is_sibling_branch_selected(c);

		while (c) {
			int child_h = -1;
			int child_self_height = 0;
			if (htotal >= 0) {
				child_h = draw_item(children_pos, in_draw_ofs, in_draw_size, c, child_self_height, ci);
				child_self_height += theme_cache.v_separation;
			}

			// Draw relationship lines.
			if (theme_cache.draw_relationship_lines > 0 && (!hide_root || c->parent != root) && c->is_visible_in_tree()) {
				int parent_ofs = in_pos_arg.x + ((in_item->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin - theme_cache.arrow->get_width() * 0.5);
				Point2i parent_pos = Point2i(parent_ofs, in_pos_arg.y + label_h * 0.5 + theme_cache.arrow->get_height() * 0.5) - theme_cache.offset + in_draw_ofs;

				bool drop_showing_arrow_on_c = (drop_mode_over == c && drop_mode_section == 0 && !c->first_child && !hide_folding);
				int root_ofs = children_pos.x + ((c->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin - (c->get_visible_child_count() > 0 || drop_showing_arrow_on_c ? theme_cache.arrow->get_width() : 0));
				root_ofs = MIN(root_ofs, get_column_width(0) + in_draw_ofs.x);
				Point2i root_pos = Point2i(root_ofs, children_pos.y + child_self_height * 0.5) - theme_cache.offset + in_draw_ofs;

				bool is_no_space = root_pos.x <= parent_pos.x;

				float line_width = theme_cache.relationship_line_width * Math::round(theme_cache.base_scale);
				float parent_line_width = theme_cache.parent_hl_line_width * Math::round(theme_cache.base_scale);
				float children_line_width = theme_cache.children_hl_line_width * Math::round(theme_cache.base_scale);

				float line_pixel_shift = int(Math::round(line_width * content_scale_factor)) % 2 == 0 ? 0.0 : 0.5;
				float parent_line_pixel_shift = int(Math::round(parent_line_width * content_scale_factor)) % 2 == 0 ? 0.0 : 0.5;
				float children_line_pixel_shift = int(Math::round(children_line_width * content_scale_factor)) % 2 == 0 ? 0.0 : 0.5;

				int v_hl_margin = 0;

				if (root_pos.y + line_width >= 0) {
					float parent_bottom_y = root_pos.y + parent_line_width * 0.5 + parent_line_pixel_shift;

					// Order of parts on this bend: the horizontal line first, then the vertical line.
					if (_is_branch_selected(c)) {
						// If this item or one of its children is selected, we draw the line using parent highlight style.
						if (!is_no_space) {
							if (htotal >= 0) {
								Point2 h_p_1 = convert_rtl_position(Point2(root_pos.x, root_pos.y + parent_line_pixel_shift));
								Point2 h_p_2 = convert_rtl_position(Point2(parent_pos.x + parent_line_width * 0.5 + parent_line_pixel_shift, root_pos.y + parent_line_pixel_shift));
								RenderingSystem::get_singleton()->canvas_item_add_line(ci, h_p_1, h_p_2, theme_cache.parent_hl_line_color, parent_line_width);
							}
							Point2 v_p_1 = convert_rtl_position(Point2(parent_pos.x + parent_line_pixel_shift, parent_bottom_y));
							Point2 v_p_2 = convert_rtl_position(Point2(parent_pos.x + parent_line_pixel_shift, prev_hl_ofs));
							RenderingSystem::get_singleton()->canvas_item_add_line(ci, v_p_1, v_p_2, theme_cache.parent_hl_line_color, parent_line_width);
						}

						v_hl_margin = theme_cache.parent_hl_line_margin;
						prev_hl_ofs = parent_bottom_y;
						has_sibling_selection = _is_sibling_branch_selected(c);
					} else if (in_item->is_any_column_selected()) {
						// If parent item is selected (but this item is not), we draw the line using children highlight style.
						// Siblings of the selected branch can be drawn with a slight offset and their vertical line must appear as highlighted.
						if (has_sibling_selection) {
							if (!is_no_space) {
								if (htotal >= 0) {
									Point2 h_p_1 = convert_rtl_position(Point2(root_pos.x, root_pos.y + children_line_pixel_shift));
									Point2 h_p_2 = convert_rtl_position(Point2(parent_pos.x + parent_line_width * 0.5 + children_line_pixel_shift, root_pos.y + children_line_pixel_shift));
									RenderingSystem::get_singleton()->canvas_item_add_line(ci, h_p_1, h_p_2, theme_cache.children_hl_line_color, children_line_width);
								}
								Point2 v_p_1 = convert_rtl_position(Point2(parent_pos.x + parent_line_pixel_shift, parent_bottom_y));
								Point2 v_p_2 = convert_rtl_position(Point2(parent_pos.x + parent_line_pixel_shift, prev_hl_ofs));
								RenderingSystem::get_singleton()->canvas_item_add_line(ci, v_p_1, v_p_2, theme_cache.parent_hl_line_color, parent_line_width);
							}

							prev_hl_ofs = parent_bottom_y;
						} else {
							if (!is_no_space) {
								if (htotal >= 0) {
									Point2 h_p_1 = convert_rtl_position(Point2(root_pos.x, root_pos.y + children_line_pixel_shift));
									Point2 h_p_2 = convert_rtl_position(Point2(parent_pos.x + children_line_width * 0.5 + children_line_pixel_shift, root_pos.y + children_line_pixel_shift));
									RenderingSystem::get_singleton()->canvas_item_add_line(ci, h_p_1, h_p_2, theme_cache.children_hl_line_color, children_line_width);
								}
								Point2 v_p_1 = convert_rtl_position(Point2(parent_pos.x + children_line_pixel_shift, root_pos.y + children_line_width * 0.5 + children_line_pixel_shift));
								Point2 v_p_2 = convert_rtl_position(Point2(parent_pos.x + children_line_pixel_shift, prev_ofs + children_line_width * 0.5));
								RenderingSystem::get_singleton()->canvas_item_add_line(ci, v_p_1, v_p_2, theme_cache.children_hl_line_color, children_line_width);
							}
						}
					} else {
						// If nothing of the above is true, we draw the line using normal style.
						// Siblings of the selected branch can be drawn with a slight offset and their vertical line must appear as highlighted.
						if (has_sibling_selection) {
							if (!is_no_space) {
								if (htotal >= 0) {
									Point2 h_p_1 = convert_rtl_position(Point2(root_pos.x, root_pos.y + line_pixel_shift));
									Point2 h_p_2 = convert_rtl_position(Point2(parent_pos.x + theme_cache.parent_hl_line_margin, root_pos.y + line_pixel_shift));
									RenderingSystem::get_singleton()->canvas_item_add_line(ci, h_p_1, h_p_2, theme_cache.relationship_line_color, line_width);
								}
								Point2 v_p_1 = convert_rtl_position(Point2(parent_pos.x + parent_line_pixel_shift, parent_bottom_y));
								Point2 v_p_2 = convert_rtl_position(Point2(parent_pos.x + parent_line_pixel_shift, prev_hl_ofs));
								RenderingSystem::get_singleton()->canvas_item_add_line(ci, v_p_1, v_p_2, theme_cache.parent_hl_line_color, parent_line_width);
							}

							prev_hl_ofs = parent_bottom_y;
						} else {
							if (!is_no_space) {
								if (htotal >= 0) {
									Point2 h_p_1 = convert_rtl_position(Point2(root_pos.x, root_pos.y + line_pixel_shift));
									Point2 h_p_2 = convert_rtl_position(Point2(parent_pos.x + line_width * 0.5 + line_pixel_shift, root_pos.y + line_pixel_shift));
									RenderingSystem::get_singleton()->canvas_item_add_line(ci, h_p_1, h_p_2, theme_cache.relationship_line_color, line_width);
								}
								Point2 v_p_1 = convert_rtl_position(Point2(parent_pos.x + line_pixel_shift, root_pos.y + line_width * 0.5 + line_pixel_shift));
								Point2 v_p_2 = convert_rtl_position(Point2(parent_pos.x + line_pixel_shift, prev_ofs + line_width * 0.5));
								RenderingSystem::get_singleton()->canvas_item_add_line(ci, v_p_1, v_p_2, theme_cache.relationship_line_color, line_width);
							}
						}
					}
				} else {
					if (_is_branch_selected(c)) {
						has_sibling_selection = _is_sibling_branch_selected(c);
					}
				}

				prev_ofs = root_pos.y + v_hl_margin + line_pixel_shift;
			}

			if (child_h < 0) {
				if (htotal == -1) {
					break; // Last loop done, stop.
				}

				if (theme_cache.draw_relationship_lines == 0 && theme_cache.scroll_max_sticky_items == 0) {
					return -1; // No need to draw anymore, full stop.
				}

				htotal = -1;
				children_pos.y = theme_cache.offset.y + draw_height;
			} else {
				htotal += child_h;
				htotal_raw += child_h;
				children_pos.y += child_h;
			}

			c = c->next;
		}
	}

	if (theme_cache.scroll_max_sticky_items > 0 && in_ci == content_ci && !in_item->collapsed) {
		sticky_candidates.push_back(in_item);
		in_item->cached_start = in_pos_arg.y;
		in_item->cached_total_end = in_pos_arg.y + htotal_raw;
		in_item->cached_label_height = label_h;
	}

	return htotal_raw;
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

	TreeItem *child_item = in_from->get_first_child();
	while (child_item) {
		if (_is_branch_selected(child_item)) {
			return true;
		}
		child_item = child_item->get_next();
	}

	return false;
}

bool Tree::_is_sibling_branch_selected(TreeItem *in_from) const {
	TreeItem *sibling_item = in_from->get_next();
	while (sibling_item) {
		if (_is_branch_selected(sibling_item)) {
			return true;
		}
		sibling_item = sibling_item->get_next();
	}

	return false;
}

void Tree::select_single_item(TreeItem *in_selected, TreeItem *in_current, int in_col, TreeItem *in_prev, bool *out_in_range, bool in_force_deselect) {
	popup_editor->hide();

	TreeItem::Cell &selected_cell = in_selected->cells.write[in_col];

	bool switched = false;
	if (out_in_range && !*out_in_range && (in_current == in_selected || in_current == in_prev)) {
		*out_in_range = true;
		switched = true;
	}

	bool emitted_row = true;

	for (int i = 0; i < columns.size(); i++) {
		TreeItem::Cell &c = in_current->cells.write[i];

		if (!c.selectable) {
			continue;
		}

		if (select_mode == SELECT_ROW) {
			if (&selected_cell == &c) {
				selected_col = i;
				emitted_row = false;
			}
			if (in_selected == in_current && (!c.selected || allow_reselect)) {
				c.selected = true;
				selected_item = in_selected;
				if (!emitted_row) {
					emit_signal(SCENE_NAME(item_selected));
					emitted_row = true;
				}
			} else if (c.selected) {
				if (in_selected != in_current) {
					// Deselect other rows.
					c.selected = false;
				}
			}
		} else if (select_mode == SELECT_SINGLE || select_mode == SELECT_MULTI) {
			if (!out_in_range && &selected_cell == &c) {
				if (!selected_cell.selected || allow_reselect) {
					selected_cell.selected = true;

					selected_item = in_selected;
					selected_col = i;
					selected_button = -1;

					emit_signal(CACHED_NAME("cell_selected"));
					if (select_mode == SELECT_MULTI) {
						emit_signal(CACHED_NAME("multi_selected"), in_current, i, true);
					} else if (select_mode == SELECT_SINGLE) {
						emit_signal(SCENE_NAME(item_selected));
					}

				} else if (select_mode == SELECT_MULTI && (selected_item != in_selected || selected_col != i)) {
					selected_item = in_selected;
					selected_col = i;
					selected_button = -1;
					emit_signal(CACHED_NAME("cell_selected"));
				}
			} else {
				if (out_in_range && *out_in_range && !in_force_deselect) {
					if (!c.selected && c.selectable) {
						c.selected = true;
						emit_signal(CACHED_NAME("multi_selected"), in_current, i, true);
					}

				} else if (!out_in_range || in_force_deselect) {
					if (select_mode == SELECT_MULTI && c.selected) {
						emit_signal(CACHED_NAME("multi_selected"), in_current, i, false);
					}
					c.selected = false;
				}
			}
		}
	}

	if (!switched && out_in_range && *out_in_range && (in_current == in_selected || in_current == in_prev)) {
		*out_in_range = false;
	}

	TreeItem *c = in_current->first_child;

	while (c) {
		if (c->is_visible()) {
			select_single_item(in_selected, c, in_col, in_prev, out_in_range, in_current->is_collapsed() || in_force_deselect);
		}
		c = c->next;
	}
	queue_accessibility_update();
}

Rect2 Tree::search_item_rect(TreeItem *in_from, TreeItem *in_item) {
	return Rect2();
}

void Tree::_range_click_timeout() {
	if (range_item_last && !range_drag_enabled && Input::get_singleton()->is_mouse_button_pressed(MouseButton::LEFT)) {
		Point2 pos = get_local_mouse_position() - theme_cache.panel_style->get_offset();
		if (show_column_titles) {
			pos.y -= _get_title_button_height();

			if (pos.y < 0) {
				range_click_timer->stop();
				return;
			}
		}

		if (!root) {
			return;
		}

		click_handled = false;
		Ref<InputEventMouseButton> mb;
		mb.instantiate();

		Size2 limit = _get_content_rect().size;
		limit.width += theme_cache.offset.width;

		cache.rtl = is_layout_rtl();

		propagate_mouse_activated = false; // Done from outside, so signal handler can't clear the tree in the middle of emit (which is a common case).
		blocked++;
		propagate_mouse_event(pos + theme_cache.offset, 0, 0, limit, false, root, MouseButton::LEFT, mb);
		blocked--;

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

	} else {
		range_click_timer->stop();
	}
}

int Tree::propagate_mouse_event(const Point2i &in_pos_arg, int x_ofs, int y_ofs, const Size2 in_limit, bool in_double_click, TreeItem *in_item, MouseButton in_button, const Ref<InputEventWithModifiers> &in_mod, bool in_first_call, bool in_skip_children) {
	if (in_first_call) {
		// Handle sticky item input first
		for (TreeItem *item : sticky_list) {
			Point2 relative_pos = in_pos_arg;
			relative_pos.y -= theme_cache.offset.y;
			relative_pos.y -= item->sticky_offset.y;
			if (relative_pos.y > item->cached_label_height) {
				continue;
			}
			int result = propagate_mouse_event(relative_pos, item->sticky_offset.x, item->sticky_offset.y, in_limit, in_double_click, item, in_button, in_mod, false, true);
			if (result < 0) {
				return result;
			}
		}
		in_first_call = false;
	}

	if (in_item && !in_item->is_visible_in_tree()) {
		// Skip any processing of invisible items.
		return 0;
	}

	float limit_height = in_limit.height;
	if (v_scroll->is_visible()) {
		limit_height += v_scroll->get_value();
	}
	if (in_pos_arg.x > in_limit.width || in_pos_arg.y > limit_height) {
		// Inside the scroll area.
		return -1;
	}

	int item_h = compute_item_height(in_item) + theme_cache.v_separation;

	bool skip = (in_item == root && hide_root);

	if (!skip && in_pos_arg.y >= 0 && in_pos_arg.y < item_h) {
		// Check event.
		if (range_click_timer->get_time_left() > 0 && in_item != range_item_last) {
			return -1;
		}

		if (!in_item->disable_folding && !hide_folding && in_item->first_child && (in_pos_arg.x < (x_ofs + theme_cache.item_margin))) {
			if (enable_recursive_folding && in_mod->is_shift_pressed()) {
				in_item->set_collapsed_recursive(!in_item->is_collapsed());
			} else {
				in_item->set_collapsed(!in_item->is_collapsed());
			}
			return -1;
		}

		FindColumnButtonResult find_result = _find_column_and_button_at_pos(in_pos_arg.x, in_item, x_ofs, in_limit.width);

		if (find_result.column_index == -1) {
			return -1;
		}

		int col = find_result.column_index;
		int col_width = find_result.column_width;
		int col_ofs = find_result.column_offset;
		int x = find_result.pos_x;
		const TreeItem::Cell &c = in_item->cells[col];

		if (find_result.button_index >= 0) {
			if (c.buttons[find_result.button_index].disabled) {
				pressed_button = -1;
				cache.click_type = Cache::CLICK_NONE;
				return -1;
			}

			// Make sure the click is correct.
			const Point2 click_pos = get_local_mouse_position();
			if (!get_item_at_position(click_pos)) {
				pressed_button = -1;
				cache.click_type = Cache::CLICK_NONE;
				return -1;
			}

			pressed_button = find_result.button_index;
			cache.click_type = Cache::CLICK_BUTTON;
			cache.click_index = find_result.button_index;
			cache.click_id = c.buttons[find_result.button_index].id;
			cache.click_item = in_item;
			cache.click_column = col;
			cache.click_pos = click_pos;
			queue_redraw();
			return -1;
		}

		if (!in_item->disable_folding && !hide_folding && !in_item->cells[col].editable && !in_item->cells[col].selectable && in_item->get_first_child()) {
			if (enable_recursive_folding && in_mod->is_shift_pressed()) {
				in_item->set_collapsed_recursive(!in_item->is_collapsed());
			} else {
				in_item->set_collapsed(!in_item->is_collapsed());
			}
			return -1; // Collapse/uncollapse, because nothing can be done with the item.
		}

		bool already_selected = c.selected;
		bool already_cursor = (in_item == selected_item) && col == selected_col;

		if (in_button == MouseButton::LEFT || (in_button == MouseButton::RIGHT && allow_rmb_select)) {
			// Process selection.

			if (in_double_click && (!c.editable || c.mode == TreeItem::CELL_MODE_CUSTOM || c.mode == TreeItem::CELL_MODE_ICON)) {
				// Emits the `item_activated` signal.
				propagate_mouse_activated = true;

				incr_search.clear();
				return -1;
			}

			if (c.selectable) {
				if (select_mode == SELECT_MULTI && in_mod->is_command_or_control_pressed()) {
					if (c.selected && in_button == MouseButton::LEFT) {
						in_item->deselect(col);
						play_theme_sound(theme_cache.item_selected_sound);
						emit_signal(CACHED_NAME("multi_selected"), in_item, col, false);
					} else {
						in_item->select(col);
						play_theme_sound(theme_cache.item_selected_sound);
						emit_signal(CACHED_NAME("multi_selected"), in_item, col, true);
						emit_signal(CACHED_NAME("item_mouse_selected"), get_local_mouse_position(), in_button);
					}
				} else {
					if (select_mode == SELECT_MULTI && in_mod->is_shift_pressed() && selected_item && selected_item != in_item) {
						bool inrange = false;

						play_theme_sound(theme_cache.item_selected_sound);
						select_single_item(in_item, root, col, selected_item, &inrange);
						emit_signal(CACHED_NAME("item_mouse_selected"), get_local_mouse_position(), in_button);
					} else {
						int icount = _count_selected_items(root);

						if (select_mode == SELECT_MULTI && icount > 1 && in_button != MouseButton::RIGHT) {
							if (!already_selected) {
								select_single_item(in_item, root, col);
								if (in_skip_children) {
									ensure_cursor_is_visible();
								}
							}
							single_select_defer = in_item;
							single_select_defer_column = col;
						} else {
							if (in_button != MouseButton::RIGHT || !c.selected) {
								select_single_item(in_item, root, col);
								if (in_skip_children && in_button != MouseButton::RIGHT) {
									ensure_cursor_is_visible();
								}
							}

							play_theme_sound(theme_cache.item_selected_sound);
							emit_signal(CACHED_NAME("item_mouse_selected"), get_local_mouse_position(), in_button);
						}
					}
					queue_accessibility_update();
					queue_redraw();
				}
			}
		}

		if (!c.editable) {
			return -1; // If cell is not editable, don't bother.
		}

		// Editing.
		bool bring_up_editor = allow_reselect ? (c.selected && already_selected) : c.selected;

		switch (c.mode) {
			case TreeItem::CELL_MODE_STRING: {
				// Nothing in particular.

				if (select_mode == SELECT_MULTI && (get_viewport()->get_processed_events_count() == focus_in_id || !already_cursor)) {
					bring_up_editor = false;
				}

			} break;
			case TreeItem::CELL_MODE_CHECK: {
				bring_up_editor = false; // Checkboxes are not edited with editor.
				if (force_edit_checkbox_only_on_checkbox) {
					if (x < theme_cache.checked->get_width()) {
						in_item->set_checked(col, !c.checked);
						item_edited(col, in_item, in_button);
					}
				} else {
					in_item->set_checked(col, !c.checked);
					item_edited(col, in_item, in_button);
				}
				click_handled = true;

			} break;
			case TreeItem::CELL_MODE_RANGE: {
				if (!c.text.is_empty()) {
					_update_popup_menu(c);
					popup_menu->set_size(Size2(col_width, 0));

					int pos_x = 0;
					Point2 panel_ofs = theme_cache.panel_style->get_offset();
					if (is_layout_rtl()) {
						pos_x = get_size().width - col_ofs - panel_ofs.x - popup_menu->get_size().width;
					} else {
						pos_x = col_ofs + panel_ofs.x;
					}
					popup_menu->set_position(get_screen_position() + Point2i(pos_x, _get_title_button_height() + y_ofs + item_h + panel_ofs.y) - theme_cache.offset);

					popup_menu->popup();
					popup_edited_item = in_item;
					popup_edited_item_col = col;
					bring_up_editor = false;
				} else {
					if (x >= (col_width - item_h / 2)) {
						// Touching the combo.
						bool up = in_pos_arg.y < (item_h / 2);

						if (in_button == MouseButton::LEFT) {
							if (range_click_timer->get_time_left() == 0) {
								range_item_last = in_item;
								range_up_last = up;

								range_click_timer->set_wait_time(0.6);
								range_click_timer->set_one_shot(true);
								range_click_timer->start();

							} else if (up != range_up_last) {
								return -1; // Break. Avoid changing direction on mouse held.
							}

							in_item->set_range(col, c.val + (up ? 1.0 : -1.0) * c.step);

							item_edited(col, in_item, in_button);

						} else if (in_button == MouseButton::RIGHT) {
							in_item->set_range(col, (up ? c.max : c.min));
							item_edited(col, in_item, in_button);
						} else if (in_button == MouseButton::WHEEL_UP) {
							in_item->set_range(col, c.val + c.step);
							item_edited(col, in_item, in_button);
						} else if (in_button == MouseButton::WHEEL_DOWN) {
							in_item->set_range(col, c.val - c.step);
							item_edited(col, in_item, in_button);
						}

						bring_up_editor = false;

					} else {
						if (select_mode == SELECT_MULTI && get_viewport()->get_processed_events_count() == focus_in_id) {
							bring_up_editor = false;
						}
					}
				}
				click_handled = true;

			} break;
			case TreeItem::CELL_MODE_ICON: {
				bring_up_editor = false;
			} break;
			case TreeItem::CELL_MODE_CUSTOM: {
				edited_item = in_item;
				edited_col = col;
				bool on_arrow = x > col_width - theme_cache.select_arrow->get_width();

				custom_popup_rect = Rect2i(get_global_position() + Point2i(col_ofs, _get_title_button_height() + y_ofs + item_h - theme_cache.offset.y), Size2(get_column_width(col), item_h));

				if (on_arrow || !in_item->cells[col].custom_button) {
					emit_signal(CACHED_NAME("custom_popup_edited"), ((bool)(x >= (col_width - item_h / 2))));
				}

				if (!in_item->cells[col].custom_button || !on_arrow) {
					item_edited(col, in_item, in_button);
				}
				click_handled = true;
				return -1;
			} break;
		};

		if (!bring_up_editor || in_button != MouseButton::LEFT) {
			return -1;
		}

		click_handled = true;
		popup_pressing_edited_item = in_item;
		popup_pressing_edited_item_column = col;
		pressing_for_editor = true;

		return -1; // Select.
	} else {
		Point2i new_pos = in_pos_arg;

		if (!skip) {
			x_ofs += theme_cache.item_margin;
			y_ofs += item_h;
			new_pos.y -= item_h;
		}

		if ((in_item && !in_item->collapsed) && !in_skip_children) { // If not collapsed, check the children.

			TreeItem *c = in_item->first_child;

			while (c) {
				int child_h = propagate_mouse_event(new_pos, x_ofs, y_ofs, in_limit, in_double_click, c, in_button, in_mod, false, false);

				if (child_h < 0) {
					return -1; // Break, stop propagating, no need to anymore.
				}

				new_pos.y -= child_h;
				y_ofs += child_h;
				c = c->next;
				item_h += child_h;
			}
		}
		if (in_item == root) {
			emit_signal(CACHED_NAME("empty_clicked"), get_local_mouse_position(), in_button);
		}
	}

	return item_h; // Nothing found.
}

void Tree::_text_editor_popup_modal_close() {
	if (popup_edit_committed) {
		return; // Already processed by `LineEdit` / `TextEdit` commit.
	}

	if (popup_editor->get_hide_reason() == Popup::HIDE_REASON_CANCELED) {
		return; // ESC pressed, app focus lost, or forced close from code.
	}

	if (value_editor && value_editor->has_point(value_editor->get_local_mouse_position())) {
		return;
	}

	if (!popup_edited_item) {
		return;
	}

	if (popup_edited_item->is_edit_multiline(popup_edited_item_col) && popup_edited_item->get_cell_mode(popup_edited_item_col) == TreeItem::CELL_MODE_STRING) {
		_apply_multiline_edit();
	} else {
		_line_editor_submit(line_editor->get_text());
	}
}

void Tree::_text_editor_gui_input(const Ref<InputEvent> &in_event) {
	if (popup_edit_committed) {
		return; // Already processed by `_text_editor_popup_modal_close`.
	}

	if (popup_editor->get_hide_reason() == Popup::HIDE_REASON_CANCELED) {
		return; // ESC pressed, app focus lost, or forced close from code.
	}

	if (in_event->is_action_pressed("ui_text_newline_blank", true)) {
		accept_event();
	} else if (in_event->is_action_pressed("ui_text_newline")) {
		bool hide_focus = !text_editor->has_focus(true);
		popup_edit_committed = true; // End edit popup processing.
		popup_editor->hide();
		_apply_multiline_edit(hide_focus);
		accept_event();
	}
}

void Tree::_apply_multiline_edit(bool in_hide_focus) {
	if (!popup_edited_item) {
		return;
	}

	if (popup_edited_item_col < 0 || popup_edited_item_col > columns.size()) {
		return;
	}

	TreeItem::Cell &c = popup_edited_item->cells.write[popup_edited_item_col];
	switch (c.mode) {
		case TreeItem::CELL_MODE_STRING: {
			c.text = text_editor->get_text();
		} break;
		default: {
			RETURN_AFTER_ERROR();
		}
	}

	grab_focus(in_hide_focus);
	item_edited(popup_edited_item_col, popup_edited_item);
	queue_redraw();
}

void Tree::_line_editor_submit(String in_text) {
	if (popup_edit_committed) {
		return; // Already processed by _text_editor_popup_modal_close.
	}

	if (popup_editor->get_hide_reason() == Popup::HIDE_REASON_CANCELED) {
		return; // ESC pressed, app focus lost, or forced close from code.
	}

	bool hide_focus = !line_editor->has_focus(true);

	popup_edit_committed = true; // End edit popup processing.
	popup_editor->hide();

	if (!popup_edited_item) {
		return;
	}

	if (popup_edited_item_col < 0 || popup_edited_item_col > columns.size()) {
		return;
	}

	TreeItem::Cell &c = popup_edited_item->cells.write[popup_edited_item_col];
	switch (c.mode) {
		case TreeItem::CELL_MODE_STRING: {
			c.text = in_text;
		} break;
		case TreeItem::CELL_MODE_RANGE: {
			c.val = in_text.to_float();
			if (c.step > 0) {
				c.val = Math::snapped(c.val, c.step);
			}
			if (c.val < c.min) {
				c.val = c.min;
			} else if (c.val > c.max) {
				c.val = c.max;
			}
		} break;
		default: {
			RETURN_AFTER_ERROR();
		}
	}

	grab_focus(hide_focus);
	item_edited(popup_edited_item_col, popup_edited_item);
	queue_redraw();
}

void Tree::value_editor_changed(double in_value) {
	if (updating_value_editor) {
		return;
	}
	if (!popup_edited_item) {
		return;
	}

	const TreeItem::Cell &c = popup_edited_item->cells[popup_edited_item_col];

	line_editor->set_text(String::num(in_value, Math::range_step_decimals(c.step)));

	queue_redraw();
}

void Tree::_update_popup_menu(const TreeItem::Cell &in_cell) {
	if (popup_menu == nullptr) {
		popup_menu = heap_new(PopupMenu);
		popup_menu->set_shrink_width(false);
		popup_menu->hide();
		add_child(popup_menu, false, INTERNAL_MODE_FRONT);
		popup_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &Tree::popup_select));
	}
	popup_menu->clear();
	for (int i = 0; i < in_cell.text.get_slice_count(","); i++) {
		String s = in_cell.text.get_slicec(',', i);
		popup_menu->add_item(s.get_slicec(':', 0), s.get_slicec(':', 1).is_empty() ? i : s.get_slicec(':', 1).to_int());
	}
}

void Tree::_update_value_editor(const TreeItem::Cell &in_cell) {
	if (value_editor == nullptr) {
		value_editor = heap_new(HSlider);
		value_editor->set_v_size_flags(SIZE_EXPAND_FILL);
		value_editor->hide();
		popup_editor_vb->add_child(value_editor);
		value_editor->connect(SCENE_NAME(value_changed), member_callable(this, &Tree::value_editor_changed));
	}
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

	int option = (int)in_cell.val;
	String valtext = ETR("(Other)");
	Vector<String> strings = in_cell.text.split(",");

	for (int j = 0; j < strings.size(); j++) {
		int value = j;
		if (!strings[j].get_slicec(':', 1).is_empty()) {
			value = strings[j].get_slicec(':', 1).to_int();
		}
		if (option == value) {
			valtext = strings[j].get_slicec(':', 0);
			break;
		}
	}
	return valtext;
}

void Tree::popup_select(int in_option) {
	if (!popup_edited_item) {
		return;
	}

	if (popup_edited_item_col < 0 || popup_edited_item_col > columns.size()) {
		return;
	}

	popup_edited_item->cells.write[popup_edited_item_col].val = in_option;
	queue_redraw();
	item_edited(popup_edited_item_col, popup_edited_item);
}

void Tree::_go_left() {
	if (get_stage()->is_accessibility_enabled() && selected_button >= 0) {
		selected_button--;
	} else if (selected_col == 0) {
		selected_button = -1;
		if (selected_item->get_first_child() != nullptr && !selected_item->is_collapsed()) {
			selected_item->set_collapsed(true);
		} else {
			if (columns.size() == 1) { // Goto parent with one column.
				TreeItem *parent = selected_item->get_parent();
				if (selected_item != get_root() && parent && parent->is_selectable(selected_col) && !(hide_root && parent == get_root())) {
					select_single_item(parent, get_root(), selected_col);
				}
			} else if (selected_item->get_prev_visible()) {
				selected_col = columns.size() - 1;
				_go_up(); // Go to upper column if possible.
			}
		}
	} else {
		selected_button = -1;
		if (select_mode == SELECT_MULTI) {
			selected_col--;
			play_theme_sound(theme_cache.focus_sound);
			emit_signal(CACHED_NAME("cell_selected"));
		} else {
			play_theme_sound(theme_cache.focus_sound);
			selected_item->select(selected_col - 1);
		}
	}
	queue_accessibility_update();
	queue_redraw();
	accept_event();
	ensure_cursor_is_visible();
}

void Tree::_go_right() {
	int buttons = (selected_item && selected_col >= 0 && selected_col < columns.size()) ? selected_item->cells[selected_col].buttons.size() : 0;
	if (get_stage()->is_accessibility_enabled() && selected_button < buttons - 1) {
		selected_button++;
	} else if (selected_col == (columns.size() - 1)) {
		selected_button = -1;
		if (selected_item->get_first_child() != nullptr && selected_item->is_collapsed()) {
			selected_item->set_collapsed(false);
		} else if (selected_item->get_next_visible()) {
			selected_col = 0;
			_go_down();
		}
	} else {
		selected_button = -1;
		if (select_mode == SELECT_MULTI) {
			selected_col++;
			play_theme_sound(theme_cache.focus_sound);
			emit_signal(CACHED_NAME("cell_selected"));
		} else {
			play_theme_sound(theme_cache.focus_sound);
			selected_item->select(selected_col + 1);
		}
	}
	queue_accessibility_update();
	queue_redraw();
	ensure_cursor_is_visible();
	accept_event();
}

void Tree::_go_up() {
	TreeItem *prev = nullptr;
	if (!selected_item) {
		prev = get_last_item();
		selected_col = 0;
		selected_button = -1;
	} else {
		prev = selected_item->get_prev_visible();
	}

	int col = MAX(selected_col, 0);

	if (select_mode == SELECT_MULTI) {
		if (!prev) {
			return;
		}

		selected_item = prev;
		play_theme_sound(theme_cache.focus_sound);
		emit_signal(CACHED_NAME("cell_selected"));
		queue_redraw();
	} else {
		while (prev && !prev->cells[col].selectable) {
			prev = prev->get_prev_visible();
		}
		if (!prev) {
			return; // Do nothing.
		}
		play_theme_sound(theme_cache.focus_sound);
		prev->select(col);
	}

	queue_accessibility_update();
	ensure_cursor_is_visible();
	accept_event();
}

void Tree::_shift_select_range(TreeItem *new_item) {
	if (!new_item) {
		new_item = selected_item;
	}
	int s_col = selected_col;
	bool in_range = false;
	TreeItem *item = root;

	if (!shift_anchor) {
		shift_anchor = selected_item;
	}

	while (item) {
		bool at_range_edge = item == shift_anchor || item == new_item;
		if (at_range_edge) {
			in_range = !in_range;
		}
		if (new_item == shift_anchor) {
			in_range = false;
		}
		if (item->is_visible_in_tree()) {
			if (in_range || at_range_edge) {
				if (!item->is_selected(selected_col) && item->is_selectable(selected_col)) {
					item->select(selected_col);
					play_theme_sound(theme_cache.focus_sound);
					emit_signal(CACHED_NAME("multi_selected"), item, selected_col, true);
				}
			} else if (item->is_selected(selected_col)) {
				item->deselect(selected_col);
				play_theme_sound(theme_cache.focus_sound);
				emit_signal(CACHED_NAME("multi_selected"), item, selected_col, false);
			}
		}
		item = item->get_next_in_tree(false);
	}

	selected_item = new_item;
	selected_col = s_col;
	ensure_cursor_is_visible();
	queue_redraw();
	accept_event();
}

void Tree::_go_down() {
	TreeItem *next = nullptr;
	if (!selected_item) {
		if (root) {
			next = hide_root ? root->get_next_visible() : root;
			selected_col = 0;
		}
	} else {
		next = selected_item->get_next_visible();
	}

	int col = MAX(selected_col, 0);

	if (select_mode == SELECT_MULTI) {
		if (!next) {
			return;
		}

		selected_item = next;
		play_theme_sound(theme_cache.focus_sound);
		emit_signal(CACHED_NAME("cell_selected"));
		queue_redraw();
	} else {
		while (next && !next->cells[col].selectable) {
			next = next->get_next_visible();
		}
		if (!next) {
			return; // Do nothing.
		}
		play_theme_sound(theme_cache.focus_sound);
		next->select(col);
	}

	queue_accessibility_update();
	ensure_cursor_is_visible();
	accept_event();
}

bool Tree::_scroll(bool in_horizontal, float in_pages) {
	ScrollBar *scroll = in_horizontal ? (ScrollBar *)h_scroll : (ScrollBar *)v_scroll;

	double prev_value = scroll->get_value();
	scroll->set_value(scroll->get_value() + scroll->get_page() * in_pages);

	bool scroll_happened = scroll->get_value() != prev_value;
	if (scroll_happened) {
		_determine_hovered_item();
	}
	return scroll_happened;
}

Rect2 Tree::_get_scrollbar_layout_rect() const {
	const Size2 control_size = get_size();
	const Ref<StyleBox> background = theme_cache.panel_style;

	// This is the background stylebox's content rect.
	const real_t width = control_size.x - background->get_margin(SIDE_LEFT) - background->get_margin(SIDE_RIGHT);
	const real_t height = control_size.y - background->get_margin(SIDE_TOP) - background->get_margin(SIDE_BOTTOM);
	const Rect2 content_rect = Rect2(background->get_offset(), Size2(width, height));

	// Use the stylebox's margins by default. Can be overridden by `scrollbar_margin_*`.
	const real_t top = theme_cache.scrollbar_margin_top < 0 ? content_rect.get_position().y : theme_cache.scrollbar_margin_top;
	const real_t right = theme_cache.scrollbar_margin_right < 0 ? content_rect.get_end().x : (control_size.x - theme_cache.scrollbar_margin_right);
	const real_t bottom = theme_cache.scrollbar_margin_bottom < 0 ? content_rect.get_end().y : (control_size.y - theme_cache.scrollbar_margin_bottom);
	const real_t left = theme_cache.scrollbar_margin_left < 0 ? content_rect.get_position().x : theme_cache.scrollbar_margin_left;

	return Rect2(left, top, right - left, bottom - top);
}

Rect2 Tree::_get_content_rect() const {
	const Size2 control_size = get_size();
	const Ref<StyleBox> background = theme_cache.panel_style;

	// This is the background stylebox's content rect.
	const real_t width = control_size.x - background->get_margin(SIDE_LEFT) - background->get_margin(SIDE_RIGHT);
	const real_t height = control_size.y - background->get_margin(SIDE_TOP) - background->get_margin(SIDE_BOTTOM);
	const Rect2 content_rect = Rect2(background->get_offset(), Size2(width, height));

	// Scrollbars won't affect Tree's content rect if they're not visible or placed inside the stylebox margin area.
	const real_t v_size = v_scroll->is_visible() ? v_scroll->get_bound_minimum_size().x : 0;
	const real_t h_size = h_scroll->is_visible() ? h_scroll->get_bound_minimum_size().y : 0;
	const Point2 scroll_begin = _get_scrollbar_layout_rect().get_end() - Vector2(v_size, h_size);
	const Size2 offset = (content_rect.get_end() - scroll_begin).maxf(0);

	return content_rect.grow_individual(0, 0, -offset.x, -offset.y);
}

void Tree::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	if (in_event->get_device() != InputEvent::DEVICE_ID_EMULATION) {
		using_native_touch = false;
		Ref<InputEventScreenTouch> touch = in_event;
		Ref<InputEventScreenDrag> drag = in_event;
		if (touch.is_valid() || drag.is_valid()) {
			using_native_touch = true;
		}
	}

	Ref<InputEventKey> k = in_event;

	if (k.is_valid() && k->get_keycode() == Key::SHIFT && !k->is_pressed()) {
		shift_anchor = nullptr;
	}

	bool is_command = k.is_valid() && k->is_command_or_control_pressed();
	if (in_event->is_action_just_pressed_or_echo(cache.rtl ? "ui_left" : "ui_right")) {
		if (!cursor_can_exit_tree) {
			accept_event();
		}

		if (!selected_item || selected_col > (columns.size() - 1)) {
			return;
		}

		if (k.is_valid() && k->is_shift_pressed()) {
			selected_item->set_collapsed_recursive(false);
		} else if (select_mode != SELECT_ROW) {
			_go_right();
		} else if (selected_item->get_first_child() != nullptr && selected_item->is_collapsed()) {
			selected_item->set_collapsed(false);
		} else {
			_go_down();
		}
	} else if (in_event->is_action_just_pressed_or_echo(cache.rtl ? "ui_right" : "ui_left")) {
		if (!cursor_can_exit_tree) {
			accept_event();
		}

		if (!selected_item || selected_col < 0) {
			return;
		}

		if (k.is_valid() && k->is_shift_pressed()) {
			selected_item->set_collapsed_recursive(true);
		} else if (select_mode != SELECT_ROW) {
			_go_left();
		} else if (selected_item->get_first_child() != nullptr && !selected_item->is_collapsed()) {
			selected_item->set_collapsed(true);
		} else {
			_go_up();
		}
	} else if (in_event->is_action_just_pressed_or_echo("ui_up") && !is_command) {
		if (!cursor_can_exit_tree) {
			accept_event();
		}
		// Shift Up Selection.
		if (k.is_valid() && k->is_shift_pressed() && selected_item && select_mode == SELECT_MULTI) {
			TreeItem *new_item = selected_item->get_prev_visible(false);
			_shift_select_range(new_item);
		} else {
			_go_up();
		}

	} else if (in_event->is_action_just_pressed_or_echo("ui_down") && !is_command) {
		if (!cursor_can_exit_tree) {
			accept_event();
		}
		// Shift Down Selection.
		if (k.is_valid() && k->is_shift_pressed() && selected_item && select_mode == SELECT_MULTI) {
			TreeItem *new_item = selected_item->get_next_visible(false);
			_shift_select_range(new_item);
		} else {
			_go_down();
		}
	} else if (in_event->is_action("ui_menu") && in_event->is_pressed()) {
		if (allow_rmb_select && selected_item) {
			emit_signal(CACHED_NAME("item_mouse_selected"), get_item_rect(selected_item).position, MouseButton::RIGHT);
		}

		accept_event();
	} else if (in_event->is_action("ui_page_down") && in_event->is_pressed()) {
		if (!cursor_can_exit_tree) {
			accept_event();
		}

		TreeItem *next = nullptr;
		if (!selected_item) {
			return;
		}
		next = selected_item;

		for (int i = 0; i < 10; i++) {
			TreeItem *_n = next->get_next_visible();
			if (_n) {
				next = _n;
			} else {
				break;
			}
		}
		if (next == selected_item) {
			return;
		}

		if (select_mode == SELECT_MULTI) {
			selected_item = next;
			emit_signal(CACHED_NAME("cell_selected"));
			queue_accessibility_update();
			queue_redraw();
		} else {
			while (next && !next->cells[selected_col].selectable) {
				next = next->get_next_visible();
			}
			if (!next) {
				return; // Do nothing.
			}
			next->select(selected_col);
		}

		ensure_cursor_is_visible();
	} else if (in_event->is_action("ui_page_up") && in_event->is_pressed()) {
		if (!cursor_can_exit_tree) {
			accept_event();
		}

		TreeItem *prev = nullptr;
		if (!selected_item) {
			return;
		}
		prev = selected_item;

		for (int i = 0; i < 10; i++) {
			TreeItem *_n = prev->get_prev_visible();
			if (_n) {
				prev = _n;
			} else {
				break;
			}
		}
		if (prev == selected_item) {
			return;
		}

		if (select_mode == SELECT_MULTI) {
			selected_item = prev;
			emit_signal(CACHED_NAME("cell_selected"));
			queue_accessibility_update();
			queue_redraw();
		} else {
			while (prev && !prev->cells[selected_col].selectable) {
				prev = prev->get_prev_visible();
			}
			if (!prev) {
				return; // Do nothing.
			}
			prev->select(selected_col);
		}
		ensure_cursor_is_visible();
	} else if (in_event->is_action("ui_home") && in_event->is_pressed() && !in_event->is_echo()) {
		if (!cursor_can_exit_tree) {
			accept_event();
		}

		if (!root) {
			return;
		}

		TreeItem *first = hide_root ? root->get_next_visible() : root;
		if (!first || first == selected_item) {
			return;
		}

		int col = MAX(selected_col, 0);

		if (select_mode == SELECT_MULTI) {
			selected_item = first;
			emit_signal(CACHED_NAME("cell_selected"));
			queue_accessibility_update();
			queue_redraw();
		} else {
			while (first && !first->cells[col].selectable) {
				first = first->get_next_visible();
			}
			if (!first) {
				return; // Do nothing.
			}
			first->select(col);
		}

		ensure_cursor_is_visible();
	} else if (in_event->is_action("ui_end") && in_event->is_pressed() && !in_event->is_echo()) {
		if (!cursor_can_exit_tree) {
			accept_event();
		}

		if (!root) {
			return;
		}

		TreeItem *last = root->get_prev_visible(true);
		if (!last || (hide_root && last == root) || last == selected_item) {
			return;
		}

		int col = MAX(selected_col, 0);

		if (select_mode == SELECT_MULTI) {
			selected_item = last;
			emit_signal(CACHED_NAME("cell_selected"));
			queue_accessibility_update();
			queue_redraw();
		} else {
			while (last && !last->cells[col].selectable) {
				last = last->get_prev_visible();
			}
			if (!last) {
				return; // Do nothing.
			}
			last->select(col);
		}

		ensure_cursor_is_visible();
	} else if (in_event->is_action("ui_select") && in_event->is_pressed()) {
		if (select_mode == SELECT_MULTI) {
			if (!selected_item) {
				return;
			}
			if (selected_item && selected_col != -1 && selected_button != -1) {
				const TreeItem::Cell &c = selected_item->cells[selected_col];
				emit_signal("button_clicked", selected_item, selected_col, c.buttons[selected_button].id, MouseButton::LEFT);
			} else if (selected_item->is_selected(selected_col)) {
				selected_item->deselect(selected_col);
				emit_signal(CACHED_NAME("multi_selected"), selected_item, selected_col, false);
			} else if (selected_item->is_selectable(selected_col)) {
				selected_item->select(selected_col);
				emit_signal(CACHED_NAME("multi_selected"), selected_item, selected_col, true);
			}
		} else if (selected_item && selected_col != -1 && selected_button != -1) {
			const TreeItem::Cell &c = selected_item->cells[selected_col];
			emit_signal("button_clicked", selected_item, selected_col, c.buttons[selected_button].id, MouseButton::LEFT);
		}
		accept_event();
	} else if (in_event->is_action("ui_accept") && in_event->is_pressed()) {
		if (selected_item) {
			// Bring up editor if possible.
			if (selected_item && selected_col != -1 && selected_button != -1) {
				const TreeItem::Cell &c = selected_item->cells[selected_col];
				play_theme_sound(theme_cache.item_selected_sound);
				emit_signal("button_clicked", selected_item, selected_col, c.buttons[selected_button].id, MouseButton::LEFT);
			} else if (!edit_selected()) {
				play_theme_sound(theme_cache.item_selected_sound);
				emit_signal(CACHED_NAME("item_activated"));
				incr_search.clear();
			}
		}
		accept_event();
	}

	if (allow_search && k.is_valid()) { // Incremental search.

		if (!k->is_pressed()) {
			return;
		}
		if (k->is_command_or_control_pressed() || (k->is_shift_pressed() && k->get_unicode() == 0) || k->is_meta_pressed()) {
			return;
		}
		if (!root) {
			return;
		}

		if (hide_root && !root->get_next_visible()) {
			return;
		}

		if (k->get_unicode() > 0) {
			// Only try to search for the typed letter if it was not a valid shortcut.
			member_callable(this, &Tree::_incr_search_as_needed).call_deferred(k);
			return;
		} else {
			if (k->get_keycode() != Key::SHIFT) {
				last_keypress = 0;
			}
		}
	}

	Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid()) {
		hovered_pos = mm->get_position();
		_determine_hovered_item();

		bool rtl = is_layout_rtl();
		if (pressing_for_editor && popup_pressing_edited_item && !popup_pressing_edited_item->cells.is_empty() && (popup_pressing_edited_item->get_cell_mode(popup_pressing_edited_item_column) == TreeItem::CELL_MODE_RANGE)) {
			// This needs to happen now, because the popup can be closed when pressing another item, and must remain the popup edited item until it actually closes.
			popup_edited_item = popup_pressing_edited_item;
			popup_edited_item_col = popup_pressing_edited_item_column;

			popup_pressing_edited_item = nullptr;
			popup_pressing_edited_item_column = -1;

			if (!range_drag_enabled) {
				// Range drag.
				Vector2 cpos = mm->get_position();
				if (rtl) {
					cpos.x = get_size().width - cpos.x;
				}
				if (cpos.distance_to(pressing_pos) > 2) {
					range_drag_enabled = true;
					range_drag_capture_pos = cpos;
					range_drag_base = popup_edited_item->get_range(popup_edited_item_col);
					Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_CAPTURED);
				}
			} else {
				const TreeItem::Cell &c = popup_edited_item->cells[popup_edited_item_col];
				float diff_y = -mm->get_relative().y;
				diff_y = Math::pow(Math::abs(diff_y), 1.8f) * SIGN(diff_y);
				diff_y *= 0.1;
				range_drag_base = CLAMP(range_drag_base + c.step * diff_y, c.min, c.max);
				popup_edited_item->set_range(popup_edited_item_col, range_drag_base);
				item_edited(popup_edited_item_col, popup_edited_item);
			}
		}

		if (drag_touching && !drag_touching_deaccel) {
			drag_accum -= mm->get_relative().y;
			v_scroll->set_value(drag_from + drag_accum);
			drag_speed = -mm->get_velocity().y;
		}
	}

	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid()) {
		bool rtl = is_layout_rtl();

		if (!mb->is_pressed()) {
			if (mb->get_button_index() == MouseButton::LEFT ||
					mb->get_button_index() == MouseButton::RIGHT) {
				Point2 pos = mb->get_position();
				if (rtl) {
					pos.x = get_size().width - pos.x - 1;
				}
				pos -= theme_cache.panel_style->get_offset();
				if (show_column_titles) {
					const int title_button_height = _get_title_button_height();
					pos.y -= title_button_height;

					if (pos.y < 0 && pos.y >= -title_button_height) {
						pos.x += theme_cache.offset.x;
						int len = 0;
						for (int i = 0; i < columns.size(); i++) {
							len += get_column_width(i);
							if (pos.x < static_cast<real_t>(len)) {
								emit_signal(CACHED_NAME("column_title_clicked"), i, mb->get_button_index());
								break;
							}
						}
					}
				}
			}

			if (mb->get_button_index() == MouseButton::LEFT) {
				if (single_select_defer) {
					select_single_item(single_select_defer, root, single_select_defer_column);
					single_select_defer = nullptr;
				}

				range_click_timer->stop();

				if (pressing_for_editor) {
					if (range_drag_enabled) {
						range_drag_enabled = false;
						Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);
						warp_mouse(range_drag_capture_pos);
					} else {
						Rect2 rect = _get_item_focus_rect(get_selected());
						Point2 mpos = mb->get_position();
						int icon_size_x = 0;
						Ref<Texture2D> icon = get_selected()->get_icon(selected_col);
						if (icon.is_valid()) {
							icon_size_x = _get_cell_icon_size(get_selected()->cells[selected_col]).x;
						}
						// Icon is treated as if it is outside of the rect so that double clicking on it will emit the `item_icon_double_clicked` signal.
						if (rtl) {
							mpos.x = get_size().width - (mpos.x + icon_size_x);
						} else {
							mpos.x -= icon_size_x;
						}
						if (rect.has_point(mpos)) {
							if (!edit_selected()) {
								emit_signal(CACHED_NAME("item_icon_double_clicked"));
							}
						} else {
							emit_signal(CACHED_NAME("item_icon_double_clicked"));
						}
					}
					pressing_for_editor = false;
				}

				if (drag_touching) {
					if (drag_speed == 0) {
						drag_touching_deaccel = false;
						drag_touching = false;
						set_internal_frame_enabled(false);
					} else {
						drag_touching_deaccel = true;
					}
				}
			}

			if (cache.click_type == Cache::CLICK_BUTTON && cache.click_item != nullptr) {
				// Make sure the reference is current in case TreeItems is reconstructed.
				cache.click_item = get_item_at_position(cache.click_pos);

				// Only emit the event if the click is still within the button rect.
				TreeItem *current_item;
				int current_column, current_index, current_section;
				_find_button_at_pos(mb->get_position(), current_item, current_column, current_index, current_section);
				if (current_item == cache.click_item && current_column == cache.click_column && current_index == cache.click_index) {
					emit_signal("button_clicked", cache.click_item, cache.click_column, cache.click_id, mb->get_button_index());
				}
			}

			cache.click_type = Cache::CLICK_NONE;
			cache.click_index = -1;
			cache.click_id = -1;
			cache.click_item = nullptr;
			cache.click_column = 0;
			queue_redraw();
			return;
		}

		if (range_drag_enabled) {
			return;
		}

		switch (mb->get_button_index()) {
			case MouseButton::RIGHT:
			case MouseButton::LEFT: {
				Ref<StyleBox> bg = theme_cache.panel_style;

				Point2 pos = mb->get_position();
				if (rtl) {
					pos.x = get_size().width - pos.x - 1;
				}
				pos -= bg->get_offset();
				cache.click_type = Cache::CLICK_NONE;
				if (show_column_titles) {
					const int title_button_height = _get_title_button_height();
					pos.y -= title_button_height;

					if (pos.y < 0 && pos.y >= -title_button_height) {
						pos.x += theme_cache.offset.x;
						int len = 0;
						for (int i = 0; i < columns.size(); i++) {
							len += get_column_width(i);
							if (pos.x < static_cast<real_t>(len)) {
								cache.click_type = Cache::CLICK_TITLE;
								cache.click_index = i;
								queue_redraw();
								break;
							}
						}
						break;
					}
				}

				if (!root || (!root->get_first_child() && hide_root)) {
					emit_signal(CACHED_NAME("empty_clicked"), get_local_mouse_position(), mb->get_button_index());
					break;
				}

				click_handled = false;
				pressing_for_editor = false;
				propagate_mouse_activated = false;

				Size2 limit = _get_content_rect().size;
				limit.width += theme_cache.offset.width;

				cache.rtl = is_layout_rtl();
				blocked++;
				propagate_mouse_event(pos + theme_cache.offset, 0, 0, limit, mb->is_double_click(), root, mb->get_button_index(), mb);
				blocked--;

				if (pressing_for_editor) {
					pressing_pos = mb->get_position();
					if (rtl) {
						pressing_pos.x = get_size().width - pressing_pos.x;
					}
				} else if (mb->is_double_click() && cache.click_type != Cache::CLICK_BUTTON && get_item_at_position(mb->get_position()) != nullptr) {
					emit_signal(CACHED_NAME("item_icon_double_clicked"));
				}

				if (mb->get_button_index() == MouseButton::RIGHT) {
					break;
				}

				if (drag_touching) {
					set_internal_frame_enabled(false);
					drag_touching_deaccel = false;
					drag_touching = false;
					drag_speed = 0;
					drag_from = 0;
				}

				if (!click_handled) {
					drag_speed = 0;
					drag_accum = 0;
					drag_from = v_scroll->get_value();

					drag_touching = using_native_touch && DisplaySystem::get_singleton()->is_touchscreen_available();
					drag_touching_deaccel = false;
					if (drag_touching) {
						set_internal_frame_enabled(true);
					}

					if (mb->get_button_index() == MouseButton::LEFT) {
						if (get_item_at_position(mb->get_position()) == nullptr && !mb->is_shift_pressed() && !mb->is_command_or_control_pressed()) {
							emit_signal(CACHED_NAME("nothing_selected"));
						}
					}
				}

				if (propagate_mouse_activated) {
					emit_signal(CACHED_NAME("item_activated"));
					propagate_mouse_activated = false;
				}

			} break;
			case MouseButton::WHEEL_UP: {
				if (_scroll(mb->is_shift_pressed(), -mb->get_factor() / 8)) {
					accept_event();
				}

			} break;
			case MouseButton::WHEEL_DOWN: {
				if (_scroll(mb->is_shift_pressed(), mb->get_factor() / 8)) {
					accept_event();
				}

			} break;
			case MouseButton::WHEEL_LEFT: {
				if (_scroll(!mb->is_shift_pressed(), -mb->get_factor() / 8)) {
					accept_event();
				}

			} break;
			case MouseButton::WHEEL_RIGHT: {
				if (_scroll(!mb->is_shift_pressed(), mb->get_factor() / 8)) {
					accept_event();
				}

			} break;
			default:
				break;
		}
	}

	Ref<InputEventPanGesture> pan_gesture = in_event;
	if (pan_gesture.is_valid()) {
		double prev_v = v_scroll->get_value();
		v_scroll->set_value(v_scroll->get_value() + pan_gesture->get_delta().y);

		double prev_h = h_scroll->get_value();
		if (is_layout_rtl()) {
			h_scroll->set_value(h_scroll->get_value() - pan_gesture->get_delta().x);
		} else {
			h_scroll->set_value(h_scroll->get_value() + pan_gesture->get_delta().x);
		}

		if (v_scroll->get_value() != prev_v || h_scroll->get_value() != prev_h) {
			accept_event();
		}
	}
}

void Tree::_incr_search_as_needed(const Ref<InputEventKey> &in_event_key) {
	if (!get_viewport()->is_input_handled()) {
		_do_incr_search(String::chr(in_event_key->get_unicode()));
	}
}

void Tree::_determine_hovered_item() {
	hovered_update_queued = false;

	Ref<StyleBox> bg = theme_cache.panel_style;
	bool rtl = is_layout_rtl();

	Point2 pos = hovered_pos;
	if (rtl) {
		pos.x = get_size().width - pos.x - 1;
	}
	pos -= theme_cache.panel_style->get_offset();

	bool old_header_row = cache.hover_header_row;
	int old_header_column = cache.hover_header_column;
	TreeItem *old_item = cache.hover_item;
	int old_column = cache.hover_column;
	int old_button_index_in_column = cache.hover_button_index_in_column;

	// Determine hover on column headers.
	cache.hover_header_row = false;
	cache.hover_header_column = 0;
	if (show_column_titles && is_mouse_hovering) {
		int tbh = _get_title_button_height();
		pos.y -= tbh;
		if (pos.y < 0 && pos.y >= -tbh) {
			pos.x += theme_cache.offset.x;
			int len = 0;
			for (int i = 0; i < columns.size(); i++) {
				len += get_column_width(i);
				if (pos.x < len) {
					cache.hover_header_row = true;
					cache.hover_header_column = i;
					cache.hover_button_index_in_column = -1;
					break;
				}
			}
		}
	}

	// Determine hover on rows and items.
	if (root && is_mouse_hovering && hovered_pos.y >= 0) {
		TreeItem *it;
		int col, section, col_button_index;
		_find_button_at_pos(hovered_pos, it, col, col_button_index, section);

		if (drop_mode_flags) {
			if (it != drop_mode_over) {
				drop_mode_over = (section != COLUMN_NOT_FOUND) ? it : nullptr;

				// Check if the drop target is a descendant of any selected item.
				if (drop_mode_over && dragging_within_self) {
					TreeItem *check = drop_mode_over->get_parent();
					while (check) {
						if (check->is_any_column_selected()) {
							drop_mode_over = nullptr;
							break;
						}
						check = check->get_parent();
					}
				}

				if (enable_drag_unfolding) {
					dropping_unfold_timer->start(theme_cache.dragging_unfold_wait_msec * 0.001);
				}
				queue_redraw();
			}

			if (it && section != COLUMN_NOT_FOUND && section != drop_mode_section) {
				drop_mode_section = section;
				queue_redraw();
			}

			drop_mode_unchanged = false;
			if (drop_mode_over && selected_item && dragging_within_self) {
				if (selected_item == root && drop_mode_over == root) {
					drop_mode_over = nullptr; // Prevent root from being dragged onto itself.
				} else {
					TreeItem *child = selected_item;
					TreeItem *parent = selected_item->get_parent();
					if (drop_mode_over == child) {
						drop_mode_unchanged = true;
					} else if (drop_mode_section == -1 && drop_mode_over->get_prev() == child && parent == drop_mode_over->get_parent()) {
						drop_mode_unchanged = true;
					} else if (drop_mode_section == 1 && drop_mode_over->get_next() == child && parent == drop_mode_over->get_parent()) {
						drop_mode_unchanged = true;
					} else if (drop_mode_section == 0 && drop_mode_over == parent && child == parent->get_last_child()) {
						drop_mode_unchanged = true;
					} else if (drop_mode_section == 2 && drop_mode_over == parent && child == parent->get_first_child()) {
						drop_mode_unchanged = true;
					}
				}
			}
		}

		cache.hover_item = it;
		cache.hover_column = col;
		cache.hover_button_index_in_column = col_button_index;

		if (it != old_item || col != old_column) {
			if (old_item && old_column >= old_item->cells.size()) {
				// Columns may have changed since last `redraw()`.
				queue_redraw();
			} else {
				// Only need to update if mouse enters/exits a button.
				bool was_over_button = old_item && old_item->cells[old_column].custom_button;
				bool is_over_button = it && it->cells[col].custom_button;
				if (was_over_button || is_over_button) {
					queue_redraw();
				}
			}
		}
	}

	// Reduce useless redraw calls.
	bool hovered_cell_button_changed = (cache.hover_button_index_in_column != old_button_index_in_column);
	bool hovered_column_changed = (cache.hover_column != old_column);

	// Mouse has moved from row to row, or from cell to cell within same row unless selection mode is full row which saves a useless redraw.
	bool item_hover_needs_redraw = !cache.hover_header_row && (cache.hover_item != old_item || hovered_cell_button_changed || (select_mode != SELECT_ROW && hovered_column_changed));
	// Mouse has moved between two different column header sections.
	bool header_hover_needs_redraw = cache.hover_header_row && cache.hover_header_column != old_header_column;
	// Mouse has moved between header and "main" areas.
	bool whole_needs_redraw = cache.hover_header_row != old_header_row;

	if (cache.hover_item != nullptr && (header_hover_needs_redraw || item_hover_needs_redraw)) {
		// Play sound if the hover state has changed, but don't play it when unhovering.
		play_theme_sound(theme_cache.item_hovered_sound);
	}

	if (whole_needs_redraw || header_hover_needs_redraw || item_hover_needs_redraw) {
		queue_redraw();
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

bool Tree::edit_selected(bool in_force_edit) {
	TreeItem *s = get_selected();
	RETURN_VALUE_IF_NULL_MSG(s, false, "No item selected.");
	ensure_cursor_is_visible();
	int col = get_selected_column();
	RETURN_VALUE_IF_BAD_INDEX_MSG(col, columns.size(), false, "No item column selected.");

	if (!s->cells[col].editable && !in_force_edit) {
		return false;
	}

	Size2 scale = popup_editor->get_parent_viewport()->get_popup_base_transform().get_scale() * get_global_transform_with_canvas().get_scale();
	real_t popup_scale = MIN(scale.x, scale.y);

	Rect2 rect = _get_item_focus_rect(s);
	rect.position *= popup_scale;
	popup_edited_item = s;
	popup_edited_item_col = col;

	const TreeItem::Cell &c = s->cells[col];

	if (c.mode == TreeItem::CELL_MODE_CHECK) {
		s->set_checked(col, !c.checked);
		item_edited(col, s);
		return true;
	} else if (c.mode == TreeItem::CELL_MODE_CUSTOM) {
		edited_item = s;
		edited_col = col;
		custom_popup_rect = Rect2i(get_global_position() + rect.position, rect.size);
		emit_signal(CACHED_NAME("custom_popup_edited"), false);
		item_edited(col, s);

		return true;
	} else if (c.mode == TreeItem::CELL_MODE_RANGE && !c.text.is_empty()) {
		_update_popup_menu(c);
		popup_menu->set_size(Size2(rect.size.width, 0));
		popup_menu->set_position(get_screen_position() + rect.position + Point2i(0, rect.size.height));
		popup_menu->popup();
		popup_edited_item = s;
		popup_edited_item_col = col;

		return true;
	} else if ((c.mode == TreeItem::CELL_MODE_STRING && !c.edit_multiline) || c.mode == TreeItem::CELL_MODE_RANGE) {
		int value_editor_height = 0;
		if (c.mode == TreeItem::CELL_MODE_RANGE) {
			_update_value_editor(c);
			value_editor_height = value_editor->get_minimum_size().height;
			value_editor->show();
		} else if (value_editor) {
			value_editor->hide();
		}

		Rect2 popup_rect;
		// `floor()` centers vertically.
		Vector2 ofs(0, Math::floor((MAX(line_editor->get_minimum_size().height, rect.size.height - value_editor_height) - rect.size.height) / 2));

		// Account for icon.
		real_t icon_ofs = 0;
		if (c.icon.is_valid()) {
			icon_ofs = _get_cell_icon_size(c).x * popup_scale + theme_cache.icon_h_separation;
		}

		popup_rect.size = rect.size + Vector2(-icon_ofs, value_editor_height);

		popup_rect.position = rect.position - ofs;
		popup_rect.position.x += icon_ofs;
		if (cache.rtl) {
			popup_rect.position.x = get_size().width - popup_rect.position.x - popup_rect.size.x;
		}
		popup_rect.position += get_screen_position();

		bool hide_focus = !has_focus(true);

		line_editor->clear();
		line_editor->set_text(c.mode == TreeItem::CELL_MODE_STRING ? c.text : String::num(c.val, Math::range_step_decimals(c.step)));
		line_editor->select_all();
		line_editor->show();

		const String &col_title = columns[col].title;
		line_editor->set_accessibility_name(col_title.is_empty() ? c.text : col_title);

		text_editor->hide();

		popup_editor->set_position(popup_rect.position);
		popup_editor->set_size(popup_rect.size * popup_scale);
		if (!popup_editor->is_embedded()) {
			popup_editor->set_content_scale_factor(popup_scale);
		}
		popup_edit_committed = false; // Start edit popup processing.
		popup_editor->popup();
		popup_editor->child_controls_changed();

		line_editor->grab_focus(hide_focus);

		return true;
	} else if (c.mode == TreeItem::CELL_MODE_STRING && c.edit_multiline) {
		bool hide_focus = !has_focus(true);

		line_editor->hide();

		text_editor->clear();
		text_editor->set_text(c.text);
		text_editor->select_all();
		text_editor->show();

		const String &col_title_ml = columns[col].title;
		text_editor->set_accessibility_name(col_title_ml.is_empty() ? c.text : col_title_ml);

		popup_editor->set_position(get_screen_position() + rect.position);
		popup_editor->set_size(rect.size * popup_scale);
		if (!popup_editor->is_embedded()) {
			popup_editor->set_content_scale_factor(popup_scale);
		}
		popup_edit_committed = false; // Start edit popup processing.
		popup_editor->popup();
		popup_editor->child_controls_changed();

		text_editor->grab_focus(hide_focus);

		return true;
	}

	return false;
}

Rect2 Tree::_get_item_focus_rect(const TreeItem *in_item) const {
	Rect2 rect;
	if (select_mode == SELECT_ROW) {
		rect = in_item->cells[selected_col].focus_rect;
	} else {
		rect = in_item->focus_rect;
	}
	return rect;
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

void Tree::update_scrollbars() {
	const Size2 control_size = get_size();
	const Ref<StyleBox> background = theme_cache.panel_style;

	// This is the background stylebox's content rect.
	const real_t width = control_size.x - background->get_margin(SIDE_LEFT) - background->get_margin(SIDE_RIGHT);
	const real_t height = control_size.y - background->get_margin(SIDE_TOP) - background->get_margin(SIDE_BOTTOM);
	const Rect2 content_rect = Rect2(background->get_offset(), Size2(width, height));

	const Size2 hmin = h_scroll->get_bound_minimum_size();
	const Size2 vmin = v_scroll->get_bound_minimum_size();

	const Size2 internal_min_size = get_internal_min_size();
	const int title_button_height = _get_title_button_height();

	Size2 tree_content_size = content_rect.get_size() - Vector2(0, title_button_height);
	bool display_vscroll = internal_min_size.height > tree_content_size.height;
	bool display_hscroll = internal_min_size.width > tree_content_size.width;
	for (int i = 0; i < 2; i++) {
		// Check twice, as both values are dependent on each other.
		if (display_hscroll) {
			tree_content_size.height = content_rect.get_size().height - title_button_height - hmin.height - theme_cache.scrollbar_v_separation;
			display_vscroll = internal_min_size.height > tree_content_size.height;
		}
		if (display_vscroll) {
			tree_content_size.width = content_rect.get_size().width - vmin.width;
			display_hscroll = internal_min_size.width > tree_content_size.width;
		}
	}

	if (display_vscroll) {
		v_scroll->show();
		v_scroll->set_max(internal_min_size.height);
		v_scroll->set_page(tree_content_size.height);
		theme_cache.offset.y = v_scroll->get_value();
	} else {
		v_scroll->hide();
		v_scroll->set_value(0);
		theme_cache.offset.y = 0;
	}

	if (display_hscroll) {
		h_scroll->show();
		h_scroll->set_max(internal_min_size.width);
		h_scroll->set_page(tree_content_size.width);
		theme_cache.offset.x = h_scroll->get_value();
	} else {
		h_scroll->hide();
		h_scroll->set_value(0);
		theme_cache.offset.x = 0;
	}

	const Rect2 scroll_rect = _get_scrollbar_layout_rect();
	v_scroll->set_begin(scroll_rect.get_position() + Vector2(scroll_rect.get_size().x - vmin.width, 0));
	v_scroll->set_end(scroll_rect.get_end() - Vector2(0, display_hscroll ? hmin.height : 0));
	h_scroll->set_begin(scroll_rect.get_position() + Vector2(0, scroll_rect.get_size().y - hmin.height));
	h_scroll->set_end(scroll_rect.get_end() - Vector2(display_vscroll ? vmin.width : 0, 0));
}

int Tree::_get_title_button_height() const {
	RETURN_VALUE_IF(theme_cache.tb_font.is_null() || theme_cache.title_button.is_null(), 0);
	int h = 0;
	if (show_column_titles) {
		for (int i = 0; i < columns.size(); i++) {
			h = MAX(h, columns[i].text_buf->get_size().y + theme_cache.title_button->get_minimum_size().height);
		}
	}
	return h;
}

void Tree::_check_item_accessibility(TreeItem *in_item, PackedStringArray &out_warnings, int &out_row_arg) const {
	for (int i = 0; i < in_item->cells.size(); i++) {
		const TreeItem::Cell &cell = in_item->cells[i];
		if (cell.description.strip_edges().is_empty() && cell.text.strip_edges().is_empty()) {
			out_warnings.push_back(vformat(RTR("Cell %d x %d: either text or alternative text must not be empty."), out_row_arg, i));
		}
		for (int j = 0; j < cell.buttons.size(); j++) {
			if (cell.buttons[j].description.strip_edges().is_empty()) {
				out_warnings.push_back(vformat(RTR("Button %d in %d x %d: alternative text must not be empty."), j, out_row_arg, i));
			}
		}
	}
	out_row_arg++;

	// Children.
	if (!in_item->collapsed) {
		TreeItem *c = in_item->first_child;
		while (c) {
			_check_item_accessibility(c, out_warnings, out_row_arg);
			c = c->next;
		}
	}
}

PackedStringArray Tree::get_accessibility_configuration_warnings() const {
	PackedStringArray warnings = Control::get_accessibility_configuration_warnings();

	if (root) {
		int row = 1;
		_check_item_accessibility(root, warnings, row);
	}

	return warnings;
}

void Tree::_accessibility_action_scroll_down(const Variant &in_data_arg) {
	if ((AccessibilitySystemEnums::AccessibilityScrollUnit)in_data_arg == AccessibilitySystemEnums::SCROLL_UNIT_ITEM) {
		v_scroll->set_value(v_scroll->get_value() + v_scroll->get_page() / 4);
	} else {
		v_scroll->set_value(v_scroll->get_value() + v_scroll->get_page());
	}
}

void Tree::_accessibility_action_scroll_left(const Variant &in_data_arg) {
	if ((AccessibilitySystemEnums::AccessibilityScrollUnit)in_data_arg == AccessibilitySystemEnums::SCROLL_UNIT_ITEM) {
		h_scroll->set_value(h_scroll->get_value() - h_scroll->get_page() / 4);
	} else {
		h_scroll->set_value(h_scroll->get_value() - h_scroll->get_page());
	}
}

void Tree::_accessibility_action_scroll_right(const Variant &in_data_arg) {
	if ((AccessibilitySystemEnums::AccessibilityScrollUnit)in_data_arg == AccessibilitySystemEnums::SCROLL_UNIT_ITEM) {
		h_scroll->set_value(h_scroll->get_value() + h_scroll->get_page() / 4);
	} else {
		h_scroll->set_value(h_scroll->get_value() + h_scroll->get_page());
	}
}

void Tree::_accessibility_action_scroll_up(const Variant &in_data_arg) {
	if ((AccessibilitySystemEnums::AccessibilityScrollUnit)in_data_arg == AccessibilitySystemEnums::SCROLL_UNIT_ITEM) {
		v_scroll->set_value(v_scroll->get_value() - v_scroll->get_page() / 4);
	} else {
		v_scroll->set_value(v_scroll->get_value() - v_scroll->get_page());
	}
}

void Tree::_accessibility_action_scroll_set(const Variant &in_data_arg) {
	const Point2 &pos = in_data_arg;
	h_scroll->set_value(pos.x);
	v_scroll->set_value(pos.y);
}

void Tree::_accessibility_action_scroll_into_view(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	scroll_to_item(in_item);
}

void Tree::_accessibility_action_focus(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->select(in_col);
}

void Tree::_accessibility_action_blur(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->deselect(in_col);
}

void Tree::_accessibility_action_collapse(const Variant &in_data_arg, TreeItem *in_item) {
	in_item->set_collapsed(true);
}

void Tree::_accessibility_action_expand(const Variant &in_data_arg, TreeItem *in_item) {
	in_item->set_collapsed(false);
}

void Tree::_accessibility_action_set_text_value(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->set_text(in_col, in_data_arg);
}

void Tree::_accessibility_action_set_num_value(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->set_range(in_col, in_data_arg);
}

void Tree::_accessibility_action_set_bool_value(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->set_checked(in_col, !in_item->cells[in_col].checked);
}

void Tree::_accessibility_action_edit_custom(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	float popup_scale = popup_editor->is_embedded() ? 1.0 : popup_editor->get_parent_visible_window()->get_content_scale_factor();
	Rect2 rect;
	if (select_mode == SELECT_ROW) {
		rect = in_item->cells[in_col].focus_rect;
	} else {
		rect = in_item->focus_rect;
	}
	rect.position *= popup_scale;

	edited_item = in_item;
	edited_col = in_col;
	custom_popup_rect = Rect2i(get_global_position() + rect.position, rect.size);
	emit_signal(CACHED_NAME("custom_popup_edited"), false);
	item_edited(in_col, in_item);
}

void Tree::_accessibility_action_set_inc(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->set_range(in_col, in_item->cells[in_col].val + in_item->cells[in_col].step);
}

void Tree::_accessibility_action_set_dec(const Variant &in_data_arg, TreeItem *in_item, int in_col) {
	in_item->set_range(in_col, in_item->cells[in_col].val - in_item->cells[in_col].step);
}

void Tree::_accessibility_action_button_press(const Variant &in_data_arg, TreeItem *in_item, int in_col, int in_btn) {
	emit_signal("button_clicked", in_item, in_col, in_btn, MouseButton::LEFT);
}

RID Tree::get_focused_accessibility_element() const {
	if (selected_item) {
		if (selected_col >= 0) {
			if (selected_button >= 0) {
				return selected_item->cells[selected_col].buttons[selected_button].accessibility_button_element;
			} else {
				return selected_item->cells[selected_col].accessibility_cell_element;
			}
		} else {
			return selected_item->accessibility_row_element;
		}
	} else {
		return get_accessibility_element();
	}
}

void Tree::_accessibility_clean_info(TreeItem *in_item) {
	in_item->accessibility_row_element = RID();
	for (TreeItem::Cell &cell : in_item->cells) {
		cell.accessibility_cell_element = RID();
		for (TreeItem::Cell::Button &btn : cell.buttons) {
			btn.accessibility_button_element = RID();
		}
	}

	// Children.
	TreeItem *c = in_item->first_child;
	while (c) {
		_accessibility_clean_info(c);
		c = c->next;
	}
}

void Tree::_accessibility_update_item(Point2 &out_ofs, TreeItem *in_item, int &out_row_arg, int in_level) {
	// Row.
	if ((in_item != root || !hide_root) && in_item->is_visible()) {
		if (in_item->accessibility_row_element.is_null()) {
			in_item->accessibility_row_element = AccessibilitySystem::get_singleton()->create_sub_element(accessibility_scroll_element, AccessibilitySystemEnums::AccessibilityRole::ROLE_TREE_ITEM);
			in_item->accessibility_row_dirty = true;
		}

		AccessibilitySystem::get_singleton()->update_set_table_row_index(in_item->accessibility_row_element, out_row_arg);
		AccessibilitySystem::get_singleton()->update_set_list_item_level(in_item->accessibility_row_element, in_level);
		AccessibilitySystem::get_singleton()->update_set_list_item_expanded(in_item->accessibility_row_element, !in_item->collapsed);
		AccessibilitySystem::get_singleton()->update_set_flag(in_item->accessibility_row_element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN, !(in_item->visible && !in_item->parent_visible_in_tree));
		AccessibilitySystem::get_singleton()->update_add_action(in_item->accessibility_row_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_COLLAPSE, member_callable(this, &Tree::_accessibility_action_collapse).bind(in_item));
		AccessibilitySystem::get_singleton()->update_add_action(in_item->accessibility_row_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_EXPAND, member_callable(this, &Tree::_accessibility_action_expand).bind(in_item));

		AccessibilitySystem::get_singleton()->update_set_list_item_selected(in_item->accessibility_row_element, selected_item == in_item);
		if (in_item == root && is_root_hidden()) {
			AccessibilitySystem::get_singleton()->update_set_flag(in_item->accessibility_row_element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN, true);
		}
		Transform2D row_xform;
		row_xform.set_origin(out_ofs);
		AccessibilitySystem::get_singleton()->update_set_transform(in_item->accessibility_row_element, row_xform);

		Size2 item_size = Size2(get_size().width, compute_item_height(in_item));
		AccessibilitySystem::get_singleton()->update_set_bounds(in_item->accessibility_row_element, Rect2(Vector2(), item_size));

		if (in_item->accessibility_row_dirty) {
			// Cells.
			int col_offset = 0;
			for (int i = 0; i < in_item->cells.size(); i++) {
				TreeItem::Cell &cell = in_item->cells.write[i];

				if (cell.accessibility_cell_element.is_null()) {
					cell.accessibility_cell_element = AccessibilitySystem::get_singleton()->create_sub_element(in_item->accessibility_row_element, AccessibilitySystemEnums::AccessibilityRole::ROLE_CELL);
				}

				float cw = get_column_width(i);

				AccessibilitySystem::get_singleton()->update_add_action(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_INTO_VIEW, member_callable(this, &Tree::_accessibility_action_scroll_into_view).bind(in_item, i));
				AccessibilitySystem::get_singleton()->update_add_action(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_FOCUS, member_callable(this, &Tree::_accessibility_action_focus).bind(in_item, i));
				AccessibilitySystem::get_singleton()->update_add_action(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_BLUR, member_callable(this, &Tree::_accessibility_action_blur).bind(in_item, i));
				AccessibilitySystem::get_singleton()->update_add_action(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_COLLAPSE, member_callable(this, &Tree::_accessibility_action_collapse).bind(in_item));
				AccessibilitySystem::get_singleton()->update_add_action(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_EXPAND, member_callable(this, &Tree::_accessibility_action_expand).bind(in_item));

				AccessibilitySystem::get_singleton()->update_set_table_cell_position(cell.accessibility_cell_element, out_row_arg, i);
				AccessibilitySystem::get_singleton()->update_set_list_item_selected(cell.accessibility_cell_element, cell.selected);
				if (cell.description.is_empty()) {
					AccessibilitySystem::get_singleton()->update_set_name(cell.accessibility_cell_element, cell.xl_text);
				} else {
					AccessibilitySystem::get_singleton()->update_set_name(cell.accessibility_cell_element, cell.description);
				}

				AccessibilitySystem::get_singleton()->update_set_text_align(cell.accessibility_cell_element, cell.text_alignment);
				AccessibilitySystem::get_singleton()->update_set_flag(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN, !(in_item->visible && !in_item->parent_visible_in_tree));
				AccessibilitySystem::get_singleton()->update_set_flag(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_READONLY, !cell.editable);
				AccessibilitySystem::get_singleton()->update_set_tooltip(cell.accessibility_cell_element, cell.tooltip);
				switch (cell.mode) {
					case TreeItem::CELL_MODE_STRING: {
						AccessibilitySystem::get_singleton()->update_add_action(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_VALUE, member_callable(this, &Tree::_accessibility_action_set_text_value).bind(in_item, i));
						AccessibilitySystem::get_singleton()->update_set_value(cell.accessibility_cell_element, cell.xl_text);
					} break;
					case TreeItem::CELL_MODE_CHECK: {
						AccessibilitySystem::get_singleton()->update_add_action(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_CLICK, member_callable(this, &Tree::_accessibility_action_set_bool_value).bind(in_item, i));
						AccessibilitySystem::get_singleton()->update_set_checked(cell.accessibility_cell_element, cell.checked);
					} break;
					case TreeItem::CELL_MODE_RANGE: {
						AccessibilitySystem::get_singleton()->update_add_action(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_DECREMENT, member_callable(this, &Tree::_accessibility_action_set_dec).bind(in_item, i));
						AccessibilitySystem::get_singleton()->update_add_action(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_INCREMENT, member_callable(this, &Tree::_accessibility_action_set_inc).bind(in_item, i));
						AccessibilitySystem::get_singleton()->update_add_action(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_VALUE, member_callable(this, &Tree::_accessibility_action_set_num_value).bind(in_item, i));
						AccessibilitySystem::get_singleton()->update_set_num_value(cell.accessibility_cell_element, cell.val);
						AccessibilitySystem::get_singleton()->update_set_num_range(cell.accessibility_cell_element, cell.min, cell.max);
						if (cell.step > 0) {
							AccessibilitySystem::get_singleton()->update_set_num_step(cell.accessibility_cell_element, cell.step);
						} else {
							AccessibilitySystem::get_singleton()->update_set_num_step(cell.accessibility_cell_element, 1);
						}
					} break;
					case TreeItem::CELL_MODE_ICON: {
						// NOP
					} break;
					case TreeItem::CELL_MODE_CUSTOM: {
						AccessibilitySystem::get_singleton()->update_add_action(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_CLICK, member_callable(this, &Tree::_accessibility_action_edit_custom).bind(in_item, i));
					} break;
				}
				AccessibilitySystem::get_singleton()->update_set_background_color(cell.accessibility_cell_element, cell.color);
				AccessibilitySystem::get_singleton()->update_set_foreground_color(cell.accessibility_cell_element, cell.bg_color);

				AccessibilitySystem::get_singleton()->update_set_bounds(cell.accessibility_cell_element, Rect2(Point2(col_offset, 0), Size2(cw, item_size.y)));

				Vector2 ofst = Vector2(col_offset + cw, 0);
				for (int j = cell.buttons.size() - 1; j >= 0; j--) {
					if (cell.buttons[j].accessibility_button_element.is_null()) {
						cell.buttons[j].accessibility_button_element = AccessibilitySystem::get_singleton()->create_sub_element(cell.accessibility_cell_element, AccessibilitySystemEnums::AccessibilityRole::ROLE_BUTTON);
					}

					AccessibilitySystem::get_singleton()->update_add_action(cell.buttons[j].accessibility_button_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_CLICK, member_callable(this, &Tree::_accessibility_action_button_press).bind(in_item, i, j));
					AccessibilitySystem::get_singleton()->update_set_flag(cell.buttons[j].accessibility_button_element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_DISABLED, cell.buttons[j].disabled);
					AccessibilitySystem::get_singleton()->update_set_tooltip(cell.buttons[j].accessibility_button_element, cell.buttons[j].tooltip);
					if (cell.buttons[j].description.is_empty()) {
						AccessibilitySystem::get_singleton()->update_set_name(cell.buttons[j].accessibility_button_element, cell.buttons[j].tooltip);
					} else {
						AccessibilitySystem::get_singleton()->update_set_name(cell.buttons[j].accessibility_button_element, cell.buttons[j].description);
					}

					Ref<Texture2D> b = cell.buttons[j].texture;
					Size2 b_size = b->get_size() + theme_cache.button_pressed->get_minimum_size();
					ofst.x -= b_size.x;

					AccessibilitySystem::get_singleton()->update_set_bounds(cell.buttons[j].accessibility_button_element, Rect2(ofst, b_size));
				}
				col_offset += cw;
			}
		}

		out_ofs.y += item_size.y;
		out_ofs.y += theme_cache.v_separation;

		in_item->accessibility_row_dirty = false;
		out_row_arg++;
	}

	// Children.
	if (!in_item->collapsed) {
		TreeItem *c = in_item->first_child;
		while (c) {
			_accessibility_update_item(out_ofs, c, out_row_arg, in_level + 1);
			c = c->next;
		}
	}
}

void Tree::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_EXIT_STAGE:
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE: {
			if (root) {
				_accessibility_clean_info(root);
			}
			for (ColumnInfo &col : columns) {
				col.accessibility_col_element = RID();
			}
			accessibility_scroll_element = RID();
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_TREE);

			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_DOWN, member_callable(this, &Tree::_accessibility_action_scroll_down));
			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_LEFT, member_callable(this, &Tree::_accessibility_action_scroll_left));
			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_RIGHT, member_callable(this, &Tree::_accessibility_action_scroll_right));
			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_SCROLL_UP, member_callable(this, &Tree::_accessibility_action_scroll_up));
			AccessibilitySystem::get_singleton()->update_add_action(ae, AccessibilitySystemEnums::AccessibilityAction::ACTION_SET_SCROLL_OFFSET, member_callable(this, &Tree::_accessibility_action_scroll_set));

			Ref<StyleBox> bg = theme_cache.panel_style;
			int tbh = _get_title_button_height();

			// Columns.
			int ofs = theme_cache.panel_style->get_margin(SIDE_LEFT);
			int cs = columns.size();
			for (int i = 0; i < cs; i++) {
				ColumnInfo &column = columns.write[i];

				if (column.accessibility_col_element.is_null()) {
					column.accessibility_col_element = AccessibilitySystem::get_singleton()->create_sub_element(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_COLUMN_HEADER);
				}

				AccessibilitySystem::get_singleton()->update_set_table_column_index(column.accessibility_col_element, i);
				AccessibilitySystem::get_singleton()->update_set_name(column.accessibility_col_element, column.xl_title);
				AccessibilitySystem::get_singleton()->update_set_text_align(column.accessibility_col_element, column.title_alignment);

				Rect2 tbrect = Rect2(ofs - theme_cache.offset.x, bg->get_margin(SIDE_TOP), get_column_width(i), tbh);
				if (cache.rtl) {
					tbrect.position.x = get_size().width - tbrect.size.x - tbrect.position.x;
				}
				ofs += tbrect.size.width;
				AccessibilitySystem::get_singleton()->update_set_bounds(column.accessibility_col_element, Rect2(tbrect.position, tbrect.size));
			}

			AccessibilitySystem::get_singleton()->update_set_table_column_count(ae, cs);

			// Scroll container.
			if (accessibility_scroll_element.is_null()) {
				accessibility_scroll_element = AccessibilitySystem::get_singleton()->create_sub_element(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_CONTAINER);
			}

			Transform2D scroll_xform;
			scroll_xform.set_origin(Vector2i(-h_scroll->get_value(), -v_scroll->get_value()));
			AccessibilitySystem::get_singleton()->update_set_transform(accessibility_scroll_element, scroll_xform);
			AccessibilitySystem::get_singleton()->update_set_bounds(accessibility_scroll_element, Rect2(0, 0, h_scroll->get_max(), v_scroll->get_max()));

			// Rows (and cells).
			Point2 origin = Point2(theme_cache.panel_style->get_margin(SIDE_LEFT) - theme_cache.offset.x, bg->get_margin(SIDE_TOP) + tbh);
			int rows = 0;
			if (root) {
				_accessibility_update_item(origin, root, rows, 0);
			}
			AccessibilitySystem::get_singleton()->update_set_table_row_count(ae, rows);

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
			hovered_pos = Vector2(-1.0, -1.0);
			is_mouse_hovering = false;
			if (enable_drag_unfolding && drop_mode_over) {
				_reset_drop_mode_over();
			}
			// Clear hovered item cache.
			if (cache.hover_header_row || cache.hover_item != nullptr) {
				cache.hover_header_row = false;
				cache.hover_header_column = -1;
				cache.hover_item = nullptr;
				cache.hover_column = -1;
				cache.hover_button_index_in_column = -1;
				queue_redraw();
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible()) {
				drag_touching = false;
				popup_editor->hide();
			}
		} break;

		case NOTIFICATION_DRAG_END: {
			drop_mode_flags = 0;
			dragging_within_self = false;
			_reset_drop_mode_over();
			scrolling = false;
			set_internal_frame_enabled(false);
			queue_redraw();
		} break;

		case NOTIFICATION_DRAG_BEGIN: {
			single_select_defer = nullptr;
			if (theme_cache.scroll_speed > 0) {
				const Dictionary drag_data = get_viewport()->gui_get_drag_data();
				// Enable scrolling, unless dragging a tab.
				if (drag_data.get("type", "").operator String() != "tab") {
					scrolling = true;
					set_internal_frame_enabled(true);
				}
			}
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			if (drag_touching) {
				if (drag_touching_deaccel) {
					float pos = v_scroll->get_value();
					pos += drag_speed * get_frame_delta();

					bool turnoff = false;
					if (pos < 0) {
						pos = 0;
						turnoff = true;
						set_internal_frame_enabled(false);
						drag_touching = false;
						drag_touching_deaccel = false;
					}
					if (pos > (v_scroll->get_max() - v_scroll->get_page())) {
						pos = v_scroll->get_max() - v_scroll->get_page();
						turnoff = true;
					}

					v_scroll->set_value(pos);
					float sgn = drag_speed < 0 ? -1 : 1;
					float val = Math::abs(drag_speed);
					val -= 1000 * get_frame_delta();

					if (val < 0) {
						turnoff = true;
					}
					drag_speed = sgn * val;

					if (turnoff) {
						set_internal_frame_enabled(false);
						drag_touching = false;
						drag_touching_deaccel = false;
					}
				}
			}

			Point2 mouse_position = get_viewport()->get_mouse_position() - get_global_position();
			if (scrolling && get_rect().grow(theme_cache.scroll_border).has_point(mouse_position)) {
				Point2 point;

				if ((Math::abs(mouse_position.x) < Math::abs(mouse_position.x - get_size().width)) && (Math::abs(mouse_position.x) < theme_cache.scroll_border)) {
					point.x = mouse_position.x - theme_cache.scroll_border;
				} else if (Math::abs(mouse_position.x - get_size().width) < theme_cache.scroll_border) {
					point.x = mouse_position.x - (get_size().width - theme_cache.scroll_border);
				}

				if ((Math::abs(mouse_position.y) < Math::abs(mouse_position.y - get_size().height)) && (Math::abs(mouse_position.y) < theme_cache.scroll_border)) {
					point.y = mouse_position.y - theme_cache.scroll_border;
				} else if (Math::abs(mouse_position.y - get_size().height) < theme_cache.scroll_border) {
					point.y = mouse_position.y - (get_size().height - theme_cache.scroll_border);
				}

				point *= theme_cache.scroll_speed * get_frame_delta();
				point += get_scroll();
				h_scroll->set_value(point.x);
				v_scroll->set_value(point.y);
			}
		} break;

		case NOTIFICATION_DRAW: {
			int font_height = cache.font_height != -1 ? cache.font_height : theme_cache.font->get_height(theme_cache.font_size);
			v_scroll->set_custom_step(font_height);

			update_scrollbars();
			RID ci = get_canvas_item();

			Ref<StyleBox> bg = theme_cache.panel_style;
			const Rect2 content_rect = _get_content_rect();

			Point2 draw_ofs = content_rect.position;
			Size2 draw_size = content_rect.size;

			int tbh = _get_title_button_height();

			draw_ofs.y += tbh;
			draw_size.y -= tbh;

			const real_t clip_top = show_column_titles ? draw_ofs.y : 0.0f; // Start clipping below headers when they are visible.
			// End clip after the bottom scroll and margin.
			real_t clip_bottom = draw_ofs.y + draw_size.y + theme_cache.panel_style->get_margin(SIDE_BOTTOM);
			clip_bottom += h_scroll->is_visible() ? h_scroll->get_bound_minimum_size().height : 0;
			const Rect2 main_clip_rect = Rect2(0.0f, clip_top, get_size().x, clip_bottom - clip_top);
			RenderingSystem *rendering_system = RenderingSystem::get_singleton();

			bg->draw(ci, Rect2(Point2(), get_size()));

			Rect2 header_clip_rect = Rect2(content_rect.position.x, 0.0f, content_rect.size.x, get_size().y); // Keep headers out of the scrollbar area.
			if (v_scroll->is_visible()) {
				const Rect2 v_scroll_rect = Rect2(v_scroll->get_position(), v_scroll->get_size()); // Actual scrollbar rect in Tree coordinates.
				if (v_scroll_rect.position.x <= header_clip_rect.position.x) {
					const real_t header_right = header_clip_rect.get_end().x;
					header_clip_rect.position.x = v_scroll_rect.get_end().x;
					header_clip_rect.size.x = MAX(0.0f, header_right - header_clip_rect.position.x);
				} else if (v_scroll_rect.position.x < header_clip_rect.get_end().x) {
					header_clip_rect.size.x = MAX(0.0f, v_scroll_rect.position.x - header_clip_rect.position.x);
				}
			}
			rendering_system->canvas_item_clear(stylebox_ci);
			rendering_system->canvas_item_set_custom_rect(stylebox_ci, !is_visibility_clip_disabled(), main_clip_rect);
			rendering_system->canvas_item_set_clip(stylebox_ci, true);

			rendering_system->canvas_item_clear(custom_ci);
			rendering_system->canvas_item_set_custom_rect(custom_ci, !is_visibility_clip_disabled(), main_clip_rect);
			rendering_system->canvas_item_set_clip(custom_ci, true);

			rendering_system->canvas_item_clear(header_ci);
			rendering_system->canvas_item_set_custom_rect(header_ci, !is_visibility_clip_disabled(), header_clip_rect);
			rendering_system->canvas_item_set_clip(header_ci, true);

			rendering_system->canvas_item_clear(content_ci);
			rendering_system->canvas_item_set_custom_rect(content_ci, !is_visibility_clip_disabled(), main_clip_rect);
			rendering_system->canvas_item_set_clip(content_ci, true);

			rendering_system->canvas_item_clear(drop_indicator_ci);
			rendering_system->canvas_item_set_custom_rect(drop_indicator_ci, !is_visibility_clip_disabled(), main_clip_rect);
			rendering_system->canvas_item_set_clip(drop_indicator_ci, true);

			rendering_system->canvas_item_clear(last_sticky_ci);
			rendering_system->canvas_item_set_clip(last_sticky_ci, true);

			cache.rtl = is_layout_rtl();
			content_scale_factor = popup_editor->is_embedded() ? 1.0 : popup_editor->get_parent_visible_window()->get_content_scale_factor();

			sticky_candidates.clear();
			if (root && get_size().x > 0 && get_size().y > 0) {
				int self_height = 0; // Just to pass a reference, we don't need the root's `self_height`.
				draw_item(Point2(), draw_ofs, draw_size, root, self_height, content_ci);

				// Draw drop indicator.
				if (drop_mode_flags && drop_mode_over) {
					// Y position from get_item_offset, adjusted for title bar.
					int item_y = get_item_offset(drop_mode_over) - _get_title_button_height();

					// X position based on depth (count parents, excluding root if hidden).
					int depth = 0;
					for (TreeItem *iter = drop_mode_over->parent; iter; iter = iter->parent) {
						if (iter == root && hide_root) {
							break;
						}
						depth += 1;
					}

					float line_width = theme_cache.parent_hl_line_width * Math::round(theme_cache.base_scale);
					float line_pixel_shift = int(Math::round(line_width * content_scale_factor)) % 2 == 0 ? 0.0 : 0.5;
					float line_join_nudge = line_width * 0.5 - line_pixel_shift;

					float stub_height = theme_cache.arrow->get_height() * 0.5;

					int item_x = theme_cache.item_margin * depth;

					Point2 item_pos = Point2(item_x, item_y);
					int item_h = compute_item_height(drop_mode_over) + theme_cache.v_separation;

					int col0_ofs = item_pos.x + ((drop_mode_over->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin);
					int col0_item_width = get_column_width(0) - col0_ofs;
					Rect2i col0_cell_rect = Rect2i(Point2i(col0_ofs, item_pos.y) - theme_cache.offset + draw_ofs, Size2i(col0_item_width, item_h));
					Rect2 r = convert_rtl_rect(col0_cell_rect);

					if (drop_mode_flags == DROP_MODE_ON_ITEM) {
						// When only "on item" drops are allowed, draw an accented outline around the target node.
						float rect_line_width = theme_cache.children_hl_line_width * Math::round(theme_cache.base_scale);
						RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, r.position, Point2(r.position.x + r.size.x, r.position.y), theme_cache.drop_on_item_color, rect_line_width);
						RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, Point2(r.position.x + r.size.x, r.position.y), r.position + r.size, theme_cache.drop_on_item_color, rect_line_width);
						RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, r.position + r.size, Point2(r.position.x, r.position.y + r.size.y), theme_cache.drop_on_item_color, rect_line_width);
						RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, Point2(r.position.x, r.position.y + r.size.y), r.position, theme_cache.drop_on_item_color, rect_line_width);
					} else if (drop_mode_unchanged) {
						// Draw a relationship line to the child already in its anticipated location.
						TreeItem *target_parent = selected_item->get_parent();

						int selected_y = get_item_offset(selected_item) - _get_title_button_height();
						int selected_h = compute_item_height(selected_item) + theme_cache.v_separation;

						Rect2i selected_cell_rect = Rect2i(Point2i(col0_ofs, selected_y) - theme_cache.offset + draw_ofs, Size2i(col0_item_width, selected_h));
						Rect2 selected_r = convert_rtl_rect(selected_cell_rect);

						int selected_item_depth = 0;
						for (TreeItem *iter = selected_item->get_parent(); iter; iter = iter->get_parent()) {
							if (iter == root && hide_root) {
								break;
							}
							selected_item_depth += 1;
						}
						int selected_item_pos_x = theme_cache.item_margin * selected_item_depth;

						float parent_x = selected_r.position.x;
						if (target_parent) {
							float parent_pos_x = selected_item_pos_x - theme_cache.item_margin;
							parent_x = parent_pos_x + ((target_parent->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin - theme_cache.arrow->get_width() * 0.5);
							parent_x = parent_x - theme_cache.offset.x + draw_ofs.x;
						}

						int selected_root_ofs = selected_item_pos_x + ((selected_item->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin - (selected_item->get_visible_child_count() > 0 ? theme_cache.arrow->get_width() : 0));
						selected_root_ofs = MIN(selected_root_ofs, get_column_width(0) + draw_ofs.x);
						float line_end_x = selected_root_ofs - theme_cache.offset.x + draw_ofs.x;

						float horizontal_y = selected_y - theme_cache.offset.y + draw_ofs.y + selected_h * 0.5;
						// Horizontal line.
						RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, Point2(parent_x - line_join_nudge, horizontal_y + line_pixel_shift), Point2(line_end_x, horizontal_y + line_pixel_shift), theme_cache.drop_position_color, line_width);

						float vertical_offset = 0;
						TreeItem *walk = selected_item->get_prev_visible(false);
						while (walk && walk != target_parent) {
							vertical_offset += compute_item_height(walk) + theme_cache.v_separation;
							walk = walk->get_prev_visible(false);
						}

						// Vertical line.
						if (walk == target_parent) {
							RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, Point2(parent_x + line_pixel_shift, selected_r.position.y - vertical_offset), Point2(parent_x + line_pixel_shift, horizontal_y), theme_cache.drop_position_color, line_width);
						}
					} else {
						TreeItem *target_parent = drop_mode_over->get_parent();

						// Calculate the x position to align with relationship lines.
						float parent_x = r.position.x;
						if (target_parent) {
							float parent_pos_x = item_pos.x - theme_cache.item_margin;
							parent_x = parent_pos_x + ((target_parent->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin - theme_cache.arrow->get_width() * 0.5);
							parent_x = parent_x - theme_cache.offset.x + draw_ofs.x;
						}

						// Calculate total height of all visible descendants.
						int descendants_height = 0;
						if (!drop_mode_over->is_collapsed()) {
							// Count depth of drop_mode_over once.
							int base_depth = 0;
							for (TreeItem *iter = drop_mode_over->get_parent(); iter; iter = iter->get_parent()) {
								base_depth++;
							}

							TreeItem *next = drop_mode_over->get_next_visible(true);
							while (next) {
								// Count depth of candidate.
								int next_depth = 0;
								for (TreeItem *iter = next->get_parent(); iter; iter = iter->get_parent()) {
									next_depth++;
								}
								if (next_depth <= base_depth) {
									break; // No longer a descendant.
								}
								descendants_height += compute_item_height(next) + theme_cache.v_separation;
								next = next->get_next_visible(true);
							}
						}

						// Total height includes item height for drop below section.
						int total_height = (drop_mode_section == 1) ? r.size.y + descendants_height : 0;

						// Calculate total width across all columns.
						float total_columns_width = 0;
						for (int i = 0; i < columns.size(); i++) {
							total_columns_width += get_column_width(i);
						}
						float line_end_x = total_columns_width - theme_cache.offset.x + draw_ofs.x;

						if (drop_mode_section == 0 || drop_mode_section == 2) {
							// Drop on item as last child (section 0) or as first child (section 2).
							Ref<Texture2D> arrow = theme_cache.arrow;
							Size2 arrow_full_size = arrow->get_size();

							float item_line_x = item_pos.x + ((drop_mode_over->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin - arrow_full_size.width * 0.5);
							item_line_x = item_line_x - theme_cache.offset.x + draw_ofs.x;

							// Section 0 with visible children: use descendants_height to insert as last child.
							// Section 2: child_height stays 0 to insert as first child.
							float child_height = (drop_mode_section == 0 && drop_mode_over->first_child && !drop_mode_over->is_collapsed()) ? descendants_height : 0;

							float horizontal_y = r.position.y + r.size.y + child_height;

							// Horizontal line.
							RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, Point2(item_line_x - line_join_nudge, horizontal_y + line_pixel_shift), Point2(line_end_x, horizontal_y + line_pixel_shift), theme_cache.drop_position_color, line_width);

							// Vertical line to parent or stub.
							if (drop_mode_section == 0) {
								Point2 apos = Point2(item_line_x - arrow_full_size.width * 0.5, r.position.y + (r.size.y - arrow_full_size.height) / 2);

								// Only draw the dropdown arrow if the item doesn't already have children and the folding arrow isn't hidden entirely.
								if (!drop_mode_over->first_child && !hide_folding) {
									Size2 arrow_draw_size = arrow_full_size;
									int out_width = (apos.x + arrow_full_size.width) - (get_column_width(0) - theme_cache.offset.x + draw_ofs.x);
									if (out_width > 0) {
										arrow_draw_size.width -= out_width;
									}

									if (arrow_draw_size.width > 0) {
										Point2 final_apos = convert_rtl_position(apos, arrow_draw_size.width);
										Point2 src_pos = Point2();
										if (cache.rtl) {
											src_pos = Point2(arrow_full_size.width - arrow_draw_size.width, 0);
										}
										Rect2 arrow_rect = Rect2(final_apos, arrow_draw_size);
										Rect2 arrow_src_rect = Rect2(src_pos, arrow_draw_size);
										arrow->draw_rect_region(drop_indicator_ci, arrow_rect, arrow_src_rect);
									}
								}

								if (drop_mode_over->first_child && !drop_mode_over->is_collapsed()) {
									// Draw line down to end of visible expanded children.
									RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, Point2(item_line_x + line_pixel_shift, r.position.y + r.size.y), Point2(item_line_x + line_pixel_shift, horizontal_y), theme_cache.drop_position_color, line_width);
								} else {
									// Collapsed children or no children, draw stub.
									RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, Point2(item_line_x + line_pixel_shift, horizontal_y - stub_height), Point2(item_line_x + line_pixel_shift, horizontal_y), theme_cache.drop_position_color, line_width);
								}
							} else if (drop_mode_section == 2) {
								// Draw stub.
								RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, Point2(item_line_x + line_pixel_shift, horizontal_y - stub_height), Point2(item_line_x + line_pixel_shift, horizontal_y), theme_cache.drop_position_color, line_width);
							}
						} else if (target_parent) {
							// Drop above (section -1) or below (section 1) as sibling.
							float horizontal_y = r.position.y + total_height;

							// Horizontal line.
							RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, Point2(parent_x - line_join_nudge, horizontal_y + line_pixel_shift), Point2(line_end_x, horizontal_y + line_pixel_shift), theme_cache.drop_position_color, line_width);

							// Calculate vertical line length to parent.
							float vertical_offset = 0;
							TreeItem *walk = drop_mode_over->get_prev_visible(false);
							while (walk && walk != target_parent) {
								vertical_offset += compute_item_height(walk) + theme_cache.v_separation;
								walk = walk->get_prev_visible(false);
							}

							// Vertical line or stub.
							float line_height = (drop_mode_section == 1) ? vertical_offset + total_height : vertical_offset;

							if (walk == target_parent && line_height > 0) {
								// Draw from parent's bottom edge to horizontal line.
								RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, Point2(parent_x + line_pixel_shift, r.position.y - vertical_offset), Point2(parent_x + line_pixel_shift, horizontal_y), theme_cache.drop_position_color, line_width);
							} else {
								// Only draw stub if not at root level.
								bool is_depth_zero = !target_parent || (target_parent == root && hide_root);
								if (!is_depth_zero) {
									RenderingSystem::get_singleton()->canvas_item_add_line(drop_indicator_ci, Point2(parent_x + line_pixel_shift, horizontal_y - stub_height), Point2(parent_x + line_pixel_shift, horizontal_y), theme_cache.drop_position_color, line_width);
								}
							}
						}
					}
				}
			}

			if (show_column_titles) {
				// Title buttons.
				int ofs2 = theme_cache.panel_style->get_margin(SIDE_LEFT);
				for (int i = 0; i < columns.size(); i++) {
					Ref<StyleBox> sb = (cache.click_type == Cache::CLICK_TITLE && cache.click_index == i) ? theme_cache.title_button_pressed : ((cache.hover_header_row && cache.hover_header_column == i) ? theme_cache.title_button_hover : theme_cache.title_button);
					Rect2 tbrect = Rect2(ofs2 - theme_cache.offset.x, bg->get_margin(SIDE_TOP), get_column_width(i), tbh);
					if (cache.rtl) {
						tbrect.position.x = get_size().width - tbrect.size.x - tbrect.position.x;
					}
					sb->draw(header_ci, tbrect);
					ofs2 += tbrect.size.width;
					// Text.
					int clip_w = tbrect.size.width - sb->get_minimum_size().width;
					columns.write[i].text_buf->set_width(clip_w);
					columns.write[i].cached_minimum_width_dirty = true;

					Vector2 text_pos = Point2i(tbrect.position.x, tbrect.position.y + (tbrect.size.height - columns[i].text_buf->get_size().y) / 2);
					switch (columns[i].title_alignment) {
						case HorizontalAlignment::HORIZONTAL_ALIGNMENT_LEFT: {
							text_pos.x += cache.rtl ? tbrect.size.width - (sb->get_offset().x + columns[i].text_buf->get_size().x) : sb->get_offset().x;
							break;
						}

						case HorizontalAlignment::HORIZONTAL_ALIGNMENT_RIGHT: {
							text_pos.x += cache.rtl ? sb->get_offset().x : tbrect.size.width - (sb->get_offset().x + columns[i].text_buf->get_size().x);
							break;
						}

						default: {
							text_pos.x += (tbrect.size.width - columns[i].text_buf->get_size().x) / 2;
							break;
						}
					}

					if (theme_cache.font_outline_size > 0 && theme_cache.font_outline_color.a > 0) {
						columns[i].text_buf->draw_outline(header_ci, text_pos, theme_cache.font_outline_size, theme_cache.font_outline_color);
					}
					columns[i].text_buf->draw(header_ci, text_pos, theme_cache.title_button_color);
				}
			}

			sticky_stack_end = 0;
			sticky_list.clear();
			if (root && !drop_mode_flags) {
				Vector2 stick_ofs;
				Vector2 last_ofs = stick_ofs;
				real_t height_limit = get_size().y * .4; // Prevent sticky items from ever exceeding 40% of the space

				// Filter sticky candidates and cache their sticky positions
				for (int i = sticky_candidates.size() - 1; i >= 0; i--) {
					TreeItem *item = sticky_candidates[i];
					bool past_top = item->cached_start - theme_cache.offset.y < stick_ofs.y;
					bool stickable = !item->collapsed && item->get_child_count() > 0;
					bool hidden_root = hide_root && item == root;
					if (past_top && stickable && !hidden_root) {
						if (item->cached_total_end - theme_cache.offset.y > stick_ofs.y) {
							last_ofs = stick_ofs;
							stick_ofs.y = MIN(stick_ofs.y, item->cached_total_end - theme_cache.offset.y - item->cached_label_height);
							item->sticky_offset = stick_ofs;
							sticky_list.push_back(item);
							stick_ofs.x += theme_cache.item_margin;
							stick_ofs.y += item->cached_label_height;
						}
					}
					if ((int)sticky_list.size() >= theme_cache.scroll_max_sticky_items || stick_ofs.y >= height_limit) {
						break;
					}
				}

				sticky_stack_end = stick_ofs.y;
				for (int i = sticky_list.size() - 1; i >= 0; i--) {
					bool is_last = i == (int)sticky_list.size() - 1;
					TreeItem *item = sticky_list[i];

					// Draw sticky items without a scroll offset temporarily
					Point2 old_offset = theme_cache.offset;
					theme_cache.offset.y = 0;
					int self_height = 0;
					draw_item(item->sticky_offset, draw_ofs, draw_size, item, self_height, is_last ? last_sticky_ci : header_ci);
					theme_cache.offset = old_offset;
				}

				if (!sticky_list.is_empty()) {
					rendering_system->canvas_item_set_custom_rect(last_sticky_ci, !is_visibility_clip_disabled(), Rect2(0, last_ofs.y + draw_ofs.y, get_size().x, sticky_stack_end - last_ofs.y));
					int grow_top = -sticky_stack_end;
					if (!show_column_titles) {
						grow_top -= content_rect.position.y;
					}
					rendering_system->canvas_item_set_custom_rect(content_ci, !is_visibility_clip_disabled(), main_clip_rect.grow_side(SIDE_TOP, grow_top));
					rendering_system->canvas_item_set_custom_rect(stylebox_ci, !is_visibility_clip_disabled(), main_clip_rect.grow_side(SIDE_TOP, grow_top));
					rendering_system->canvas_item_set_custom_rect(custom_ci, !is_visibility_clip_disabled(), main_clip_rect.grow_side(SIDE_TOP, grow_top));
					rendering_system->canvas_item_set_custom_rect(header_ci, !is_visibility_clip_disabled(), header_clip_rect.grow_side(SIDE_BOTTOM, last_ofs.y + content_rect.position.y));
				}
			}

			if (scroll_hint_mode != SCROLL_HINT_MODE_DISABLED) {
				Size2 size = get_size();
				float v_scroll_value = v_scroll->get_value();
				bool v_scroll_below_max = v_scroll_value < (get_internal_min_size().height - (content_rect.get_size().height - _get_title_button_height()) - 1);
				if (v_scroll_value > 1 || v_scroll_below_max) {
					int hint_height = theme_cache.scroll_hint->get_height();
					if ((scroll_hint_mode == SCROLL_HINT_MODE_BOTH || scroll_hint_mode == SCROLL_HINT_MODE_TOP) && v_scroll_value > 1) {
						draw_texture_rect(theme_cache.scroll_hint, Rect2(0, sticky_stack_end > 0 ? sticky_stack_end + draw_ofs.y : 0, size.width, hint_height), tile_scroll_hint, theme_cache.scroll_hint_color);
					}
					if ((scroll_hint_mode == SCROLL_HINT_MODE_BOTH || scroll_hint_mode == SCROLL_HINT_MODE_BOTTOM) && v_scroll_below_max) {
						draw_texture_rect(theme_cache.scroll_hint, Rect2(Point2(0, size.height - hint_height), Size2(size.width, -hint_height)), tile_scroll_hint, theme_cache.scroll_hint_color);
					}
				}
			}

			// Draw the focus outline last, so that it is drawn in front of the section headings.
			// Otherwise, section heading backgrounds can appear to be in front of the focus outline when scrolling.
			if (has_focus(true)) {
				RenderingSystem::get_singleton()->canvas_item_add_clip_ignore(ci, true);
				theme_cache.focus_style->draw(ci, Rect2(Point2(), get_size()));
				RenderingSystem::get_singleton()->canvas_item_add_clip_ignore(ci, false);
			}
		} break;

		case NOTIFICATION_THEME_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED: {
			_update_all();
		} break;

		case NOTIFICATION_RESIZED:
		case NOTIFICATION_TRANSFORM_CHANGED: {
			if (popup_edited_item != nullptr && popup_editor->is_visible()) {
				Rect2 rect = _get_item_focus_rect(popup_edited_item);

				popup_editor->set_position(get_screen_position() + rect.position);
				popup_editor->set_size(rect.size);
				popup_editor->child_controls_changed();
			}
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
	Vector2 min_size = Vector2(0, _get_title_button_height());

	if (theme_cache.panel_style.is_valid()) {
		min_size += theme_cache.panel_style->get_minimum_size();
	}

	Vector2 content_min_size = get_internal_min_size();
	if (h_scroll_enabled) {
		content_min_size.x = 0;
		min_size.y += h_scroll->get_bound_minimum_size().height;
	}
	if (v_scroll_enabled) {
		min_size.x += v_scroll->get_bound_minimum_size().width;
		content_min_size.y = 0;
	}

	return min_size + content_min_size;
}

TreeItem *Tree::create_item(TreeItem *in_parent, int in_index) {
	RETURN_VALUE_IF_MSG(blocked > 0, nullptr, "The tree cannot create items during mouse selection events.");

	TreeItem *ti = nullptr;

	if (in_parent) {
		RETURN_VALUE_IF_MSG(in_parent->tree != this, nullptr, "A different tree owns the given parent");
		ti = in_parent->create_child(in_index);
	} else {
		if (!root) {
			// No root exists, make the given item the new root.
			ti = heap_new(TreeItem(this));
			RETURN_VALUE_IF_NULL(ti, nullptr);
			ti->cells.resize(columns.size());
			ti->is_root = true;
			root = ti;
		} else {
			// Root exists, append or insert to root.
			ti = create_item(root, in_index);
		}
	}
	_queue_update_hovered_item();
	queue_accessibility_update();
	return ti;
}

TreeItem *Tree::get_root() const {
	return root;
}

TreeItem *Tree::get_last_item() const {
	TreeItem *last = root;
	while (last && last->last_child && !last->collapsed) {
		last = last->last_child;
	}

	return last;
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

void Tree::item_selected(int in_column, TreeItem *in_item, bool in_set_as_cursor) {
	if (select_mode == SELECT_MULTI) {
		if (!in_item->cells[in_column].selectable) {
			return;
		}

		in_item->cells.write[in_column].selected = true;
		//emit_signal(CACHED_NAME("multi_selected"),in_item,in_column,true); - NO this is for `TreeItem::select`

		if (in_set_as_cursor) {
			selected_col = in_column;
			selected_item = in_item;
			selected_button = -1;
		}
	} else {
		select_single_item(in_item, root, in_column);
	}
	in_item->accessibility_row_dirty = true;
	queue_accessibility_update();
	queue_redraw();
}

void Tree::item_deselected(int in_column, TreeItem *in_item) {
	if (select_mode == SELECT_SINGLE && selected_item == in_item && selected_col == in_column) {
		selected_item = nullptr;
		selected_col = -1;
	} else {
		if (select_mode == SELECT_ROW && selected_item == in_item) {
			selected_item = nullptr;
			selected_col = -1;
		} else {
			if (select_mode == SELECT_MULTI) {
				selected_item = in_item;
				selected_col = in_column;
			}
		}
	}
	selected_button = -1;

	if (select_mode == SELECT_MULTI || select_mode == SELECT_SINGLE) {
		in_item->cells.write[in_column].selected = false;
	} else if (select_mode == SELECT_ROW) {
		for (int i = 0; i < in_item->cells.size(); i++) {
			in_item->cells.write[i].selected = false;
		}
	}
	in_item->accessibility_row_dirty = true;
	queue_accessibility_update();
	queue_redraw();
}

void Tree::update_min_size_for_item_change() {
	// Only need to update when any scroll bar is disabled because that's the only time item size
	// affects tree size.
	if (!h_scroll_enabled || !v_scroll_enabled) {
		update_minimum_size();
	}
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
	if (root) {
		TreeItem *item = root;
		while (item) {
			if (select_mode == SELECT_ROW) {
				item->deselect(0);
			} else {
				for (int i = 0; i < columns.size(); i++) {
					item->deselect(i);
				}
			}
			TreeItem *prev_item = item;
			item = get_next_selected(root);
			RETURN_IF(item == prev_item);
		}
	}

	selected_item = nullptr;
	selected_col = -1;
	selected_button = -1;
	queue_accessibility_update();
	queue_redraw();
}

bool Tree::is_anything_selected() {
	return (selected_item != nullptr);
}

void Tree::clear() {
	RETURN_IF_MSG(blocked > 0, "The tree cannot be cleared during mouse selection events.");

	if (pressing_for_editor) {
		if (range_drag_enabled) {
			range_drag_enabled = false;
			Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);
			warp_mouse(range_drag_capture_pos);
		}
		pressing_for_editor = false;
	}

	if (root) {
		heap_delete(root);
		root = nullptr;
	};

	selected_item = nullptr;
	edited_item = nullptr;
	popup_edited_item = nullptr;
	popup_pressing_edited_item = nullptr;

	_determine_hovered_item();

	queue_accessibility_update();
	queue_redraw();
}

void Tree::set_hide_root(bool in_enabled) {
	if (hide_root == in_enabled) {
		return;
	}

	hide_root = in_enabled;
	queue_accessibility_update();
	queue_redraw();
	update_minimum_size();
}

bool Tree::is_root_hidden() const {
	return hide_root;
}

void Tree::set_column_custom_minimum_width(int in_column, int in_min_width) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());

	if (columns[in_column].custom_min_width == in_min_width) {
		return;
	}

	if (in_min_width < 0) {
		return;
	}
	columns.write[in_column].custom_min_width = in_min_width;
	columns.write[in_column].cached_minimum_width_dirty = true;
	queue_accessibility_update();
	queue_redraw();
}

void Tree::set_column_expand(int in_column, bool in_expand) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());

	if (columns[in_column].expand == in_expand) {
		return;
	}

	columns.write[in_column].expand = in_expand;
	columns.write[in_column].cached_minimum_width_dirty = true;
	queue_accessibility_update();
	queue_redraw();
}

void Tree::set_column_expand_ratio(int in_column, int in_ratio) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());

	if (columns[in_column].expand_ratio == in_ratio) {
		return;
	}

	columns.write[in_column].expand_ratio = in_ratio;
	columns.write[in_column].cached_minimum_width_dirty = true;
	queue_accessibility_update();
	queue_redraw();
}

void Tree::set_column_clip_content(int in_column, bool in_fit) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());

	if (columns[in_column].clip_content == in_fit) {
		return;
	}

	columns.write[in_column].clip_content = in_fit;
	columns.write[in_column].cached_minimum_width_dirty = true;
	queue_accessibility_update();
	queue_redraw();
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

TreeItem *Tree::get_selected() const {
	return selected_item;
}

void Tree::set_selected(TreeItem *in_item, int in_column) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());
	RETURN_IF_NULL(in_item);
	RETURN_IF_MSG(in_item->get_tree() != this, "The provided TreeItem does not belong to this Tree. Ensure that the TreeItem is a part of the Tree before setting it as selected.");

	select_single_item(in_item, get_root(), in_column);
}

int Tree::get_selected_column() const {
	return selected_col;
}

TreeItem *Tree::get_edited() const {
	return edited_item;
}

int Tree::get_edited_column() const {
	return edited_col;
}

TreeItem *Tree::get_next_selected(TreeItem *in_item) {
	if (!root) {
		return nullptr;
	}

	while (true) {
		if (!in_item) {
			in_item = root;
		} else {
			if (in_item->first_child) {
				in_item = in_item->first_child;

			} else if (in_item->next) {
				in_item = in_item->next;
			} else {
				while (!in_item->next) {
					in_item = in_item->parent;
					if (in_item == nullptr) {
						return nullptr;
					}
				}

				in_item = in_item->next;
			}
		}

		for (int i = 0; i < columns.size(); i++) {
			if (in_item->cells[i].selected) {
				return in_item;
			}
		}
	}

	return nullptr;
}

int Tree::get_column_minimum_width(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), -1);

	if (columns[in_column].cached_minimum_width_dirty) {
		// Use the custom minimum width.
		int min_width = columns[in_column].custom_min_width;

		// Check if the visible title of the column is wider.
		if (show_column_titles) {
			const float padding = theme_cache.title_button->get_margin(SIDE_LEFT) + theme_cache.title_button->get_margin(SIDE_RIGHT);
			min_width = MAX(theme_cache.font->get_string_size(columns[in_column].xl_title, HORIZONTAL_ALIGNMENT_LEFT, -1, theme_cache.font_size).width + padding, min_width);
		}

		if (root && !columns[in_column].clip_content) {
			int depth = 1;

			TreeItem *last = nullptr;
			TreeItem *first = hide_root ? root->get_next_visible() : root;
			for (TreeItem *item = first; item; last = item, item = item->get_next_visible()) {
				// Get column indentation.
				int indent;
				if (in_column == 0) {
					if (last) {
						if (item->parent == last) {
							depth += 1;
						} else if (item->parent != last->parent) {
							depth = hide_root ? 0 : 1;
							for (TreeItem *iter = item->parent; iter; iter = iter->parent) {
								depth += 1;
							}
						}
					}
					indent = theme_cache.item_margin * depth;
				} else {
					indent = theme_cache.h_separation;
				}

				// Get the item minimum size.
				Size2 item_size = item->get_minimum_size(in_column);
				item_size.width += indent;

				// Check if the item is wider.
				min_width = MAX(min_width, item_size.width);
			}
		}

		columns.get(in_column).cached_minimum_width = min_width;
		columns.get(in_column).cached_minimum_width_dirty = false;
	}

	return columns[in_column].cached_minimum_width;
}

int Tree::get_column_width(int in_column) const {
	RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), -1);

	int column_width = get_column_minimum_width(in_column);

	if (columns[in_column].expand) {
		int expand_area = _get_content_rect().size.width;
		int expanding_total = 0;

		for (int i = 0; i < columns.size(); i++) {
			expand_area -= get_column_minimum_width(i);
			if (columns[i].expand) {
				expanding_total += columns[i].expand_ratio;
			}
		}

		if (expand_area >= expanding_total && expanding_total > 0) {
			column_width += expand_area * columns[in_column].expand_ratio / expanding_total;
		}
	}

	return column_width;
}

void Tree::propagate_set_columns(TreeItem *in_item) {
	in_item->cells.resize(columns.size());
	in_item->accessibility_row_dirty = true;
	for (TreeItem::Cell &cell : in_item->cells) {
		if (cell.accessibility_cell_element.is_valid()) {
			AccessibilitySystem::get_singleton()->free_element(cell.accessibility_cell_element);
			cell.accessibility_cell_element = RID();
		}
		for (TreeItem::Cell::Button &btn : cell.buttons) {
			if (btn.accessibility_button_element.is_valid()) {
				AccessibilitySystem::get_singleton()->free_element(btn.accessibility_button_element);
				btn.accessibility_button_element = RID();
			}
		}
	}

	TreeItem *c = in_item->get_first_child();
	while (c) {
		propagate_set_columns(c);
		c = c->next;
	}
}

void Tree::set_columns(int in_columns) {
	RETURN_IF(in_columns < 1);
	RETURN_IF_MSG(blocked > 0, "The number of columns cannot be changed during mouse selection events.");

	if (columns.size() > in_columns) {
		for (int i = in_columns; i < columns.size(); i++) {
			if (columns[i].accessibility_col_element.is_valid()) {
				AccessibilitySystem::get_singleton()->free_element(columns[i].accessibility_col_element);
				columns.write[i].accessibility_col_element = RID();
			}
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
	queue_accessibility_update();
	queue_redraw();
}

int Tree::get_columns() const {
	return columns.size();
}

void Tree::_scroll_moved(float) {
	_determine_hovered_item();
	queue_redraw();

	if (scroll_pending > 0) {
		// If both vertical and horizontal scroll happen in the same frame,
		// this condition needs to cancel 2 movements, hence the counter.
		scroll_pending--;
	} else {
		popup_editor->hide();
	}
}

Rect2 Tree::get_custom_popup_rect() const {
	return custom_popup_rect;
}

int Tree::get_item_offset(TreeItem *in_item) const {
	TreeItem *it = root;
	int ofs = _get_title_button_height();
	if (!it) {
		return 0;
	}

	while (true) {
		if (it == in_item) {
			return ofs;
		}

		if ((it != root || !hide_root) && it->is_visible_in_tree()) {
			ofs += compute_item_height(it);
			ofs += theme_cache.v_separation;
		}

		if (it->first_child && !it->collapsed) {
			it = it->first_child;

		} else if (it->next) {
			it = it->next;
		} else {
			while (!it->next) {
				it = it->parent;
				if (it == nullptr) {
					return 0;
				}
			}

			it = it->next;
		}
	}

	return -1; // Not found.
}

void Tree::ensure_cursor_is_visible() {
	if (!is_inside_stage()) {
		return;
	}
	if (!selected_item || (selected_col == -1)) {
		return; // Nothing under cursor.
	}

	// Note: Code below similar to `Tree::scroll_to_item()`, in case of bug fix both.
	const Size2 area_size = _get_content_rect().size;

	double delta_v = 0;
	int y_offset = get_item_offset(selected_item);
	if (y_offset != -1) {
		const int tbh = _get_title_button_height();
		y_offset -= tbh;

		y_offset = _get_offset_below_sticky(selected_item, y_offset);

		const int cell_h = compute_item_height(selected_item) + theme_cache.v_separation;
		int screen_h = area_size.height - tbh - sticky_stack_end;

		if (cell_h > screen_h) { // Screen size is too small, maybe it was not resized yet.
			delta_v = y_offset - v_scroll->get_value();
			v_scroll->set_value(y_offset);
		} else if (y_offset + cell_h > v_scroll->get_value() + screen_h) {
			delta_v = y_offset - screen_h + cell_h - v_scroll->get_value();
			scroll_pending++;
			member_callable((Range *)v_scroll, &Range::set_value).call_deferred(y_offset - screen_h + cell_h);
		} else if (y_offset < v_scroll->get_value()) {
			delta_v = y_offset - v_scroll->get_value();
			v_scroll->set_value(y_offset);
		}
	}

	double delta_h = 0;
	if (select_mode != SELECT_ROW) { // Cursor always at column 0 in this mode.
		int x_offset = 0;
		for (int i = 0; i < selected_col; i++) {
			x_offset += get_column_width(i);
		}

		const int cell_w = get_column_width(selected_col);
		const int screen_w = area_size.width;

		if (cell_w > screen_w) {
			delta_h = x_offset - h_scroll->get_value();
			scroll_pending++;
			h_scroll->set_value(x_offset);
		} else if (x_offset + cell_w > h_scroll->get_value() + screen_w) {
			delta_h = x_offset - screen_w + cell_w - h_scroll->get_value();
			scroll_pending++;
			member_callable((Range *)h_scroll, &Range::set_value).call_deferred(x_offset - screen_w + cell_w);
		} else if (x_offset < h_scroll->get_value()) {
			delta_h = x_offset - h_scroll->get_value();
			h_scroll->set_value(x_offset);
		}
	}

	// Move focus_rect.
	if (select_mode == SELECT_ROW) {
		Rect2 r = selected_item->cells[selected_col].focus_rect;
		r.position -= Vector2(delta_h, delta_v);
		selected_item->cells.write[selected_col].focus_rect = r;
	} else {
		Rect2 r = selected_item->focus_rect;
		r.position -= Vector2(delta_h, delta_v);
		selected_item->focus_rect = r;
	}

	queue_accessibility_update();
}

int Tree::get_pressed_button() const {
	return pressed_button;
}

Rect2 Tree::get_item_rect(TreeItem *in_item, int in_column, int in_button) const {
	RETURN_VALUE_IF_NULL(in_item, Rect2());
	RETURN_VALUE_IF(in_item->tree != this, Rect2());
	if (in_column != -1) {
		RETURN_VALUE_IF_BAD_INDEX(in_column, columns.size(), Rect2());
	}
	if (in_button != -1) {
		RETURN_VALUE_IF(in_column == -1, Rect2()); // Pass a column if you want to pass a button.
		RETURN_VALUE_IF_BAD_INDEX(in_button, in_item->cells[in_column].buttons.size(), Rect2());
	}

	int ofs = get_item_offset(in_item);
	int height = compute_item_height(in_item) + theme_cache.v_separation;
	Rect2 r;
	r.position.y = ofs - theme_cache.offset.y + theme_cache.panel_style->get_offset().y;
	r.size.height = height;
	bool rtl = is_layout_rtl();
	const Rect2 content_rect = _get_content_rect();

	if (in_column == -1) {
		r.position.x = 0;
		r.size.x = get_size().width;
	} else {
		int accum = 0;
		for (int i = 0; i < in_column; i++) {
			accum += get_column_width(i);
		}
		r.position.x = (rtl) ? get_size().x - (accum - theme_cache.offset.x) - get_column_width(in_column) - theme_cache.panel_style->get_margin(SIDE_LEFT) : accum - theme_cache.offset.x + theme_cache.panel_style->get_margin(SIDE_LEFT);
		r.size.x = get_column_width(in_column);
		if (in_button != -1) {
			// RTL direction support for button rect is different due to buttons not
			// having same behavior as they do in LTR when tree is scrolled.
			const TreeItem::Cell &c = in_item->cells[in_column];
			Vector2 ofst = Vector2(r.position.x + r.size.x + theme_cache.button_margin, r.position.y);

			// Compute total width of buttons block including spacings.
			int buttons_width = 0;
			for (int j = c.buttons.size() - 1; j >= 0; j--) {
				Ref<Texture2D> b = c.buttons[j].texture;
				Size2 size = b->get_size() + theme_cache.button_pressed->get_minimum_size();
				buttons_width += size.width + theme_cache.button_margin;
			}
			for (int j = c.buttons.size() - 1; j >= 0; j--) {
				Ref<Texture2D> b = c.buttons[j].texture;
				Size2 size = b->get_size() + theme_cache.button_pressed->get_minimum_size();
				ofst.x -= size.x + theme_cache.button_margin;

				if (rtl) {
					if (j == in_button) {
						return Rect2(r.position, Size2(size.x, r.size.y));
					}
					r.position.x += size.x + theme_cache.button_margin;
					continue;
				}

				if (j == in_button) {
					float content_rect_end_x = content_rect.position.x + content_rect.size.width;
					if (r.position.x + r.size.x < content_rect_end_x) {
						return Rect2(ofst, Size2(size.x, r.size.y));
					}
					// Button block can be outside of `content_rect`.
					if (content_rect_end_x - (r.position.x + theme_cache.h_separation) < buttons_width) {
						return Rect2(r.position + Point2(theme_cache.h_separation + (buttons_width - ((r.position.x + r.size.x) - ofst.x)), 0), Size2(size.x, r.size.y));
					}

					return Rect2(ofst - Vector2((r.position.x + r.size.x) - content_rect_end_x, 0), Size2(size.x, r.size.y));
				}
			}
		}
	}

	return r;
}

void Tree::set_column_titles_visible(bool in_show) {
	if (show_column_titles == in_show) {
		return;
	}

	show_column_titles = in_show;
	queue_accessibility_update();
	queue_redraw();
	update_minimum_size();
}

bool Tree::are_column_titles_visible() const {
	return show_column_titles;
}

void Tree::set_column_title(int in_column, const String &in_title) {
	RETURN_IF_BAD_INDEX(in_column, columns.size());

	if (columns[in_column].title == in_title) {
		return;
	}

	columns.write[in_column].title = in_title;
	columns.write[in_column].xl_title = atr(in_title);
	update_column(in_column);
	queue_accessibility_update();
	queue_redraw();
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

	if (columns[in_column].title_alignment == in_alignment) {
		return;
	}

	columns.write[in_column].title_alignment = in_alignment;
	update_column(in_column);
	queue_accessibility_update();
	queue_redraw();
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
		update_column(in_column);
		queue_accessibility_update();
		queue_redraw();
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
		update_column(in_column);
		queue_accessibility_update();
		queue_redraw();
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

int Tree::_get_offset_below_sticky(const TreeItem *in_item, int in_y_offset) const {
	// Sticky rows cover the top of the view, so a row must stop below them. A sticky row is drawn at its own offset.
	for (const TreeItem *item : sticky_list) {
		if (item == in_item) {
			return in_y_offset - item->sticky_offset.y;
		}
	}
	return in_y_offset - sticky_stack_end;
}

void Tree::scroll_to_item(TreeItem *in_item, bool in_center_on_item) {
	RETURN_IF_NULL(in_item);

	update_scrollbars();

	// Note: Code below similar to `Tree::ensure_cursor_is_visible()`, in case of bug fix both.
	const Size2 area_size = _get_content_rect().size;

	int y_offset = get_item_offset(in_item);
	if (y_offset != -1) {
		const int title_button_height = _get_title_button_height();
		y_offset = _get_offset_below_sticky(in_item, y_offset - title_button_height);

		const int cell_h = compute_item_height(in_item) + theme_cache.v_separation;
		int screen_h = area_size.height - title_button_height - sticky_stack_end;

		if (in_center_on_item) {
			// This makes sure that centering the offset doesn't overflow.
			const double v_scroll_value = y_offset - MAX((screen_h - cell_h) / 2.0, 0.0);
			v_scroll->set_value(v_scroll_value);
		} else {
			if (cell_h > screen_h) { // Screen size is too small, maybe it was not resized yet.
				v_scroll->set_value(y_offset);
			} else if (y_offset + cell_h > v_scroll->get_value() + screen_h) {
				v_scroll->set_value(y_offset - screen_h + cell_h);
			} else if (y_offset < v_scroll->get_value()) {
				v_scroll->set_value(y_offset);
			}
		}
	}
	queue_accessibility_update();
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
	if (in_column < 0) {
		for (TreeItem *current = root; current; current = current->get_next_in_tree()) {
			for (int i = 0; i < columns.size(); i++) {
				if (current->get_metadata(i) == in_find) {
					return current;
				}
			}
		}
		return nullptr;
	}

	for (TreeItem *current = root; current; current = current->get_next_in_tree()) {
		if (current->get_metadata(in_column) == in_find) {
			return current;
		}
	}
	return nullptr;
}

void Tree::_do_incr_search(const String &in_add) {
	uint64_t time = OS::get_singleton()->get_ticks_usec() / 1000; // Convert to msec.
	uint64_t diff = time - last_keypress;
	if (diff > uint64_t(GET_PROJECT_SETTING_CACHED(uint64_t, "gui/timers/incremental_search_max_interval_msec"))) {
		incr_search = in_add;
	} else if (incr_search != in_add) {
		incr_search += in_add;
	}

	last_keypress = time;
	int col;
	TreeItem *item = search_item_text(incr_search, &col, true);
	if (!item) {
		return;
	}

	if (select_mode == SELECT_MULTI) {
		item->set_as_cursor(col);
	} else {
		item->select(col);
	}
	ensure_cursor_is_visible();
}

TreeItem *Tree::_find_item_at_pos(TreeItem *in_item, const Point2 &in_pos_arg, int &out_column, int &out_height_arg, int &out_section, bool in_sticky_check) const {
	out_column = -1;
	out_height_arg = 0;
	out_section = COLUMN_NOT_FOUND;

	if (!root) {
		return nullptr;
	}

	if (in_sticky_check) {
		Point2 relative_pos = in_pos_arg - theme_cache.offset;
		for (TreeItem *item : sticky_list) {
			if (item && relative_pos.y >= item->sticky_offset.y && relative_pos.y < item->sticky_offset.y + item->cached_label_height) {
				item = _find_item_at_pos(item, relative_pos - Point2(0, item->cached_start), out_column, out_height_arg, out_section, false);
				return item;
			}
		}
	}

	Point2 pos = in_pos_arg;

	// Calculate target parent based on horizontal mouse position.
	int indent_width = theme_cache.item_margin;
	int target_depth = MAX(0, (in_pos_arg.x / indent_width) + 1); // +1 to overlap with relationship lines.
	int current_item_depth = 0;
	for (TreeItem *depth_parent = in_item->get_parent(); depth_parent; depth_parent = depth_parent->get_parent()) {
		if (depth_parent == root && hide_root) {
			break;
		}
		current_item_depth++;
	}

	if (drop_mode_flags && drop_mode_flags != DROP_MODE_ON_ITEM) {
		// Clamp maximum depth to current item's depth.
		target_depth = MIN(target_depth, current_item_depth);
	} else if (drop_mode_flags == DROP_MODE_ON_ITEM) {
		// Ignore indent space and always target items directly.
		target_depth = current_item_depth;
	}

	bool is_at_target_depth = (drop_mode_flags && current_item_depth == target_depth);

	if ((root != in_item || !hide_root) && in_item->is_visible_in_tree()) {
		out_height_arg = compute_item_height(in_item) + theme_cache.v_separation;

		bool within_vertical_bounds = (pos.y < out_height_arg);

		if (within_vertical_bounds) {
			bool skip_item = false;
			if (drop_mode_flags && current_item_depth != target_depth) {
				// Skip items not at target depth.
				skip_item = true;
			}

			if (!skip_item) {
				int item_content_start_x = current_item_depth * theme_cache.item_margin;
				if (!in_item->first_child) {
					item_content_start_x += ((in_item->disable_folding || hide_folding) ? theme_cache.h_separation : theme_cache.item_margin);
				}
				bool over_content_area = (in_pos_arg.x >= item_content_start_x);

				bool item_allows_drop = in_item->is_accepting_children();
				bool parent_allows_drop = in_item->get_parent() && in_item->get_parent()->is_accepting_children();
				// A hidden root has no row, so its children can take a sibling above.
				bool item_can_have_siblings = (in_item != root) && (current_item_depth > 0 || hide_root);

				if (drop_mode_flags == DROP_MODE_ON_ITEM) {
					// When only on item drops are allowed.
					out_section = item_allows_drop ? 0 : COLUMN_NOT_FOUND;
				} else if (drop_mode_flags == DROP_MODE_INBETWEEN) {
					// When only sibling drops are allowed.
					if (parent_allows_drop) { // Parent must accept children.
						out_section = pos.y < out_height_arg / 2 ? -1 : 1; // Above or below.
					} else {
						out_section = COLUMN_NOT_FOUND;
					}
				} else if (drop_mode_flags) {
					// When either are allowed, section is determined by cursor position.
					if (!over_content_area) {
						// In indent space.
						if (pos.y < out_height_arg / 2 && item_can_have_siblings) {
							out_section = parent_allows_drop ? -1 : COLUMN_NOT_FOUND; // Sibling above.
						} else {
							out_section = parent_allows_drop ? 1 : COLUMN_NOT_FOUND; // Sibling below.
						}
					} else if (pos.y < out_height_arg / 4) {
						// Near top edge.
						if (item_can_have_siblings) {
							out_section = parent_allows_drop ? -1 : COLUMN_NOT_FOUND; // Sibling above.
						} else {
							out_section = item_allows_drop ? 0 : COLUMN_NOT_FOUND; // On root, or as last child of root.
						}
					} else if (pos.y >= out_height_arg * 3 / 4) {
						// Near bottom edge.
						if (in_item->first_child && item_allows_drop) {
							out_section = 2; // As first child.
						} else {
							out_section = parent_allows_drop ? 1 : COLUMN_NOT_FOUND; // Sibling below.
						}
					} else {
						// Middle zone.
						if (item_allows_drop) {
							out_section = 0; // On item, or as last child.
						} else if (parent_allows_drop) {
							out_section = pos.y < out_height_arg / 2 ? -1 : 1; // Above or below as sibling.
						} else {
							out_section = COLUMN_NOT_FOUND;
						}
					}
				} else {
					out_section = 0;
				}

				for (int i = 0; i < columns.size(); i++) {
					int col_width = get_column_width(i);

					if (in_item->cells[i].expand_right) {
						int plus = 1;
						while (i + plus < columns.size() && !in_item->cells[i + plus].editable && in_item->cells[i + plus].mode == TreeItem::CELL_MODE_STRING && in_item->cells[i + plus].text.is_empty() && in_item->cells[i + plus].icon.is_null() && in_item->cells[i + plus].buttons.is_empty()) {
							col_width += theme_cache.h_separation;
							col_width += get_column_width(i + plus);
							plus++;
						}
					}

					if (pos.x < col_width) {
						out_column = i;
						return in_item;
					}
					pos.x -= col_width;
				}
				return nullptr;
			}
		} else {
			pos.y -= out_height_arg;
		}
	} else {
		out_height_arg = 0;
	}

	if (in_item->is_collapsed() || !in_item->is_visible_in_tree()) {
		return nullptr; // Do not try children, it's collapsed.
	}

	TreeItem *n = in_item->get_first_child();
	while (n) {
		int ch;
		TreeItem *r = _find_item_at_pos(n, pos, out_column, ch, out_section, false);
		pos.y -= ch;
		out_height_arg += ch;
		if (r) {
			return r;
		}
		n = n->get_next();
	}

	// Fallback: if in drop mode, at target depth, and mouse is below all nodes (pos.y is now negative after subtracting all children).
	if (drop_mode_flags && is_at_target_depth && (root != in_item || !hide_root) && in_item->is_visible_in_tree() && pos.y < 0) {
		// Dropping below the last item at specified depth level.
		if (!in_item->get_parent() || !in_item->get_parent()->is_accepting_children()) {
			return nullptr;
		}
		out_section = 1;

		Point2 col_pos = in_pos_arg;
		for (int i = 0; i < columns.size(); i++) {
			int col_width = get_column_width(i);

			if (in_item->cells[i].expand_right) {
				int plus = 1;
				while (i + plus < columns.size() && !in_item->cells[i + plus].editable && in_item->cells[i + plus].mode == TreeItem::CELL_MODE_STRING && in_item->cells[i + plus].text.is_empty() && in_item->cells[i + plus].icon.is_null() && in_item->cells[i + plus].buttons.is_empty()) {
					col_width += theme_cache.h_separation;
					col_width += get_column_width(i + plus);
					plus++;
				}
			}

			if (col_pos.x < col_width) {
				out_column = i;
				return in_item;
			}
			col_pos.x -= col_width;
		}
	}

	return nullptr;
}

void Tree::_find_button_at_pos(const Point2 &in_pos_arg, TreeItem *&out_item, int &out_column, int &out_index_arg, int &out_section) const {
	// When on a button, `out_index_arg` is valid.
	// When on an item, both `out_item` and `out_column` are valid.
	// Otherwise, all output arguments are invalid.
	out_item = nullptr;
	out_column = -1;
	out_index_arg = -1;
	out_section = -1;

	if (!root) {
		return;
	}

	Point2 pos = in_pos_arg;
	if (cache.rtl) {
		pos.x = get_size().width - pos.x - 1;
	}
	Point2 margin_offset = theme_cache.panel_style->get_offset();
	pos -= margin_offset;
	pos.y -= _get_title_button_height();
	if (pos.y + margin_offset.y < 0) {
		return;
	}
	pos += theme_cache.offset; // Scrolling.

	if (pos.y < 0) {
		return; // Above all items.
	}

	Size2 limit = _get_content_rect().size;
	limit.width += theme_cache.offset.width;

	float limit_height = limit.height;
	if (v_scroll->is_visible()) {
		limit_height += v_scroll->get_value();
	}
	if (pos.x > limit.width || pos.y > limit_height) {
		return; // Inside the scroll area.
	}

	int col, h, section;
	TreeItem *it = _find_item_at_pos(root, pos, col, h, section);
	if (!it) {
		return;
	}

	out_item = it;
	out_column = col;
	out_section = section;

	const TreeItem::Cell &c = it->cells[col];
	if (c.buttons.is_empty()) {
		return;
	}

	// Search the button index.
	FindColumnButtonResult result = _find_column_and_button_at_pos(pos.x, it, 0, limit.width);
	out_index_arg = result.button_index;
}

Tree::FindColumnButtonResult Tree::_find_column_and_button_at_pos(int in_x_arg, const TreeItem *in_item, int in_x_ofs, int in_x_limit) const {
	int x = in_x_arg;

	int col = -1;
	int col_ofs = 0;
	int col_width = 0;

	int limit_w = in_x_limit;

	FindColumnButtonResult result;

	for (int i = 0; i < columns.size(); i++) {
		col_width = get_column_width(i);

		if (in_item->cells[i].expand_right) {
			int plus = 1;
			while (i + plus < columns.size() && !in_item->cells[i + plus].editable && in_item->cells[i + plus].mode == TreeItem::CELL_MODE_STRING && in_item->cells[i + plus].text.is_empty() && in_item->cells[i + plus].icon.is_null()) {
				col_width += theme_cache.h_separation;
				col_width += get_column_width(i + plus);
				plus++;
			}
		}

		if (x < col_width) {
			col = i;
			break;
		}

		col_ofs += col_width;
		x -= col_width;
		limit_w -= col_width;
	}

	if (col >= 0) {
		if (col == 0) {
			int margin = in_x_ofs + theme_cache.item_margin;
			col_width -= margin;
			limit_w -= margin;
			col_ofs += margin;
			x -= margin;
		} else {
			col_width -= theme_cache.h_separation;
			limit_w -= theme_cache.h_separation;
			x -= theme_cache.h_separation;
		}

		if (!cache.rtl && !in_item->cells[col].buttons.is_empty()) {
			int button_w = 0;
			for (int j = in_item->cells[col].buttons.size() - 1; j >= 0; j--) {
				const Ref<Texture2D> &b = in_item->cells[col].buttons[j].texture;
				button_w += b->get_size().width + theme_cache.button_pressed->get_minimum_size().width + theme_cache.button_margin;
			}

			col_width = MAX(button_w, MIN(limit_w, col_width));
		}

		// Cell button detection code.
		// The first half of the button margin will be applied to the left button,
		// and the other half to the right button.
		const int offset_button_width = theme_cache.button_margin / 2;
		const TreeItem::Cell &c = in_item->cells[col];
		for (int j = c.buttons.size() - 1; j >= 0; j--) {
			const Ref<Texture2D> &b = c.buttons[j].texture;
			int w = b->get_size().width + theme_cache.button_pressed->get_minimum_size().width;

			if (x >= col_width - w - offset_button_width - 1) {
				result.button_index = j;
				break;
			}

			col_width -= w + theme_cache.button_margin;
		}
	}

	result.column_index = col;
	result.column_offset = col_ofs;
	result.column_width = col_width;
	result.pos_x = x;

	return result;
}

int Tree::get_column_at_position(const Point2 &in_pos_arg) const {
	if (!root || !Rect2(Vector2(), get_size()).has_point(in_pos_arg)) {
		return -1;
	}

	Point2 pos = in_pos_arg;
	if (is_layout_rtl()) {
		pos.x = get_size().width - pos.x - 1;
	}
	Point2 margin_offset = theme_cache.panel_style->get_offset();
	pos -= margin_offset;
	pos.y -= _get_title_button_height();
	if (pos.y + margin_offset.y < 0) {
		return -1;
	}

	if (h_scroll->is_visible_in_stage()) {
		pos.x += h_scroll->get_value();
	}
	if (v_scroll->is_visible_in_stage()) {
		pos.y += v_scroll->get_value();
	}

	int col, h, section;
	TreeItem *it = _find_item_at_pos(root, pos, col, h, section);

	if (it) {
		return col;
	}
	return -1;
}

int Tree::get_drop_section_at_position(const Point2 &in_pos_arg) const {
	if (!root || !Rect2(Vector2(), get_size()).has_point(in_pos_arg) || !drop_mode_flags) {
		return COLUMN_NOT_FOUND;
	}

	Point2 pos = in_pos_arg;
	if (is_layout_rtl()) {
		pos.x = get_size().width - pos.x - 1;
	}
	Point2 margin_offset = theme_cache.panel_style->get_offset();
	pos -= margin_offset;
	pos.y -= _get_title_button_height();
	if (pos.y + margin_offset.y < 0) {
		return COLUMN_NOT_FOUND;
	}

	if (h_scroll->is_visible_in_stage()) {
		pos.x += h_scroll->get_value();
	}
	if (v_scroll->is_visible_in_stage()) {
		pos.y += v_scroll->get_value();
	}

	int col, h, section;
	TreeItem *it = _find_item_at_pos(root, pos, col, h, section);

	if (it) {
		if (dragging_within_self) {
			TreeItem *check = it->get_parent();
			while (check) {
				if (check->is_any_column_selected()) {
					return COLUMN_NOT_FOUND;
				}
				check = check->get_parent();
			}
		}
		return section;
	}
	return COLUMN_NOT_FOUND;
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

TreeItem *Tree::get_item_at_position(const Point2 &in_pos_arg) const {
	if (!root) {
		return nullptr;
	}

	Size2 size = get_size();
	size.height -= theme_cache.panel_style->get_margin(SIDE_BOTTOM);
	if (!Rect2(Vector2(), size).has_point(in_pos_arg)) {
		return nullptr;
	}

	Point2 pos = in_pos_arg;
	if (is_layout_rtl()) {
		pos.x = size.width - pos.x - 1;
	}
	Point2 margin_offset = theme_cache.panel_style->get_offset();
	pos -= margin_offset;
	pos.y -= _get_title_button_height();
	if (pos.y + margin_offset.y < 0) {
		return nullptr;
	}

	if (h_scroll->is_visible_in_stage()) {
		pos.x += h_scroll->get_value();
	}
	if (v_scroll->is_visible_in_stage()) {
		pos.y += v_scroll->get_value();
	}

	int col, h, section;
	TreeItem *it = _find_item_at_pos(root, pos, col, h, section);

	if (it) {
		return it;
	}
	return nullptr;
}

int Tree::get_button_id_at_position(const Point2 &in_pos_arg) const {
	if (!root) {
		return -1;
	}

	if (in_pos_arg == Vector2(Math::INF, Math::INF)) {
		if (selected_item && selected_button >= 0) {
			return selected_item->cells[selected_col].buttons[selected_button].id;
		}
	} else {
		Size2 size = get_size();
		size.height -= theme_cache.panel_style->get_margin(SIDE_BOTTOM);
		if (!Rect2(Vector2(), size).has_point(in_pos_arg)) {
			return -1;
		}

		TreeItem *it;
		int col, index, section;
		_find_button_at_pos(in_pos_arg, it, col, index, section);

		if (index == -1) {
			return -1;
		}
		return it->cells[col].buttons[index].id;
	}
	return -1;
}

String Tree::get_tooltip(const Point2 &in_pos_arg) const {
	Point2 pos = in_pos_arg - theme_cache.panel_style->get_offset();
	pos.y -= _get_title_button_height();

	// `pos.y` less than 0 indicates we're in the header.
	if (pos.y < 0) {
		// Get the x position of the cursor.
		real_t pos_x = in_pos_arg.x;
		if (is_layout_rtl()) {
			pos_x = get_size().width - pos_x;
		}
		pos_x -= theme_cache.panel_style->get_offset().x;
		if (h_scroll->is_visible_in_stage()) {
			pos_x += h_scroll->get_value();
		}

		// Walk forwards until we know which column we're in.
		int next_edge = 0;
		int i = 0;
		for (const ColumnInfo &column : columns) {
			next_edge += get_column_width(i++);

			if (pos_x < next_edge) {
				if (!column.title_tooltip.is_empty()) {
					return column.title_tooltip;
				}
				break;
			}
		}

		// If the column has no tooltip, use the default.
		return Control::get_tooltip(in_pos_arg);
	}

	TreeItem *it;
	int col, index, section;
	_find_button_at_pos(in_pos_arg, it, col, index, section);

	if (index != -1) {
		return it->cells[col].buttons[index].tooltip;
	}

	if (it) {
		const String item_tooltip = it->get_tooltip_text(col);
		if (enable_auto_tooltip && item_tooltip.is_empty()) {
			if (it->cells[col].mode == TreeItem::CELL_MODE_RANGE) {
				return _get_range_cell_text(it->cells[col]);
			}
			return it->get_text(col);
		}
		return item_tooltip;
	}

	return Control::get_tooltip(in_pos_arg);
}

Entity::AutoTranslateMode Tree::get_tooltip_auto_translate_mode_at(const Point2 &in_at) const {
	Point2 pos = in_at - theme_cache.panel_style->get_offset();
	pos.y -= _get_title_button_height();

	// `pos.y` less than 0 indicates we're in the header.
	if (pos.y < 0) {
		// Columns don't have auto-translate mode, so return the default.
		return Control::get_tooltip_auto_translate_mode_at(in_at);
	}

	TreeItem *it;
	int col, index, section;
	_find_button_at_pos(in_at, it, col, index, section);

	if (it) {
		return it->get_auto_translate_mode(col);
	}
	return Control::get_tooltip_auto_translate_mode_at(in_at);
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

Tree::Tree() {
	columns.resize(1);

	set_focus_mode(FOCUS_ALL);

	RenderingSystem *rs = RenderingSystem::get_singleton();

	stylebox_ci = rs->canvas_item_create();
	rs->canvas_item_set_parent(stylebox_ci, get_canvas_item());
	rs->canvas_item_set_use_parent_material(stylebox_ci, true);

	custom_ci = rs->canvas_item_create();
	rs->canvas_item_set_parent(custom_ci, get_canvas_item());
	rs->canvas_item_set_use_parent_material(custom_ci, true);

	content_ci = rs->canvas_item_create();
	rs->canvas_item_set_parent(content_ci, get_canvas_item());
	rs->canvas_item_set_use_parent_material(content_ci, true);

	header_ci = rs->canvas_item_create();
	rs->canvas_item_set_parent(header_ci, get_canvas_item());
	rs->canvas_item_set_use_parent_material(header_ci, true);

	drop_indicator_ci = rs->canvas_item_create();
	rs->canvas_item_set_parent(drop_indicator_ci, get_canvas_item());
	rs->canvas_item_set_use_parent_material(drop_indicator_ci, true);

	last_sticky_ci = rs->canvas_item_create();
	rs->canvas_item_set_parent(last_sticky_ci, get_canvas_item());
	rs->canvas_item_set_use_parent_material(last_sticky_ci, true);

	popup_editor = heap_new(Popup);
	add_child(popup_editor, false, INTERNAL_MODE_FRONT);

	popup_editor_vb = heap_new(VBoxContainer);
	popup_editor_vb->add_theme_constant_override("separation", 0);
	popup_editor_vb->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	popup_editor->add_child(popup_editor_vb);

	line_editor = heap_new(LineEdit);
	line_editor->set_theme_type_variation("TreeLineEdit");
	line_editor->set_v_size_flags(SIZE_EXPAND_FILL);
	line_editor->hide();
	popup_editor_vb->add_child(line_editor);

	text_editor = heap_new(TextEdit);
	text_editor->set_v_size_flags(SIZE_EXPAND_FILL);
	text_editor->hide();
	popup_editor_vb->add_child(text_editor);

	h_scroll = heap_new(HScrollBar);
	h_scroll->set_use_parent_material(true);
	v_scroll = heap_new(VScrollBar);
	v_scroll->set_use_parent_material(true);

	add_child(h_scroll, false, INTERNAL_MODE_FRONT);
	add_child(v_scroll, false, INTERNAL_MODE_FRONT);

	range_click_timer = heap_new(Timer);
	range_click_timer->connect("timeout", member_callable(this, &Tree::_range_click_timeout));
	add_child(range_click_timer, false, INTERNAL_MODE_FRONT);

	dropping_unfold_timer = heap_new(Timer);
	dropping_unfold_timer->set_one_shot(true);
	dropping_unfold_timer->connect("timeout", member_callable(this, &Tree::_on_dropping_unfold_timer_timeout));
	add_child(dropping_unfold_timer);

	h_scroll->connect(SCENE_NAME(value_changed), member_callable(this, &Tree::_scroll_moved));
	v_scroll->connect(SCENE_NAME(value_changed), member_callable(this, &Tree::_scroll_moved));
	line_editor->connect(SCENE_NAME(text_submitted), member_callable(this, &Tree::_line_editor_submit));
	text_editor->connect(SCENE_NAME(gui_input), member_callable(this, &Tree::_text_editor_gui_input));
	popup_editor->connect("popup_hide", member_callable(this, &Tree::_text_editor_popup_modal_close));

	set_notify_transform(true);

	set_mouse_filter(MOUSE_FILTER_STOP);

	set_clip_contents(true);
}

Tree::~Tree() {
	heap_delete(root);
	RenderingSystem::get_singleton()->free_rid(drop_indicator_ci);
	RenderingSystem::get_singleton()->free_rid(content_ci);
	RenderingSystem::get_singleton()->free_rid(custom_ci);
	RenderingSystem::get_singleton()->free_rid(header_ci);
	RenderingSystem::get_singleton()->free_rid(stylebox_ci);
	RenderingSystem::get_singleton()->free_rid(last_sticky_ci);
}
