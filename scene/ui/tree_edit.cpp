/**************************************************************************/
/*  tree_edit.cpp                                                         */

#include "core/math/math_funcs.h"
#include "scene/stage/viewport.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/slider.h"
#include "scene/ui/text_edit.h"
#include "scene/ui/tree.h"

Tree::EditTarget Tree::_get_edit_target(TreeItem *in_item, int in_col) const {
	const Size2 scale = popup_editor->get_parent_viewport()->get_popup_base_transform().get_scale() * get_global_transform_with_canvas().get_scale();

	EditTarget target;
	target.item = in_item;
	target.col = in_col;
	target.popup_scale = MIN(scale.x, scale.y);
	target.rect = _get_focus_rect(in_item, selected_col);
	target.rect.position *= target.popup_scale;
	return target;
}

void Tree::_show_edit_popup(const Rect2 &in_rect, real_t in_popup_scale) {
	popup_editor->set_position(in_rect.position);
	popup_editor->set_size(in_rect.size * in_popup_scale);
	if (!popup_editor->is_embedded()) {
		popup_editor->set_content_scale_factor(in_popup_scale);
	}
	popup_edit_committed = false; // Start edit popup processing.
	popup_editor->popup();
	popup_editor->child_controls_changed();
}

void Tree::_edit_check_cell(const EditTarget &in_target) {
	in_target.item->set_checked(in_target.col, !in_target.item->cells[in_target.col].checked);
	item_edited(in_target.col, in_target.item);
}

void Tree::_edit_custom_cell(const EditTarget &in_target) {
	edited_item = in_target.item;
	edited_col = in_target.col;
	custom_popup_rect = Rect2i(get_global_position() + in_target.rect.position, in_target.rect.size);
	emit_signal(CACHED_NAME("custom_popup_edited"), false);
	item_edited(in_target.col, in_target.item);
}

void Tree::_edit_choice_cell(const EditTarget &in_target) {
	_update_popup_menu(in_target.item->cells[in_target.col]);
	popup_menu->set_size(Size2(in_target.rect.size.width, 0));
	popup_menu->set_position(get_screen_position() + in_target.rect.position + Point2i(0, in_target.rect.size.height));
	popup_menu->popup();
	popup_edited_item = in_target.item;
	popup_edited_item_col = in_target.col;
}

void Tree::_edit_line_cell(const EditTarget &in_target) {
	const TreeItem::Cell &cell = in_target.item->cells[in_target.col];
	const Rect2 &rect = in_target.rect;

	// A number also gets a slider below the text field.
	int value_editor_height = 0;
	if (cell.mode == TreeItem::CELL_MODE_RANGE) {
		_update_value_editor(cell);
		value_editor_height = value_editor->get_minimum_size().height;
		value_editor->show();
	} else if (value_editor) {
		value_editor->hide();
	}

	// `floor()` centers vertically.
	const Vector2 ofs(0, Math::floor((MAX(line_editor->get_minimum_size().height, rect.size.height - value_editor_height) - rect.size.height) / 2));

	// The icon stays outside the text field.
	real_t icon_ofs = 0;
	if (cell.icon.is_valid()) {
		icon_ofs = _get_cell_icon_size(cell).x * in_target.popup_scale + theme_cache.icon_h_separation;
	}

	Rect2 popup_rect;
	popup_rect.size = rect.size + Vector2(-icon_ofs, value_editor_height);
	popup_rect.position = rect.position - ofs;
	popup_rect.position.x += icon_ofs;
	if (cache.rtl) {
		popup_rect.position.x = get_size().width - popup_rect.position.x - popup_rect.size.x;
	}
	popup_rect.position += get_screen_position();

	const bool hide_focus = !has_focus(true);

	line_editor->clear();
	line_editor->set_text(cell.mode == TreeItem::CELL_MODE_STRING ? cell.text : String::num(cell.val, Math::range_step_decimals(cell.step)));
	line_editor->select_all();
	line_editor->show();

	const String &col_title = columns[in_target.col].title;
	line_editor->set_accessibility_name(col_title.is_empty() ? cell.text : col_title);

	text_editor->hide();

	_show_edit_popup(popup_rect, in_target.popup_scale);
	line_editor->grab_focus(hide_focus);
}

void Tree::_edit_multiline_cell(const EditTarget &in_target) {
	const TreeItem::Cell &cell = in_target.item->cells[in_target.col];
	const bool hide_focus = !has_focus(true);

	line_editor->hide();

	text_editor->clear();
	text_editor->set_text(cell.text);
	text_editor->select_all();
	text_editor->show();

	const String &col_title = columns[in_target.col].title;
	text_editor->set_accessibility_name(col_title.is_empty() ? cell.text : col_title);

	_show_edit_popup(Rect2(get_screen_position() + in_target.rect.position, in_target.rect.size), in_target.popup_scale);
	text_editor->grab_focus(hide_focus);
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

	const EditTarget target = _get_edit_target(s, col);
	popup_edited_item = s;
	popup_edited_item_col = col;

	const TreeItem::Cell &cell = s->cells[col];
	const bool has_choices = cell.mode == TreeItem::CELL_MODE_RANGE && !cell.text.is_empty();
	if (cell.mode == TreeItem::CELL_MODE_CHECK) {
		_edit_check_cell(target);
	} else if (cell.mode == TreeItem::CELL_MODE_CUSTOM) {
		_edit_custom_cell(target);
	} else if (has_choices) {
		_edit_choice_cell(target);
	} else if ((cell.mode == TreeItem::CELL_MODE_STRING && !cell.edit_multiline) || cell.mode == TreeItem::CELL_MODE_RANGE) {
		_edit_line_cell(target);
	} else if (cell.mode == TreeItem::CELL_MODE_STRING && cell.edit_multiline) {
		_edit_multiline_cell(target);
	} else {
		return false;
	}
	return true;
}

bool Tree::_is_edit_finished() const {
	// A commit already ran, or the edit was cancelled by ESC, a focus loss or code.
	return popup_edit_committed || popup_editor->get_hide_reason() == Popup::HIDE_REASON_CANCELED;
}

TreeItem::Cell *Tree::_get_edited_cell() {
	if (!popup_edited_item) {
		return nullptr;
	}
	if (popup_edited_item_col < 0 || popup_edited_item_col >= columns.size()) {
		return nullptr;
	}
	return &popup_edited_item->cells.write[popup_edited_item_col];
}

void Tree::_finish_edit(bool in_hide_focus) {
	grab_focus(in_hide_focus);
	item_edited(popup_edited_item_col, popup_edited_item);
	queue_redraw();
}

void Tree::_set_range_from_text(TreeItem::Cell &io_cell, const String &in_text) {
	io_cell.val = in_text.to_float();
	if (io_cell.step > 0) {
		io_cell.val = Math::snapped(io_cell.val, io_cell.step);
	}
	io_cell.val = CLAMP(io_cell.val, io_cell.min, io_cell.max);
}

void Tree::_text_editor_popup_modal_close() {
	if (_is_edit_finished()) {
		return;
	}
	// Nothing is committed while the pointer is over the value slider.
	if (value_editor && value_editor->has_point(value_editor->get_local_mouse_position())) {
		return;
	}
	if (!popup_edited_item) {
		return;
	}

	const bool is_multiline_text = popup_edited_item->is_edit_multiline(popup_edited_item_col) && popup_edited_item->get_cell_mode(popup_edited_item_col) == TreeItem::CELL_MODE_STRING;
	if (is_multiline_text) {
		_apply_multiline_edit();
	} else {
		_line_editor_submit(line_editor->get_text());
	}
}

void Tree::_text_editor_gui_input(const Ref<InputEvent> &in_event) {
	if (_is_edit_finished()) {
		return;
	}

	if (in_event->is_action_pressed("ui_text_newline_blank", true)) {
		accept_event(); // The key inserts a line break into the text.
	} else if (in_event->is_action_pressed("ui_text_newline")) {
		const bool hide_focus = !text_editor->has_focus(true);
		popup_edit_committed = true; // End edit popup processing.
		popup_editor->hide();
		_apply_multiline_edit(hide_focus);
		accept_event();
	}
}

void Tree::_apply_multiline_edit(bool in_hide_focus) {
	TreeItem::Cell *cell = _get_edited_cell();
	if (!cell) {
		return;
	}

	if (cell->mode != TreeItem::CELL_MODE_STRING) {
		RETURN_AFTER_ERROR();
	}
	cell->text = text_editor->get_text();
	_finish_edit(in_hide_focus);
}

void Tree::_line_editor_submit(String in_text) {
	if (_is_edit_finished()) {
		return;
	}

	const bool hide_focus = !line_editor->has_focus(true);
	popup_edit_committed = true; // End edit popup processing.
	popup_editor->hide();

	TreeItem::Cell *cell = _get_edited_cell();
	if (!cell) {
		return;
	}

	switch (cell->mode) {
		case TreeItem::CELL_MODE_STRING: {
			cell->text = in_text;
		} break;
		case TreeItem::CELL_MODE_RANGE: {
			_set_range_from_text(*cell, in_text);
		} break;
		default: {
			RETURN_AFTER_ERROR();
		}
	}
	_finish_edit(hide_focus);
}
