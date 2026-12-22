/**************************************************************************/
/*  tile_set_atlas_source_editor_commit.cpp                               */

#include "tile_property_snapshot.h"
#include "tile_set_atlas_source_editor.h"

#include "core/input/input.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/ui/popup_menu.h"

void TileSetAtlasSourceEditor::_end_dragging() {
	switch (drag.gesture) {
		case Gesture::CREATE_TILES:
			_commit_created_tiles();
			break;
		case Gesture::CREATE_BIG_TILE:
			_commit_big_tile();
			break;
		case Gesture::REMOVE_TILES:
			_commit_removed_tiles();
			break;
		case Gesture::CREATE_TILES_IN_RECT:
			_commit_rect_create();
			break;
		case Gesture::REMOVE_TILES_IN_RECT:
			_commit_rect_remove();
			break;
		case Gesture::MOVE_TILE:
			if (drag.tile != drag.start_shape.position) {
				_commit_tile_reshape(TTR("Move a tile"));
			}
			break;
		case Gesture::SELECT_RECT: {
			const Vector2i from = atlas_view->get_atlas_tile_coords_at_pos(drag.press_pos, true);
			const Vector2i to = atlas_view->get_atlas_tile_coords_at_pos(atlas_overlay.scaled->get_local_mouse_position(), true);
			// A rectangle that ends off the atlas leaves the gesture open, as it always has.
			if (from == TileSetSource::INVALID_ATLAS_COORDS) {
				return;
			}
			if (to == TileSetSource::INVALID_ATLAS_COORDS) {
				return;
			}
			_commit_rect_select(from, to);
		} break;
		case Gesture::MAY_OPEN_MENU:
			_open_context_menu();
			break;
		case Gesture::RESIZE_TILE:
			if (drag.start_shape != Rect2i(drag.tile, edited_source->get_tile_size_in_atlas(drag.tile))) {
				_commit_tile_reshape(TTR("Resize a tile"));
			}
			break;
		case Gesture::NONE:
			break;
	}

	drag.touched.clear();
	drag.gesture = Gesture::NONE;
}

void TileSetAtlasSourceEditor::_commit_created_tiles() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create tiles"));
	for (const Vector2i &cell : drag.touched) {
		undo_redo->add_do_method(edited_source, "create_tile", cell);
		undo_redo->add_undo_method(edited_source, "remove_tile", cell);
	}
	// The tiles exist already, so the action is only recorded.
	undo_redo->commit_action(false);
}

void TileSetAtlasSourceEditor::_commit_big_tile() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create a tile"));
	undo_redo->add_do_method(edited_source, "create_tile", drag.tile, edited_source->get_tile_size_in_atlas(drag.tile));
	undo_redo->add_undo_method(edited_source, "remove_tile", drag.tile);
	undo_redo->commit_action(false);
}

void TileSetAtlasSourceEditor::_commit_removed_tiles() {
	const TilePropertySnapshot snapshot(edited_source);
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove tiles"));
	for (const Vector2i &cell : drag.touched) {
		snapshot.add_removal_calls(undo_redo, cell);
	}
	undo_redo->commit_action();
}

void TileSetAtlasSourceEditor::_commit_rect_create() {
	const Rect2i area = _dragged_cells();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create tiles"));
	for (int x = area.get_position().x; x < area.get_end().x; x++) {
		for (int y = area.get_position().y; y < area.get_end().y; y++) {
			const Vector2i cell(x, y);
			if (edited_source->get_tile_at_coords(cell) == TileSetSource::INVALID_ATLAS_COORDS) {
				undo_redo->add_do_method(edited_source, "create_tile", cell);
				undo_redo->add_undo_method(edited_source, "remove_tile", cell);
			}
		}
	}
	undo_redo->commit_action();
}

void TileSetAtlasSourceEditor::_commit_rect_remove() {
	const Rect2i area = _dragged_cells();
	const TilePropertySnapshot snapshot(edited_source);

	// A tile that spans several cells is met once for each of them but removed once.
	RBSet<Vector2i> doomed;
	for (int x = area.get_position().x; x < area.get_end().x; x++) {
		for (int y = area.get_position().y; y < area.get_end().y; y++) {
			const Vector2i base_tile = edited_source->get_tile_at_coords(Vector2i(x, y));
			if (base_tile != TileSetSource::INVALID_ATLAS_COORDS) {
				doomed.insert(base_tile);
			}
		}
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove tiles"));
	undo_redo->add_do_method(this, "_set_selection_from_array", Array());
	for (const Vector2i &base_tile : doomed) {
		snapshot.add_removal_calls(undo_redo, base_tile);
	}
	undo_redo->add_undo_method(this, "_set_selection_from_array", _get_selection_as_array());
	undo_redo->commit_action();
}

void TileSetAtlasSourceEditor::_commit_tile_reshape(const String &in_title) {
	const Vector2i size_now = edited_source->get_tile_size_in_atlas(drag.tile);
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_title);
	undo_redo->add_do_method(edited_source, "move_tile_in_atlas", drag.start_shape.position, drag.tile, size_now);
	undo_redo->add_do_method(this, "_set_selection_from_array", _get_selection_as_array());
	undo_redo->add_undo_method(edited_source, "move_tile_in_atlas", drag.tile, drag.start_shape.position, drag.start_shape.size);
	undo_redo->add_undo_method(this, "_set_selection_from_array", Array{ drag.start_shape.position, 0 });
	undo_redo->commit_action(false);
}

void TileSetAtlasSourceEditor::_commit_rect_select(const Vector2i &in_from, const Vector2i &in_to) {
	const Rect2i region = TileAtlasRules::spanned_cells(in_from, in_to);

	// With shift held the drag edits the selection: it removes when it starts on a selected tile and adds otherwise.
	bool adding = true;
	if (Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		const Vector2i first_tile = edited_source->get_tile_at_coords(in_from);
		adding = first_tile == TileSetSource::INVALID_ATLAS_COORDS || !_tile_is_selected(first_tile, 0);
	} else {
		selected_tiles.clear();
	}

	for (int x = region.position.x; x < region.get_end().x; x++) {
		for (int y = region.position.y; y < region.get_end().y; y++) {
			const Vector2i base_tile = edited_source->get_tile_at_coords(Vector2i(x, y));
			if (base_tile == TileSetSource::INVALID_ATLAS_COORDS) {
				continue;
			}
			if (adding) {
				selected_tiles.insert({ base_tile, 0 });
			} else {
				selected_tiles.erase({ base_tile, 0 });
			}
		}
	}
	_refresh_selection_views();
}

void TileSetAtlasSourceEditor::_open_context_menu() {
	TileSelection pressed = { atlas_view->get_atlas_tile_coords_at_pos(atlas_overlay.scaled->get_local_mouse_position()), 0 };
	if (pressed.tile != TileSetSource::INVALID_ATLAS_COORDS) {
		pressed.tile = edited_source->get_tile_at_coords(pressed.tile);
	}

	// A click on a tile selects it first, unless a bigger selection is meant to be the target.
	if (selected_tiles.size() <= 1 && pressed.tile != TileSetSource::INVALID_ATLAS_COORDS) {
		selected_tiles.clear();
		selected_tiles.insert(pressed);
		_refresh_selection_views();
	}

	const bool on_selected_tile = pressed.tile != TileSetSource::INVALID_ATLAS_COORDS && selected_tiles.has(pressed);
	const Rect2i menu_rect(get_screen_transform().xform(get_local_mouse_position()), Size2i());
	if (on_selected_tile) {
		menus.coords = pressed.tile;
		menus.alternative_id = 0;
		menus.base_tile->popup(menu_rect);
	} else if (hovered_cell != TileSetSource::INVALID_ATLAS_COORDS) {
		// There is no tile here, but one can be created.
		menus.coords = hovered_cell;
		menus.alternative_id = TileSetSource::INVALID_TILE_ALTERNATIVE;
		menus.empty_cell->popup(menu_rect);
	}
}
