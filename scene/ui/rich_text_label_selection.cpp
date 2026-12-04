/**************************************************************************/
/*  rich_text_label_selection.cpp                                         */

#include "scene/ui/rich_text_label.h"

/* Text of a leaf item as search and copy see it. An image counts as one
 * space so that character positions line up with the layout. */
String RichTextLabel::_get_item_text(const Item *in_item) {
	switch (in_item->type) {
		case ITEM_TEXT:
			return static_cast<const ItemText *>(in_item)->text;
		case ITEM_NEWLINE:
			return "\n";
		case ITEM_IMAGE:
			return " ";
		default:
			return String();
	}
}

/* The selected text is gathered line by line from the top of the document.
 * `io_scan` remembers whether the start of the selection has been passed, and
 * whether its end has been reached, because both can be found inside a table
 * cell while the walk is still working on the line that holds the table. */
String RichTextLabel::_get_line_text(ItemFrame *in_frame, int in_line, SelectionScan &io_scan) const {
	RETURN_VALUE_IF_NULL(in_frame, String());
	RETURN_VALUE_IF(in_line < 0 || in_line >= int(in_frame->lines.size()), String());

	int start = 0;
	if (!io_scan.from_found && in_frame == selection.from_frame) {
		if (in_line < selection.from_line) {
			return String();
		}
		io_scan.from_found = true;
		start = selection.from_char;
	}
	const bool started_before_table_cells = io_scan.from_found;

	String txt;
	const bool has_next_line = in_line + 1 < int(in_frame->lines.size());
	const Item *next_line_start = has_next_line ? in_frame->lines[in_line + 1].from : nullptr;
	for (Item *it = in_frame->lines[in_line].from; !io_scan.to_found && it && it != next_line_start; it = _get_next_item(it)) {
		if (it->type == ITEM_TABLE) {
			txt += _get_table_text(static_cast<ItemTable *>(it), io_scan);
		} else if (io_scan.from_found) {
			txt += it->type == ITEM_DROPCAP ? static_cast<const ItemDropcap *>(it)->text : _get_item_text(it);
		}
	}

	if (!io_scan.from_found) {
		return String();
	}

	int length = -1;
	if (in_frame == selection.to_frame && in_line == selection.to_line) {
		io_scan.to_found = true;
		// A selection that began in a cell of this line's table ends on the line
		// that holds the table. `start` is 0 then, so the length is measured
		// from the selection's own start column.
		length = selection.to_char - (started_before_table_cells ? start : selection.from_char);
	}
	return txt.substr(start, length);
}

String RichTextLabel::_get_table_text(ItemTable *in_table, SelectionScan &io_scan) const {
	String txt;
	for (Item *cell : in_table->subitems) {
		CONTINUE_IF(cell->type != ITEM_FRAME); // Children should all be frames.
		ItemFrame *frame = static_cast<ItemFrame *>(cell);
		for (int i = 0; !io_scan.to_found && i < int(frame->lines.size()); i++) {
			txt += _get_line_text(frame, i, io_scan);
		}
		if (io_scan.to_found) {
			break;
		}
	}
	return txt;
}

String RichTextLabel::get_selected_text() const {
	if (!selection.active || !selection.enabled) {
		return "";
	}

	SelectionScan scan;
	String txt;
	const int line_count = main->first_invalid_line.load();
	for (int i = 0; !scan.to_found && i < line_count; i++) {
		txt += _get_line_text(main, i, scan);
	}

	if (selection_modifier.is_valid()) {
		txt = selection_modifier.call(txt);
	}
	return txt;
}

void RichTextLabel::select_all() {
	_validate_line_caches();

	if (!selection.enabled) {
		return;
	}

	/* The selection spans the first to the last item that is not a frame. */
	Item *first_item = nullptr;
	Item *last_item = nullptr;
	for (Item *it = main; it; it = _get_next_item(it, true)) {
		if (it->type == ITEM_FRAME) {
			continue;
		}
		if (!first_item) {
			first_item = it;
		}
		last_item = it;
	}
	if (!first_item) {
		return;
	}

	ItemFrame *first_frame = nullptr;
	int base_line = 0;
	_find_frame(first_item, &first_frame, &base_line);
	if (!first_frame) {
		return;
	}
	ItemFrame *last_frame = nullptr;
	int last_line = 0;
	_find_frame(last_item, &last_frame, &last_line);
	if (!last_frame) {
		return;
	}

	selection.from_frame = first_frame;
	selection.from_line = base_line;
	selection.from_item = first_item;
	selection.from_char = 0;
	selection.to_frame = last_frame;
	selection.to_line = last_line;
	selection.to_item = last_item;
	selection.to_char = last_frame->lines[last_line].char_count;
	selection.active = true;
	queue_accessibility_update();
	queue_redraw();
}

/* Searches one line. Tables in the line are searched first, cell by cell,
 * then the line's own text from `in_start_char`. A hit becomes the selection. */
bool RichTextLabel::_search_line(ItemFrame *in_frame, int in_line, const SearchQuery &in_query, int in_start_char) {
	RETURN_VALUE_IF_NULL(in_frame, false);
	RETURN_VALUE_IF(in_line < 0 || in_line >= int(in_frame->lines.size()), false);

	Item *line_start = in_frame->lines[in_line].from;
	Item *line_end = in_line + 1 < int(in_frame->lines.size()) ? in_frame->lines[in_line + 1].from : nullptr;

	String line_text;
	for (Item *it = line_start; it && it != line_end; it = _get_next_item(it)) {
		if (it->type != ITEM_TABLE) {
			line_text += _get_item_text(it);
			continue;
		}
		ItemTable *table = static_cast<ItemTable *>(it);
		if (_search_cells_from(in_query.backwards ? table->subitems.back() : table->subitems.front(), in_query)) {
			return true;
		}
	}

	const int hit = in_query.backwards ? line_text.rfindn(in_query.needle, in_start_char) : line_text.findn(in_query.needle, in_start_char);
	if (hit == -1) {
		return false;
	}

	const int hit_end = hit + in_query.needle.length();
	selection.from_frame = in_frame;
	selection.from_line = in_line;
	selection.from_item = _get_item_at_pos(line_start, line_end, hit);
	selection.from_char = hit;
	selection.to_frame = in_frame;
	selection.to_line = in_line;
	selection.to_item = _get_item_at_pos(line_start, line_end, hit_end);
	selection.to_char = hit_end;
	selection.active = true;
	queue_accessibility_update();
	return true;
}

/* Searches the lines of one table cell, starting at `in_from_line`. A negative
 * start line means the last line, which is where a backward search begins. */
bool RichTextLabel::_search_cell(List<Item *>::Element *in_cell, const SearchQuery &in_query, int in_from_line) {
	RETURN_VALUE_IF(in_cell->get()->type != ITEM_FRAME, false); // Children should all be frames.
	ItemFrame *frame = static_cast<ItemFrame *>(in_cell->get());
	const int line_count = int(frame->lines.size());
	const int base_line = in_from_line < 0 ? line_count - 1 : in_from_line;

	if (in_query.backwards) {
		for (int i = base_line; i >= 0; i--) {
			if (_search_line(frame, i, in_query, in_query.first_char())) {
				return true;
			}
		}
		return false;
	}
	for (int i = base_line; i < line_count; i++) {
		if (_search_line(frame, i, in_query, in_query.first_char())) {
			return true;
		}
	}
	return false;
}

/* Searches whole cells from `in_first_cell` to the end of the table in the
 * search direction. */
bool RichTextLabel::_search_cells_from(List<Item *>::Element *in_first_cell, const SearchQuery &in_query) {
	const int base_line = in_query.backwards ? -1 : 0;
	for (List<Item *>::Element *cell = in_first_cell; cell; cell = in_query.backwards ? cell->prev() : cell->next()) {
		if (_search_cell(cell, in_query, base_line)) {
			return true;
		}
	}
	return false;
}

/* Searches the cell that holds the selection past the selected line, then the
 * cells after it. */
bool RichTextLabel::_search_rest_of_table(const SearchQuery &in_query) {
	ItemFrame *cell_frame = selection.from_frame;
	ItemTable *table = static_cast<ItemTable *>(cell_frame->parent);
	List<Item *>::Element *cell = table->subitems.find(cell_frame);
	RETURN_VALUE_IF_NULL(cell, false);

	const int next_line = selection.from_line + (in_query.backwards ? -1 : 1);
	if (next_line >= 0 && _search_cell(cell, in_query, next_line)) {
		return true;
	}

	List<Item *>::Element *neighbor = in_query.backwards ? cell->prev() : cell->next();
	return neighbor && _search_cells_from(neighbor, in_query);
}

/* Looks for another hit close to the current selection: the rest of its line,
 * then the rest of its table. When there is none, `out_sweep` is set to walk
 * the other lines of the document, starting next to the selection's line. */
bool RichTextLabel::_search_near_selection(const SearchQuery &in_query, SearchSweep &out_sweep) {
	const int start_char = in_query.backwards ? selection.from_char - 1 : selection.to_char;
	if (!(in_query.backwards && start_char < 0) && _search_line(selection.from_frame, selection.from_line, in_query, start_char)) {
		return true;
	}

	const bool in_table = selection.from_frame->parent && selection.from_frame->parent->type == ITEM_TABLE;
	if (in_table && _search_rest_of_table(in_query)) {
		return true;
	}

	int selected_line = selection.from_frame->line;
	if (!in_table) {
		selected_line += selection.from_line;
	}
	out_sweep.stop_line = selected_line;
	out_sweep.first_line = selected_line + (in_query.backwards ? -1 : 1);
	return false;
}

/* Walks the lines of the main frame from `first_line` to `stop_line`, wrapping
 * at both ends of the document. The stop line itself is not searched. */
bool RichTextLabel::_search_lines(const SearchQuery &in_query, const SearchSweep &in_sweep) {
	const int step = in_query.backwards ? -1 : 1;
	int line = in_sweep.first_line;
	while (line != in_sweep.stop_line) {
		if (line < 0) {
			line = in_sweep.line_count - 1;
		} else if (line >= in_sweep.line_count) {
			line = 0;
		}

		if (_search_line(main, line, in_query, in_query.first_char())) {
			return true;
		}
		if (line != in_sweep.stop_line) {
			line += step;
		}
	}
	return false;
}

bool RichTextLabel::search(const String &in_string_arg, bool in_from_selection, bool in_search_previous) {
	RETURN_VALUE_IF(!selection.enabled, false);

	if (in_string_arg.is_empty()) {
		selection.active = false;
		queue_accessibility_update();
		return false;
	}

	const SearchQuery query{ in_string_arg, in_search_previous };
	const bool resume = in_from_selection && selection.active;
	const int line_count = main->first_invalid_line.load();
	// Without a selection the walk stops past the end, so every line is searched.
	SearchSweep sweep{ line_count, 0, line_count };
	if (in_search_previous) {
		sweep = { line_count, line_count - 1, -1 };
	}

	if ((resume && _search_near_selection(query, sweep)) || _search_lines(query, sweep)) {
		scroll_to_selection();
		queue_redraw();
		return true;
	}

	// The stop line is searched last, from its start. A hit here does not scroll.
	return resume && _search_line(main, sweep.stop_line, query, query.first_char());
}
