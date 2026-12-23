/**************************************************************************/
/*  find_in_files_results_draw.cpp                                        */

#include "editor/editor_string_names.h"
#include "editor/script/find_in_files_results_panel.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/tree.h"
#include "systems/rendering/rendering_system.h"

// Weak enough to read the text through.
static constexpr float FIND_IN_FILES_HIGHLIGHT_ALPHA = 0.17;

void FindInFilesResultsPanel::_apply_theme() {
	new_tab_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
	results_display->add_theme_font_override(SCENE_NAME(font), get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts)));
	results_display->add_theme_font_size_override(SCENE_NAME(font_size), get_theme_font_size(CACHED_NAME("source_size"), EditorStringName(EditorFonts)));

	const Color file_color = results_display->get_theme_color(SCENE_NAME(font_color)) * Color(1, 1, 1, 0.67);
	const int column = with_replace ? 1 : 0;
	for (TreeItem *file_row = results_display->get_root()->get_first_child(); file_row; file_row = file_row->get_next()) {
		file_row->set_custom_color(0, file_color);
		_set_row_icons(file_row, 0);
		for (TreeItem *row = file_row->get_first_child(); row; row = row->get_next()) {
			_set_row_icons(row, column);
		}
	}

	colors.match = get_theme_color("accent_color", EditorStringName(Editor));
	colors.removed = get_theme_color("error_color", EditorStringName(Editor));
	colors.added = get_theme_color("success_color", EditorStringName(Editor));
	colors.text = get_theme_color(SCENE_NAME(font_color), Tree::get_static_class_name());
}

Vector<Rect2> FindInFilesResultsPanel::_column_rects(const Ref<TextParagraph> &p_text, const Rect2 &p_cell, Vector2i p_columns) const {
	Vector<Rect2> rects;
	for (const Vector2 &span : TS->shaped_text_get_selection(p_text->get_rid(), p_columns.x, p_columns.y)) {
		rects.push_back(Rect2(p_cell.position.x + span.x - 1, p_cell.position.y + 1 * EDSCALE, span.y - span.x + 2, p_cell.size.y - 2 * EDSCALE));
	}
	return rects;
}

// Marks the match. A replacement also strikes it out and marks the new text.
void FindInFilesResultsPanel::_draw_result_text(Object *p_row, const Rect2 &p_cell) {
	TreeItem *row = Object::cast_to<TreeItem>(p_row);
	if (!row) {
		return;
	}
	const HashMap<TreeItem *, Result>::Iterator found = matches.find(row);
	if (!found) {
		return;
	}
	const Ref<TextParagraph> text = row->_get_text_buf(with_replace ? 1 : 0);
	const RID canvas = row->get_tree()->get_custom_drawing_canvas_item();

	const int start = found->value.row.column;
	const int end = start + finder->get_search_text().length();
	for (const Rect2 &rect : _column_rects(text, p_cell, Vector2i(start, end))) {
		if (!with_replace) {
			_draw_outlined_rect(canvas, rect, colors.match);
			return;
		}
		_draw_outlined_rect(canvas, rect, colors.removed);
		const float middle = rect.get_center().y;
		RenderingSystem::get_singleton()->canvas_item_add_line(canvas, Vector2(rect.position.x, middle), Vector2(rect.get_end().x, middle), colors.text);
	}
	if (replace_text.is_empty()) {
		return;
	}
	for (const Rect2 &rect : _column_rects(text, p_cell, Vector2i(end, end + replace_text.length()))) {
		_draw_outlined_rect(canvas, rect, colors.added);
	}
}

void FindInFilesResultsPanel::_draw_outlined_rect(RID p_canvas_item, const Rect2 &p_rect, const Color &p_color) const {
	const Vector2 from = p_rect.position;
	const Vector2 to = p_rect.get_end();
	const PackedVector2Array outline = { from, Vector2(to.x, from.y), to, Vector2(from.x, to.y), from };
	const Color tint = Color(p_color, FIND_IN_FILES_HIGHLIGHT_ALPHA);
	RenderingSystem *rendering = RenderingSystem::get_singleton();
	rendering->canvas_item_add_polyline(p_canvas_item, outline, PackedColorArray{ tint }, 2.0);
	rendering->canvas_item_add_rect(p_canvas_item, p_rect, tint);
}
