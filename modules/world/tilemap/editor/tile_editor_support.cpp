/**************************************************************************/
/*  tile_editor_support.cpp                                               */

#include "tile_editor_support.h"

#include "tile_set_editor.h"

#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"

namespace TileEditorSupport {

Color grid_color() {
	return GET_EDITOR_SETTING("editors/tiles_editor/grid_color");
}

Color selection_color() {
	const Color grid = grid_color();
	return Color::from_hsv(Math::fposmod(grid.get_h() + 0.5, 1.0), grid.get_s(), grid.get_v(), 1.0);
}

Color marker_color(bool in_selected) {
	return in_selected ? selection_color() : Color(1.0, 1.0, 1.0);
}

TileMapCell atlas_cell(const Vector2i &in_coords, int in_alternative) {
	return TileMapCell(0, in_coords, in_alternative);
}

String property_path(const Vector2i &in_coords, int in_alternative, const String &in_suffix) {
	return vformat("%d:%d/%d/%s", in_coords.x, in_coords.y, in_alternative, in_suffix);
}

void add_property_undo(TileSetAtlasSource *in_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value, const String &in_suffix) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	for (const KeyValue<TileMapCell, Variant> &entry : in_previous_values) {
		const String path = property_path(entry.key.get_atlas_coords(), entry.key.alternative_tile, in_suffix);
		undo_redo->add_undo_property(in_source, path, entry.value);
		undo_redo->add_do_property(in_source, path, in_new_value);
	}
}

Vector2i marker_position(const Rect2i &in_region, const TileData *in_tile_data) {
	return in_region.get_center() + in_tile_data->get_texture_origin();
}

AlternativeAt alternative_at(const TileAtlasView *in_view, const Vector2 &in_position) {
	const Vector3i tile = in_view->get_alternative_tile_at_pos(in_position);
	return { Vector2i(tile.x, tile.y), tile.z };
}

Rect2i dragged_rect(const TileAtlasView *in_view, const Vector2 &in_from, const Vector2 &in_to) {
	Rect2i rect;
	rect.set_position(in_view->get_atlas_tile_coords_at_pos(in_from, true));
	rect.set_end(in_view->get_atlas_tile_coords_at_pos(in_to, true));
	return rect.abs();
}

void draw_rect_selection(CanvasItem *in_canvas_item, const Transform2D &in_transform, TileAtlasView *in_view, TileSetAtlasSource *in_source, const Vector2 &in_drag_start) {
	const Vector2 mouse = in_transform.affine_inverse().xform(in_canvas_item->get_local_mouse_position());
	const Rect2i rect = dragged_rect(in_view, in_drag_start, mouse);
	const Color outline_color = selection_color();

	in_canvas_item->draw_set_transform_matrix(in_transform);
	for (const TileMapCell &cell : cells_in_rect(in_source, rect, [](const Vector2i &) { return true; })) {
		in_canvas_item->draw_rect(in_source->get_tile_texture_region(cell.get_atlas_coords()), outline_color, false);
	}
	in_canvas_item->draw_set_transform_matrix(Transform2D());
}

void draw_position_icon(CanvasItem *in_canvas_item, const Transform2D &in_transform, const Vector2 &in_position, const Color &in_color) {
	const Ref<Texture2D> icon = TileSetEditor::get_singleton()->get_editor_theme_icon(CACHED_NAME("EditorPosition"));
	in_canvas_item->draw_texture(icon, in_transform.xform(in_position) - icon->get_size() / 2, in_color);
}

void draw_tile_label(CanvasItem *in_canvas_item, const Point2 &in_anchor, const String &in_text, const Color &in_color, const LabelStyle &in_style) {
	TileSetEditor *editor = TileSetEditor::get_singleton();
	const Ref<Font> font = editor->get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts));
	const int font_size = editor->get_theme_font_size(CACHED_NAME("bold_size"), EditorStringName(EditorFonts));
	const Vector2 text_size = font->get_string_size(in_text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size);
	const Point2 origin = in_anchor + Vector2i(-text_size.x / 2, text_size.y / in_style.drop_divisor);

	in_canvas_item->draw_string_outline(font, origin, in_text, HORIZONTAL_ALIGNMENT_CENTER, text_size.x, font_size, in_style.outline_size, Color(0, 0, 0, 1));
	in_canvas_item->draw_string(font, origin, in_text, HORIZONTAL_ALIGNMENT_CENTER, text_size.x, font_size, in_color);
}

} // namespace TileEditorSupport
