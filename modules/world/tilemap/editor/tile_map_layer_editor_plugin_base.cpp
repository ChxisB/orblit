/**************************************************************************/
/*  tile_map_layer_editor_plugin_base.cpp                                 */

#include "../tile_map_layer.h"
#include "tile_map_layer_editor.h"

#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/themes/editor_scale.h"

void SwitchSeparator::set_vertical(bool in_vertical) {
	h_separator->set_visible(in_vertical);
	v_separator->set_visible(!in_vertical);
}

SwitchSeparator::SwitchSeparator() {
	h_separator = heap_new(HSeparator);
	h_separator->hide();
	add_child(h_separator);

	v_separator = heap_new(VSeparator);
	add_child(v_separator);
}

TileMapLayer *TileMapLayerSubEditorPlugin::_get_edited_layer() const {
	return ObjectRegistry::get_instance<TileMapLayer>(edited_tile_map_layer_id);
}

TileMapLayerSubEditorPlugin::EditedTiles TileMapLayerSubEditorPlugin::_get_edited_tiles() const {
	EditedTiles edited;
	edited.layer = _get_edited_layer();
	if (edited.layer) {
		edited.tile_set = edited.layer->get_tile_set();
	}
	return edited;
}

Vector2 TileMapLayerSubEditorPlugin::_to_layer_space(const TileMapLayer *in_layer, const Vector2 &in_viewport_pos) const {
	const Transform2D to_viewport = CanvasItemEditor::get_singleton()->get_canvas_transform() * in_layer->get_global_transform_with_canvas();
	return to_viewport.affine_inverse().xform(in_viewport_pos);
}

void TileMapLayerSubEditorPlugin::_add_to_output_if_tile_changed(HashMap<Vector2i, TileMapCell> &in_output, const TileMapLayer *in_layer, Vector2i in_coords, const TileMapCell &in_cell) {
	if (in_cell != in_layer->get_cell(in_coords)) {
		in_output[in_coords] = in_cell;
	}
}

void TileMapLayerSubEditorPlugin::draw_tile_coords_over_viewport(Control *in_overlay, const TileMapLayer *in_edited_layer, Ref<TileSet> in_tile_set, bool in_show_rectangle_size, const Vector2i &in_rectangle_origin) {
	const Vector2i hovered_cell = in_tile_set->local_to_map(in_edited_layer->get_local_mouse_position());
	String text = String(hovered_cell);
	if (in_show_rectangle_size) {
		const Vector2i span = hovered_cell - in_tile_set->local_to_map(in_rectangle_origin);
		text += vformat(" %s (%dx%d)", TTR("Drawing Rect:"), Math::abs(span.x) + 1, Math::abs(span.y) + 1);
	}

	const Ref<Font> font = in_overlay->get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = in_overlay->get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const Point2 text_pos = Point2(20 * EDSCALE, in_overlay->get_size().y - 20 * EDSCALE);

	// Two dark copies shifted by a pixel outline the white text on any background.
	const Color shadow = Color(0, 0, 0, 0.8);
	for (const Point2 &shift : { Point2(1, 1), Point2(-1, -1) }) {
		in_overlay->draw_string(font, text_pos + shift, text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, shadow);
	}
	in_overlay->draw_string(font, text_pos, text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, Color(1, 1, 1, 1));
}
