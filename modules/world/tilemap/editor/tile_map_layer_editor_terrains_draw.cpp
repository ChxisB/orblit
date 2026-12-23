/**************************************************************************/
/*  tile_map_layer_editor_terrains_draw.cpp                               */

#include "../tile_map_layer.h"
#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_rules.h"
#include "tile_map_layer_editor_widgets.h"

#include "core/input/input.h"
#include "core/os/keyboard.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"

namespace {
namespace Rules = TileMapLayerEditorRules;
using TileMapLayerEditorWidgets::draw_preview_grid;
using TileMapLayerEditorWidgets::tile_transform;
} // namespace

void TileMapLayerEditorTerrainsPlugin::forward_canvas_draw_over_viewport(Control *in_overlay) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	// The preview only shows while the terrain panel is open and the viewport is hovered.
	if (!(main_box_container->is_visible_in_stage() && has_mouse)) {
		return;
	}

	const Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited.layer->get_global_transform_with_canvas();
	const Vector2 mouse_pos = edited.layer->get_local_mouse_position();
	bool drawing_rect = false;
	CellPreview preview;

	if (drag_type == DRAG_TYPE_PICK) {
		const Vector2i coords = edited.tile_set->local_to_map(mouse_pos);
		if (edited.layer->get_cell(coords).source_id != TileSet::INVALID_SOURCE) {
			edited.tile_set->draw_tile_shape(in_overlay, xform * tile_transform(edited.tile_set, coords), Color(1.0, 1.0, 1.0), false);
		}
	} else if (!picker_button->is_pressed() && !(drag_type == DRAG_TYPE_NONE && Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL) && !Input::get_singleton()->is_key_pressed(Key::SHIFT))) {
		preview = _preview_cells(edited, mouse_pos);
		drawing_rect = preview.is_rect && !preview.cells.is_empty();
	}

	if (!preview.cells.is_empty()) {
		if (GET_EDITOR_SETTING("editors/tiles_editor/display_grid") && preview.expand_grid) {
			draw_preview_grid(in_overlay, edited.tile_set, xform, Rules::terrain_preview_bounds(preview.cells));
		}
		_draw_preview_shapes(in_overlay, edited.tile_set, xform, preview.cells);
	}

	draw_tile_coords_over_viewport(in_overlay, edited.layer, edited.tile_set, drawing_rect, drag_start_mouse_pos);
}

TileMapLayerEditorTerrainsPlugin::CellPreview TileMapLayerEditorTerrainsPlugin::_preview_cells(const EditedTiles &in_edited, const Vector2 &in_mouse_pos) {
	const Ref<TileSet> &tile_set = in_edited.tile_set;
	const Vector2i hovered_cell = tile_set->local_to_map(in_mouse_pos);
	const Rules::Tool tool = _pressed_tool();

	CellPreview preview;
	if (tool == Rules::Tool::PAINT && drag_type == DRAG_TYPE_NONE) {
		preview.cells.insert(hovered_cell);
		preview.expand_grid = true;
	} else if (tool == Rules::Tool::LINE || drag_type == DRAG_TYPE_LINE) {
		if (drag_type == DRAG_TYPE_NONE) {
			preview.cells.insert(hovered_cell);
		} else if (drag_type == DRAG_TYPE_LINE) {
			for (const Vector2i &coords : TileMapLayerEditor::get_line(in_edited.layer, tile_set->local_to_map(drag_start_mouse_pos), hovered_cell)) {
				preview.cells.insert(coords);
			}
			preview.expand_grid = true;
		}
	} else if (drag_type == DRAG_TYPE_RECT) {
		Rules::for_each_cell(Rules::inclusive_rect(tile_set->local_to_map(drag_start_mouse_pos), hovered_cell), [&](const Vector2i &coords) {
			preview.cells.insert(coords);
		});
		preview.is_rect = true;
		preview.expand_grid = true;
	} else if (tool == Rules::Tool::BUCKET && drag_type == DRAG_TYPE_NONE) {
		preview.cells = _get_cells_for_bucket_fill(hovered_cell, bucket_contiguous_checkbox->is_pressed());
	}
	return preview;
}

void TileMapLayerEditorTerrainsPlugin::_draw_preview_shapes(Control *in_overlay, const Ref<TileSet> &in_tile_set, const Transform2D &in_xform, const RBSet<Vector2i> &in_cells) {
	const bool erasing = drag_erasing || erase_button->is_pressed();
	const Color shape_color = erasing ? Color(0.0, 0.0, 0.0, 0.5) : Color(1.0, 1.0, 1.0, 0.5);
	for (const Vector2i &coords : in_cells) {
		in_tile_set->draw_tile_shape(in_overlay, in_xform * tile_transform(in_tile_set, coords), shape_color, true);
	}
}
