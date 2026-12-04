/**************************************************************************/
/*  tile_map_layer_editor_cells.cpp                                       */

#include "tile_map_layer_editor_cells.h"

namespace TileMapLayerEditorCells {

void record_modified(const String &in_action_name, TileMapLayer *in_layer, const HashMap<Vector2i, TileMapCell> &in_old_cells) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_action_name);
	for (const KeyValue<Vector2i, TileMapCell> &old_cell : in_old_cells) {
		add_do_cell(undo_redo, in_layer, old_cell.key, in_layer->get_cell(old_cell.key));
		add_undo_cell(undo_redo, in_layer, old_cell.key, old_cell.value);
	}
	undo_redo->commit_action(false);
}

void record_drawn(const String &in_action_name, TileMapLayer *in_layer, const HashMap<Vector2i, TileMapCell> &in_cells, bool in_erasing) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_action_name);
	for (const KeyValue<Vector2i, TileMapCell> &drawn : in_cells) {
		if (!in_erasing && drawn.value.source_id == TileSet::INVALID_SOURCE) {
			continue;
		}
		add_do_cell(undo_redo, in_layer, drawn.key, drawn.value);
		add_undo_cell(undo_redo, in_layer, drawn.key, in_layer->get_cell(drawn.key));
	}
	undo_redo->commit_action();
}

void paint_and_remember(TileMapLayer *in_layer, const HashMap<Vector2i, TileMapCell> &in_drawn, HashMap<Vector2i, TileMapCell> &io_old_cells, bool in_erasing) {
	for (const KeyValue<Vector2i, TileMapCell> &drawn : in_drawn) {
		if (!in_erasing && drawn.value.source_id == TileSet::INVALID_SOURCE) {
			continue;
		}
		if (!io_old_cells.has(drawn.key)) {
			io_old_cells.insert(drawn.key, in_layer->get_cell(drawn.key));
		}
		put(in_layer, drawn.key, drawn.value);
	}
}

void paint_new_cells(TileMapLayer *in_layer, const HashMap<Vector2i, TileMapCell> &in_drawn, HashMap<Vector2i, TileMapCell> &io_old_cells, bool in_erasing) {
	for (const KeyValue<Vector2i, TileMapCell> &drawn : in_drawn) {
		if (io_old_cells.has(drawn.key)) {
			continue;
		}
		io_old_cells.insert(drawn.key, in_layer->get_cell(drawn.key));
		if (!in_erasing && drawn.value.source_id == TileSet::INVALID_SOURCE) {
			continue;
		}
		put(in_layer, drawn.key, drawn.value);
	}
}

void paint_all_and_remember(TileMapLayer *in_layer, const HashMap<Vector2i, TileMapCell> &in_drawn, HashMap<Vector2i, TileMapCell> &io_old_cells) {
	for (const KeyValue<Vector2i, TileMapCell> &drawn : in_drawn) {
		if (!io_old_cells.has(drawn.key)) {
			io_old_cells.insert(drawn.key, in_layer->get_cell(drawn.key));
		}
		put(in_layer, drawn.key, drawn.value);
	}
}

} // namespace TileMapLayerEditorCells
