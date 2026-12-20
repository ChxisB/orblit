/**************************************************************************/
/*  rich_text_label_shaping.cpp                                           */

#include "scene/resources/font.h"
#include "scene/resources/text_paragraph.h"
#include "scene/ui/rich_text_label.h"
#include "systems/text/text_system.h"

/* Shapes the content of one paragraph into the text buffer of its line. The
 * items of the line are visited in order and each adds its text, image or
 * table to the buffer. The plain text of the line is built alongside it for
 * the bidi override. */
struct RichTextLabel::LineShaper final {
	RichTextLabel &label;
	const LineBox &box;
	const SpanFont &base;
	Line &line;
	String text;
	String shown_text;
	int remaining_characters = 0;
	Item *last_item = nullptr;

	LineShaper(RichTextLabel &in_label, const LineBox &in_box, const SpanFont &in_base, Line &in_line) :
			label(in_label), box(in_box), base(in_base), line(in_line) {}

	float run(int &io_char_offset);

private:
	void begin(int in_char_offset);
	void place_text_buffer();
	void shape_items();
	void shape_dropcap(ItemDropcap *in_dropcap);
	void shape_newline(Item *in_newline);
	void shape_text(ItemText *in_text);
	void shape_image(ItemImage *in_image);
	void shape_table(ItemTable *in_table);
	int measure_cells(ItemTable *in_table);
	bool cuts_text_here(int in_length) const;
	void finish();
};

void RichTextLabel::LineShaper::begin(int in_char_offset) {
	/* Drop what an earlier shaping left behind. */
	line.dc_item = nullptr;
	line.text_buf_disp = Ref<TextParagraph>();
	line.text_buf->clear();
	line.text_buf->set_break_flags(label._get_line_break_flags());
	line.text_buf->set_justification_flags(label._find_jst_flags(line.from));
	line.char_offset = in_char_offset;
	line.char_count = 0;
	line.last_line = false;

	label._add_list_prefixes(box.frame, box.line, line, base.size);
	remaining_characters = label.visible_characters - line.char_offset;
	last_item = line.from;
}

void RichTextLabel::LineShaper::place_text_buffer() {
	line.indent = label._find_margin(line.from, base.font, base.size) + line.prefix_width;
	line.offset.x = line.indent;
	line.text_buf->set_width(box.width - line.offset.x);
	line.text_buf->set_alignment(label._find_alignment(line.from));
	line.text_buf->set_direction(label._find_direction(line.from));
	label._align_tabs(line.text_buf, label._find_tab_stops(line.from), base);
}

void RichTextLabel::LineShaper::shape_dropcap(ItemDropcap *in_dropcap) {
	const int size = label._fit_font_size(in_dropcap->font_size, base.size);
	line.text_buf->set_dropcap(in_dropcap->text, in_dropcap->font, size, in_dropcap->dropcap_margins);
	line.dc_item = in_dropcap;
	line.dc_color = in_dropcap->color;
	line.dc_ol_size = in_dropcap->ol_size;
	line.dc_ol_color = in_dropcap->ol_color;
}

/* A newline is a zero-width space that carries the font of its tags, so an
 * empty line still gets the right height. */
void RichTextLabel::LineShaper::shape_newline(Item *in_newline) {
	SpanFont font = label._find_tag_font(in_newline, base);
	font.size = label._fit_font_size(font.size, base.size);
	line.text_buf->add_string(String::chr(0x200B), font.font, font.size, label._find_language(in_newline), in_newline->rid);

	text += "\n";
	line.char_count++;
	remaining_characters--;
	last_item = nullptr;
}

/* True when the visible characters end inside this text. The paragraph is
 * then also shaped up to that point, and that copy is what gets drawn. */
bool RichTextLabel::LineShaper::cuts_text_here(int in_length) const {
	return line.text_buf_disp.is_null() && label.visible_chars_behavior == TextSystem::VC_CHARS_BEFORE_SHAPING && label.visible_characters >= 0 && remaining_characters >= 0 && in_length > remaining_characters;
}

void RichTextLabel::LineShaper::shape_text(ItemText *in_text) {
	const SpanFont font = label._find_text_font(in_text, base);
	const String lang_code = label._find_language(in_text);
	const String &content = in_text->text;

	if (cuts_text_here(content.length())) {
		const String shown = content.substr(0, remaining_characters);
		line.text_buf_disp = line.text_buf->duplicate();
		line.text_buf_disp->add_string(shown, font.font, font.size, lang_code, in_text->rid);
		shown_text = text + shown;
	}
	line.text_buf->add_string(content, font.font, font.size, lang_code, in_text->rid);
	remaining_characters -= content.length();

	text += content;
	line.char_count += content.length();
}

void RichTextLabel::LineShaper::shape_image(ItemImage *in_image) {
	line.text_buf->add_object(in_image->rid, label._get_inline_image_size(in_image, box.width, base.size), in_image->inline_align, 1);
	text += String::chr(0xfffc);
	line.char_count++;
	remaining_characters--;
}

/* Shapes the lines of every cell at their narrowest and records the smallest
 * and largest width each column needs. Returns the characters in the cells. */
int RichTextLabel::LineShaper::measure_cells(ItemTable *in_table) {
	const int column_count = in_table->columns.size();
	int table_characters = 0;
	int cell_index = 0;

	for (Item *child : in_table->subitems) {
		CONTINUE_IF(child->type != ITEM_FRAME); // Children should all be frames.
		ItemFrame *cell = static_cast<ItemFrame *>(child);
		ItemTable::Column &column = in_table->columns[cell_index++ % column_count];
		const real_t padding_width = cell->padding.position.x + cell->padding.size.x;

		float line_top = 0;
		for (int i = 0; i < (int)cell->lines.size(); i++) {
			Line &cell_line = cell->lines[i];
			MutexLock lock(cell_line.text_buf->get_mutex());

			int char_offset = line.char_offset + line.char_count;
			const int narrowest = label._find_margin(cell_line.from, base.font, base.size) + 1;
			line_top = label._shape_line({ cell, i, narrowest, line_top }, base, char_offset);

			const int cell_characters = char_offset - (line.char_offset + line.char_count);
			line.char_count += cell_characters;
			table_characters += cell_characters;
			remaining_characters -= cell_characters;

			column.min_width = MAX(column.min_width, Math::ceil(padding_width + cell_line.indent) + Math::ceil(cell_line.text_buf->get_size().x));
			column.max_width = MAX(column.max_width, label._get_line_max_width(cell, i));
		}
	}
	return table_characters;
}

void RichTextLabel::LineShaper::shape_table(ItemTable *in_table) {
	for (ItemTable::Column &column : in_table->columns) {
		column.min_width = 0;
		column.max_width = 0;
		column.width = 0;
	}

	const int table_characters = measure_cells(in_table);
	in_table->char_count = table_characters;

	const int available_width = box.width - line.offset.x - label.theme_cache.table_h_separation * (int)in_table->columns.size();
	label._update_table_column_width(in_table, available_width);
	label._resize_table_cells(in_table, base);
	label._update_table_size(in_table);

	line.text_buf->add_object(in_table->rid, Size2(in_table->total_width, in_table->total_height), in_table->inline_align, table_characters, label._get_table_baseline(*in_table));
	text += String::chr(0xfffc).repeat(table_characters);
}

void RichTextLabel::LineShaper::shape_items() {
	Item *next_line_start = label._get_next_line_start(box.frame, box.line);
	for (Item *item = line.from; item != nullptr && item != next_line_start; item = label._get_next_item(item)) {
		last_item = item;
		switch (item->type) {
			case ITEM_DROPCAP:
				shape_dropcap(static_cast<ItemDropcap *>(item));
				break;
			case ITEM_NEWLINE:
				shape_newline(item);
				break;
			case ITEM_TEXT:
				shape_text(static_cast<ItemText *>(item));
				break;
			case ITEM_IMAGE:
				shape_image(static_cast<ItemImage *>(item));
				break;
			case ITEM_TABLE:
				shape_table(static_cast<ItemTable *>(item));
				break;
			default:
				break;
		}
	}
}

/* A line that did not end in a newline gets a zero-width space, so every line
 * has the height of its last tag's font. */
void RichTextLabel::LineShaper::finish() {
	if (last_item != nullptr) {
		const SpanFont font = label._find_tag_font(last_item, base);
		line.text_buf->add_string(String::chr(0x200B), font.font, font.size, label._find_language(last_item), last_item->rid);
		line.last_line = true;
		text += "\n";
	}

	const TextSystem::StructuredTextParser parser = label._find_stt(line.from);
	line.text_buf->set_bidi_override(label.structured_text_parser(parser, label.st_args, text));
	if (line.text_buf_disp.is_valid()) {
		line.text_buf_disp->set_bidi_override(label.structured_text_parser(parser, label.st_args, shown_text));
	}
}

float RichTextLabel::LineShaper::run(int &io_char_offset) {
	begin(io_char_offset);
	place_text_buffer();
	shape_items();
	finish();

	io_char_offset = line.char_offset + line.char_count;
	line.offset.y = box.top;
	return label._calculate_line_vertical_offset(line);
}

float RichTextLabel::_shape_line(const LineBox &in_box, const SpanFont &in_base, int &io_char_offset) {
	RETURN_VALUE_IF_NULL(in_box.frame, in_box.top);
	RETURN_VALUE_IF(in_box.line < 0 || in_box.line >= (int)in_box.frame->lines.size(), in_box.top);

	Line &line = in_box.frame->lines[in_box.line];
	MutexLock lock(line.text_buf->get_mutex());
	LineShaper shaper(*this, in_box, in_base, line);
	return shaper.run(io_char_offset);
}

BitField<TextSystem::LineBreakFlag> RichTextLabel::_get_line_break_flags() const {
	BitField<TextSystem::LineBreakFlag> flags = TextSystem::BREAK_MANDATORY;
	switch (autowrap_mode) {
		case TextSystem::AUTOWRAP_WORD_SMART:
			flags = TextSystem::BREAK_WORD_BOUND | TextSystem::BREAK_ADAPTIVE | TextSystem::BREAK_MANDATORY;
			break;
		case TextSystem::AUTOWRAP_WORD:
			flags = TextSystem::BREAK_WORD_BOUND | TextSystem::BREAK_MANDATORY;
			break;
		case TextSystem::AUTOWRAP_ARBITRARY:
			flags = TextSystem::BREAK_GRAPHEME_BOUND | TextSystem::BREAK_MANDATORY;
			break;
		case TextSystem::AUTOWRAP_OFF:
			break;
	}
	return flags | autowrap_flags_trim;
}

RichTextLabel::Item *RichTextLabel::_get_next_line_start(const ItemFrame *in_frame, int in_line) {
	const bool has_next = in_line + 1 < (int)in_frame->lines.size();
	return has_next ? in_frame->lines[in_line + 1].from : nullptr;
}

/* A tab stop is the width of a tab_size run of spaces, and never under one pixel. */
void RichTextLabel::_align_tabs(const Ref<TextParagraph> &io_text, const PackedFloat32Array &in_tab_stops, const SpanFont &in_base) const {
	if (!in_tab_stops.is_empty()) {
		io_text->tab_align(in_tab_stops);
	} else if (tab_size > 0) {
		const float space_width = in_base.font->get_char_size(' ', in_base.size).width + in_base.font->get_spacing(TextSystem::SPACING_SPACE);
		io_text->tab_align({ MAX(1, tab_size * space_width) });
	}
}

/* The partly shown copy of a paragraph measures a tab by the glyph of a space
 * alone, without its spacing and without a one pixel minimum. */
void RichTextLabel::_align_shown_tabs(const Ref<TextParagraph> &io_text, const PackedFloat32Array &in_tab_stops, const SpanFont &in_base) const {
	if (!in_tab_stops.is_empty()) {
		io_text->tab_align(in_tab_stops);
	} else if (tab_size > 0) {
		io_text->tab_align({ float(tab_size * in_base.font->get_char_size(' ', in_base.size).width) });
	}
}

bool RichTextLabel::_is_relatively_sized(const ItemImage &in_image) {
	const auto is_relative = [](ImageUnit in_unit) {
		return in_unit == IMAGE_UNIT_PERCENT || in_unit == IMAGE_UNIT_EM;
	};
	return is_relative(in_image.width_unit) || is_relative(in_image.height_unit);
}

/* The size an inline image is shaped at. Percent and em sizes follow the width
 * of the line and the font size. */
Size2 RichTextLabel::_get_inline_image_size(ItemImage *in_image, int in_line_width, int in_base_font_size) {
	if (!_is_relatively_sized(*in_image)) {
		return in_image->size;
	}
	const Size2 requested = _get_item_image_final_size(in_image, in_line_width, in_base_font_size);
	return _get_image_size(in_image->image, requested.width, requested.height, in_image->region);
}

Size2 RichTextLabel::_get_item_image_final_size(ItemImage *in_img, float in_orig_width, float in_base_font_size) {
	/* An em is the font size of the nearest size tag. With resize to fit on, that size is scaled like the text. */
	float em = in_base_font_size;
	if (const ItemFontSize *size_tag = _find_font_size(in_img)) {
		em = size_tag->font_size;
		if (resize_font_to_fit && theme_cache.normal_font_size > 0 && em != in_base_font_size) {
			em = MAX(1, em * in_base_font_size / theme_cache.normal_font_size);
		}
	}

	/* A percent height is a share of the line width, like a percent width. */
	const auto resolve = [&](ImageUnit in_unit, float in_requested, float in_pixels) {
		switch (in_unit) {
			case IMAGE_UNIT_PERCENT:
				return in_orig_width * in_requested / 100.f;
			case IMAGE_UNIT_EM:
				return em * in_requested;
			case IMAGE_UNIT_PIXEL:
				break;
		}
		return in_pixels;
	};
	Size2 size(in_img->rq_size);
	size.width = resolve(in_img->width_unit, in_img->rq_size.width, size.width);
	size.height = resolve(in_img->height_unit, in_img->rq_size.height, size.height);
	return size;
}

void RichTextLabel::_resize_inline_object(Line &io_line, const RID &in_key, const Size2 &in_size, InlineAlignment in_align, float in_baseline) {
	io_line.text_buf->resize_object(in_key, in_size, in_align, in_baseline);
	if (io_line.text_buf_disp.is_valid() && io_line.text_buf_disp->has_object(in_key)) {
		io_line.text_buf_disp->resize_object(in_key, in_size, in_align, in_baseline);
	}
}

/* The baseline of the row a table lines up with, or zero when it has none. */
float RichTextLabel::_get_table_baseline(const ItemTable &in_table) const {
	const int row_count = in_table.rows_baseline.size();
	const int row = in_table.align_to_row < 0 ? row_count - 1 : in_table.align_to_row;
	return (row_count != 0 && row < row_count) ? Math::round(in_table.rows_baseline[row]) : 0.0f;
}

void RichTextLabel::_resize_table_object(Line &io_line, ItemTable *in_table) {
	const Size2 size(in_table->total_width, in_table->total_height);
	_resize_inline_object(io_line, in_table->rid, size, in_table->inline_align, _get_table_baseline(*in_table));
}

/* Fits an already shaped paragraph to a new width. Its text is not shaped again. */
float RichTextLabel::_resize_line(const LineBox &in_box, const SpanFont &in_base) {
	RETURN_VALUE_IF_NULL(in_box.frame, in_box.top);
	RETURN_VALUE_IF(in_box.line < 0 || in_box.line >= (int)in_box.frame->lines.size(), in_box.top);

	Line &line = in_box.frame->lines[in_box.line];
	MutexLock lock(line.text_buf->get_mutex());

	line.indent = _find_margin(line.from, in_base.font, in_base.size) + line.prefix_width;
	line.offset.x = line.indent;
	const PackedFloat32Array tab_stops = _find_tab_stops(line.from);
	line.text_buf->set_width(in_box.width - line.offset.x);
	_align_tabs(line.text_buf, tab_stops, in_base);
	if (line.text_buf_disp.is_valid()) {
		line.text_buf_disp->set_width(in_box.width - line.offset.x);
		_align_shown_tabs(line.text_buf_disp, tab_stops, in_base);
	}

	Item *next_line_start = _get_next_line_start(in_box.frame, in_box.line);
	for (Item *item = line.from; item != nullptr && item != next_line_start; item = _get_next_item(item)) {
		if (item->type == ITEM_IMAGE && _is_relatively_sized(*static_cast<ItemImage *>(item))) {
			ItemImage *image = static_cast<ItemImage *>(item);
			_resize_inline_object(line, image->rid, _get_inline_image_size(image, in_box.width, in_base.size), image->inline_align, 0);
		} else if (item->type == ITEM_TABLE) {
			ItemTable *table = static_cast<ItemTable *>(item);
			const int available_width = in_box.width - line.offset.x - theme_cache.table_h_separation * (int)table->columns.size();
			for (ItemTable::Column &column : table->columns) {
				column.width = 0;
			}
			_update_table_column_width(table, available_width);
			_resize_table_cells(table, in_base);
			_update_table_size(table);
			_resize_table_object(line, table);
		}
	}

	line.offset.y = in_box.top;
	return _calculate_line_vertical_offset(line);
}
