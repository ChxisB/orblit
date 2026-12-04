/**************************************************************************/
/*  rich_text_label_hit_test.cpp                                          */

#include "scene/resources/font.h"
#include "scene/resources/text_paragraph.h"
#include "scene/resources/texture.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/scroll_bar.h"
#include "systems/text/text_system.h"

/* Finds what lies under a point inside one paragraph: the item, the wrapped
 * line and the character. Tables are searched cell by cell. */
struct RichTextLabel::ClickFinder final {
	RichTextLabel &label;
	const LinePlacement &place;
	const ClickQuery &query;
	ClickResult &result;
	Line &line;
	bool is_rtl = false;
	bool layout_rtl = false;
	Ref<TextParagraph> text;

	/* The pen of the current wrapped line. */
	Vector2 off;
	RID rid;
	Array objects;

	bool line_clicked = false;
	float text_rect_begin = 0.0;
	int char_pos = -1;
	bool char_clicked = false;

	/* A hit inside a table cell wins over the text of the paragraph around it. */
	bool table_hit = false;
	Vector2i table_range;
	ClickResult table_result;

	ClickFinder(RichTextLabel &in_label, const LinePlacement &in_place, const ClickQuery &in_query, ClickResult &out_result) :
			label(in_label),
			place(in_place),
			query(in_query),
			result(out_result),
			line(in_place.frame->lines[in_place.line]) {
		is_rtl = line.text_buf->get_direction() == TextSystem::DIRECTION_RTL;
		layout_rtl = label.is_layout_rtl();
		text = line.text_buf_disp.is_valid() ? line.text_buf_disp : line.text_buf;
		table_result.line = -1;
		table_result.character = -1;
	}

	void run() {
		for (int sub = 0; sub < text->get_line_count(); sub++) {
			rid = text->get_line_rid(sub);
			off.x = label._align_line_x(label._get_line_origin_x(place.frame, line, place.width, text->get_width()), *text.ptr(), is_rtl, text->get_width(), TS->shaped_text_get_width(rid));
			off.x = label._shift_for_dropcap(off.x, *text.ptr(), sub, is_rtl);
			off.y += TS->shaped_text_get_ascent(rid);

			objects = TS->shaped_text_get_objects(rid);
			for (int i = 0; i < objects.size(); i++) {
				find_in_table_object(objects[i]);
			}
			const Rect2 rect = line_rect();
			if (query.point.y >= rect.position.y && query.point.y <= rect.position.y + rect.size.y) {
				find_in_text(rect);
			}
			if (table_hit_wins()) {
				copy_table_result();
				return;
			}
			if (sub == text->get_line_count() - 1) {
				off.y += TS->shaped_text_get_descent(rid) + label.theme_cache.paragraph_separation;
			}
			off.y += TS->shaped_text_get_descent(rid) + label.theme_cache.line_separation + place.vsep;
		}
		if (line_clicked) {
			report_line_hit();
		}
	}

	Rect2 line_rect() const {
		Rect2 rect = Rect2(place.offset + off - Vector2(0, TS->shaped_text_get_ascent(rid)), TS->shaped_text_get_size(rid) + place.frame->padding.size);
		rect.size.y += query.extra_line_height;
		return rect;
	}

	/* The table wins when the clicked character lies inside it, or when no character was hit at all. */
	bool table_hit_wins() const {
		if (!table_hit) {
			return false;
		}
		const int absolute_char = char_pos + line.char_offset;
		return (absolute_char >= table_range.x && absolute_char <= table_range.y) || !char_clicked;
	}

	void copy_table_result() {
		result.frame = table_result.frame;
		result.line = table_result.line;
		result.item = table_result.item;
		result.character = table_result.character;
	}

	void find_in_table_object(const RID &in_object) {
		Item *object_item = items.get_or_null(in_object);
		if (object_item == nullptr || object_item->type != ITEM_TABLE) {
			return;
		}
		Rect2 rect = TS->shaped_text_get_object_rect(rid, in_object);
		rect.position += place.offset + off;
		if (query.point.y < rect.position.y || query.point.y > rect.position.y + rect.size.y) {
			return;
		}
		ItemTable *table = static_cast<ItemTable *>(object_item);
		int index = 0;
		for (Item *child : table->subitems) {
			ItemFrame *cell = static_cast<ItemFrame *>(child);
			if (cell_box(table, cell, index, rect).has_point(query.point)) {
				find_in_cell(table, cell, rect);
			}
			index++;
		}
	}

	/* The hit area of a cell. The last column reaches to the edge of the label. */
	Rect2 cell_box(ItemTable *in_table, ItemFrame *in_cell, int in_index, const Rect2 &in_table_rect) {
		const int column_count = in_table->columns.size();
		const int column = in_index % column_count;
		const int row = in_index / column_count;
		if (in_cell->lines.size() == 0 || row >= (int)in_table->rows.size()) {
			return Rect2(-1, -1, 0, 0);
		}
		Vector2 cell_start = in_cell->lines[0].offset;
		if (is_rtl) {
			cell_start.x = in_table_rect.size.width - in_table->columns[column].width - cell_start.x;
		}
		/* Both axes use the horizontal separation. */
		const Vector2 half_gap = Vector2(label.theme_cache.table_h_separation * 0.5, label.theme_cache.table_h_separation * 0.5).floor();
		Rect2 box = Rect2(in_table_rect.position + cell_start - in_cell->padding.position - half_gap, Size2(in_table->columns[column].width + label.theme_cache.table_h_separation, in_table->rows[row] + label.theme_cache.table_v_separation) + in_cell->padding.position + in_cell->padding.size);
		if (column == column_count - 1) {
			if (is_rtl) {
				box.size.x = box.position.x + box.size.x;
				box.position.x = 0;
			} else {
				box.size.x = label.get_size().x;
			}
		}
		return box;
	}

	void find_in_cell(ItemTable *in_table, ItemFrame *in_cell, const Rect2 &in_table_rect) {
		for (int j = 0; j < (int)in_cell->lines.size(); j++) {
			const LinePlacement inner = { in_cell, j, in_table_rect.position + Vector2(0.0, in_cell->lines[j].offset.y), int(in_table_rect.size.x), 0 };
			const ClickQuery inner_query = { query.point, query.meta, float(label.theme_cache.table_v_separation) };
			label._find_click_in_line(inner, inner_query, table_result);
			if (table_result.frame && table_result.item) {
				table_range = character_range_of(in_table);
				table_hit = true;
			}
		}
	}

	static Vector2i character_range_of(ItemTable *in_table) {
		Vector2i range = Vector2i(INT32_MAX, 0);
		for (Item *child : in_table->subitems) {
			const ItemFrame *cell = static_cast<ItemFrame *>(child);
			for (int k = 0; k < (int)cell->lines.size(); k++) {
				range.x = MIN(range.x, cell->lines[k].char_offset);
				range.y = MAX(range.y, cell->lines[k].char_offset + cell->lines[k].char_count);
			}
		}
		return range;
	}

	/* Called when the point is inside the vertical span of a wrapped line. */
	void find_in_text(const Rect2 &in_rect) {
		if (!query.meta) {
			char_pos = is_rtl ? TS->shaped_text_get_range(rid).y : TS->shaped_text_get_range(rid).x;
		}
		const bool on_text_side = (!is_rtl && query.point.x >= in_rect.position.x) || (is_rtl && query.point.x <= in_rect.position.x + in_rect.size.x);
		if (on_text_side) {
			if (query.meta) {
				find_meta_glyph(in_rect);
			} else {
				find_character(in_rect);
			}
		}
		line_clicked = true;
		text_rect_begin = is_rtl ? in_rect.position.x + in_rect.size.x : in_rect.position.x;
	}

	void find_character(const Rect2 &in_rect) {
		const int position = TS->shaped_text_hit_test_position(rid, query.point.x - in_rect.position.x);
		if (position != -1) {
			char_pos = TS->shaped_text_closest_character_pos(rid, position);
			char_clicked = true;
		}
	}

	/* Meta links only count when the point is on a glyph, an object or a hex box and not beside it. */
	void find_meta_glyph(const Rect2 &in_rect) {
		const int64_t glyph_index = TS->shaped_text_hit_test_grapheme(rid, query.point.x - in_rect.position.x);
		if (glyph_index < 0) {
			return;
		}
		const float baseline_y = in_rect.position.y + TS->shaped_text_get_ascent(rid);
		const Glyph &glyph = TS->shaped_text_get_glyphs(rid)[glyph_index];
		bool inside = false;
		if (glyph.flags & TextSystem::GRAPHEME_IS_EMBEDDED_OBJECT) {
			inside = inside_embedded_object(glyph_index, in_rect);
		} else if (glyph.font_rid != RID()) {
			const float ascent = TS->font_get_ascent(glyph.font_rid, glyph.font_size);
			const float descent = TS->font_get_descent(glyph.font_rid, glyph.font_size);
			inside = query.point.y >= baseline_y - ascent && query.point.y <= baseline_y + descent;
		} else if (!(glyph.flags & TextSystem::GRAPHEME_IS_VIRTUAL)) {
			const Vector2 box_size = TS->get_hex_code_box_size(glyph.font_size, glyph.index);
			inside = query.point.y >= baseline_y - box_size.y * 0.85 && query.point.y <= baseline_y + box_size.y * 0.15;
		}
		if (inside) {
			char_pos = glyph.start;
			char_clicked = true;
		}
	}

	bool inside_embedded_object(int64_t in_glyph_index, const Rect2 &in_line_rect) {
		for (int i = 0; i < objects.size(); i++) {
			if (TS->shaped_text_get_object_glyph(rid, objects[i]) != in_glyph_index) {
				continue;
			}
			Rect2 object_rect = TS->shaped_text_get_object_rect(rid, objects[i]);
			object_rect.position += place.offset + off;
			Item *object_item = items.get_or_null(objects[i]);
			if (object_item && object_item->type == ITEM_IMAGE) {
				ItemImage *image = reinterpret_cast<ItemImage *>(object_item);
				if (image->pad && image->image.is_valid()) {
					/* The padding is worked out from the size of the whole line. */
					const Size2 padded_size = in_line_rect.size.min(image->image->get_size());
					object_rect.position += (in_line_rect.size - padded_size) / 2;
					object_rect.size = padded_size;
				}
			}
			return query.point.y >= object_rect.position.y && query.point.y <= object_rect.position.y + object_rect.size.y;
		}
		return false;
	}

	/* Reports the line that was hit. Without a character the click is left of the text, so it is matched to an indent level. */
	void report_line_hit() {
		const ItemFrame *frame = place.frame;
		Item *from = frame->lines[place.line].from;
		Item *to = (place.line + 1 < (int)frame->lines.size()) ? frame->lines[place.line + 1].from : nullptr;
		if (char_pos >= 0) {
			result.item = label._get_item_at_pos(from, to, char_pos);
		} else {
			result.item = find_indent_item(from);
		}
		result.frame = place.frame;
		result.line = place.line;
		result.character = char_pos;
	}

	/* The width of one indent step of an indent or list item, in the font that item uses. */
	float indent_step(Item *in_item) {
		int level = 1;
		if (in_item->type == ITEM_INDENT) {
			level = static_cast<ItemIndent *>(in_item)->level;
		} else if (in_item->type == ITEM_LIST) {
			level = static_cast<ItemList *>(in_item)->level;
		}
		Ref<Font> font = label.theme_cache.normal_font;
		int font_size = label.theme_cache.normal_font_size;
		ItemFont *font_item = label._find_font(in_item);
		if (font_item) {
			if (font_item->font.is_valid()) {
				font = font_item->font;
			}
			if (font_item->font_size > 0) {
				font_size = font_item->font_size;
			}
		}
		ItemFontSize *size_item = label._find_font_size(in_item);
		if (size_item && size_item->font_size > 0) {
			font_size = size_item->font_size;
		}
		return MAX(1, level * label.tab_size * (font->get_char_size(' ', font_size).width + font->get_spacing(TextSystem::SPACING_SPACE)));
	}

	/* Walks out through the indent levels until the click is right of (or, mirrored, left of) the level edge. */
	Item *find_indent_item(Item *in_from) {
		int stop = text_rect_begin;
		Item *found = label._find_indentable(in_from);
		while (found) {
			if (is_rtl) {
				stop += indent_step(found);
				if (stop > query.point.x) {
					break;
				}
			} else {
				stop -= indent_step(found);
				if (stop < query.point.x) {
					break;
				}
			}
			found = label._find_indentable(found->parent);
		}
		return found;
	}
};

void RichTextLabel::_find_click_in_line(const LinePlacement &in_place, const ClickQuery &in_query, ClickResult &io_result) {
	MutexLock lock(in_place.frame->lines[in_place.line].text_buf->get_mutex());
	ClickFinder finder(*this, in_place, in_query, io_result);
	finder.run();
}

void RichTextLabel::_find_click(const Point2i &in_click, bool in_meta, ClickResult &out_result) {
	out_result.item = nullptr;
	out_result.character = 0;
	out_result.outside = true;

	const Size2 size = get_size();
	const Rect2 text_rect = _get_text_rect();
	const int vofs = vscroll->get_value();
	const int to_line = main->first_invalid_line.load();
	int from_line = _find_first_line(0, to_line, vofs);
	const VerticalLayout layout = _get_vertical_layout(text_rect, from_line, to_line);

	const ClickQuery query = { in_click, in_meta, 0 };
	Point2 ofs = text_rect.get_position() + Vector2(0, layout.begin + main->lines[from_line].offset.y - vofs);
	while (ofs.y < size.height && from_line < to_line) {
		MutexLock lock(main->lines[from_line].text_buf->get_mutex());
		_find_click_in_line({ main, from_line, ofs, int(text_rect.size.x), layout.separation }, query, out_result);
		ofs.y += main->lines[from_line].text_buf->get_size().y + main->lines[from_line].text_buf->get_line_count() * (theme_cache.line_separation + layout.separation) + (theme_cache.paragraph_separation);
		/* A hover search only wants an item, so a line without one does not end it. */
		const bool found = out_result.item != nullptr || (!in_meta && out_result.frame != nullptr);
		if (found) {
			out_result.outside = false;
			return;
		}
		from_line++;
	}
}
