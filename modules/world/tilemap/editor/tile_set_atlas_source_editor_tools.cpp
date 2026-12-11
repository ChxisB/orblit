/**************************************************************************/
/*  tile_set_atlas_source_editor_tools.cpp                                */

#include "tile_property_snapshot.h"
#include "tile_set_atlas_source_editor.h"

#include "core/object/callable_mp.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/texture_rect.h"

void TileSetAtlasSourceEditor::_tile_alternatives_control_mouse_exited() {
	hovered_alternative = _no_hovered_alternative();
	atlas_overlay.queue_redraw();
	alternatives_overlay.queue_redraw();
}

void TileSetAtlasSourceEditor::_pick_alternative_at(const Vector2 &in_pos) {
	const Vector3 hit = atlas_view->get_alternative_tile_at_pos(in_pos);
	selected_tiles.clear();
	const TileSelection picked = { Vector2i(hit.x, hit.y), int(hit.z) };
	if (picked.tile != TileSetSource::INVALID_ATLAS_COORDS) {
		selected_tiles.insert(picked);
	}
	_update_tile_inspector();
	_update_tile_id_label();
}

void TileSetAtlasSourceEditor::_tile_alternatives_control_gui_input(const Ref<InputEvent> &in_event) {
	hovered_alternative = atlas_view->get_alternative_tile_at_pos(alternatives_overlay.scaled->get_local_mouse_position());

	if (_paint_active()) {
		if (active_data_editor) {
			active_data_editor->forward_painting_alternatives_gui_input(atlas_view, edited_source, in_event);
		}
		_queue_redraw_all();
		return;
	}

	const Vector2 pointer = alternatives_overlay.scaled->get_local_mouse_position();
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		atlas_overlay.queue_redraw();
		alternatives_overlay.queue_redraw();
		if (drag.gesture == Gesture::MAY_OPEN_MENU && Vector2(drag.press_pos).distance_to(pointer) > 5.0 * EDSCALE) {
			drag.gesture = Gesture::NONE;
		}
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (!button.is_valid()) {
		return;
	}
	const MouseButton which = button->get_button_index();
	if (which == MouseButton::LEFT && button->is_pressed() && _select_active()) {
		_pick_alternative_at(pointer);
	} else if (which == MouseButton::RIGHT && button->is_pressed()) {
		drag.gesture = Gesture::MAY_OPEN_MENU;
		drag.press_pos = pointer;
	} else if (which == MouseButton::RIGHT) {
		// The menu opens only for a release that did not travel far from the press.
		if (drag.gesture == Gesture::MAY_OPEN_MENU) {
			_pick_alternative_at(pointer);
			if (selected_tiles.size() == 1) {
				const TileSelection &only = selected_tiles.front()->get();
				menus.coords = only.tile;
				menus.alternative_id = only.alternative;
				menus.alternative->popup(Rect2i(get_screen_transform().xform(get_local_mouse_position()), Size2i()));
			}
		}
		drag.gesture = Gesture::NONE;
	}
	atlas_overlay.queue_redraw();
	alternatives_overlay.queue_redraw();
}

void TileSetAtlasSourceEditor::_tile_alternatives_create_button_pressed(const Vector2i &in_atlas_coords) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	const int next_id = edited_source->get_next_alternative_tile_id(in_atlas_coords);

	// Undo removes the alternative but does not wind back the counter of the next ID.
	undo_redo->create_action(TTR("Create tile alternatives"));
	undo_redo->add_do_method(edited_source, "create_alternative_tile", in_atlas_coords, next_id);
	undo_redo->add_undo_method(edited_source, "remove_alternative_tile", in_atlas_coords, next_id);
	undo_redo->commit_action();
}

void TileSetAtlasSourceEditor::_set_selection_from_array(const Array &in_selection) {
	RETURN_IF((in_selection.size() % 2) != 0);
	selected_tiles.clear();
	for (int pair = 0; pair < in_selection.size() / 2; pair++) {
		const TileSelection restored = { in_selection[pair * 2], in_selection[pair * 2 + 1] };
		if (edited_source->has_tile(restored.tile) && edited_source->has_alternative_tile(restored.tile, restored.alternative)) {
			selected_tiles.insert(restored);
		}
	}
	_update_tile_inspector();
	_update_tile_id_label();
	// The view and the data editor both read the new selection, and the view is rebuilt first.
	_update_atlas_view();
	_update_current_tile_data_editor();
}

Array TileSetAtlasSourceEditor::_get_selection_as_array() {
	Array flattened;
	for (const TileSelection &tile : selected_tiles) {
		flattened.push_back(tile.tile);
		flattened.push_back(tile.alternative);
	}
	return flattened;
}

void TileSetAtlasSourceEditor::_delete_selected_tiles() {
	const TilePropertySnapshot snapshot(edited_source);
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove tile"));

	// A removed base tile takes its alternatives with it, so those need no calls of their own.
	RBSet<Vector2i> removed_base_tiles;
	for (const TileSelection &tile : selected_tiles) {
		if (tile.alternative == 0) {
			snapshot.add_removal_calls(undo_redo, tile.tile);
			removed_base_tiles.insert(tile.tile);
		}
	}
	for (const TileSelection &tile : selected_tiles) {
		if (tile.alternative > 0 && !removed_base_tiles.has(tile.tile)) {
			undo_redo->add_do_method(edited_source, "remove_alternative_tile", tile.tile, tile.alternative);
			undo_redo->add_undo_method(edited_source, "create_alternative_tile", tile.tile, tile.alternative);
			snapshot.add_alternative_restore_calls(undo_redo, tile.tile, tile.alternative);
		}
	}
	undo_redo->commit_action();
	_update_fix_selected_and_hovered_tiles();
	_update_tile_id_label();
}

void TileSetAtlasSourceEditor::_create_menu_tile() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create a tile"));
	undo_redo->add_do_method(edited_source, "create_tile", menus.coords);
	undo_redo->add_do_method(this, "_set_selection_from_array", Array{ menus.coords, 0 });
	undo_redo->add_undo_method(edited_source, "remove_tile", menus.coords);
	undo_redo->add_undo_method(this, "_set_selection_from_array", _get_selection_as_array());
	undo_redo->commit_action();
	_update_tile_id_label();
}

void TileSetAtlasSourceEditor::_create_alternatives_for_selection() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create tile alternatives"));
	Array created;
	for (const TileSelection &tile : selected_tiles) {
		if (tile.alternative != 0) {
			continue;
		}
		const int next_id = edited_source->get_next_alternative_tile_id(tile.tile);
		undo_redo->add_do_method(edited_source, "create_alternative_tile", tile.tile, next_id);
		undo_redo->add_undo_method(edited_source, "remove_alternative_tile", tile.tile, next_id);
		created.push_back(tile.tile);
		created.push_back(next_id);
	}
	undo_redo->add_do_method(this, "_set_selection_from_array", created);
	undo_redo->add_undo_method(this, "_set_selection_from_array", _get_selection_as_array());
	undo_redo->commit_action();
	_update_tile_id_label();
}

void TileSetAtlasSourceEditor::_menu_option(int in_option) {
	switch (in_option) {
		case TILE_DELETE:
			_delete_selected_tiles();
			break;
		case TILE_CREATE:
			_create_menu_tile();
			break;
		case TILE_CREATE_ALTERNATIVE:
			_create_alternatives_for_selection();
			break;
		case ADVANCED_AUTO_CREATE_TILES:
			pending_auto_create.clear();
			pending_auto_create.append(edited_source);
			_auto_create_tiles();
			break;
		case ADVANCED_AUTO_REMOVE_TILES:
			_auto_remove_tiles();
			break;
		case ADVANCED_CLEANUP_TILES:
			_cleanup_outside_tiles();
			break;
	}
}

void TileSetAtlasSourceEditor::_create_tiles_in_opaque_regions(const Ref<TileSetAtlasSource> &in_atlas) {
	const Ref<Texture2D> texture = in_atlas->get_texture();
	if (texture.is_null()) {
		return;
	}
	const Vector2i margins = in_atlas->get_margins();
	const Vector2i separation = in_atlas->get_separation();
	const Vector2i cell_size = in_atlas->get_texture_region_size();
	const Size2i grid = in_atlas->get_atlas_grid_size();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create tiles in non-transparent texture regions"));
	for (int y = 0; y < grid.y; y++) {
		for (int x = 0; x < grid.x; x++) {
			const Vector2i cell(x, y);
			if (in_atlas->get_tile_at_coords(cell) != TileSetSource::INVALID_ATLAS_COORDS) {
				continue;
			}
			// Cells with nothing visible in them stay empty.
			const Rect2i pixels = TileAtlasRules::tile_pixels(margins, separation, cell_size, cell, Vector2i(1, 1));
			if (TileAtlasRules::has_opaque_pixel(pixels, [&texture](int in_x, int in_y) { return texture->is_pixel_opaque(in_x, in_y); })) {
				undo_redo->add_do_method(in_atlas.ptr(), "create_tile", cell);
				undo_redo->add_undo_method(in_atlas.ptr(), "remove_tile", cell);
			}
		}
	}
	undo_redo->commit_action();
}

void TileSetAtlasSourceEditor::_auto_create_tiles() {
	for (const Ref<TileSetAtlasSource> &atlas : pending_auto_create) {
		if (atlas.is_valid()) {
			_create_tiles_in_opaque_regions(atlas);
		}
	}
	_cancel_auto_create_tiles();
}

void TileSetAtlasSourceEditor::_cancel_auto_create_tiles() {
	pending_auto_create.clear();
}

void TileSetAtlasSourceEditor::_auto_remove_tiles() {
	if (!edited_source) {
		return;
	}
	const Ref<Texture2D> texture = edited_source->get_texture();
	if (texture.is_null()) {
		return;
	}
	const Vector2i margins = edited_source->get_margins();
	const Vector2i separation = edited_source->get_separation();
	const Vector2i cell_size = edited_source->get_texture_region_size();
	const Vector2i grid = edited_source->get_atlas_grid_size();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove tiles in fully transparent texture regions"));
	const TilePropertySnapshot snapshot(edited_source);
	for (int i = 0; i < edited_source->get_tiles_count(); i++) {
		const Vector2i coords = edited_source->get_tile_id(i);
		const Vector2i size_in_atlas = edited_source->get_tile_size_in_atlas(coords);
		// A tile that hangs over the texture edge is the cleanup tool's business.
		if (TileAtlasRules::reaches_past_grid(coords, size_in_atlas, grid)) {
			continue;
		}
		const Rect2i pixels = TileAtlasRules::tile_pixels(margins, separation, cell_size, coords, size_in_atlas);
		if (!TileAtlasRules::has_opaque_pixel(pixels, [&texture](int in_x, int in_y) { return texture->is_pixel_opaque(in_x, in_y); })) {
			snapshot.add_removal_calls(undo_redo, coords);
		}
	}
	undo_redo->commit_action();
}

void TileSetAtlasSourceEditor::_cleanup_outside_tiles() {
	RETURN_IF_NULL(edited_source);

	const TilePropertySnapshot snapshot(edited_source);
	const Vector<Vector2i> outside = edited_source->get_tiles_outside_texture();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Remove Tiles Outside the Texture"));
	undo_redo->add_do_method(edited_source, "clear_tiles_outside_texture");
	for (const Vector2i &coords : outside) {
		undo_redo->add_undo_method(edited_source, "create_tile", coords);
		snapshot.add_restore_calls(undo_redo, coords);
	}
	undo_redo->add_do_method(this, "_check_outside_tiles");
	undo_redo->add_undo_method(this, "_check_outside_tiles");
	undo_redo->commit_action();
	tools.outside_warning->hide();
}

void TileSetAtlasSourceEditor::_check_outside_tiles() {
	RETURN_IF_NULL(edited_source);
	const bool has_outside = edited_source->has_tiles_outside_texture();
	tools.outside_warning->set_visible(!read_only && has_outside);
	PopupMenu *advanced_popup = tools.advanced->get_popup();
	advanced_popup->set_item_disabled(advanced_popup->get_item_index(ADVANCED_CLEANUP_TILES), !has_outside);
}

void TileSetAtlasSourceEditor::_update_source_texture() {
	if (edited_source && edited_source->get_texture() == watched_texture) {
		_check_outside_tiles();
		return;
	}
	if (watched_texture.is_valid()) {
		watched_texture->disconnect_changed(member_callable(this, &TileSetAtlasSourceEditor::_check_outside_tiles));
		watched_texture = Ref<Texture2D>();
	}
	if (!edited_source || edited_source->get_texture().is_null()) {
		return;
	}
	watched_texture = edited_source->get_texture();
	watched_texture->connect_changed(member_callable(this, &TileSetAtlasSourceEditor::_check_outside_tiles), CONNECT_DEFERRED);
	_check_outside_tiles();
}
