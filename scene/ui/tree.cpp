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
	RETURN_IF_BAD_INDEX(in_column, cells.size());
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

		ClickContext click;
		click.limit = limit;
		click.button = MouseButton::LEFT;
		click.mods = mb;

		propagate_mouse_activated = false; // Done from outside, so signal handler can't clear the tree in the middle of emit (which is a common case).
		blocked++;
		_click_tree(click, pos + theme_cache.offset);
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

	if (popup_edited_item_col < 0 || popup_edited_item_col >= columns.size()) {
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
	int h = 0;
	if (show_column_titles) {
		for (int i = 0; i < columns.size(); i++) {
			h = MAX(h, columns[i].text_buf->get_size().y + theme_cache.title_button->get_minimum_size().height);
		}
	}
	return h;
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
			if (popup_edited_item != nullptr && popup_editor->is_visible()) {
				Rect2 rect = _get_focus_rect(popup_edited_item, selected_col);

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
	in_item->_free_cell_elements();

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

int Tree::get_pressed_button() const {
	return pressed_button;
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

	_create_edit_popup();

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
