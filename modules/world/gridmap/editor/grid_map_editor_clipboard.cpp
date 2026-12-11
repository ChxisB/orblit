/**************************************************************************/
/*  grid_map_editor_clipboard.cpp                                         */

#include "grid_map_editor_plugin.h"

#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/menu_button.h"
#include "systems/rendering/rendering_system.h"

void GridMapEditor::_setup_paste_mode() {
	input_action = INPUT_PASTE;
	paste_indicator.orientation = 0;
	paste_indicator.begin = selection.begin;
	paste_indicator.end = selection.end;
	paste_indicator.click = selection.click;
	paste_indicator.current = cursor_gridpos;
	paste_indicator.distance_from_cursor = cursor_gridpos - paste_indicator.begin;
	_update_paste_indicator();
}

void GridMapEditor::_clear_clipboard_data() {
	for (const ClipboardItem &item : clipboard_items) {
		if (item.instance.is_valid()) {
			RS::get_singleton()->free_rid(item.instance);
		}
	}
	clipboard_is_move = false;
	clipboard_items.clear();
}

void GridMapEditor::_set_clipboard_data() {
	_clear_clipboard_data();

	const Ref<MeshLibrary> library = node->get_mesh_library();
	const RID scenario = get_stage()->get_root()->get_world_3d()->get_scenario();

	for (const Vector3i &cell : _get_selection_cells()) {
		const int cell_item = node->get_cell_item(cell);
		if (cell_item == GridMap::INVALID_CELL_ITEM) {
			continue;
		}

		ClipboardItem item;
		item.cell_item = cell_item;
		item.grid_offset = Vector3(cell) - selection.begin;
		item.orientation = node->get_cell_item_orientation(cell);

		// The library can be cleared while cells still hold item ids. Those cells are copied without a preview.
		const Ref<Mesh> mesh = library.is_valid() ? library->get_item_mesh(cell_item) : Ref<Mesh>();
		if (mesh.is_valid()) {
			item.instance = RS::get_singleton()->instance_create2(mesh->get_rid(), scenario);
		}
		clipboard_items.push_back(item);
	}
}

void GridMapEditor::_update_paste_indicator() {
	RS *rs = RS::get_singleton();
	if (input_action != INPUT_PASTE) {
		Transform3D hidden;
		hidden.basis.set_zero();
		rs->instance_set_transform(paste_instance, hidden);
		return;
	}

	const Vector3 cell_size = node->get_cell_size();
	const Transform3D to_world = node->get_global_transform();
	const Vector3 center = 0.5 * Vector3(real_t(node->get_center_x()), real_t(node->get_center_y()), real_t(node->get_center_z()));
	const Vector3 anchor = (paste_indicator.current - paste_indicator.distance_from_cursor + center) * cell_size;
	const Basis turn = node->get_basis_with_orthogonal_index(paste_indicator.orientation);

	const Vector3 extent = (Vector3(1, 1, 1) + (paste_indicator.end - paste_indicator.begin)) * cell_size;
	Transform3D box;
	box.scale(extent);
	box.origin = anchor;
	box.basis = turn * box.basis;
	box.translate_local((-center * cell_size) / extent);
	rs->instance_set_transform(paste_instance, to_world * box);

	for (const ClipboardItem &item : clipboard_items) {
		if (item.instance.is_null()) {
			continue;
		}
		Transform3D placed;
		placed.origin = anchor;
		placed.basis = turn;
		placed.translate_local(item.grid_offset * cell_size);
		placed.basis *= node->get_basis_with_orthogonal_index(item.orientation) * node->get_cell_scale();
		rs->instance_set_transform(item.instance, to_world * placed);
	}
}

void GridMapEditor::_cancel_pending_move() {
	if (input_action != INPUT_PASTE) {
		return;
	}
	// A move took the cells out of the map for the preview, so they go back where they were.
	if (clipboard_is_move) {
		for (const ClipboardItem &item : clipboard_items) {
			node->set_cell_item(Vector3i(paste_indicator.begin + item.grid_offset), item.cell_item, item.orientation);
		}
	}
	_clear_clipboard_data();
	input_action = INPUT_NONE;
	_update_paste_indicator();
}

const GridMapEditor::ClipboardItem *GridMapEditor::_find_item_at_origin(const Vector3 &in_position) const {
	for (const ClipboardItem &item : clipboard_items) {
		if (paste_indicator.begin + item.grid_offset == in_position) {
			return &item;
		}
	}
	return nullptr;
}

void GridMapEditor::_record_pasted_cell(EditorUndoRedoManager *in_history, const ClipboardItem &in_item, const Basis &in_turn) {
	const Vector3 position = in_turn.xform(in_item.grid_offset) + paste_indicator.current - paste_indicator.distance_from_cursor;
	const Basis item_turn = in_turn * node->get_basis_with_orthogonal_index(in_item.orientation);
	in_history->add_do_method(node, "set_cell_item", position, in_item.cell_item, node->get_orthogonal_index_from_basis(item_turn));

	// A moved cell that is empty now may be a cell that the preview took out of the map.
	const int previous = node->get_cell_item(position);
	const bool emptied = clipboard_is_move && previous == GridMap::INVALID_CELL_ITEM;
	const ClipboardItem *taken = emptied ? _find_item_at_origin(position) : nullptr;
	if (taken) {
		in_history->add_undo_method(node, "set_cell_item", position, taken->cell_item, taken->orientation);
	} else {
		in_history->add_undo_method(node, "set_cell_item", position, previous, node->get_cell_item_orientation(position));
	}
}

void GridMapEditor::_do_paste() {
	PopupMenu *menu = options->get_popup();
	const bool reselect = menu->is_item_checked(menu->get_item_index(MENU_OPTION_PASTE_SELECTS));
	const Basis turn = node->get_basis_with_orthogonal_index(paste_indicator.orientation);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(clipboard_is_move ? TTR("GridMap Move Selection") : TTR("GridMap Paste Selection"));
	if (clipboard_is_move) {
		for (const ClipboardItem &item : clipboard_items) {
			const Vector3 origin = paste_indicator.begin + item.grid_offset;
			history->add_undo_method(node, "set_cell_item", origin, item.cell_item, item.orientation);
			history->add_do_method(node, "set_cell_item", origin, GridMap::INVALID_CELL_ITEM);
		}
	}

	for (const ClipboardItem &item : clipboard_items) {
		_record_pasted_cell(history, item, turn);
	}

	if (reselect) {
		const Vector3 origin = paste_indicator.current - paste_indicator.distance_from_cursor;
		const GridMapEditorRules::Box pasted = GridMapEditorRules::get_pasted_box(turn, paste_indicator.end - paste_indicator.begin, origin);
		history->add_do_method(this, "_set_selection", true, pasted.begin, pasted.end);
		history->add_undo_method(this, "_set_selection", selection.active, selection.begin, selection.end);
	}

	history->commit_action();
	_clear_clipboard_data();
}
