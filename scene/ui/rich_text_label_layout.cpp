/**************************************************************************/
/*  rich_text_label_layout.cpp                                            */

#include "core/string/translation_system.h"
#include "scene/resources/font.h"
#include "scene/resources/text_line.h"
#include "scene/resources/text_paragraph.h"
#include "scene/ui/rich_text_label.h"
#include "systems/text/text_system.h"

namespace rich_text_layout {

/* One decimal digit in Roman numerals, written with the symbols of its place. */
String roman_digit(int in_digit, char32_t in_one, char32_t in_five, char32_t in_ten) {
	const String one = String::chr(in_one);
	if (in_digit == 9) {
		return one + String::chr(in_ten);
	}
	if (in_digit == 4) {
		return one + String::chr(in_five);
	}
	const String five = in_digit >= 5 ? String::chr(in_five) : String();
	return five + one.repeat(in_digit % 5);
}

} // namespace rich_text_layout

String RichTextLabel::_roman(int in_num, bool in_capitalize) const {
	using namespace rich_text_layout;

	if (in_num > 3999) {
		return "ERR";
	}
	const String numeral = String("M").repeat(in_num / 1000) +
			roman_digit((in_num % 1000) / 100, 'C', 'D', 'M') +
			roman_digit((in_num % 100) / 10, 'X', 'L', 'C') +
			roman_digit(in_num % 10, 'I', 'V', 'X');
	return in_capitalize ? numeral : numeral.to_lower();
}

/* Spreadsheet-style letters: a to z, then aa, ab and so on. */
String RichTextLabel::_letters(int in_num, bool in_capitalize) const {
	const char32_t first_letter = in_capitalize ? 'A' : 'a';
	String letters;
	for (uint64_t remaining = in_num; remaining > 0; remaining = (remaining - 1) / 26) {
		letters = String::chr(first_letter + (remaining - 1) % 26) + letters;
	}
	return letters;
}

/* The text before a list row, such as "2.1." for the first row of a list
 * inside the second row of another. Outer lists come first. A bulleted list
 * ends the number and takes its bullet when nothing outside it is numbered. */
String RichTextLabel::_get_prefix(Item *in_item, const ListNesting &in_nesting) {
	String prefix;
	bool numbered = false;
	for (int level = 0; level < in_nesting.items.size(); level++) {
		const ItemList *list = in_nesting.items[level];
		const int index = in_nesting.index[level];
		if (list->list_type == LIST_DOTS) {
			if (!numbered) {
				prefix = list->bullet;
			}
			break;
		}

		String number;
		switch (list->list_type) {
			case LIST_NUMBERS:
				number = itos(index);
				if (is_localizing_numeral_system()) {
					number = TranslationSystem::get_singleton()->format_number(number, _find_language(in_item));
				}
				numbered = true;
				break;
			case LIST_LETTERS:
				number = _letters(index, list->capitalize);
				numbered = true;
				break;
			case LIST_ROMAN:
				number = _roman(index, list->capitalize);
				numbered = true;
				break;
			default:
				break;
		}
		prefix = number + "." + prefix;
	}
	return prefix + " ";
}

/* Collects the formatting tags that apply to the text of one list row. The
 * prefix takes the same look. A row without text yet uses the tags that open
 * at the row's offset. */
void RichTextLabel::_collect_row_tags(ItemList *in_list, int in_row_char_ofs, Vector<Item *> &out_tags) {
	Vector<Item *> text_tags;
	Vector<Item *> leading_tags;
	bool has_text = false;

	for (Item *item = _get_next_item(in_list); item != nullptr && item->char_ofs <= in_row_char_ofs; item = _get_next_item(item)) {
		if (item->char_ofs != in_row_char_ofs) {
			continue;
		}
		if (item->type == ITEM_TEXT) {
			has_text = true;
			_collect_enclosing_format_tags(item, text_tags);
		} else if (formatting_items.has(item->type)) {
			leading_tags.push_back(item);
		}
	}
	out_tags = has_text ? text_tags : leading_tags;
}

/* The `parent` of an item is the tag around it, which can sit inside another
 * tag and so on. All of them style the item. */
void RichTextLabel::_collect_enclosing_format_tags(const Item *in_item, Vector<Item *> &out_tags) {
	for (Item *tag = in_item->parent; tag != nullptr && tag != main; tag = tag->parent) {
		if (formatting_items.has(tag->type)) {
			out_tags.push_back(tag);
		}
	}
}

/* A bold italic font wins over a plain bold or italic one when tags nest. */
void RichTextLabel::_prefer_prefix_font(ItemFont *in_candidate, ItemFont *&io_chosen) {
	ItemFont *font_item = _find_font(in_candidate);
	if (!font_item->font.is_valid()) {
		return;
	}
	const bool keeps_bold_italics = io_chosen != nullptr && io_chosen->def_font == RTL_BOLD_ITALICS_FONT && font_item->def_font != RTL_BOLD_ITALICS_FONT;
	if (!keeps_bold_italics) {
		io_chosen = font_item;
	}
}

/* Sets the colors of the prefix on the row and picks its font. A size tag
 * wins over the size of a font tag. */
void RichTextLabel::_style_list_prefix(const Vector<Item *> &in_tags, Line &io_row, SpanFont &io_font) {
	ItemFont *chosen_font = nullptr;
	int tagged_size = -1;
	for (Item *tag : in_tags) {
		switch (tag->type) {
			case ITEM_FONT:
				_prefer_prefix_font(static_cast<ItemFont *>(tag), chosen_font);
				if (chosen_font != nullptr && chosen_font->font_size > 0) {
					io_font.size = chosen_font->font_size;
				}
				break;
			case ITEM_FONT_SIZE:
				tagged_size = static_cast<ItemFontSize *>(tag)->font_size;
				break;
			case ITEM_COLOR:
				io_row.prefix_color = static_cast<ItemColor *>(tag)->color;
				break;
			case ITEM_OUTLINE_SIZE:
				io_row.prefix_outline_size = static_cast<ItemOutlineSize *>(tag)->outline_size;
				break;
			case ITEM_OUTLINE_COLOR:
				io_row.prefix_outline_color = static_cast<ItemOutlineColor *>(tag)->color;
				break;
			default:
				break;
		}
	}

	if (chosen_font != nullptr) {
		io_font.font = chosen_font->font;
	}
	if (tagged_size != -1) {
		io_font.size = tagged_size;
	}
}

void RichTextLabel::_shape_row_prefix(Line &io_row, const ListNesting &in_nesting, int in_base_font_size) {
	Vector<Item *> tags;
	_collect_row_tags(in_nesting.items[0], io_row.from->char_ofs, tags);

	SpanFont prefix_font = { theme_cache.normal_font, theme_cache.normal_font_size };
	_style_list_prefix(tags, io_row, prefix_font);
	prefix_font.size = _fit_font_size(prefix_font.size, in_base_font_size);

	io_row.text_prefix.instantiate();
	io_row.text_prefix->set_direction(_find_direction(io_row.from));
	io_row.text_prefix->add_string(_get_prefix(io_row.from, in_nesting), prefix_font.font, prefix_font.size);
}

/* Shapes the prefix of every row in the list, then records the widest one so
 * the rows of a list line up. */
void RichTextLabel::_shape_list_prefixes(const ListRun &in_run, ListNesting &io_nesting) {
	ItemList *list = io_nesting.items[0];
	list->max_width = 0;

	int row_number = 0;
	for (int i = in_run.first_line; i < (int)in_run.frame->lines.size(); i++) {
		Line &row = in_run.frame->lines[i];
		if (_find_list_item(row.from) != list) {
			continue;
		}
		io_nesting.index.write[0] = ++row_number;
		_shape_row_prefix(row, io_nesting, in_run.base_font_size);
		list->max_width = MAX(list->max_width, row.text_prefix->get_size().x);
	}
}

void RichTextLabel::_add_list_prefixes(ItemFrame *in_frame_arg, int in_line, Line &out_l_arg, int in_base_font_size) {
	ListNesting nesting;
	_find_list(out_l_arg.from, nesting);
	if (nesting.items.is_empty()) {
		return;
	}

	/* The first row of a list shapes all the prefixes of that list. */
	if (nesting.index[0] == 1) {
		_shape_list_prefixes({ in_frame_arg, in_line, in_base_font_size }, nesting);
	}
	out_l_arg.prefix_width = nesting.items[0]->max_width;
}

/* Points every span of a shaped text at the font that its tags now select. */
void RichTextLabel::_refresh_span_fonts(const RID &in_text, const SpanFont &in_base) {
	const int span_count = TS->shaped_get_span_count(in_text);
	for (int i = 0; i < span_count; i++) {
		Item *span_item = items.get_or_null(TS->shaped_get_span_meta(in_text, i));
		const SpanFont font = span_item != nullptr ? _find_text_font(span_item, in_base) : in_base;
		TS->shaped_set_span_update_font(in_text, i, font.font->get_rids(), font.size, font.font->get_opentype_features());
	}
}

void RichTextLabel::_update_table_line_fonts(ItemTable *in_table, const Ref<Font> &in_base_font, int in_base_font_size) {
	for (Item *child : in_table->subitems) {
		CONTINUE_IF(child->type != ITEM_FRAME); // Children should all be frames.
		ItemFrame *frame = static_cast<ItemFrame *>(child);
		for (int i = 0; i < (int)frame->lines.size(); i++) {
			_update_line_font(frame, i, in_base_font, in_base_font_size);
		}
	}
}

void RichTextLabel::_update_line_font(ItemFrame *in_frame_arg, int in_line, const Ref<Font> &in_base_font, int in_base_font_size) {
	RETURN_IF_NULL(in_frame_arg);
	RETURN_IF(in_line < 0 || in_line >= (int)in_frame_arg->lines.size());

	Line &line = in_frame_arg->lines[in_line];
	MutexLock lock(line.text_buf->get_mutex());

	const SpanFont base = { in_base_font, in_base_font_size };
	_add_list_prefixes(in_frame_arg, in_line, line, in_base_font_size);
	_refresh_span_fonts(line.text_buf->get_rid(), base);
	if (line.text_buf_disp.is_valid()) {
		_refresh_span_fonts(line.text_buf_disp->get_rid(), base);
	}

	Item *next_line_start = _get_next_line_start(in_frame_arg, in_line);
	for (Item *item = line.from; item != nullptr && item != next_line_start; item = _get_next_item(item)) {
		if (item->type == ITEM_TABLE) {
			_update_table_line_fonts(static_cast<ItemTable *>(item), in_base_font, in_base_font_size);
		}
	}
}
