/**************************************************************************/
/*  rich_text_label_table.cpp                                             */

#include "scene/resources/text_paragraph.h"
#include "scene/ui/rich_text_label.h"

/* Splits the free width of a table between the columns that can grow. A
 * column that cannot use its share drops out at its own limit, and the rest
 * share what is left. */
struct RichTextLabel::ColumnPool final {
	ItemTable &table;
	LocalVector<bool> stretches;
	int total_ratio = 0;
	float remaining_width = 0;

	ColumnPool(ItemTable &in_table, int in_available_width);
	void distribute();

private:
	void drop(int in_column, int in_width);
	bool place(int in_column, float &io_error);
};

RichTextLabel::ColumnPool::ColumnPool(ItemTable &in_table, int in_available_width) :
		table(in_table) {
	const int column_count = table.columns.size();
	stretches.resize(column_count);

	table.total_width = 0;
	for (int i = 0; i < column_count; i++) {
		ItemTable::Column &column = table.columns[i];
		table.total_width += column.min_width;
		column.width = column.min_width;
		if (column.max_width > column.min_width) {
			column.expand = true; // A column that wants more than its minimum shares the free width.
		}
		stretches[i] = column.expand;
		if (stretches[i]) {
			remaining_width += column.min_width;
			total_ratio += column.expand_ratio;
		}
	}
	remaining_width += MAX(0, in_available_width - table.total_width);
}

void RichTextLabel::ColumnPool::drop(int in_column, int in_width) {
	ItemTable::Column &column = table.columns[in_column];
	stretches[in_column] = false;
	total_ratio -= column.expand_ratio;
	remaining_width -= in_width;
	column.width = in_width;
}

/* Gives a column its share. Returns true when the column dropped out instead,
 * which changes every other share. Rounding left over from the shares so far
 * is paid out one pixel at a time. */
bool RichTextLabel::ColumnPool::place(int in_column, float &io_error) {
	ItemTable::Column &column = table.columns[in_column];
	const float share = remaining_width * column.expand_ratio / total_ratio;
	io_error += Math::fract(share);

	if (column.shrink && share > column.max_width) {
		drop(in_column, column.max_width);
		return true;
	}
	if (share < column.min_width) {
		drop(in_column, column.min_width);
		return true;
	}

	column.width = share;
	if (io_error >= 1) {
		column.width += 1;
		io_error -= 1;
	}
	return false;
}

void RichTextLabel::ColumnPool::distribute() {
	bool column_dropped = true;
	while (column_dropped) {
		column_dropped = false;
		float error = 0.0;
		for (int i = 0; i < (int)stretches.size() && !column_dropped; i++) {
			if (stretches[i]) {
				column_dropped = place(i, error);
			}
		}
	}
}

void RichTextLabel::_update_table_column_width(ItemTable *in_table_arg, int in_available_width) {
	ColumnPool pool(*in_table_arg, in_available_width);
	pool.distribute();

	in_table_arg->total_width = theme_cache.table_h_separation * (int)in_table_arg->columns.size();
	for (const ItemTable::Column &column : in_table_arg->columns) {
		in_table_arg->total_width += column.width;
	}
}

/* Gives every line of a cell its width and its place inside the cell. Returns
 * the height the lines take and the baseline of the tallest one. */
RichTextLabel::CellExtent RichTextLabel::_layout_table_cell(ItemFrame *in_cell, int in_column_width, const Vector2 &in_offset) {
	const real_t padding_width = in_cell->padding.position.x + in_cell->padding.size.x;
	CellExtent extent;
	float next_line_top = 0.0;

	for (int i = 0; i < (int)in_cell->lines.size(); i++) {
		Line &line = in_cell->lines[i];
		MutexLock lock(line.text_buf->get_mutex());
		line.text_buf->set_width(in_column_width - Math::ceil(padding_width + line.indent));
		line.offset.y = next_line_top;

		float height = line.text_buf->get_size().y + (line.text_buf->get_line_count() - 1) * theme_cache.line_separation;
		if (i > 0) {
			height += theme_cache.paragraph_separation + theme_cache.line_separation;
		}
		if (in_cell->min_size_over.y > 0) {
			height = MAX(height, in_cell->min_size_over.y);
		}
		if (in_cell->max_size_over.y > 0) {
			height = MIN(height, in_cell->max_size_over.y);
		}
		extent.height += height;
		next_line_top = line.offset.y + line.text_buf->get_size().y + line.text_buf->get_line_count() * theme_cache.line_separation + theme_cache.paragraph_separation;

		line.offset += in_offset;
		extent.baseline = MAX(extent.baseline, line.text_buf->get_line_ascent(line.text_buf->get_line_count() - 1));
	}
	return extent;
}

/* Places the cells row by row, left to right, and records the height and
 * baseline of each row. A row ends after its last column or the last cell. */
void RichTextLabel::_update_table_size(ItemTable *in_table_arg) {
	const int column_count = in_table_arg->columns.size();

	in_table_arg->total_height = 0;
	in_table_arg->rows.clear();
	in_table_arg->rows_baseline.clear();

	Vector2 offset = Vector2(theme_cache.table_h_separation * 0.5, theme_cache.table_v_separation * 0.5).floor();
	float row_height = 0.0;
	int cell_index = 0;

	for (const List<Item *>::Element *E = in_table_arg->subitems.front(); E; E = E->next()) {
		CONTINUE_IF(E->get()->type != ITEM_FRAME); // Children should all be frames.
		ItemFrame *cell = static_cast<ItemFrame *>(E->get());
		const int column = cell_index++ % column_count;

		offset += cell->padding.position;
		const CellExtent extent = _layout_table_cell(cell, in_table_arg->columns[column].width, offset);
		offset -= cell->padding.position;
		offset.x += in_table_arg->columns[column].width + theme_cache.table_h_separation;

		row_height = MAX(extent.height + cell->padding.position.y + cell->padding.size.y, row_height);
		if (column == column_count - 1 || E->next() == nullptr) {
			offset.x = Math::floor(theme_cache.table_h_separation * 0.5);
			row_height += theme_cache.table_v_separation;
			in_table_arg->rows.push_back(row_height);
			in_table_arg->rows_baseline.push_back(in_table_arg->total_height + extent.baseline + Math::floor(theme_cache.table_v_separation * 0.5));
			in_table_arg->total_height += row_height;
			offset.y += row_height;
			row_height = 0.0;
		}
	}
}

/* Resizes the lines of every cell to the width its column now has. */
void RichTextLabel::_resize_table_cells(ItemTable *in_table, const SpanFont &in_base) {
	const int column_count = in_table->columns.size();
	int cell_index = 0;

	for (Item *child : in_table->subitems) {
		CONTINUE_IF(child->type != ITEM_FRAME); // Children should all be frames.
		ItemFrame *cell = static_cast<ItemFrame *>(child);
		const int padding_width = Math::ceil(cell->padding.position.x + cell->padding.size.x);
		const int column = cell_index++ % column_count;

		float line_top = 0;
		for (int i = 0; i < (int)cell->lines.size(); i++) {
			MutexLock lock(cell->lines[i].text_buf->get_mutex());
			int width = in_table->columns[column].width - padding_width;
			width = MAX(width, _find_margin(cell->lines[i].from, in_base.font, in_base.size) + 1);
			line_top = _resize_line({ cell, i, width, line_top }, in_base);
		}
	}
}

/* The width a table takes when each column gets all it asks for. */
int RichTextLabel::_get_table_max_width(const ItemTable &in_table) const {
	int width = theme_cache.table_h_separation * (int)in_table.columns.size();
	for (const ItemTable::Column &column : in_table.columns) {
		width += column.max_width;
	}
	return width;
}

int RichTextLabel::_get_line_max_width(ItemFrame *in_frame_arg, int in_line) const {
	RETURN_VALUE_IF_NULL(in_frame_arg, 0);
	RETURN_VALUE_IF_BAD_INDEX(in_line, (int)in_frame_arg->lines.size(), 0);

	Line &line = in_frame_arg->lines[in_line];
	MutexLock lock(line.text_buf->get_mutex());

	int max_width = Math::ceil(line.text_buf->get_non_wrapped_size().x);

	/* A table counts at its widest. The width in the text buffer is the width it was last given. */
	Item *next_line_start = _get_next_line_start(in_frame_arg, in_line);
	for (Item *item = line.from; item != nullptr && item != next_line_start; item = _get_next_item(item)) {
		if (item->type == ITEM_TABLE) {
			const ItemTable *table = static_cast<ItemTable *>(item);
			max_width += _get_table_max_width(*table) - table->total_width;
		}
	}

	max_width += Math::ceil(in_frame_arg->padding.position.x + in_frame_arg->padding.size.x + line.indent);
	return max_width;
}
