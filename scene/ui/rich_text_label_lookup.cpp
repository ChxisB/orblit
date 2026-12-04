/**************************************************************************/
/*  rich_text_label_lookup.cpp                                            */

#include "scene/resources/font.h"
#include "scene/ui/rich_text_label.h"
#include "systems/text/text_system.h"

/* A tag applies to everything inside it. Each lookup here walks from an item
 * up through its enclosing tags and takes the nearest one that matters. */

void RichTextLabel::_find_frame(Item *in_item, ItemFrame **out_frame, int *out_line_arg) {
	if (out_frame != nullptr) {
		*out_frame = nullptr;
	}
	if (out_line_arg != nullptr) {
		*out_line_arg = 0;
	}

	for (Item *item = in_item; item != nullptr; item = item->parent) {
		if (item->parent == nullptr || item->parent->type != ITEM_FRAME) {
			continue;
		}
		if (out_frame != nullptr) {
			*out_frame = static_cast<ItemFrame *>(item->parent);
		}
		if (out_line_arg != nullptr) {
			*out_line_arg = item->line;
		}
		return;
	}
}

RichTextLabel::Item *RichTextLabel::_find_indentable(Item *in_item) {
	for (Item *item = in_item; item != nullptr; item = item->parent) {
		if (item->type == ITEM_INDENT || item->type == ITEM_LIST) {
			return item;
		}
	}
	return nullptr;
}

bool RichTextLabel::_get_theme_font(DefaultFont in_kind, SpanFont &out_font) const {
	switch (in_kind) {
		case RTL_NORMAL_FONT:
			out_font = { theme_cache.normal_font, theme_cache.normal_font_size };
			return true;
		case RTL_BOLD_FONT:
			out_font = { theme_cache.bold_font, theme_cache.bold_font_size };
			return true;
		case RTL_ITALICS_FONT:
			out_font = { theme_cache.italics_font, theme_cache.italics_font_size };
			return true;
		case RTL_BOLD_ITALICS_FONT:
			out_font = { theme_cache.bold_italics_font, theme_cache.bold_italics_font_size };
			return true;
		case RTL_MONO_FONT:
			out_font = { theme_cache.mono_font, theme_cache.mono_font_size };
			return true;
		case RTL_CUSTOM_FONT:
			break;
	}
	return false;
}

/* A font tag that asks for a theme font follows the theme, so a theme change
 * reaches text that is already added. */
void RichTextLabel::_refresh_themed_font(ItemFont &io_font_item) const {
	SpanFont themed;
	if (!_get_theme_font(io_font_item.def_font, themed)) {
		return;
	}

	if (io_font_item.variation) {
		const Ref<FontVariation> variation = io_font_item.font;
		if (variation.is_valid()) {
			variation->set_base_font(themed.font);
		}
	} else {
		io_font_item.font = themed.font;
	}
	if (io_font_item.def_size) {
		io_font_item.font_size = themed.size;
	}
}

RichTextLabel::ItemFont *RichTextLabel::_find_font(Item *in_item) {
	ItemFont *font_item = _nearest_tag<ItemFont>(in_item, ITEM_FONT);
	if (font_item != nullptr) {
		_refresh_themed_font(*font_item);
	}
	return font_item;
}

RichTextLabel::ItemFontSize *RichTextLabel::_find_font_size(Item *in_item) {
	return _nearest_tag<ItemFontSize>(in_item, ITEM_FONT_SIZE);
}

int RichTextLabel::_apply_size_tag(Item *in_item, int in_size) {
	const ItemFontSize *size_tag = _find_font_size(in_item);
	return (size_tag != nullptr && size_tag->font_size > 0) ? size_tag->font_size : in_size;
}

RichTextLabel::SpanFont RichTextLabel::_find_tag_font(Item *in_item, const SpanFont &in_base) {
	SpanFont result = in_base;
	const ItemFont *font_tag = _find_font(in_item);
	if (font_tag != nullptr) {
		if (font_tag->font.is_valid()) {
			result.font = font_tag->font;
		}
		if (font_tag->font_size > 0) {
			result.size = font_tag->font_size;
		}
	}
	result.size = _apply_size_tag(in_item, result.size);
	return result;
}

RichTextLabel::SpanFont RichTextLabel::_find_text_font(Item *in_item, const SpanFont &in_base) {
	SpanFont result = in_base;
	const ItemFont *font_tag = _find_font(in_item);
	if (font_tag != nullptr) {
		if (font_tag->font.is_valid()) {
			result.font = font_tag->font;
		}
		/* A font tag sized by the theme leaves the size the line was laid out with. */
		if (font_tag->font_size > 0 && !font_tag->def_size) {
			result.size = font_tag->font_size;
		}
	}
	result.size = _fit_font_size(_apply_size_tag(in_item, result.size), in_base.size);
	return result;
}

int RichTextLabel::_fit_font_size(int in_size, int in_base_size) const {
	if (!resize_font_to_fit || theme_cache.normal_font_size <= 0 || in_size == in_base_size) {
		return in_size;
	}
	return MAX(1, in_size * in_base_size / theme_cache.normal_font_size);
}

int RichTextLabel::_find_outline_size(Item *in_item, int in_default) {
	const ItemOutlineSize *tag = _nearest_tag<ItemOutlineSize>(in_item, ITEM_OUTLINE_SIZE);
	return tag != nullptr ? tag->outline_size : in_default;
}

RichTextLabel::ItemDropcap *RichTextLabel::_find_dc_item(Item *in_item) {
	return _nearest_tag<ItemDropcap>(in_item, ITEM_DROPCAP);
}

RichTextLabel::ItemList *RichTextLabel::_find_list_item(Item *in_item) {
	return _nearest_tag<ItemList>(in_item, ITEM_LIST);
}

/* The row of a list that holds the inner item, counted from 1. */
int RichTextLabel::_get_list_row_index(ItemList *in_list, const Item *in_inner_item) {
	ItemFrame *frame = nullptr;
	_find_frame(in_list, &frame, nullptr);

	int row_index = 1;
	if (frame == nullptr) {
		return row_index;
	}
	for (int i = in_list->line + 1; i < (int)frame->lines.size() && i <= in_inner_item->line; i++) {
		if (_find_list_item(frame->lines[i].from) == in_list) {
			row_index++;
		}
	}
	return row_index;
}

void RichTextLabel::_find_list(Item *in_item, ListNesting &out_nesting) {
	const Item *inner_item = in_item;
	for (Item *item = in_item; item != nullptr; item = item->parent) {
		if (item->type != ITEM_LIST) {
			continue;
		}
		ItemList *list = static_cast<ItemList *>(item);
		out_nesting.index.push_back(_get_list_row_index(list, inner_item));
		out_nesting.items.push_back(list);
		inner_item = item;
	}
}

/* An indent or list that opens as the first child of a line's start item also
 * applies to that line. The walk for the margin starts at the innermost one. */
RichTextLabel::Item *RichTextLabel::_find_innermost_leading_indent(Item *in_item) {
	Item *item = in_item;
	while (item != nullptr && !item->subitems.is_empty()) {
		Item *first_child = item->subitems.front()->get();
		if (first_child == nullptr || (first_child->type != ITEM_INDENT && first_child->type != ITEM_LIST)) {
			break;
		}
		item = first_child;
	}
	return item;
}

float RichTextLabel::_get_indent_width(Item *in_tag, int in_level, const SpanFont &in_base) {
	const SpanFont tag_font = _find_tag_font(in_tag, in_base);
	const float space_width = tag_font.font->get_char_size(' ', tag_font.size).width + tag_font.font->get_spacing(TextSystem::SPACING_SPACE);
	return MAX(1.0f, in_level * tab_size * space_width);
}

int RichTextLabel::_find_margin(Item *in_item, const Ref<Font> &in_base_font, int in_base_font_size) {
	if (tab_size <= 0) {
		return 0;
	}

	const SpanFont base = { in_base_font, in_base_font_size };
	float margin = 0.0;
	for (Item *item = _find_innermost_leading_indent(in_item); item != nullptr && item->type != ITEM_FRAME; item = item->parent) {
		if (item->type == ITEM_INDENT) {
			margin += _get_indent_width(item, static_cast<ItemIndent *>(item)->level, base);
		} else if (item->type == ITEM_LIST) {
			margin += _get_indent_width(item, static_cast<ItemList *>(item)->level, base);
		}
	}
	return margin;
}

BitField<TextSystem::JustificationFlag> RichTextLabel::_find_jst_flags(Item *in_item) {
	const ItemParagraph *paragraph = _nearest_tag<ItemParagraph>(in_item, ITEM_PARAGRAPH);
	return paragraph != nullptr ? paragraph->jst_flags : default_jst_flags;
}

PackedFloat32Array RichTextLabel::_find_tab_stops(Item *in_item) {
	const ItemParagraph *paragraph = _nearest_tag<ItemParagraph>(in_item, ITEM_PARAGRAPH);
	return paragraph != nullptr ? paragraph->tab_stops : default_tab_stops;
}

HorizontalAlignment RichTextLabel::_find_alignment(Item *in_item) {
	const ItemParagraph *paragraph = _nearest_tag<ItemParagraph>(in_item, ITEM_PARAGRAPH);
	return paragraph != nullptr ? paragraph->alignment : default_alignment;
}

TextSystem::StructuredTextParser RichTextLabel::_find_stt(Item *in_item) {
	const ItemParagraph *paragraph = _nearest_tag<ItemParagraph>(in_item, ITEM_PARAGRAPH);
	return paragraph != nullptr ? paragraph->st_parser : st_parser;
}

/* Only a paragraph that sets a direction decides it. One that inherits leaves
 * the choice to the tags around it and then to the label. */
TextSystem::Direction RichTextLabel::_find_direction(Item *in_item) {
	for (Item *item = in_item; item != nullptr; item = item->parent) {
		if (item->type != ITEM_PARAGRAPH) {
			continue;
		}
		const ItemParagraph *paragraph = static_cast<ItemParagraph *>(item);
		if (paragraph->direction != Control::TEXT_DIRECTION_INHERITED) {
			return (TextSystem::Direction)paragraph->direction;
		}
	}

	if (text_direction == Control::TEXT_DIRECTION_INHERITED) {
		return is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR;
	}
	return (TextSystem::Direction)text_direction;
}

String RichTextLabel::_find_language(Item *in_item) {
	const auto or_locale = [this](const String &in_language) {
		return in_language.is_empty() ? _get_locale() : in_language;
	};

	for (Item *item = in_item; item != nullptr; item = item->parent) {
		if (item->type == ITEM_LANGUAGE) {
			return or_locale(static_cast<ItemLanguage *>(item)->language);
		}
		if (item->type == ITEM_PARAGRAPH) {
			return or_locale(static_cast<ItemParagraph *>(item)->language);
		}
	}
	return or_locale(language);
}

Color RichTextLabel::_find_color(Item *in_item, const Color &in_default_color) {
	const ItemColor *tag = _nearest_tag<ItemColor>(in_item, ITEM_COLOR);
	return tag != nullptr ? tag->color : in_default_color;
}

Color RichTextLabel::_find_outline_color(Item *in_item, const Color &in_default_color) {
	const ItemOutlineColor *tag = _nearest_tag<ItemOutlineColor>(in_item, ITEM_OUTLINE_COLOR);
	return tag != nullptr ? tag->color : in_default_color;
}

Color RichTextLabel::_find_bgcolor(Item *in_item) {
	const ItemBGColor *tag = _nearest_tag<ItemBGColor>(in_item, ITEM_BGCOLOR);
	return tag != nullptr ? tag->color : Color(0, 0, 0, 0);
}

Color RichTextLabel::_find_fgcolor(Item *in_item) {
	const ItemFGColor *tag = _nearest_tag<ItemFGColor>(in_item, ITEM_FGCOLOR);
	return tag != nullptr ? tag->color : Color(0, 0, 0, 0);
}

bool RichTextLabel::_find_underline(Item *in_item, Color *out_color_arg) {
	const ItemUnderline *tag = _nearest_tag<ItemUnderline>(in_item, ITEM_UNDERLINE);
	if (tag != nullptr && out_color_arg != nullptr) {
		*out_color_arg = tag->color;
	}
	return tag != nullptr;
}

bool RichTextLabel::_find_strikethrough(Item *in_item, Color *out_color_arg) {
	const ItemStrikethrough *tag = _nearest_tag<ItemStrikethrough>(in_item, ITEM_STRIKETHROUGH);
	if (tag != nullptr && out_color_arg != nullptr) {
		*out_color_arg = tag->color;
	}
	return tag != nullptr;
}

bool RichTextLabel::_find_meta(Item *in_item, Variant *out_meta, ItemMeta **out_item) {
	ItemMeta *tag = _nearest_tag<ItemMeta>(in_item, ITEM_META);
	if (tag != nullptr && out_meta != nullptr) {
		*out_meta = tag->meta;
	}
	if (tag != nullptr && out_item != nullptr) {
		*out_item = tag;
	}
	return tag != nullptr;
}

bool RichTextLabel::_find_hint(Item *in_item, String *out_description) {
	const ItemHint *tag = _nearest_tag<ItemHint>(in_item, ITEM_HINT);
	if (tag != nullptr && out_description != nullptr) {
		*out_description = tag->description;
	}
	return tag != nullptr;
}

bool RichTextLabel::_is_effect_item(const Item &in_item) {
	switch (in_item.type) {
		case ITEM_CUSTOMFX:
		case ITEM_SHAKE:
		case ITEM_WAVE:
		case ITEM_TORNADO:
		case ITEM_RAINBOW:
		case ITEM_PULSE:
			return true;
		default:
			return false;
	}
}

/* Collects the effects that change glyph positions or colors, innermost first. */
void RichTextLabel::_fetch_item_fx_stack(Item *in_item, Vector<ItemFX *> &out_stack) {
	for (Item *item = in_item; item != nullptr; item = item->parent) {
		if (_is_effect_item(*item)) {
			out_stack.push_back(static_cast<ItemFX *>(item));
		}
	}
}

/* True when `in_from` or an item below it, other than `in_to`, holds content
 * or layout. Font, size, color, underline, strikethrough and indent tags only
 * style the text, so they count through what they contain. */
bool RichTextLabel::_find_layout_subitem(Item *in_from, Item *in_to) {
	if (in_from == nullptr || in_from == in_to) {
		return false;
	}

	switch (in_from->type) {
		case ITEM_FONT:
		case ITEM_FONT_SIZE:
		case ITEM_COLOR:
		case ITEM_UNDERLINE:
		case ITEM_STRIKETHROUGH:
		case ITEM_INDENT:
			break;
		default:
			return true;
	}

	for (Item *child : in_from->subitems) {
		if (_find_layout_subitem(child, in_to)) {
			return true;
		}
	}
	return false;
}
