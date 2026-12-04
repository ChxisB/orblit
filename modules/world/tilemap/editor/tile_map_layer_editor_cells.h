/**************************************************************************/
/*  tile_map_layer_editor_cells.h                                         */

#pragma once

#include "../tile_map_layer.h"

#include "editor/editor_undo_redo_manager.h"

// Small helpers for moving cells between patterns, layers and undo steps.
namespace TileMapLayerEditorCells {

[[nodiscard]] inline TileMapCell from_pattern(const Ref<TileMapPattern> &in_pattern, const Vector2i &in_coords) {
	return TileMapCell(in_pattern->get_cell_source_id(in_coords), in_pattern->get_cell_atlas_coords(in_coords), in_pattern->get_cell_alternative_tile(in_coords));
}

inline void put(TileMapLayer *in_layer, const Vector2i &in_coords, const TileMapCell &in_cell) {
	in_layer->set_cell(in_coords, in_cell.source_id, in_cell.get_atlas_coords(), in_cell.alternative_tile);
}

inline void add_do_cell(EditorUndoRedoManager *in_undo_redo, TileMapLayer *in_layer, const Vector2i &in_coords, const TileMapCell &in_cell) {
	in_undo_redo->add_do_method(in_layer, "set_cell", in_coords, in_cell.source_id, in_cell.get_atlas_coords(), in_cell.alternative_tile);
}

inline void add_undo_cell(EditorUndoRedoManager *in_undo_redo, TileMapLayer *in_layer, const Vector2i &in_coords, const TileMapCell &in_cell) {
	in_undo_redo->add_undo_method(in_layer, "set_cell", in_coords, in_cell.source_id, in_cell.get_atlas_coords(), in_cell.alternative_tile);
}

// Records strokes that are already on the layer as one undo step. The cells in the map are the
// old ones, so undo puts them back and redo keeps what the layer holds now.
void record_modified(const String &in_action_name, TileMapLayer *in_layer, const HashMap<Vector2i, TileMapCell> &in_old_cells);

// Records the cells of a finished stroke as one undo step and puts them on the layer.
// Empty cells are skipped unless the stroke erases.
void record_drawn(const String &in_action_name, TileMapLayer *in_layer, const HashMap<Vector2i, TileMapCell> &in_cells, bool in_erasing);

// Puts the drawn cells on the layer and remembers the cell each one replaced.
// Empty cells are skipped unless the stroke erases.
void paint_and_remember(TileMapLayer *in_layer, const HashMap<Vector2i, TileMapCell> &in_drawn, HashMap<Vector2i, TileMapCell> &io_old_cells, bool in_erasing);

// Same, but a cell that is already remembered stays as it is, and a skipped cell is remembered too.
void paint_new_cells(TileMapLayer *in_layer, const HashMap<Vector2i, TileMapCell> &in_drawn, HashMap<Vector2i, TileMapCell> &io_old_cells, bool in_erasing);

// Same as the first, with no cells skipped.
void paint_all_and_remember(TileMapLayer *in_layer, const HashMap<Vector2i, TileMapCell> &in_drawn, HashMap<Vector2i, TileMapCell> &io_old_cells);

} // namespace TileMapLayerEditorCells
