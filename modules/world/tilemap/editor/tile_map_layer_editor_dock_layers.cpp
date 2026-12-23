/**************************************************************************/
/*  tile_map_layer_editor_dock_layers.cpp                                 */

#include "../tile_map_layer.h"
#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_cells.h"
#include "tile_map_layer_editor_rules.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/stage.h"

namespace {

// An entity belongs to the edited scene when the scene root owns it, or when the owner is an
// instance that the root opened for editing.
bool is_part_of_scene(const Entity *in_entity, const Entity *in_root) {
	if (in_entity == in_root) {
		return true;
	}
	const Entity *entity_owner = in_entity->get_owner();
	if (!entity_owner) {
		return false;
	}
	return entity_owner == in_root || in_root->is_editable_instance(entity_owner);
}

TileMapLayer::HighlightMode to_highlight_mode(TileMapLayerEditorRules::LayerHighlight in_highlight) {
	switch (in_highlight) {
		case TileMapLayerEditorRules::LayerHighlight::ABOVE:
			return TileMapLayer::HIGHLIGHT_MODE_ABOVE;
		case TileMapLayerEditorRules::LayerHighlight::BELOW:
			return TileMapLayer::HIGHLIGHT_MODE_BELOW;
		case TileMapLayerEditorRules::LayerHighlight::DEFAULT:
			break;
	}
	return TileMapLayer::HIGHLIGHT_MODE_DEFAULT;
}

TileMapCell proxied_cell(const Ref<TileSet> &in_tile_set, const TileMapCell &in_cell) {
	const Array target = in_tile_set->map_tile_proxy(in_cell.source_id, in_cell.get_atlas_coords(), in_cell.alternative_tile);
	return TileMapCell(target[0], target[1], target[2]);
}

void replace_with_proxies(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTRC("Replace Tiles with Proxies"));
	const TypedArray<Vector2i> used_cells = in_layer->get_used_cells();
	for (int i = 0; i < used_cells.size(); i++) {
		const Vector2i coords = used_cells[i];
		const TileMapCell before = in_layer->get_cell(coords);
		const TileMapCell after = proxied_cell(in_tile_set, before);
		if (before != after) {
			TileMapLayerEditorCells::add_do_cell(undo_redo, in_layer, coords, after);
			TileMapLayerEditorCells::add_undo_cell(undo_redo, in_layer, coords, before);
		}
	}
	undo_redo->commit_action();
}

} // namespace

TileMapLayer *TileMapLayerEditor::_get_edited_layer() const {
	return ObjectRegistry::get_instance<TileMapLayer>(edited_tile_map_layer_id);
}

void TileMapLayerEditor::_find_tile_map_layers_in_scene(Entity *in_current, const Entity *in_owner, Vector<TileMapLayer *> &out_list) const {
	RETURN_IF(!in_current || !in_owner);

	if (!is_part_of_scene(in_current, in_owner)) {
		return;
	}
	if (TileMapLayer *layer = Object::cast_to<TileMapLayer>(in_current)) {
		out_list.append(layer);
	}
	for (int i = 0; i < in_current->get_child_count(); i++) {
		_find_tile_map_layers_in_scene(in_current->get_child(i), in_owner, out_list);
	}
}

void TileMapLayerEditor::_update_tile_map_layers_in_scene_list_cache() {
	if (!layers_in_scene_list_cache_needs_update) {
		return;
	}
	Entity *scene_root = EditorNode::get_singleton()->get_edited_scene();
	if (!scene_root) {
		return;
	}

	tile_map_layers_in_scene_cache.clear();
	_find_tile_map_layers_in_scene(scene_root, scene_root, tile_map_layers_in_scene_cache);
	layers_in_scene_list_cache_needs_update = false;
}

void TileMapLayerEditor::_node_change(Entity *in_node_arg) {
	if (layers_in_scene_list_cache_needs_update) {
		return;
	}
	if (in_node_arg->is_part_of_edited_scene() && Object::cast_to<TileMapLayer>(in_node_arg)) {
		layers_in_scene_list_cache_needs_update = true;
	}
}

void TileMapLayerEditor::_watch_stage(bool in_watch) {
	Stage *stage = get_stage();
	const Callable on_change = member_callable(this, &TileMapLayerEditor::_node_change);
	for (const char *signal_name : { "entity_added", "entity_removed" }) {
		if (in_watch) {
			stage->connect(signal_name, on_change);
		} else {
			stage->disconnect(signal_name, on_change);
		}
	}
}

void TileMapLayerEditor::_watch_layer(TileMapLayer *in_layer, bool in_watch) {
	const Callable on_change = member_callable(this, &TileMapLayerEditor::_tile_map_layer_changed);
	for (const StringName &signal_name : { CoreStringName(changed), SCENE_NAME(visibility_changed) }) {
		if (in_watch) {
			in_layer->connect(signal_name, on_change);
		} else {
			in_layer->disconnect(signal_name, on_change);
		}
	}
}

void TileMapLayerEditor::_select_previous_layer_pressed() {
	_layers_select_next_or_previous(false);
}

void TileMapLayerEditor::_select_next_layer_pressed() {
	_layers_select_next_or_previous(true);
}

void TileMapLayerEditor::_select_all_layers_pressed() {
	EditorNode *editor = EditorNode::get_singleton();
	Entity *scene_root = editor->get_edited_scene();
	RETURN_IF_NULL(scene_root);

	EditorSelection *selection = editor->get_editor_selection();
	selection->clear();
	if (tile_map_layers_in_scene_cache.size() == 1) {
		TileMapLayer *only_layer = tile_map_layers_in_scene_cache[0];
		editor->edit_entity(only_layer);
		selection->add_entity(only_layer);
		return;
	}

	_update_tile_map_layers_in_scene_list_cache();
	Ref<MultiEntityEdit> multi_edit = heap_new(MultiEntityEdit);
	for (TileMapLayer *layer : tile_map_layers_in_scene_cache) {
		multi_edit->add_node(scene_root->get_path_to(layer));
		selection->add_entity(layer);
	}
	editor->push_item(multi_edit.ptr());
}

void TileMapLayerEditor::_layers_select_next_or_previous(bool in_next) {
	const TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	EditorNode *editor = EditorNode::get_singleton();
	RETURN_IF_NULL(editor->get_edited_scene());

	_update_tile_map_layers_in_scene_list_cache();
	// The cache can be empty when the edited layer lives outside the edited scene.
	if (tile_map_layers_in_scene_cache.is_empty()) {
		return;
	}
	int edited_index = -1;
	for (int i = 0; i < tile_map_layers_in_scene_cache.size() && edited_index < 0; i++) {
		if (tile_map_layers_in_scene_cache[i] == edited_layer) {
			edited_index = i;
		}
	}
	const int next_index = TileMapLayerEditorRules::cycled_index(edited_index, in_next ? 1 : -1, tile_map_layers_in_scene_cache.size());
	TileMapLayer *next_layer = tile_map_layers_in_scene_cache[next_index];
	RETURN_IF_NULL(next_layer);

	editor->edit_entity(next_layer);
	editor->get_editor_selection()->clear();
	editor->get_editor_selection()->add_entity(next_layer);
}

void TileMapLayerEditor::_update_layers_selector() {
	const bool has_layer = _get_edited_layer() != nullptr;
	select_all_layers->set_visible(has_layer);
	select_next_layer->set_disabled(!has_layer);
	select_previous_layer->set_disabled(!has_layer);

	_update_layer_selector_layout(get_current_layout() == EditorDock::DockLayout::DOCK_LAYOUT_VERTICAL);
}

void TileMapLayerEditor::_clear_all_layers_highlighting() {
	_update_tile_map_layers_in_scene_list_cache();
	for (TileMapLayer *layer : tile_map_layers_in_scene_cache) {
		layer->set_highlight_mode(TileMapLayer::HIGHLIGHT_MODE_DEFAULT);
	}
}

void TileMapLayerEditor::_update_all_layers_highlighting() {
	if (!EditorNode::get_singleton()->get_edited_scene()) {
		return;
	}
	const TileMapLayer *edited_layer = _get_edited_layer();
	const bool highlight_enabled = GET_EDITOR_SETTING("editors/tiles_editor/highlight_selected_layer");
	if (!edited_layer || !highlight_enabled) {
		return;
	}

	_update_tile_map_layers_in_scene_list_cache();
	const int edited_z = edited_layer->get_z_index();
	bool after_edited = false;
	for (TileMapLayer *layer : tile_map_layers_in_scene_cache) {
		const bool is_edited = layer == edited_layer;
		after_edited = after_edited || is_edited;
		layer->set_highlight_mode(to_highlight_mode(TileMapLayerEditorRules::layer_highlight(is_edited, after_edited, layer->get_z_index(), edited_z)));
	}
}

void TileMapLayerEditor::_highlight_selected_layer_button_toggled(bool in_pressed) {
	if (!_get_edited_layer()) {
		return;
	}

	EditorSettings::get_singleton()->set("editors/tiles_editor/highlight_selected_layer", in_pressed);
	if (in_pressed) {
		_update_all_layers_highlighting();
	} else {
		_clear_all_layers_highlighting();
	}
}

void TileMapLayerEditor::_on_grid_toggled(bool in_pressed) {
	EditorSettings::get_singleton()->set("editors/tiles_editor/display_grid", in_pressed);
	CanvasItemEditor::get_singleton()->update_viewport();
}

void TileMapLayerEditor::_sync_toggle_buttons() {
	toggle_grid_button->set_pressed_no_signal(GET_EDITOR_SETTING("editors/tiles_editor/display_grid"));
	toggle_highlight_selected_layer_button->set_pressed_no_signal(GET_EDITOR_SETTING("editors/tiles_editor/highlight_selected_layer"));
}

void TileMapLayerEditor::_advanced_menu_button_id_pressed(int in_id_arg) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}
	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	switch (in_id_arg) {
		case ADVANCED_MENU_REPLACE_WITH_PROXIES:
			replace_with_proxies(edited_layer, tile_set);
			break;
		default:
			break;
	}
}
