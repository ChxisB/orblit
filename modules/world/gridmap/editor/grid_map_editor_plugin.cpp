/**************************************************************************/
/*  grid_map_editor_plugin.cpp                                            */

#include "grid_map_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/scene/spatial/mesh_library_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "systems/rendering/rendering_system.h"

void GridMapEditor::_detach_node() {
	if (!node) {
		return;
	}
	node->disconnect(CACHED_NAME("cell_size_changed"), member_callable(this, &GridMapEditor::_draw_grids));
	node->disconnect(CoreStringName(changed), member_callable(this, &GridMapEditor::_update_mesh_library));
	node->disconnect(CoreStringName(changed), member_callable(this, &GridMapEditor::_rebuild_categories));
	if (mesh_library.is_valid()) {
		_watch_mesh_library(false);
		mesh_library = Ref<MeshLibrary>();
	}
}

void GridMapEditor::_attach_node() {
	// The cursor starts on the grid cell, before any input moves it.
	cursor_origin = _compute_cursor_origin();

	update_palette();
	_update_cursor_instance();
	_update_edit_axis();
	set_frame_enabled(true);

	_draw_grids(node->get_cell_size());
	update_grid();

	node->connect(CACHED_NAME("cell_size_changed"), member_callable(this, &GridMapEditor::_draw_grids));
	node->connect(CoreStringName(changed), member_callable(this, &GridMapEditor::_update_mesh_library));
	node->connect(CoreStringName(changed), member_callable(this, &GridMapEditor::_rebuild_categories));

	_update_mesh_library();
	_rebuild_categories();
}

void GridMapEditor::edit(GridMap *in_gridmap) {
	_detach_node();
	_cancel_pending_move();

	node = in_gridmap;
	input_action = INPUT_NONE;
	selection.active = false;
	_update_selection_transform();
	_update_paste_indicator();

	if (node) {
		_attach_node();
		return;
	}

	set_frame_enabled(false);
	for (const RID &lines : grid_instance) {
		RS::get_singleton()->instance_set_visible(lines, false);
	}
	if (cursor_instance.is_valid()) {
		RS::get_singleton()->instance_set_visible(cursor_instance, false);
	}
}

void GridMapEditorPlugin::_notification(int in_what) {
	if (in_what == NOTIFICATION_ENTER_STAGE) {
		grid_map_editor = heap_new(GridMapEditor);
		EditorDockManager::get_singleton()->add_dock(grid_map_editor);
		grid_map_editor->close();
		grid_map_editor->connect(CACHED_NAME("overlay_update_requested"), member_callable((EditorPlugin *)this, &EditorPlugin::update_overlays));
	} else if (in_what == NOTIFICATION_EXIT_STAGE) {
		EditorDockManager::get_singleton()->remove_dock(grid_map_editor);
		heap_delete(grid_map_editor);
		grid_map_editor = nullptr;
	}
}

void GridMapEditorPlugin::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_current_grid_map"), &GridMapEditorPlugin::get_current_grid_map);
	ClassRegistry::bind_method(D_METHOD("set_selection", "begin", "end"), &GridMapEditorPlugin::set_selection);
	ClassRegistry::bind_method(D_METHOD("clear_selection"), &GridMapEditorPlugin::clear_selection);
	ClassRegistry::bind_method(D_METHOD("get_selection"), &GridMapEditorPlugin::get_selection);
	ClassRegistry::bind_method(D_METHOD("has_selection"), &GridMapEditorPlugin::has_selection);
	ClassRegistry::bind_method(D_METHOD("get_selected_cells"), &GridMapEditorPlugin::get_selected_cells);
	ClassRegistry::bind_method(D_METHOD("set_selected_palette_item", "item"), &GridMapEditorPlugin::set_selected_palette_item);
	ClassRegistry::bind_method(D_METHOD("get_selected_palette_item"), &GridMapEditorPlugin::get_selected_palette_item);
}

void GridMapEditorPlugin::forward_3d_draw_over_viewport(Control *in_overlay) {
	const String text = grid_map_editor->_get_cursor_coordinates();
	if (text.is_empty()) {
		return;
	}

	const Point2 corner = Point2(20 * EDSCALE, in_overlay->get_size().y - 20 * EDSCALE);
	const Ref<Font> font = in_overlay->get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = in_overlay->get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));

	// Two dark copies one pixel off to either side keep the text readable on any background.
	struct Pass {
		Point2 offset;
		Color color;
	};
	const Pass passes[] = {
		{ Point2(1, 1), Color(0, 0, 0, 0.8) },
		{ Point2(-1, -1), Color(0, 0, 0, 0.8) },
		{ Point2(), Color(1, 1, 1, 1) },
	};
	for (const Pass &pass : passes) {
		in_overlay->draw_string(font, corner + pass.offset, text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, pass.color);
	}
}

void GridMapEditorPlugin::edit(Object *in_object) {
	RETURN_IF_NULL(grid_map_editor);
	grid_map_editor->edit(Object::cast_to<GridMap>(in_object));
}

bool GridMapEditorPlugin::handles(Object *in_object) const {
	return in_object->is_class("GridMap");
}

void GridMapEditorPlugin::make_visible(bool in_visible) {
	RETURN_IF_NULL(grid_map_editor);
	if (!in_visible) {
		grid_map_editor->_cancel_pending_move();
		grid_map_editor->_show_viewports_transform_gizmo(true);
		grid_map_editor->close();
		grid_map_editor->set_frame_enabled(false);

		MeshLibraryEditorPlugin::get_singleton()->make_visible(false);
		return;
	}

	// Selection mode is the default tool when none is pressed.
	if (grid_map_editor->mode_buttons_group->get_pressed_button() == nullptr) {
		grid_map_editor->select_mode_button->set_pressed(true);
	}
	grid_map_editor->_on_tool_mode_changed();
	grid_map_editor->make_visible();
	grid_map_editor->set_frame_enabled(true);
}

Array GridMapEditorPlugin::get_selected_cells() const {
	RETURN_VALUE_IF_NULL(grid_map_editor, Array());
	return grid_map_editor->_get_selected_cells();
}

void GridMapEditorPlugin::set_selection(const Vector3i &in_begin, const Vector3i &in_end_arg) {
	RETURN_IF_NULL(grid_map_editor);
	grid_map_editor->_set_selection(true, in_begin, in_end_arg);
}

bool GridMapEditorPlugin::has_selection() const {
	RETURN_VALUE_IF_NULL(grid_map_editor, false);
	return grid_map_editor->_has_selection();
}

void GridMapEditorPlugin::clear_selection() {
	RETURN_IF_NULL(grid_map_editor);
	grid_map_editor->_set_selection(false);
}

AABB GridMapEditorPlugin::get_selection() const {
	RETURN_VALUE_IF_NULL(grid_map_editor, AABB());
	return grid_map_editor->_get_selection();
}

GridMap *GridMapEditorPlugin::get_current_grid_map() const {
	RETURN_VALUE_IF_NULL(grid_map_editor, nullptr);
	return grid_map_editor->node;
}

void GridMapEditorPlugin::set_selected_palette_item(int in_item) const {
	RETURN_IF_NULL(grid_map_editor);
	GridMapEditor *editor = grid_map_editor;
	if (!editor->node || !editor->node->get_mesh_library().is_valid()) {
		return;
	}

	const int item_count = editor->node->get_mesh_library()->get_item_list().size();
	const int picked = GridMapEditorRules::clamp_palette_item(in_item, item_count);
	if (picked == editor->selected_palette) {
		return;
	}
	editor->selected_palette = picked;
	editor->_update_cursor_instance();
	editor->update_palette();
}

int GridMapEditorPlugin::get_selected_palette_item() const {
	RETURN_VALUE_IF_NULL(grid_map_editor, 0);
	const GridMapEditor *editor = grid_map_editor;
	const bool has_library = editor->node && editor->node->get_mesh_library().is_valid();
	return editor->selected_palette >= 0 && has_library ? editor->selected_palette : -1;
}
