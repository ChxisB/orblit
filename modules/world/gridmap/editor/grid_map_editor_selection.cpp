/**************************************************************************/
/*  grid_map_editor_selection.cpp                                         */

#include "grid_map_editor_plugin.h"

#include "editor/editor_undo_redo_manager.h"
#include "systems/rendering/rendering_system.h"

void GridMapEditor::_update_selection_transform() {
	RS *rs = RS::get_singleton();
	Transform3D hidden;
	hidden.basis.set_zero();

	if (!selection.active) {
		rs->instance_set_transform(selection_instance, hidden);
		for (const RID &level : selection_level_instance) {
			rs->instance_set_transform(level, hidden);
		}
		return;
	}

	const Vector3 cell_size = node->get_cell_size();
	const Transform3D to_world = node->get_global_transform();
	const Vector3 extent = selection.end - selection.begin + Vector3(1, 1, 1);

	Transform3D box;
	box.scale(extent * cell_size);
	box.origin = selection.begin * cell_size;
	rs->instance_set_transform(selection_instance, to_world * box);

	// The floor outline is shown only while the edited floor cuts through the selection.
	const Vector3::Axis axis = _get_edit_axis();
	const bool floor_in_selection = edit_floor[axis] >= selection.begin[axis] && edit_floor[axis] <= selection.end[axis] + 1;

	Vector3 level_extent = extent;
	level_extent[axis] = 1.0;
	Vector3 level_origin = selection.begin;
	level_origin[axis] = edit_floor[axis];
	Transform3D level;
	level.basis.scale(level_extent * cell_size);
	level.origin = level_origin * cell_size;

	for (int i = 0; i < 3; i++) {
		const bool shown = i == axis && floor_in_selection;
		rs->instance_set_transform(selection_level_instance[i], shown ? to_world * level : hidden);
	}
}

void GridMapEditor::_validate_selection() {
	if (!selection.active) {
		return;
	}
	const GridMapEditorRules::Box ordered = GridMapEditorRules::get_ordered_box(selection.click, selection.current);
	selection.begin = ordered.begin;
	selection.end = ordered.end;

	_update_selection_transform();
}

void GridMapEditor::_set_selection(bool in_active, const Vector3 &in_begin, const Vector3 &in_end_arg) {
	const Selection before = selection;

	selection.active = in_active;
	selection.click = in_begin;
	selection.current = in_end_arg;
	selection.begin = in_begin;
	selection.end = in_end_arg;

	if (!is_inside_stage()) {
		return;
	}
	_update_selection_transform();

	const bool moved = before.active != selection.active || before.begin != selection.begin || before.end != selection.end;
	if (moved) {
		emit_signal(CACHED_NAME("overlay_update_requested"));
	}
}

AABB GridMapEditor::_get_selection() const {
	AABB bounds;
	if (selection.active) {
		bounds.position = selection.begin;
		bounds.size = selection.end - selection.begin;
	}
	return bounds;
}

bool GridMapEditor::_has_selection() const {
	return node != nullptr && selection.active;
}

LocalVector<Vector3i> GridMapEditor::_get_selection_cells() const {
	return GridMapEditorRules::get_box_cells({ selection.begin, selection.end });
}

Array GridMapEditor::_get_selected_cells() const {
	Array filled;
	if (!_has_selection()) {
		return filled;
	}
	for (const Vector3i &cell : _get_selection_cells()) {
		if (node->get_cell_item(cell) != GridMap::INVALID_CELL_ITEM) {
			filled.append(cell);
		}
	}
	return filled;
}

void GridMapEditor::_delete_selection() {
	if (!selection.active) {
		return;
	}
	for (const Vector3i &cell : _get_selection_cells()) {
		node->set_cell_item(cell, GridMap::INVALID_CELL_ITEM);
	}
}

// The selection is flipped by the action, and flipped back by its undo.
void GridMapEditor::_finish_selection_action(EditorUndoRedoManager *in_history) {
	in_history->add_do_method(this, "_set_selection", !selection.active, selection.begin, selection.end);
	in_history->add_undo_method(this, "_set_selection", selection.active, selection.begin, selection.end);
	in_history->commit_action();
}

void GridMapEditor::_delete_selection_with_undo() {
	if (!selection.active) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("GridMap Delete Selection"));
	for (const Vector3i &cell : _get_selection_cells()) {
		history->add_do_method(node, "set_cell_item", cell, GridMap::INVALID_CELL_ITEM);
		history->add_undo_method(node, "set_cell_item", cell, node->get_cell_item(cell), node->get_cell_item_orientation(cell));
	}
	_finish_selection_action(history);
}

void GridMapEditor::_clear_selection_with_undo() {
	if (!selection.active) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("GridMap Clear Selection"));
	history->add_do_method(this, "_set_selection", false, Vector3(), Vector3());
	history->add_undo_method(this, "_set_selection", true, selection.begin, selection.end);
	history->commit_action();
}

void GridMapEditor::_fill_selection() {
	if (!selection.active) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("GridMap Fill Selection"));
	for (const Vector3i &cell : _get_selection_cells()) {
		history->add_do_method(node, "set_cell_item", cell, selected_palette, cursor_rot);
		history->add_undo_method(node, "set_cell_item", cell, node->get_cell_item(cell), node->get_cell_item_orientation(cell));
	}
	_finish_selection_action(history);
}
