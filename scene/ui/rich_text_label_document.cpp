/**************************************************************************/
/*  rich_text_label_document.cpp                                          */

#include "scene/resources/text_line.h"
#include "scene/resources/text_paragraph.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/scroll_bar.h"

/* The text is a tree of items. Text, images and tags are added at `current`,
 * the tag that is open. The tree is cut into paragraphs, called lines, and each
 * keeps the item it starts at. */

void RichTextLabel::_invalidate_current_line(ItemFrame *in_frame_arg) {
	const int last_line = (int)in_frame_arg->lines.size() - 1;
	if (last_line <= in_frame_arg->first_invalid_line) {
		in_frame_arg->first_invalid_line = last_line;
		queue_accessibility_update();
	}
}

/* The characters an item adds to the text. */
int RichTextLabel::_get_own_character_count(const Item &in_item) {
	switch (in_item.type) {
		case ITEM_TEXT:
			return static_cast<const ItemText &>(in_item).text.length();
		case ITEM_IMAGE:
		case ITEM_NEWLINE:
			return 1;
		default:
			return 0;
	}
}

/* Hangs an item below the open tag. */
void RichTextLabel::_attach_item(Item *in_item) {
	in_item->parent = current;
	in_item->E = current->subitems.push_back(in_item);
	in_item->index = current_idx++;
	in_item->char_ofs = current_char_ofs;
	current_char_ofs += _get_own_character_count(*in_item);
}

/* Content that is not styling starts a new paragraph when the last one
 * already has content. */
void RichTextLabel::_break_line_before(Item *in_item) {
	Item *line_start = current_frame->lines[current_frame->lines.size() - 1].from;
	if (_find_layout_subitem(line_start, in_item)) {
		_invalidate_current_line(current_frame);
		current_frame->lines.resize(current_frame->lines.size() + 1);
	}
}

void RichTextLabel::_add_item(Item *in_item, bool in_enter, bool in_ensure_newline) {
	if (!internal_stack_editing) {
		stack_externally_modified = true;
	}
	if (in_enter && !parsing_bbcode.load() && !tag_stack.is_empty()) {
		tag_stack.push_back(U"?");
	}

	_attach_item(in_item);
	if (in_enter) {
		current = in_item;
	}
	if (in_ensure_newline) {
		_break_line_before(in_item);
	}

	Line &last_line = current_frame->lines[current_frame->lines.size() - 1];
	if (last_line.from == nullptr) {
		last_line.from = in_item;
	}
	in_item->line = current_frame->lines.size() - 1;
	_invalidate_current_line(current_frame);

	if (fit_content) {
		update_minimum_size();
	}
	queue_accessibility_update();
	queue_redraw();
}

/* Text added right after text joins the same item. */
void RichTextLabel::_append_text_segment(const String &in_segment) {
	if (in_segment.is_empty()) {
		return;
	}

	Item *last_child = current->subitems.is_empty() ? nullptr : current->subitems.back()->get();
	if (last_child != nullptr && last_child->type == ITEM_TEXT) {
		static_cast<ItemText *>(last_child)->text += in_segment;
		current_char_ofs += in_segment.length();
		_invalidate_current_line(main);
		return;
	}

	ItemText *item = heap_new(ItemText);
	item->rid = items.make_rid(item);
	item->text = in_segment;
	_add_item(item, false);
}

void RichTextLabel::_append_line_break() {
	ItemNewline *item = heap_new(ItemNewline);
	item->rid = items.make_rid(item);
	item->line = current_frame->lines.size();
	_add_item(item, false);
	current_frame->lines.resize(current_frame->lines.size() + 1);
	_invalidate_current_line(current_frame);
}

void RichTextLabel::add_text(const String &in_text) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	if (current->type == ITEM_TABLE) {
		return; // A table holds cells, not text.
	}

	const Vector<String> segments = in_text.replace("\r\n", "\n").split("\n", true);
	for (int i = 0; i < segments.size(); i++) {
		_append_text_segment(segments[i]);
		if (i + 1 < segments.size()) {
			_append_line_break();
		}
	}
	queue_redraw();
}

void RichTextLabel::add_newline() {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	if (current->type == ITEM_TABLE) {
		return;
	}
	_append_line_break();
	queue_redraw();
}

void RichTextLabel::_pop_tag_stack() {
	if (!parsing_bbcode.load() && !tag_stack.is_empty()) {
		tag_stack.pop_back();
	}
}

/* Closes the open tag and makes its parent the open one. */
void RichTextLabel::_leave_current_tag() {
	if (current->type == ITEM_FRAME) {
		current_frame = static_cast<ItemFrame *>(current)->parent_frame;
	}
	current = current->parent;
	_pop_tag_stack();
}

void RichTextLabel::pop() {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF_NULL(current->parent);
	_leave_current_tag();
}

/* Closes tags up to and including the nearest context tag, or up to the root. */
void RichTextLabel::pop_context() {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	RETURN_IF_NULL(current->parent);

	while (current->parent != nullptr && current != main) {
		const bool is_context = current->type == ITEM_CONTEXT;
		_leave_current_tag();
		if (is_context) {
			return;
		}
	}
}

void RichTextLabel::pop_all() {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	current = main;
	current_frame = main;
}

/* Drops every item and leaves one empty paragraph. */
void RichTextLabel::_reset_item_tree() {
	main->_clear_children();
	current = main;
	current_frame = main;
	main->lines.clear();
	main->lines.resize(1);
}

void RichTextLabel::clear() {
	_stop_thread();
	set_internal_frame_enabled(false);
	MutexLock data_lock(data_mutex);

	stack_externally_modified = false;
	tag_stack.clear();
	_reset_item_tree();
	main->first_invalid_line.store(0);
	_invalidate_accessibility();

	keyboard_focus_frame = nullptr;
	keyboard_focus_line = 0;
	keyboard_focus_item = nullptr;
	selection.click_frame = nullptr;
	selection.click_item = nullptr;
	deselect();

	current_idx = 1;
	current_char_ofs = 0;
	if (scroll_follow) {
		scroll_following = true;
	}
	if (fit_content) {
		update_minimum_size();
	}
	queue_accessibility_update();
	update_configuration_warnings();
}

/* What removing a paragraph does to the items of the paragraphs after it. */
struct RichTextLabel::RemovalShift {
	bool erase = false;
	int char_offset = 0;
	int line_offset = 0;
};

/* Moves an item of a later paragraph out from under an item that is being
 * erased and makes it a child of the nearest tag that stays. */
void RichTextLabel::_reparent_past_erased(Item *in_item, const HashSet<Item *> &in_erase_list) {
	while (in_erase_list.has(in_item->parent)) {
		in_item->E->erase();
		in_item->parent = in_item->parent->parent;
		in_item->E = in_item->parent->subitems.push_back(in_item);
	}
}

void RichTextLabel::_remove_table_cells(HashSet<Item *> &out_erase_list, ItemTable *in_table, const RemovalShift &in_shift) {
	for (Item *child : in_table->subitems) {
		CONTINUE_IF(child->type != ITEM_FRAME); // Children should all be frames.
		ItemFrame *cell = static_cast<ItemFrame *>(child);
		for (int i = 0; i < (int)cell->lines.size(); i++) {
			_remove_frame(out_erase_list, cell, i, { in_shift.erase, in_shift.char_offset, 0 });
		}
		if (in_shift.erase) {
			out_erase_list.insert(cell);
		} else {
			cell->char_ofs -= in_shift.char_offset;
		}
	}
}

/* Visits the items of one paragraph. An erased paragraph puts its items in the
 * erase list. A later paragraph keeps them and shifts their numbers back. */
void RichTextLabel::_remove_frame(HashSet<Item *> &out_erase_list, ItemFrame *in_frame_arg, int in_line, const RemovalShift &in_shift) {
	Line &line = in_frame_arg->lines[in_line];
	Item *next_line_start = _get_next_line_start(in_frame_arg, in_line);
	if (!in_shift.erase) {
		line.char_offset -= in_shift.char_offset;
	}

	for (Item *item = line.from; item != nullptr && item != next_line_start;) {
		Item *next_item = _get_next_item(item);
		item->line -= in_shift.line_offset;
		if (!in_shift.erase) {
			_reparent_past_erased(item, out_erase_list);
		}
		if (item->type == ITEM_TABLE) {
			_remove_table_cells(out_erase_list, static_cast<ItemTable *>(item), in_shift);
		}
		if (in_shift.erase) {
			out_erase_list.insert(item);
		} else {
			item->char_ofs -= in_shift.char_offset;
		}
		item = next_item;
	}
}

void RichTextLabel::_delete_items(const HashSet<Item *> &in_erase_list) {
	for (Item *item : in_erase_list) {
		if (current_frame == item) {
			current_frame = main;
		}
		if (current == item) {
			current = main;
		}
		if (!in_erase_list.has(item->parent)) {
			item->E->erase();
		}
		item->subitems.clear();
		heap_delete(item);
	}
}

/* Removes one paragraph from a document that has more. The paragraphs after it
 * move up by one. */
void RichTextLabel::_erase_paragraph(int in_paragraph) {
	HashSet<Item *> erase_list;
	const int removed_characters = main->lines[in_paragraph].char_count;
	_remove_frame(erase_list, main, in_paragraph, { true, removed_characters, 0 });

	for (int i = in_paragraph + 1; i < (int)main->lines.size(); i++) {
		_remove_frame(erase_list, main, i, { false, removed_characters, 1 });

		/* A paragraph that started at an erased item now starts at the next item that stays. */
		Item *next_line_start = _get_next_line_start(main, i);
		Line &line = main->lines[i];
		while (erase_list.has(line.from)) {
			line.from = _get_next_item(line.from);
			if (line.from == next_line_start) {
				line.from = nullptr;
				break;
			}
		}
	}

	_delete_items(erase_list);
	main->lines.remove_at(in_paragraph);
	current_char_ofs -= removed_characters;
}

bool RichTextLabel::_has_effect_items() const {
	for (Item *item = main; item != nullptr; item = _get_next_item(item, true)) {
		if (_is_effect_item(*item)) {
			return true;
		}
	}
	return false;
}

void RichTextLabel::_invalidate_from_paragraph(int in_paragraph) {
	main->first_invalid_line.store(MIN(main->first_invalid_line.load(), in_paragraph));
	main->first_resized_line.store(MIN(main->first_resized_line.load(), in_paragraph));
	main->first_invalid_font_line.store(MIN(main->first_invalid_font_line.load(), in_paragraph));
}

/* After a removal the paragraphs below keep their shaping. Only their heights
 * and the scroll range are brought up to date. */
void RichTextLabel::_shift_lines_after_removal(int in_paragraph) {
	const int last_shaped_line = main->first_invalid_line.load() - 1;
	float total_height = (in_paragraph == 0) ? 0 : _calculate_line_vertical_offset(main->lines[in_paragraph - 1]);
	for (int i = in_paragraph; i < last_shaped_line; i++) {
		MutexLock lock(main->lines[i].text_buf->get_mutex());
		main->lines[i].offset.y = total_height;
		total_height = _calculate_line_vertical_offset(main->lines[i]);
	}

	updating_scroll = true;
	vscroll->set_max(total_height);
	updating_scroll = false;

	main->first_invalid_line.store(MAX(main->first_invalid_line.load() - 1, 0));
	main->first_resized_line.store(MAX(main->first_resized_line.load() - 1, 0));
	main->first_invalid_font_line.store(MAX(main->first_invalid_font_line.load() - 1, 0));
}

bool RichTextLabel::remove_paragraph(int in_paragraph, bool in_no_invalidate) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	if (in_paragraph < 0 || in_paragraph >= (int)main->lines.size()) {
		return false;
	}
	stack_externally_modified = true;

	if (main->lines.size() == 1) {
		_reset_item_tree();
		current_char_ofs = 0;
	} else {
		_erase_paragraph(in_paragraph);
	}

	// These may point at items that were just freed.
	keyboard_focus_frame = nullptr;
	keyboard_focus_line = 0;
	keyboard_focus_item = nullptr;
	selection.click_frame = nullptr;
	selection.click_item = nullptr;
	selection.active = false;

	if (is_internal_frame_enabled()) {
		set_internal_frame_enabled(_has_effect_items());
	}

	if (in_no_invalidate) {
		_shift_lines_after_removal(in_paragraph);
	} else {
		_invalidate_from_paragraph(in_paragraph);
	}
	queue_redraw();
	return true;
}

bool RichTextLabel::invalidate_paragraph(int in_paragraph) {
	_stop_thread();
	MutexLock data_lock(data_mutex);

	if (in_paragraph < 0 || in_paragraph >= (int)main->lines.size()) {
		return false;
	}

	_invalidate_from_paragraph(in_paragraph);
	_invalidate_accessibility();
	if (is_inside_stage()) {
		queue_accessibility_update();
	}
	queue_redraw();
	update_configuration_warnings();
	return true;
}
