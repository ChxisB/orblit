/**************************************************************************/
/*  tile_map_layer_editor.cpp                                             */

#include "tile_map_layer_editor.h"

#include "../tile_map_layer.h"
#include "tiles_editor_plugin.h"

#include "core/input/input.h"
#include "core/math/geometry_planar.h"
#include "core/math/random_pcg.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/stage.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/split_container.h"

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

void TileMapLayerSubEditorPlugin::_add_to_output_if_tile_changed(HashMap<Vector2i, TileMapCell> &in_output, const TileMapLayer *in_layer, Vector2i in_coords, const TileMapCell &in_cell) {
	if (in_cell != in_layer->get_cell(in_coords)) {
		in_output[in_coords] = in_cell;
	}
}

void TileMapLayerSubEditorPlugin::draw_tile_coords_over_viewport(Control *in_overlay, const TileMapLayer *in_edited_layer, Ref<TileSet> in_tile_set, bool in_show_rectangle_size, const Vector2i &in_rectangle_origin) {
	Point2 msgpos = Point2(20 * EDSCALE, in_overlay->get_size().y - 20 * EDSCALE);
	String text = String(in_tile_set->local_to_map(in_edited_layer->get_local_mouse_position()));

	if (in_show_rectangle_size) {
		Vector2i rect_size = in_tile_set->local_to_map(in_edited_layer->get_local_mouse_position()) - in_tile_set->local_to_map(in_rectangle_origin);
		text += vformat(" %s (%dx%d)", TTR("Drawing Rect:"), Math::abs(rect_size.x) + 1, Math::abs(rect_size.y) + 1);
	}

	Ref<Font> font = in_overlay->get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	int font_size = in_overlay->get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));

	in_overlay->draw_string(font, msgpos + Point2(1, 1), text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, Color(0, 0, 0, 0.8));
	in_overlay->draw_string(font, msgpos + Point2(-1, -1), text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, Color(0, 0, 0, 0.8));
	in_overlay->draw_string(font, msgpos, text, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, Color(1, 1, 1, 1));
}

void TileMapLayerEditorTilesPlugin::tile_set_changed() {
	_update_fix_selected_and_hovered();
	_update_tile_set_sources_list();
	_update_source_display();
	_update_patterns_list();
}

void TileMapLayerEditorTilesPlugin::_on_random_tile_checkbox_toggled(bool in_pressed) {
	scatter_controls_container->set_visible(in_pressed);
}

void TileMapLayerEditorTilesPlugin::_on_scattering_spinbox_changed(double in_value) {
	scattering = in_value;
}

void TileMapLayerEditorTilesPlugin::_update_toolbar() {
	// Stop dragging if needed.
	_stop_dragging();

	// Show only the correct settings.
	const BaseButton *pressed_tool = tool_buttons_group->get_pressed_button();
	bool using_select = (pressed_tool == select_tool_button);
	tools_settings_vsep->set_visible(!using_select);
	picker_button->set_visible(!using_select);
	erase_button->set_visible(!using_select);
	random_tile_toggle->set_visible(!using_select);
	bucket_contiguous_checkbox->set_visible(!using_select && pressed_tool == bucket_tool_button);
	scatter_controls_container->set_visible(!using_select && random_tile_toggle->is_pressed());
	CanvasItemEditor::get_singleton()->set_current_tool(CanvasItemManipulator::TOOL_SELECT);
}

void TileMapLayerEditorTilesPlugin::_update_transform_buttons() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null() || selection_pattern.is_null()) {
		return;
	}

	if (tile_set->get_tile_shape() != TileSet::TILE_SHAPE_SQUARE && selection_pattern->get_size() != Vector2i(1, 1)) {
		_set_transform_buttons_state({ transform_button_flip_h, transform_button_flip_v }, { transform_button_rotate_left, transform_button_rotate_right },
				TTRC("Can't rotate patterns when using non-square tile grid."));
	} else {
		_set_transform_buttons_state({ transform_button_rotate_left, transform_button_rotate_right, transform_button_flip_h, transform_button_flip_v }, {}, "");
	}
}

void TileMapLayerEditorTilesPlugin::_set_transform_buttons_state(const Vector<Button *> &in_enabled_buttons, const Vector<Button *> &in_disabled_buttons, const String &in_why_disabled) {
	for (Button *button : in_enabled_buttons) {
		button->set_disabled(false);
		button->set_tooltip_text("");
	}
	for (Button *button : in_disabled_buttons) {
		button->set_disabled(true);
		button->set_tooltip_text(in_why_disabled);
	}
}

void TileMapLayerEditorTilesPlugin::_update_translation() {
	paint_tool_button->set_tooltip_text(TTR("Shift: Draw line.") + "\n" + vformat(TTR("%s+Shift: Draw rectangle."), keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL)));

	if (scene_tiles_list->is_visible_in_stage()) {
		_update_scenes_collection_view();
		_update_tile_set_sources_list();
	}
	_update_patterns_list();
}

Vector<TileMapLayerSubEditorPlugin::TabData> TileMapLayerEditorTilesPlugin::get_tabs() const {
	Vector<TileMapLayerSubEditorPlugin::TabData> tabs;
	Vector<Control *> toolbar_controls;
	toolbar_controls.push_back(tilemap_tiles_tools_buttons);
	toolbar_controls.push_back(tools_settings);
	toolbar_controls.push_back(tools_settings_vsep);
	tabs.push_back({ toolbar_controls, wide_toolbar, tiles_bottom_panel });
	tabs.push_back({ toolbar_controls, wide_toolbar, patterns_mc });
	return tabs;
}

void TileMapLayerEditorTilesPlugin::_tab_changed() {
	if (tiles_bottom_panel->is_visible_in_stage()) {
		_update_selection_pattern_from_tileset_tiles_selection();
	} else if (patterns_mc->is_visible_in_stage()) {
		_update_selection_pattern_from_tileset_pattern_selection();
	}
}

void TileMapLayerEditorTilesPlugin::_update_tile_set_sources_list() {
	// Update the sources.
	int old_current = sources_list->get_current();
	int old_source = -1;
	if (old_current > -1) {
		old_source = sources_list->get_item_metadata(old_current);
	} else {
		old_source = sources_list->get_meta("old_source", -1);
	}
	sources_list->set_meta("old_source", old_source);
	sources_list->clear();
	sources_list->tile_set = Ref<TileSet>();

	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}
	sources_list->tile_set = tile_set;

	if (!tile_set->has_source(old_source)) {
		old_source = -1;
	}

	List<int> source_ids = TilesEditorUtils::get_singleton()->get_sorted_sources(tile_set);
	for (const int &source_id : source_ids) {
		TileSetSource *source = *tile_set->get_source(source_id);

		Ref<Texture2D> texture;
		String item_text;

		// Common to all type of sources.
		if (!source->get_name().is_empty()) {
			item_text = source->get_name();
		}

		// Atlas source.
		TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
		if (atlas_source) {
			texture = atlas_source->get_texture();
			if (item_text.is_empty()) {
				if (texture.is_valid()) {
					item_text = texture->get_path().get_file();
				} else {
					item_text = vformat(TTR("No Texture Atlas Source (ID: %d)"), source_id);
				}
			}
		}

		// Scene collection source.
		TileSetScenesCollectionSource *scene_collection_source = Object::cast_to<TileSetScenesCollectionSource>(source);
		if (scene_collection_source) {
			texture = tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("Prefab"));
			if (item_text.is_empty()) {
				if (scene_collection_source->get_scene_tiles_count() > 0) {
					item_text = vformat(TTR("Scene Collection Source (ID: %d)"), source_id);
				} else {
					item_text = vformat(TTR("Empty Scene Collection Source (ID: %d)"), source_id);
				}
			}
		}

		// Use default if not valid.
		if (item_text.is_empty()) {
			item_text = vformat(TTR("Unknown Type Source (ID: %d)"), source_id);
		}
		if (texture.is_null()) {
			texture = missing_atlas_texture_icon;
		}

		sources_list->add_item(item_text, texture);
		sources_list->set_item_metadata(-1, source_id);
	}

	if (sources_list->get_item_count() > 0) {
		if (old_source >= 0) {
			for (int i = 0; i < sources_list->get_item_count(); i++) {
				if ((int)sources_list->get_item_metadata(i) == old_source) {
					sources_list->set_current(i);
					sources_list->ensure_current_is_visible();
					break;
				}
			}
		} else {
			sources_list->set_current(0);
		}
		sources_list->emit_signal(SCENE_NAME(item_selected), sources_list->get_current());
	}

	// Synchronize the lists.
	TilesEditorUtils::get_singleton()->set_sources_lists_current(sources_list->get_current());
}

void TileMapLayerEditorTilesPlugin::_update_source_display() {
	// Update the atlas display.
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	int source_index = sources_list->get_current();
	if (source_index >= 0 && source_index < sources_list->get_item_count()) {
		atlas_sources_split_container->show();
		missing_source_label->hide();

		int source_id = sources_list->get_item_metadata(source_index);
		TileSetSource *source = *tile_set->get_source(source_id);
		TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
		TileSetScenesCollectionSource *scenes_collection_source = Object::cast_to<TileSetScenesCollectionSource>(source);

		if (atlas_source) {
			scene_tiles_list->hide();
			invalid_source_label->hide();
			tile_atlas_view->show();
			_update_atlas_view();
		} else if (scenes_collection_source) {
			tile_atlas_view->hide();
			invalid_source_label->hide();
			scene_tiles_list->show();
			_update_scenes_collection_view();
		} else {
			tile_atlas_view->hide();
			scene_tiles_list->hide();
			invalid_source_label->show();
		}
	} else {
		atlas_sources_split_container->hide();
		missing_source_label->show();

		tile_atlas_view->hide();
		scene_tiles_list->hide();
		invalid_source_label->hide();
	}
}

void TileMapLayerEditorTilesPlugin::_patterns_item_list_gui_input(const Ref<InputEvent> &in_event) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	if (ED_IS_SHORTCUT("tiles_editor/paste", in_event) && in_event->is_pressed() && !in_event->is_echo()) {
		select_last_pattern = true;
		int new_pattern_index = tile_set->get_patterns_count();
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(TTR("Add TileSet pattern"));
		undo_redo->add_do_method(*tile_set, "add_pattern", tile_map_clipboard, new_pattern_index);
		undo_redo->add_undo_method(*tile_set, "remove_pattern", new_pattern_index);
		undo_redo->commit_action();
		patterns_item_list->accept_event();
	}

	if (ED_IS_SHORTCUT("tiles_editor/delete", in_event) && in_event->is_pressed() && !in_event->is_echo()) {
		Vector<int> selected = patterns_item_list->get_selected_items();
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(TTR("Remove TileSet patterns"));
		for (int i = 0; i < selected.size(); i++) {
			int pattern_index = selected[i];
			undo_redo->add_do_method(*tile_set, "remove_pattern", pattern_index);
			undo_redo->add_undo_method(*tile_set, "add_pattern", tile_set->get_pattern(pattern_index), pattern_index);
		}
		undo_redo->commit_action();
		patterns_item_list->accept_event();
	}
}

void TileMapLayerEditorTilesPlugin::_pattern_preview_done(Ref<TileMapPattern> in_pattern, Ref<Texture2D> in_texture) {
	// TODO optimize ?
	for (int i = 0; i < patterns_item_list->get_item_count(); i++) {
		if (patterns_item_list->get_item_metadata(i) == in_pattern) {
			patterns_item_list->set_item_icon(i, in_texture);
			break;
		}
	}
}

void TileMapLayerEditorTilesPlugin::_update_patterns_list() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	// Recreate the items.
	patterns_item_list->clear();
	for (int i = 0; i < tile_set->get_patterns_count(); i++) {
		int id = patterns_item_list->add_item("");
		patterns_item_list->set_item_metadata(id, tile_set->get_pattern(i));
		patterns_item_list->set_item_tooltip(id, vformat(TTR("Index: %d"), i));
		TilesEditorUtils::get_singleton()->queue_pattern_preview(tile_set, tile_set->get_pattern(i), member_callable(this, &TileMapLayerEditorTilesPlugin::_pattern_preview_done));
	}

	// Update the label visibility.
	patterns_help_label->set_visible(patterns_item_list->get_item_count() == 0);

	// Added a new pattern, thus select the last one.
	if (select_last_pattern) {
		patterns_item_list->select(tile_set->get_patterns_count() - 1);
		patterns_item_list->grab_focus(true);
		_update_selection_pattern_from_tileset_pattern_selection();
	}
	select_last_pattern = false;
}

void TileMapLayerEditorTilesPlugin::_update_atlas_view() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	int source_id = sources_list->get_item_metadata(sources_list->get_current());
	TileSetSource *source = *tile_set->get_source(source_id);
	TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
	RETURN_IF_NULL(atlas_source);

	tile_atlas_view->set_atlas_source(*tile_set, atlas_source, source_id);
	TilesEditorUtils::get_singleton()->synchronize_atlas_view(tile_atlas_view);
	tile_atlas_control->queue_redraw();
}

void TileMapLayerEditorTilesPlugin::_update_scenes_collection_view() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	int source_id = sources_list->get_item_metadata(sources_list->get_current());
	TileSetSource *source = *tile_set->get_source(source_id);
	TileSetScenesCollectionSource *scenes_collection_source = Object::cast_to<TileSetScenesCollectionSource>(source);
	RETURN_IF_NULL(scenes_collection_source);

	// Clear the list.
	scene_tiles_list->clear();

	// Rebuild the list.
	for (int i = 0; i < scenes_collection_source->get_scene_tiles_count(); i++) {
		int scene_id = scenes_collection_source->get_scene_tile_id(i);

		Ref<Prefab> scene = scenes_collection_source->get_scene_tile_scene(scene_id);

		int item_index = 0;
		if (scene.is_valid()) {
			item_index = scene_tiles_list->add_item(vformat("%s (Path: %s, ID: %d)", scene->get_path().get_file().get_basename(), scene->get_path(), scene_id));
			EditorResourcePreview::get_singleton()->queue_edited_resource_preview(scene, member_callable(this, &TileMapLayerEditorTilesPlugin::_scene_thumbnail_done).bind(i));
		} else {
			item_index = scene_tiles_list->add_item(TTR("Tile with Invalid Scene"), tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("Prefab")));
		}
		scene_tiles_list->set_item_metadata(item_index, scene_id);

		// Check if in selection.
		if (tile_set_selection.has(TileMapCell(source_id, Vector2i(), scene_id))) {
			scene_tiles_list->select(item_index, false);
		}
	}
	if (scene_tiles_list->get_item_count() == 0) {
		scene_tiles_list->add_item(TTR("The selected scene collection source has no scenes. Add scenes in the TileSet bottom tab."));
		scene_tiles_list->set_item_disabled(-1, true);
	}

	// Icon size update.
	int int_size = int(GET_EDITOR_SETTING("filesystem/file_dialog/thumbnail_size")) * EDSCALE;
	scene_tiles_list->set_fixed_icon_size(Vector2(int_size, int_size));
}

void TileMapLayerEditorTilesPlugin::_scene_thumbnail_done(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_index) {
	if (in_index >= 0 && in_index < scene_tiles_list->get_item_count()) {
		scene_tiles_list->set_item_icon(in_index, in_preview);
	}
}

void TileMapLayerEditorTilesPlugin::_scenes_list_multi_selected(int in_index, bool in_selected) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	// Add or remove the Tile form the selection.
	int scene_id = scene_tiles_list->get_item_metadata(in_index);
	int source_id = sources_list->get_item_metadata(sources_list->get_current());
	TileSetSource *source = *tile_set->get_source(source_id);
	TileSetScenesCollectionSource *scenes_collection_source = Object::cast_to<TileSetScenesCollectionSource>(source);
	RETURN_IF_NULL(scenes_collection_source);

	TileMapCell selected = TileMapCell(source_id, Vector2i(), scene_id);

	// Clear the selection if shift is not pressed.
	if (!Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		tile_set_selection.clear();
	}

	if (in_selected) {
		tile_set_selection.insert(selected);
	} else {
		if (tile_set_selection.has(selected)) {
			tile_set_selection.erase(selected);
		}
	}

	_update_selection_pattern_from_tileset_tiles_selection();
}

void TileMapLayerEditorTilesPlugin::_scenes_list_lmb_empty_clicked(const Vector2 &in_pos_arg, MouseButton in_mouse_button_index) {
	if (in_mouse_button_index != MouseButton::LEFT) {
		return;
	}

	scene_tiles_list->deselect_all();
	tile_set_selection.clear();
	tile_map_selection.clear();
	selection_pattern.instantiate();
	_update_selection_pattern_from_tileset_tiles_selection();
}

void TileMapLayerEditorTilesPlugin::_update_theme() {
	source_sort_button->set_button_icon(tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("Sort")));
	select_tool_button->set_button_icon(tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("ToolSelect")));
	paint_tool_button->set_button_icon(tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("Edit")));
	line_tool_button->set_button_icon(tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("Line")));
	rect_tool_button->set_button_icon(tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("Rectangle")));
	bucket_tool_button->set_button_icon(tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("Bucket")));

	picker_button->set_button_icon(tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("ColorPick")));
	erase_button->set_button_icon(tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("Eraser")));
	random_tile_toggle->set_button_icon(tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("RandomNumberGenerator")));

	transform_button_rotate_left->set_button_icon(tiles_bottom_panel->get_editor_theme_icon("RotateLeft"));
	transform_button_rotate_right->set_button_icon(tiles_bottom_panel->get_editor_theme_icon("RotateRight"));
	transform_button_flip_h->set_button_icon(tiles_bottom_panel->get_editor_theme_icon("MirrorX"));
	transform_button_flip_v->set_button_icon(tiles_bottom_panel->get_editor_theme_icon("MirrorY"));

	missing_atlas_texture_icon = tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("TileSet"));
	_update_tile_set_sources_list();
}

bool TileMapLayerEditorTilesPlugin::forward_canvas_gui_input(const Ref<InputEvent> &in_event) {
	if (!(tiles_bottom_panel->is_visible_in_stage() || patterns_mc->is_visible_in_stage())) {
		// If the bottom editor is not visible, we ignore inputs.
		return false;
	}

	if (CanvasItemEditor::get_singleton()->get_current_tool() != CanvasItemManipulator::TOOL_SELECT) {
		_stop_dragging();
		return false;
	}

	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return false;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return false;
	}

	// Shortcuts
	if (ED_IS_SHORTCUT("tiles_editor/cut", in_event) || ED_IS_SHORTCUT("tiles_editor/copy", in_event)) {
		// Fill in the clipboard.
		if (!tile_map_selection.is_empty()) {
			tile_map_clipboard.instantiate();
			TypedArray<Vector2i> coords_array;
			for (const Vector2i &E : tile_map_selection) {
				coords_array.push_back(E);
			}
			tile_map_clipboard = edited_layer->get_pattern(coords_array);
		}

		if (ED_IS_SHORTCUT("tiles_editor/cut", in_event)) {
			// Delete selected tiles.
			if (!tile_map_selection.is_empty()) {
				EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
				undo_redo->create_action(TTR("Delete tiles"));
				for (const Vector2i &coords : tile_map_selection) {
					undo_redo->add_do_method(edited_layer, "set_cell", coords, TileSet::INVALID_SOURCE, TileSetSource::INVALID_ATLAS_COORDS, TileSetSource::INVALID_TILE_ALTERNATIVE);
					undo_redo->add_undo_method(edited_layer, "set_cell", coords, edited_layer->get_cell_source_id(coords), edited_layer->get_cell_atlas_coords(coords), edited_layer->get_cell_alternative_tile(coords));
				}
				undo_redo->add_undo_method(this, "_set_tile_map_selection", _get_tile_map_selection());
				tile_map_selection.clear();
				undo_redo->add_do_method(this, "_set_tile_map_selection", _get_tile_map_selection());
				undo_redo->commit_action();
			}
		}

		return true;
	}
	if (ED_IS_SHORTCUT("tiles_editor/paste", in_event)) {
		if (drag_type == DRAG_TYPE_NONE) {
			drag_type = DRAG_TYPE_CLIPBOARD_PASTE;
		}
		CanvasItemEditor::get_singleton()->update_viewport();
		return true;
	}
	if (ED_IS_SHORTCUT("tiles_editor/cancel", in_event)) {
		if (drag_type == DRAG_TYPE_CLIPBOARD_PASTE) {
			drag_type = DRAG_TYPE_NONE;
			CanvasItemEditor::get_singleton()->update_viewport();
			return true;
		}
	}
	if (ED_IS_SHORTCUT("tiles_editor/delete", in_event)) {
		// Delete selected tiles.
		if (!tile_map_selection.is_empty()) {
			EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
			undo_redo->create_action(TTR("Delete tiles"));
			for (const Vector2i &coords : tile_map_selection) {
				undo_redo->add_do_method(edited_layer, "set_cell", coords, TileSet::INVALID_SOURCE, TileSetSource::INVALID_ATLAS_COORDS, TileSetSource::INVALID_TILE_ALTERNATIVE);
				undo_redo->add_undo_method(edited_layer, "set_cell", coords, edited_layer->get_cell_source_id(coords), edited_layer->get_cell_atlas_coords(coords), edited_layer->get_cell_alternative_tile(coords));
			}
			undo_redo->add_undo_method(this, "_set_tile_map_selection", _get_tile_map_selection());
			tile_map_selection.clear();
			undo_redo->add_do_method(this, "_set_tile_map_selection", _get_tile_map_selection());
			undo_redo->commit_action();
		}
		return true;
	}

	Ref<InputEventKey> k = in_event;
	if (k.is_valid() && k->is_pressed() && !k->is_echo()) {
		for (BaseButton *b : viewport_shortcut_buttons) {
			if (b->is_disabled()) {
				continue;
			}

			if (b->get_shortcut().is_valid() && b->get_shortcut()->matches_event(in_event)) {
				if (b->is_toggle_mode()) {
					b->set_pressed(b->get_button_group().is_valid() || !b->is_pressed());
				} else {
					// Can't press a button without toggle mode, so just emit the signal directly.
					b->emit_signal(SCENE_NAME(pressed));
				}
				return true;
			}
		}
	}

	Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid()) {
		has_mouse = true;
		Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited_layer->get_global_transform_with_canvas();
		Vector2 mpos = xform.affine_inverse().xform(mm->get_position());

		if (edited_layer->local_to_map(drag_last_mouse_pos) != edited_layer->local_to_map(mpos)) {
			pattern_rng.randomize();
			rng_base_state = pattern_rng.get_state();
		}

		switch (drag_type) {
			case DRAG_TYPE_PAINT: {
				HashMap<Vector2i, TileMapCell> to_draw = _draw_line(drag_start_mouse_pos, drag_last_mouse_pos, mpos, drag_erasing);
				for (const KeyValue<Vector2i, TileMapCell> &E : to_draw) {
					Vector2i coords = E.key;
					if (!drag_modified.has(coords)) {
						drag_modified.insert(coords, edited_layer->get_cell(coords));
						if (!drag_erasing && E.value.source_id == TileSet::INVALID_SOURCE) {
							continue;
						}
						edited_layer->set_cell(coords, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
					}
				}
				_fix_invalid_tiles_in_tile_map_selection();
			} break;
			case DRAG_TYPE_BUCKET: {
				Vector<Vector2i> line = TileMapLayerEditor::get_line(edited_layer, tile_set->local_to_map(drag_last_mouse_pos), tile_set->local_to_map(mpos));
				for (int i = 0; i < line.size(); i++) {
					if (!drag_modified.has(line[i])) {
						HashMap<Vector2i, TileMapCell> to_draw = _draw_bucket_fill(line[i], bucket_contiguous_checkbox->is_pressed(), drag_erasing);
						for (const KeyValue<Vector2i, TileMapCell> &E : to_draw) {
							Vector2i coords = E.key;
							if (!drag_modified.has(coords)) {
								drag_modified.insert(coords, edited_layer->get_cell(coords));
								if (!drag_erasing && E.value.source_id == TileSet::INVALID_SOURCE) {
									continue;
								}
								edited_layer->set_cell(coords, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
							}
						}
					}
				}
				_fix_invalid_tiles_in_tile_map_selection();
			} break;
			default:
				break;
		}
		drag_last_mouse_pos = mpos;
		CanvasItemEditor::get_singleton()->update_viewport();

		return true;
	}

	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid()) {
		has_mouse = true;
		Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited_layer->get_global_transform_with_canvas();
		Vector2 mpos = xform.affine_inverse().xform(mb->get_position());

		const BaseButton *pressed_tool = tool_buttons_group->get_pressed_button();
		if (mb->get_button_index() == MouseButton::LEFT || mb->get_button_index() == MouseButton::RIGHT) {
			if (mb->is_pressed()) {
				// Pressed
				if (erase_button->is_pressed() || mb->get_button_index() == MouseButton::RIGHT) {
					drag_erasing = true;
				}

				if (drag_type == DRAG_TYPE_CLIPBOARD_PASTE) {
					// Cancel tile pasting on right-click
					if (mb->get_button_index() == MouseButton::RIGHT) {
						drag_type = DRAG_TYPE_NONE;
					}
				} else if (pressed_tool == select_tool_button) {
					drag_start_mouse_pos = mpos;
					if (tile_map_selection.has(tile_set->local_to_map(drag_start_mouse_pos)) && !mb->is_shift_pressed() && !mb->is_command_or_control_pressed()) {
						// Move the selection
						_update_selection_pattern_from_tilemap_selection(); // Make sure the pattern is up to date before moving.
						drag_type = DRAG_TYPE_MOVE;
						drag_modified.clear();
						for (const Vector2i &E : tile_map_selection) {
							Vector2i coords = E;
							drag_modified.insert(coords, edited_layer->get_cell(coords));
							edited_layer->set_cell(coords, TileSet::INVALID_SOURCE, TileSetSource::INVALID_ATLAS_COORDS, TileSetSource::INVALID_TILE_ALTERNATIVE);
						}
					} else {
						// Select tiles
						drag_type = DRAG_TYPE_SELECT;
					}
				} else {
					// Check if we are picking a tile.
					if (picker_button->is_pressed() || (Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL) && !Input::get_singleton()->is_key_pressed(Key::SHIFT))) {
						drag_type = DRAG_TYPE_PICK;
						drag_start_mouse_pos = mpos;
					} else {
						// Paint otherwise.
						if (pressed_tool == paint_tool_button && !Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL) && !Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
							drag_type = DRAG_TYPE_PAINT;
							drag_start_mouse_pos = mpos;
							drag_modified.clear();
							HashMap<Vector2i, TileMapCell> to_draw = _draw_line(drag_start_mouse_pos, mpos, mpos, drag_erasing);
							for (const KeyValue<Vector2i, TileMapCell> &E : to_draw) {
								if (!drag_erasing && E.value.source_id == TileSet::INVALID_SOURCE) {
									continue;
								}
								Vector2i coords = E.key;
								if (!drag_modified.has(coords)) {
									drag_modified.insert(coords, edited_layer->get_cell(coords));
								}
								edited_layer->set_cell(coords, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
							}
							_fix_invalid_tiles_in_tile_map_selection();
						} else if (pressed_tool == line_tool_button || (pressed_tool == paint_tool_button && Input::get_singleton()->is_key_pressed(Key::SHIFT) && !Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL))) {
							drag_type = DRAG_TYPE_LINE;
							drag_start_mouse_pos = mpos;
							drag_modified.clear();
						} else if (pressed_tool == rect_tool_button || (pressed_tool == paint_tool_button && Input::get_singleton()->is_key_pressed(Key::SHIFT) && Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL))) {
							drag_type = DRAG_TYPE_RECT;
							drag_start_mouse_pos = mpos;
							drag_modified.clear();
						} else if (pressed_tool == bucket_tool_button) {
							drag_type = DRAG_TYPE_BUCKET;
							drag_start_mouse_pos = mpos;
							drag_modified.clear();
							Vector<Vector2i> line = TileMapLayerEditor::get_line(edited_layer, tile_set->local_to_map(drag_last_mouse_pos), tile_set->local_to_map(mpos));
							for (int i = 0; i < line.size(); i++) {
								if (!drag_modified.has(line[i])) {
									HashMap<Vector2i, TileMapCell> to_draw = _draw_bucket_fill(line[i], bucket_contiguous_checkbox->is_pressed(), drag_erasing);
									for (const KeyValue<Vector2i, TileMapCell> &E : to_draw) {
										Vector2i coords = E.key;
										if (!drag_modified.has(coords)) {
											drag_modified.insert(coords, edited_layer->get_cell(coords));
											if (!drag_erasing && E.value.source_id == TileSet::INVALID_SOURCE) {
												continue;
											}
											edited_layer->set_cell(coords, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
										}
									}
								}
							}
							_fix_invalid_tiles_in_tile_map_selection();
						}
					}
				}

			} else {
				// Released.
				if (drag_type == DRAG_TYPE_NONE) {
					drag_erasing = false;
					return false;
				} else {
					_stop_dragging();
				}
				drag_erasing = false;
			}

			CanvasItemEditor::get_singleton()->update_viewport();

			return true;
		}
		drag_last_mouse_pos = mpos;
	}

	return false;
}

void TileMapLayerEditorTilesPlugin::forward_canvas_draw_over_viewport(Control *in_overlay) {
	const TileMapLayer *edited_layer = _get_edited_layer();
	Ref<TileSet> tile_set = edited_layer->get_tile_set();

	Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited_layer->get_global_transform_with_canvas();
	Vector2 mpos = edited_layer->get_local_mouse_position();
	Vector2i tile_shape_size = tile_set->get_tile_size();
	bool drawing_rect = false;

	// Draw the selection.
	const BaseButton *pressed_tool = tool_buttons_group->get_pressed_button();
	if ((tiles_bottom_panel->is_visible_in_stage() || patterns_mc->is_visible_in_stage()) && pressed_tool == select_tool_button) {
		// In select mode, we only draw the current selection if we are modifying it (pressing control or shift).
		if (drag_type == DRAG_TYPE_MOVE || (drag_type == DRAG_TYPE_SELECT && !Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL) && !Input::get_singleton()->is_key_pressed(Key::SHIFT))) {
			// Do nothing.
		} else {
			Color grid_color = GET_EDITOR_SETTING("editors/tiles_editor/grid_color");
			Color selection_color = Color::from_hsv(Math::fposmod(grid_color.get_h() + 0.5, 1.0), grid_color.get_s(), grid_color.get_v(), 1.0);
			tile_set->draw_cells_outline(in_overlay, tile_map_selection, selection_color, xform);
		}
	}

	// Handle the preview of the tiles to be placed.
	if ((tiles_bottom_panel->is_visible_in_stage() || patterns_mc->is_visible_in_stage()) && CanvasItemEditor::get_singleton()->get_current_tool() == CanvasItemManipulator::TOOL_SELECT && has_mouse) { // Only if the tilemap editor is opened and the viewport is hovered.
		HashMap<Vector2i, TileMapCell> preview;
		Rect2i drawn_grid_rect;

		if (drag_type == DRAG_TYPE_PICK) {
			// Draw the area being picked.
			Rect2i rect = Rect2i(tile_set->local_to_map(drag_start_mouse_pos), tile_set->local_to_map(mpos) - tile_set->local_to_map(drag_start_mouse_pos)).abs();
			rect.size += Vector2i(1, 1);
			for (int x = rect.position.x; x < rect.get_end().x; x++) {
				for (int y = rect.position.y; y < rect.get_end().y; y++) {
					Vector2i coords = Vector2i(x, y);
					if (edited_layer->get_cell_source_id(coords) != TileSet::INVALID_SOURCE) {
						Transform2D tile_xform(0, tile_shape_size, 0, tile_set->map_to_local(coords));
						tile_set->draw_tile_shape(in_overlay, xform * tile_xform, Color(1.0, 1.0, 1.0), false);
					}
				}
			}
		} else if (drag_type == DRAG_TYPE_SELECT) {
			// Draw the area being selected.
			Rect2i rect = Rect2i(tile_set->local_to_map(drag_start_mouse_pos), tile_set->local_to_map(mpos) - tile_set->local_to_map(drag_start_mouse_pos)).abs();
			rect.size += Vector2i(1, 1);
			RBSet<Vector2i> to_draw;
			for (int x = rect.position.x; x < rect.get_end().x; x++) {
				for (int y = rect.position.y; y < rect.get_end().y; y++) {
					Vector2i coords = Vector2i(x, y);
					if (edited_layer->get_cell_source_id(coords) != TileSet::INVALID_SOURCE) {
						to_draw.insert(coords);
					}
					Transform2D tile_xform(0, tile_shape_size, 0, tile_set->map_to_local(coords));
					tile_set->draw_tile_shape(in_overlay, xform * tile_xform, Color(1.0, 1.0, 1.0, 0.2), true);
				}
			}
			tile_set->draw_cells_outline(in_overlay, to_draw, Color(1.0, 1.0, 1.0), xform);
		} else if (drag_type == DRAG_TYPE_MOVE) {
			if (!(patterns_item_list->is_visible_in_stage() && patterns_item_list->has_point(patterns_item_list->get_local_mouse_position()))) {
				// Preview when moving.
				Vector2i top_left;
				if (!tile_map_selection.is_empty()) {
					top_left = tile_map_selection.front()->get();
				}
				for (const Vector2i &E : tile_map_selection) {
					top_left = top_left.min(E);
				}
				Vector2i offset = drag_start_mouse_pos - tile_set->map_to_local(top_left);
				offset = tile_set->local_to_map(mpos - offset) - tile_set->local_to_map(drag_start_mouse_pos - offset);

				TypedArray<Vector2i> selection_used_cells = selection_pattern->get_used_cells();
				for (int i = 0; i < selection_used_cells.size(); i++) {
					Vector2i coords = tile_set->map_pattern(offset + top_left, selection_used_cells[i], selection_pattern);
					preview[coords] = TileMapCell(selection_pattern->get_cell_source_id(selection_used_cells[i]), selection_pattern->get_cell_atlas_coords(selection_used_cells[i]), selection_pattern->get_cell_alternative_tile(selection_used_cells[i]));
				}
			}
		} else if (drag_type == DRAG_TYPE_CLIPBOARD_PASTE) {
			// Preview when pasting.
			Vector2 mouse_offset = (Vector2(tile_map_clipboard->get_size()) / 2.0 - Vector2(0.5, 0.5)) * tile_set->get_tile_size();
			TypedArray<Vector2i> clipboard_used_cells = tile_map_clipboard->get_used_cells();
			for (int i = 0; i < clipboard_used_cells.size(); i++) {
				Vector2i coords = tile_set->map_pattern(tile_set->local_to_map(mpos - mouse_offset), clipboard_used_cells[i], tile_map_clipboard);
				preview[coords] = TileMapCell(tile_map_clipboard->get_cell_source_id(clipboard_used_cells[i]), tile_map_clipboard->get_cell_atlas_coords(clipboard_used_cells[i]), tile_map_clipboard->get_cell_alternative_tile(clipboard_used_cells[i]));
			}
		} else if (!picker_button->is_pressed() && !(drag_type == DRAG_TYPE_NONE && Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL) && !Input::get_singleton()->is_key_pressed(Key::SHIFT))) {
			bool expand_grid = false;
			if (pressed_tool == paint_tool_button && drag_type == DRAG_TYPE_NONE) {
				// Preview for a single pattern.
				preview = _draw_line(mpos, mpos, mpos, erase_button->is_pressed());
				expand_grid = true;
			} else if (pressed_tool == line_tool_button || drag_type == DRAG_TYPE_LINE) {
				if (drag_type == DRAG_TYPE_NONE) {
					// Preview for a single pattern.
					preview = _draw_line(mpos, mpos, mpos, erase_button->is_pressed());
					expand_grid = true;
				} else if (drag_type == DRAG_TYPE_LINE) {
					// Preview for a line pattern.
					preview = _draw_line(drag_start_mouse_pos, drag_start_mouse_pos, mpos, drag_erasing);
					expand_grid = true;
				}
			} else if (drag_type == DRAG_TYPE_RECT) {
				// Preview for a rect pattern.
				preview = _draw_rect(tile_set->local_to_map(drag_start_mouse_pos), tile_set->local_to_map(mpos), drag_erasing);
				drawing_rect = !preview.is_empty();
				expand_grid = true;
			} else if (pressed_tool == bucket_tool_button && drag_type == DRAG_TYPE_NONE) {
				// Preview for a fill pattern.
				preview = _draw_bucket_fill(tile_set->local_to_map(mpos), bucket_contiguous_checkbox->is_pressed(), erase_button->is_pressed());
			}

			// Expand the grid if needed
			if (expand_grid && !preview.is_empty()) {
				drawn_grid_rect = Rect2i(preview.begin()->key, Vector2i(0, 0));
				for (const KeyValue<Vector2i, TileMapCell> &E : preview) {
					drawn_grid_rect.expand_to(E.key);
				}
				drawn_grid_rect.size += Vector2i(1, 1);
			}
		}

		if (!preview.is_empty()) {
			const int fading = 5;

			// Draw the lines of the grid behind the preview.
			bool display_grid = GET_EDITOR_SETTING("editors/tiles_editor/display_grid");
			if (display_grid) {
				Color grid_color = GET_EDITOR_SETTING("editors/tiles_editor/grid_color");
				if (drawn_grid_rect.size.x > 0 && drawn_grid_rect.size.y > 0) {
					drawn_grid_rect = drawn_grid_rect.grow(fading);
					for (int x = drawn_grid_rect.position.x; x < (drawn_grid_rect.position.x + drawn_grid_rect.size.x); x++) {
						for (int y = drawn_grid_rect.position.y; y < (drawn_grid_rect.position.y + drawn_grid_rect.size.y); y++) {
							Vector2i pos_in_rect = Vector2i(x, y) - drawn_grid_rect.position;

							// Fade out the border of the grid.
							float left_opacity = CLAMP(Math::inverse_lerp(0.0f, (float)fading, (float)pos_in_rect.x), 0.0f, 1.0f);
							float right_opacity = CLAMP(Math::inverse_lerp((float)drawn_grid_rect.size.x, (float)(drawn_grid_rect.size.x - fading), (float)(pos_in_rect.x + 1)), 0.0f, 1.0f);
							float top_opacity = CLAMP(Math::inverse_lerp(0.0f, (float)fading, (float)pos_in_rect.y), 0.0f, 1.0f);
							float bottom_opacity = CLAMP(Math::inverse_lerp((float)drawn_grid_rect.size.y, (float)(drawn_grid_rect.size.y - fading), (float)(pos_in_rect.y + 1)), 0.0f, 1.0f);
							float opacity = CLAMP(MIN(left_opacity, MIN(right_opacity, MIN(top_opacity, bottom_opacity))) + 0.1, 0.0f, 1.0f);

							Transform2D tile_xform;
							tile_xform.set_origin(tile_set->map_to_local(Vector2(x, y)));
							tile_xform.set_scale(tile_shape_size);
							Color color = grid_color;
							color.a = color.a * opacity;
							tile_set->draw_tile_shape(in_overlay, xform * tile_xform, color, false);
						}
					}
				}
			}

			// Draw the preview.
			for (const KeyValue<Vector2i, TileMapCell> &E : preview) {
				Transform2D tile_xform;
				tile_xform.set_origin(tile_set->map_to_local(E.key));
				tile_xform.set_scale(tile_set->get_tile_size());
				if (tile_set->has_source(E.value.source_id)) {
					TileSetSource *source = *tile_set->get_source(E.value.source_id);
					TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
					if (atlas_source) {
						// Get tile data.
						TileData *tile_data = atlas_source->get_tile_data(E.value.get_atlas_coords(), E.value.alternative_tile);
						if (!tile_data) {
							continue;
						}

						Rect2i source_rect = atlas_source->get_tile_texture_region(E.value.get_atlas_coords());

						// Compute the destination rectangle in the CanvasItem.
						Rect2 dest_rect;
						bool transpose;
						TileMapLayer::compute_transformed_tile_dest_rect(dest_rect, transpose, tile_set->map_to_local(E.key), source_rect.size, tile_data, E.value.alternative_tile);

						// Get the tile modulation.
						Color modulate = tile_data->get_modulate() * edited_layer->get_modulate_in_tree() * edited_layer->get_self_modulate();

						// Draw the tile.
						in_overlay->draw_set_transform_matrix(xform);
						in_overlay->draw_texture_rect_region(atlas_source->get_texture(), dest_rect, source_rect, modulate * Color(1.0, 1.0, 1.0, 0.5), transpose, tile_set->is_uv_clipping());
						in_overlay->draw_set_transform_matrix(Transform2D());
					} else {
						tile_set->draw_tile_shape(in_overlay, xform * tile_xform, Color(1.0, 1.0, 1.0, 0.5), true);
					}
				} else {
					tile_set->draw_tile_shape(in_overlay, xform * tile_xform, Color(0.0, 0.0, 0.0, 0.5), true);
				}
			}
		}

		draw_tile_coords_over_viewport(in_overlay, edited_layer, tile_set, drawing_rect, drag_start_mouse_pos);
	}
}

void TileMapLayerEditorTilesPlugin::_mouse_exited_viewport() {
	has_mouse = false;
	CanvasItemEditor::get_singleton()->update_viewport();
}

TileMapCell TileMapLayerEditorTilesPlugin::_pick_random_tile(Ref<TileMapPattern> in_pattern) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return TileMapCell();
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return TileMapCell();
	}

	TypedArray<Vector2i> used_cells = in_pattern->get_used_cells();
	double sum = 0.0;
	for (int i = 0; i < used_cells.size(); i++) {
		int source_id = in_pattern->get_cell_source_id(used_cells[i]);
		Vector2i atlas_coords = in_pattern->get_cell_atlas_coords(used_cells[i]);
		int alternative_tile = in_pattern->get_cell_alternative_tile(used_cells[i]);

		TileSetSource *source = *tile_set->get_source(source_id);
		TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
		if (atlas_source) {
			TileData *tile_data = atlas_source->get_tile_data(atlas_coords, alternative_tile);
			RETURN_VALUE_IF_NULL(tile_data, TileMapCell());
			sum += tile_data->get_probability();
		} else {
			sum += 1.0;
		}
	}

	double empty_probability = sum * scattering;
	double current = 0.0;
	double rand = pattern_rng.random(0.0, sum + empty_probability);
	for (int i = 0; i < used_cells.size(); i++) {
		int source_id = in_pattern->get_cell_source_id(used_cells[i]);
		Vector2i atlas_coords = in_pattern->get_cell_atlas_coords(used_cells[i]);
		int alternative_tile = in_pattern->get_cell_alternative_tile(used_cells[i]);

		TileSetSource *source = *tile_set->get_source(source_id);
		TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
		if (atlas_source) {
			current += atlas_source->get_tile_data(atlas_coords, alternative_tile)->get_probability();
		} else {
			current += 1.0;
		}

		if (current >= rand) {
			return TileMapCell(source_id, atlas_coords, alternative_tile);
		}
	}
	return TileMapCell();
}

HashMap<Vector2i, TileMapCell> TileMapLayerEditorTilesPlugin::_draw_line(Vector2 in_start_drag_mouse_pos, Vector2 in_from_mouse_pos, Vector2 in_to_mouse_pos, bool in_erase) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return HashMap<Vector2i, TileMapCell>();
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return HashMap<Vector2i, TileMapCell>();
	}

	// Get or create the pattern.
	Ref<TileMapPattern> pattern = in_erase ? erase_pattern : selection_pattern;

	HashMap<Vector2i, TileMapCell> output;
	if (!pattern->is_empty()) {
		// Paint the tiles on the tile map.
		if (!in_erase && random_tile_toggle->is_pressed()) {
			pattern_rng.set_state(rng_base_state);
			// Paint a random tile.
			Vector<Vector2i> line = TileMapLayerEditor::get_line(edited_layer, tile_set->local_to_map(in_from_mouse_pos), tile_set->local_to_map(in_to_mouse_pos));
			for (int i = 0; i < line.size(); i++) {
				_add_to_output_if_tile_changed(output, edited_layer, line[i], _pick_random_tile(pattern));
			}
		} else {
			// Paint the pattern.
			// If we paint several tiles, we virtually move the mouse as if it was in the center of the "brush"
			Vector2 mouse_offset = (Vector2(pattern->get_size()) / 2.0 - Vector2(0.5, 0.5)) * tile_set->get_tile_size();
			Vector2i last_hovered_cell = tile_set->local_to_map(in_from_mouse_pos - mouse_offset);
			Vector2i new_hovered_cell = tile_set->local_to_map(in_to_mouse_pos - mouse_offset);
			Vector2i drag_start_cell = tile_set->local_to_map(in_start_drag_mouse_pos - mouse_offset);

			TypedArray<Vector2i> used_cells = pattern->get_used_cells();
			Vector2i offset = Vector2i(Math::posmod(drag_start_cell.x, pattern->get_size().x), Math::posmod(drag_start_cell.y, pattern->get_size().y)); // Note: no posmodv for Vector2i for now. Meh.s
			Vector<Vector2i> line = TileMapLayerEditor::get_line(edited_layer, (last_hovered_cell - offset) / pattern->get_size(), (new_hovered_cell - offset) / pattern->get_size());
			for (int i = 0; i < line.size(); i++) {
				Vector2i top_left = line[i] * pattern->get_size() + offset;
				for (int j = 0; j < used_cells.size(); j++) {
					Vector2i coords = tile_set->map_pattern(top_left, used_cells[j], pattern);
					_add_to_output_if_tile_changed(output, edited_layer, coords, TileMapCell(pattern->get_cell_source_id(used_cells[j]), pattern->get_cell_atlas_coords(used_cells[j]), pattern->get_cell_alternative_tile(used_cells[j])));
				}
			}
		}
	}
	return output;
}

HashMap<Vector2i, TileMapCell> TileMapLayerEditorTilesPlugin::_draw_rect(Vector2i in_start_cell, Vector2i in_end_cell, bool in_erase) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return HashMap<Vector2i, TileMapCell>();
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return HashMap<Vector2i, TileMapCell>();
	}

	// Create the rect to draw.
	Rect2i rect = Rect2i(in_start_cell, in_end_cell - in_start_cell).abs();
	rect.size += Vector2i(1, 1);

	// Get or create the pattern.
	Ref<TileMapPattern> pattern = in_erase ? erase_pattern : selection_pattern;

	HashMap<Vector2i, TileMapCell> output;
	if (!pattern->is_empty()) {
		// Compute the offset to align things to the bottom or right.
		bool aligned_right = in_end_cell.x < in_start_cell.x;
		bool valigned_bottom = in_end_cell.y < in_start_cell.y;
		Vector2i offset = Vector2i(aligned_right ? -(pattern->get_size().x - (rect.get_size().x % pattern->get_size().x)) : 0, valigned_bottom ? -(pattern->get_size().y - (rect.get_size().y % pattern->get_size().y)) : 0);

		if (!in_erase && random_tile_toggle->is_pressed()) {
			pattern_rng.set_state(rng_base_state);
			// Paint a random tile.
			for (int x = 0; x < rect.size.x; x++) {
				for (int y = 0; y < rect.size.y; y++) {
					Vector2i coords = rect.position + Vector2i(x, y);
					_add_to_output_if_tile_changed(output, edited_layer, coords, _pick_random_tile(pattern));
				}
			}
		} else {
			// Paint the pattern.
			TypedArray<Vector2i> used_cells = pattern->get_used_cells();
			for (int x = 0; x <= rect.size.x / pattern->get_size().x; x++) {
				for (int y = 0; y <= rect.size.y / pattern->get_size().y; y++) {
					Vector2i pattern_coords = rect.position + Vector2i(x, y) * pattern->get_size() + offset;
					for (int j = 0; j < used_cells.size(); j++) {
						Vector2i coords = pattern_coords + used_cells[j];
						if (rect.has_point(coords)) {
							_add_to_output_if_tile_changed(output, edited_layer, coords, TileMapCell(pattern->get_cell_source_id(used_cells[j]), pattern->get_cell_atlas_coords(used_cells[j]), pattern->get_cell_alternative_tile(used_cells[j])));
						}
					}
				}
			}
		}
	}

	return output;
}

HashMap<Vector2i, TileMapCell> TileMapLayerEditorTilesPlugin::_draw_bucket_fill(Vector2i in_coords, bool in_contiguous, bool in_erase) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return HashMap<Vector2i, TileMapCell>();
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return HashMap<Vector2i, TileMapCell>();
	}

	HashMap<Vector2i, TileMapCell> output;

	// Get or create the pattern.
	Ref<TileMapPattern> pattern = in_erase ? erase_pattern : selection_pattern;

	if (!pattern->is_empty()) {
		TileMapCell source_cell = edited_layer->get_cell(in_coords);

		// If we are filling empty tiles, compute the tilemap boundaries.
		Rect2i boundaries;
		if (source_cell.source_id == TileSet::INVALID_SOURCE) {
			boundaries = edited_layer->get_used_rect();
		}

		pattern_rng.set_state(rng_base_state);
		if (in_contiguous) {
			// Replace continuous tiles like the source.
			RBSet<Vector2i> already_checked;
			List<Vector2i> to_check;
			to_check.push_back(in_coords);
			while (!to_check.is_empty()) {
				Vector2i coords = to_check.back()->get();
				to_check.pop_back();
				if (!already_checked.has(coords)) {
					if (source_cell.source_id == edited_layer->get_cell_source_id(coords) &&
							source_cell.get_atlas_coords() == edited_layer->get_cell_atlas_coords(coords) &&
							source_cell.alternative_tile == edited_layer->get_cell_alternative_tile(coords) &&
							(source_cell.source_id != TileSet::INVALID_SOURCE || boundaries.has_point(coords))) {
						if (!in_erase && random_tile_toggle->is_pressed()) {
							// Paint a random tile.
							_add_to_output_if_tile_changed(output, edited_layer, coords, _pick_random_tile(pattern));
						} else {
							// Paint the pattern.
							Vector2i pattern_coords = (coords - in_coords) % pattern->get_size(); // Note: it would be good to have posmodv for Vector2i.
							pattern_coords.x = pattern_coords.x < 0 ? pattern_coords.x + pattern->get_size().x : pattern_coords.x;
							pattern_coords.y = pattern_coords.y < 0 ? pattern_coords.y + pattern->get_size().y : pattern_coords.y;
							if (pattern->has_cell(pattern_coords)) {
								_add_to_output_if_tile_changed(output, edited_layer, coords, TileMapCell(pattern->get_cell_source_id(pattern_coords), pattern->get_cell_atlas_coords(pattern_coords), pattern->get_cell_alternative_tile(pattern_coords)));
							} else {
								_add_to_output_if_tile_changed(output, edited_layer, coords, TileMapCell());
							}
						}

						// Get surrounding tiles (handles different tile shapes).
						TypedArray<Vector2i> around = tile_set->get_surrounding_cells(coords);
						for (int i = 0; i < around.size(); i++) {
							to_check.push_back(around[i]);
						}
					}
					already_checked.insert(coords);
				}
			}
		} else {
			// Replace all tiles like the source.
			TypedArray<Vector2i> to_check;
			if (source_cell.source_id == TileSet::INVALID_SOURCE) {
				Rect2i rect = edited_layer->get_used_rect();
				if (!rect.has_area()) {
					rect = Rect2i(in_coords, Vector2i(1, 1));
				}
				for (int x = boundaries.position.x; x < boundaries.get_end().x; x++) {
					for (int y = boundaries.position.y; y < boundaries.get_end().y; y++) {
						to_check.append(Vector2i(x, y));
					}
				}
			} else {
				to_check = edited_layer->get_used_cells();
			}
			for (int i = 0; i < to_check.size(); i++) {
				Vector2i coords = to_check[i];
				if (source_cell.source_id == edited_layer->get_cell_source_id(coords) &&
						source_cell.get_atlas_coords() == edited_layer->get_cell_atlas_coords(coords) &&
						source_cell.alternative_tile == edited_layer->get_cell_alternative_tile(coords) &&
						(source_cell.source_id != TileSet::INVALID_SOURCE || boundaries.has_point(coords))) {
					if (!in_erase && random_tile_toggle->is_pressed()) {
						// Paint a random tile.
						_add_to_output_if_tile_changed(output, edited_layer, coords, _pick_random_tile(pattern));
					} else {
						// Paint the pattern.
						Vector2i pattern_coords = (coords - in_coords) % pattern->get_size(); // Note: it would be good to have posmodv for Vector2i.
						pattern_coords.x = pattern_coords.x < 0 ? pattern_coords.x + pattern->get_size().x : pattern_coords.x;
						pattern_coords.y = pattern_coords.y < 0 ? pattern_coords.y + pattern->get_size().y : pattern_coords.y;
						if (pattern->has_cell(pattern_coords)) {
							_add_to_output_if_tile_changed(output, edited_layer, coords, TileMapCell(pattern->get_cell_source_id(pattern_coords), pattern->get_cell_atlas_coords(pattern_coords), pattern->get_cell_alternative_tile(pattern_coords)));
						} else {
							_add_to_output_if_tile_changed(output, edited_layer, coords, TileMapCell());
						}
					}
				}
			}
		}
	}
	return output;
}

void TileMapLayerEditorTilesPlugin::_stop_dragging() {
	if (drag_type == DRAG_TYPE_NONE) {
		return;
	}

	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited_layer->get_global_transform_with_canvas();
	Vector2 mpos = xform.affine_inverse().xform(CanvasItemEditor::get_singleton()->get_viewport_control()->get_local_mouse_position());

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	switch (drag_type) {
		case DRAG_TYPE_SELECT: {
			undo_redo->create_action_for_history(TTR("Change selection"), EditorNode::get_editor_data().get_current_edited_scene_history_id(), UndoRedo::MERGE_DISABLE, false, false);
			undo_redo->add_undo_method(this, "_set_tile_map_selection", _get_tile_map_selection());

			if (!Input::get_singleton()->is_key_pressed(Key::SHIFT) && !Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
				tile_map_selection.clear();
			}
			Rect2i rect = Rect2i(tile_set->local_to_map(drag_start_mouse_pos), tile_set->local_to_map(mpos) - tile_set->local_to_map(drag_start_mouse_pos)).abs();
			for (int x = rect.position.x; x <= rect.get_end().x; x++) {
				for (int y = rect.position.y; y <= rect.get_end().y; y++) {
					Vector2i coords = Vector2i(x, y);
					if (Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL)) {
						if (tile_map_selection.has(coords)) {
							tile_map_selection.erase(coords);
						}
					} else {
						if (edited_layer->get_cell_source_id(coords) != TileSet::INVALID_SOURCE) {
							tile_map_selection.insert(coords);
						}
					}
				}
			}
			undo_redo->add_do_method(this, "_set_tile_map_selection", _get_tile_map_selection());
			undo_redo->commit_action(false);

			_update_selection_pattern_from_tilemap_selection();
			_update_tileset_selection_from_selection_pattern();
		} break;
		case DRAG_TYPE_MOVE: {
			if (patterns_item_list->is_visible_in_stage() && patterns_item_list->has_point(patterns_item_list->get_local_mouse_position())) {
				// Restore the cells.
				for (KeyValue<Vector2i, TileMapCell> kv : drag_modified) {
					edited_layer->set_cell(kv.key, kv.value.source_id, kv.value.get_atlas_coords(), kv.value.alternative_tile);
				}

				if (!EditorNode::get_singleton()->is_resource_read_only(tile_set)) {
					// Creating a pattern in the pattern list.
					select_last_pattern = true;
					int new_pattern_index = tile_set->get_patterns_count();
					undo_redo->create_action(TTR("Add TileSet pattern"));
					undo_redo->add_do_method(*tile_set, "add_pattern", selection_pattern, new_pattern_index);
					undo_redo->add_undo_method(*tile_set, "remove_pattern", new_pattern_index);
					undo_redo->commit_action();
				}
			} else {
				// Get the top-left cell.
				Vector2i top_left;
				if (!tile_map_selection.is_empty()) {
					top_left = tile_map_selection.front()->get();
				}
				for (const Vector2i &E : tile_map_selection) {
					top_left = top_left.min(E);
				}

				// Get the offset from the mouse.
				Vector2i offset = drag_start_mouse_pos - tile_set->map_to_local(top_left);
				offset = tile_set->local_to_map(mpos - offset) - tile_set->local_to_map(drag_start_mouse_pos - offset);

				TypedArray<Vector2i> selection_used_cells = selection_pattern->get_used_cells();

				// Build the list of cells to undo.
				Vector2i coords;
				HashMap<Vector2i, TileMapCell> cells_undo;
				for (int i = 0; i < selection_used_cells.size(); i++) {
					coords = tile_set->map_pattern(top_left + offset, selection_used_cells[i], selection_pattern);
					cells_undo[coords] = TileMapCell(edited_layer->get_cell_source_id(coords), edited_layer->get_cell_atlas_coords(coords), edited_layer->get_cell_alternative_tile(coords));
				}
				for (int i = 0; i < selection_used_cells.size(); i++) {
					coords = tile_set->map_pattern(top_left, selection_used_cells[i], selection_pattern);
					cells_undo[coords] = TileMapCell(drag_modified[coords].source_id, drag_modified[coords].get_atlas_coords(), drag_modified[coords].alternative_tile);
				}

				// Build the list of cells to do.
				HashMap<Vector2i, TileMapCell> cells_do;
				for (int i = 0; i < selection_used_cells.size(); i++) {
					coords = tile_set->map_pattern(top_left, selection_used_cells[i], selection_pattern);
					cells_do[coords] = TileMapCell();
				}
				for (int i = 0; i < selection_used_cells.size(); i++) {
					coords = tile_set->map_pattern(top_left + offset, selection_used_cells[i], selection_pattern);
					cells_do[coords] = TileMapCell(selection_pattern->get_cell_source_id(selection_used_cells[i]), selection_pattern->get_cell_atlas_coords(selection_used_cells[i]), selection_pattern->get_cell_alternative_tile(selection_used_cells[i]));
				}

				// Move the tiles.
				undo_redo->create_action(TTR("Move tiles"));
				for (const KeyValue<Vector2i, TileMapCell> &E : cells_do) {
					undo_redo->add_do_method(edited_layer, "set_cell", E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
				}
				for (const KeyValue<Vector2i, TileMapCell> &E : cells_undo) {
					undo_redo->add_undo_method(edited_layer, "set_cell", E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
				}

				// Update the selection.
				undo_redo->add_undo_method(this, "_set_tile_map_selection", _get_tile_map_selection());
				tile_map_selection.clear();
				for (int i = 0; i < selection_used_cells.size(); i++) {
					coords = tile_set->map_pattern(top_left + offset, selection_used_cells[i], selection_pattern);
					tile_map_selection.insert(coords);
				}
				undo_redo->add_do_method(this, "_set_tile_map_selection", _get_tile_map_selection());
				undo_redo->commit_action();
			}
		} break;
		case DRAG_TYPE_PICK: {
			Rect2i rect = Rect2i(tile_set->local_to_map(drag_start_mouse_pos), tile_set->local_to_map(mpos) - tile_set->local_to_map(drag_start_mouse_pos)).abs();
			rect.size += Vector2i(1, 1);

			int picked_source = -1;
			TypedArray<Vector2i> coords_array;
			for (int x = rect.position.x; x < rect.get_end().x; x++) {
				for (int y = rect.position.y; y < rect.get_end().y; y++) {
					Vector2i coords = Vector2i(x, y);

					int source = edited_layer->get_cell_source_id(coords);
					if (source != TileSet::INVALID_SOURCE) {
						coords_array.push_back(coords);
						if (picked_source == -1) {
							picked_source = source;
						} else if (picked_source != source) {
							picked_source = -2;
						}
					}
				}
			}

			if (picked_source >= 0) {
				for (int i = 0; i < sources_list->get_item_count(); i++) {
					if (int(sources_list->get_item_metadata(i)) == picked_source) {
						sources_list->set_current(i);
						TilesEditorUtils::get_singleton()->set_sources_lists_current(i);
						break;
					}
				}
				sources_list->ensure_current_is_visible();
			}

			Ref<TileMapPattern> new_selection_pattern = edited_layer->get_pattern(coords_array);
			if (!new_selection_pattern->is_empty()) {
				selection_pattern = new_selection_pattern;
				_update_tileset_selection_from_selection_pattern();
			}
			picker_button->set_pressed(false);
		} break;
		case DRAG_TYPE_PAINT: {
			undo_redo->create_action(TTR("Paint tiles"));
			for (const KeyValue<Vector2i, TileMapCell> &E : drag_modified) {
				undo_redo->add_do_method(edited_layer, "set_cell", E.key, edited_layer->get_cell_source_id(E.key), edited_layer->get_cell_atlas_coords(E.key), edited_layer->get_cell_alternative_tile(E.key));
				undo_redo->add_undo_method(edited_layer, "set_cell", E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
			}
			undo_redo->commit_action(false);
		} break;
		case DRAG_TYPE_LINE: {
			HashMap<Vector2i, TileMapCell> to_draw = _draw_line(drag_start_mouse_pos, drag_start_mouse_pos, mpos, drag_erasing);
			undo_redo->create_action(TTR("Paint tiles"));
			for (const KeyValue<Vector2i, TileMapCell> &E : to_draw) {
				if (!drag_erasing && E.value.source_id == TileSet::INVALID_SOURCE) {
					continue;
				}
				undo_redo->add_do_method(edited_layer, "set_cell", E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
				undo_redo->add_undo_method(edited_layer, "set_cell", E.key, edited_layer->get_cell_source_id(E.key), edited_layer->get_cell_atlas_coords(E.key), edited_layer->get_cell_alternative_tile(E.key));
			}
			undo_redo->commit_action();
		} break;
		case DRAG_TYPE_RECT: {
			HashMap<Vector2i, TileMapCell> to_draw = _draw_rect(tile_set->local_to_map(drag_start_mouse_pos), tile_set->local_to_map(mpos), drag_erasing);
			undo_redo->create_action(TTR("Paint tiles"));
			for (const KeyValue<Vector2i, TileMapCell> &E : to_draw) {
				if (!drag_erasing && E.value.source_id == TileSet::INVALID_SOURCE) {
					continue;
				}
				undo_redo->add_do_method(edited_layer, "set_cell", E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
				undo_redo->add_undo_method(edited_layer, "set_cell", E.key, edited_layer->get_cell_source_id(E.key), edited_layer->get_cell_atlas_coords(E.key), edited_layer->get_cell_alternative_tile(E.key));
			}
			undo_redo->commit_action();
		} break;
		case DRAG_TYPE_BUCKET: {
			undo_redo->create_action(TTR("Paint tiles"));
			for (const KeyValue<Vector2i, TileMapCell> &E : drag_modified) {
				undo_redo->add_do_method(edited_layer, "set_cell", E.key, edited_layer->get_cell_source_id(E.key), edited_layer->get_cell_atlas_coords(E.key), edited_layer->get_cell_alternative_tile(E.key));
				undo_redo->add_undo_method(edited_layer, "set_cell", E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
			}
			undo_redo->commit_action(false);
		} break;
		case DRAG_TYPE_CLIPBOARD_PASTE: {
			Vector2 mouse_offset = (Vector2(tile_map_clipboard->get_size()) / 2.0 - Vector2(0.5, 0.5)) * tile_set->get_tile_size();
			undo_redo->create_action(TTR("Paste tiles"));
			TypedArray<Vector2i> used_cells = tile_map_clipboard->get_used_cells();
			for (int i = 0; i < used_cells.size(); i++) {
				Vector2i coords = tile_set->map_pattern(tile_set->local_to_map(mpos - mouse_offset), used_cells[i], tile_map_clipboard);
				undo_redo->add_do_method(edited_layer, "set_cell", coords, tile_map_clipboard->get_cell_source_id(used_cells[i]), tile_map_clipboard->get_cell_atlas_coords(used_cells[i]), tile_map_clipboard->get_cell_alternative_tile(used_cells[i]));
				undo_redo->add_undo_method(edited_layer, "set_cell", coords, edited_layer->get_cell_source_id(coords), edited_layer->get_cell_atlas_coords(coords), edited_layer->get_cell_alternative_tile(coords));
			}
			undo_redo->commit_action();
		} break;
		default:
			break;
	}
	drag_type = DRAG_TYPE_NONE;
}

void TileMapLayerEditorTilesPlugin::_apply_transform(TileTransformType in_type_arg) {
	if (selection_pattern.is_null() || selection_pattern->is_empty()) {
		return;
	}

	Ref<TileMapPattern> transformed_pattern;
	transformed_pattern.instantiate();

	Vector2i size = selection_pattern->get_size();
	for (int y = 0; y < size.y; y++) {
		for (int x = 0; x < size.x; x++) {
			Vector2i src_coords = Vector2i(x, y);
			if (!selection_pattern->has_cell(src_coords)) {
				continue;
			}

			Vector2i dst_coords;

			if (in_type_arg == TRANSFORM_ROTATE_LEFT) {
				dst_coords = Vector2i(y, size.x - x - 1);
			} else if (in_type_arg == TRANSFORM_ROTATE_RIGHT) {
				dst_coords = Vector2i(size.y - y - 1, x);
			} else if (in_type_arg == TRANSFORM_FLIP_H) {
				dst_coords = Vector2i(size.x - x - 1, y);
			} else if (in_type_arg == TRANSFORM_FLIP_V) {
				dst_coords = Vector2i(x, size.y - y - 1);
			}

			transformed_pattern->set_cell(dst_coords,
					selection_pattern->get_cell_source_id(src_coords), selection_pattern->get_cell_atlas_coords(src_coords),
					_get_transformed_alternative(selection_pattern->get_cell_alternative_tile(src_coords), in_type_arg));
		}
	}
	selection_pattern = transformed_pattern;
	CanvasItemEditor::get_singleton()->update_viewport();
}

int TileMapLayerEditorTilesPlugin::_get_transformed_alternative(int in_alternative_id, TileTransformType in_transform) {
	bool transform_flip_h = in_alternative_id & TileSetAtlasSource::TRANSFORM_FLIP_H;
	bool transform_flip_v = in_alternative_id & TileSetAtlasSource::TRANSFORM_FLIP_V;
	bool transform_transpose = in_alternative_id & TileSetAtlasSource::TRANSFORM_TRANSPOSE;

	switch (in_transform) {
		case TRANSFORM_ROTATE_LEFT: { // (h, v, t) -> (v, !h, !t)
			bool negated_flip_h = !transform_flip_h;
			transform_flip_h = transform_flip_v;
			transform_flip_v = negated_flip_h;
			transform_transpose = !transform_transpose;
		} break;
		case TRANSFORM_ROTATE_RIGHT: { // (h, v, t) -> (!v, h, !t)
			bool negated_flip_v = !transform_flip_v;
			transform_flip_v = transform_flip_h;
			transform_flip_h = negated_flip_v;
			transform_transpose = !transform_transpose;
		} break;
		case TRANSFORM_FLIP_H: { // (h, v, t) -> (!h, v, t)
			transform_flip_h = !transform_flip_h;
		} break;
		case TRANSFORM_FLIP_V: { // (h, v, t) -> (h, !v, t)
			transform_flip_v = !transform_flip_v;
		} break;
	}

	return TileSetAtlasSource::alternative_no_transform(in_alternative_id) |
			int(transform_flip_h) * TileSetAtlasSource::TRANSFORM_FLIP_H |
			int(transform_flip_v) * TileSetAtlasSource::TRANSFORM_FLIP_V |
			int(transform_transpose) * TileSetAtlasSource::TRANSFORM_TRANSPOSE;
}

void TileMapLayerEditorTilesPlugin::_update_fix_selected_and_hovered() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		hovered_tile.source_id = TileSet::INVALID_SOURCE;
		hovered_tile.set_atlas_coords(TileSetSource::INVALID_ATLAS_COORDS);
		hovered_tile.alternative_tile = TileSetSource::INVALID_TILE_ALTERNATIVE;
		tile_set_selection.clear();
		patterns_item_list->deselect_all();
		tile_map_selection.clear();
		selection_pattern.instantiate();
		return;
	}
	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		hovered_tile.source_id = TileSet::INVALID_SOURCE;
		hovered_tile.set_atlas_coords(TileSetSource::INVALID_ATLAS_COORDS);
		hovered_tile.alternative_tile = TileSetSource::INVALID_TILE_ALTERNATIVE;
		tile_set_selection.clear();
		patterns_item_list->deselect_all();
		tile_map_selection.clear();
		selection_pattern.instantiate();
		return;
	}

	int source_index = sources_list->get_current();
	if (source_index < 0 || source_index >= sources_list->get_item_count()) {
		hovered_tile.source_id = TileSet::INVALID_SOURCE;
		hovered_tile.set_atlas_coords(TileSetSource::INVALID_ATLAS_COORDS);
		hovered_tile.alternative_tile = TileSetSource::INVALID_TILE_ALTERNATIVE;
		tile_set_selection.clear();
		patterns_item_list->deselect_all();
		tile_map_selection.clear();
		selection_pattern.instantiate();
		return;
	}

	int source_id = sources_list->get_item_metadata(source_index);

	// Clear hovered if needed.
	if (source_id != hovered_tile.source_id ||
			!tile_set->has_source(hovered_tile.source_id) ||
			!tile_set->get_source(hovered_tile.source_id)->has_tile(hovered_tile.get_atlas_coords()) ||
			!tile_set->get_source(hovered_tile.source_id)->has_alternative_tile(hovered_tile.get_atlas_coords(), hovered_tile.alternative_tile)) {
		hovered_tile.source_id = TileSet::INVALID_SOURCE;
		hovered_tile.set_atlas_coords(TileSetSource::INVALID_ATLAS_COORDS);
		hovered_tile.alternative_tile = TileSetSource::INVALID_TILE_ALTERNATIVE;
	}

	// Cleanup tile set selection.
	for (RBSet<TileMapCell>::Element *E = tile_set_selection.front(); E;) {
		RBSet<TileMapCell>::Element *N = E->next();
		const TileMapCell *selected = &(E->get());
		if (!tile_set->has_source(selected->source_id) ||
				!tile_set->get_source(selected->source_id)->has_tile(selected->get_atlas_coords()) ||
				!tile_set->get_source(selected->source_id)->has_alternative_tile(selected->get_atlas_coords(), selected->alternative_tile)) {
			tile_set_selection.erase(E);
		}
		E = N;
	}

	// Cleanup selection.
	for (const KeyValue<Vector2i, TileMapCell> &E : selection_pattern->get_pattern()) {
		const Vector2i key = E.key;
		const TileMapCell &selected = E.value;
		if (!tile_set->has_source(selected.source_id) ||
				!tile_set->get_source(selected.source_id)->has_tile(selected.get_atlas_coords()) ||
				!tile_set->get_source(selected.source_id)->has_alternative_tile(selected.get_atlas_coords(), selected.alternative_tile)) {
			selection_pattern->remove_cell(key);
		}
	}
}

void TileMapLayerEditorTilesPlugin::_fix_invalid_tiles_in_tile_map_selection() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	RBSet<Vector2i> to_remove;
	for (Vector2i selected : tile_map_selection) {
		TileMapCell cell = edited_layer->get_cell(selected);
		if (cell.source_id == TileSet::INVALID_SOURCE && cell.get_atlas_coords() == TileSetSource::INVALID_ATLAS_COORDS && cell.alternative_tile == TileSetAtlasSource::INVALID_TILE_ALTERNATIVE) {
			to_remove.insert(selected);
		}
	}

	for (Vector2i cell : to_remove) {
		tile_map_selection.erase(cell);
	}
}
void TileMapLayerEditorTilesPlugin::patterns_item_list_empty_clicked(const Vector2 &in_pos_arg, MouseButton in_mouse_button_index) {
	if (in_mouse_button_index == MouseButton::LEFT) {
		_update_selection_pattern_from_tileset_pattern_selection();
	}
}

void TileMapLayerEditorTilesPlugin::_update_selection_pattern_from_tilemap_selection() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	selection_pattern.instantiate();

	TypedArray<Vector2i> coords_array;
	for (const Vector2i &E : tile_map_selection) {
		coords_array.push_back(E);
	}
	selection_pattern = edited_layer->get_pattern(coords_array);
	_update_transform_buttons();
}

void TileMapLayerEditorTilesPlugin::_update_selection_pattern_from_tileset_tiles_selection() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	// Clear the tilemap selection.
	tile_map_selection.clear();

	// Clear the selected pattern.
	selection_pattern.instantiate();

	// Group per source.
	HashMap<int, List<const TileMapCell *>> per_source;
	for (const TileMapCell &E : tile_set_selection) {
		per_source[E.source_id].push_back(&(E));
	}

	int vertical_offset = 0;
	for (const KeyValue<int, List<const TileMapCell *>> &E_source : per_source) {
		// Per source.
		List<const TileMapCell *> unorganized;
		Rect2i encompassing_rect_coords;
		HashMap<Vector2i, const TileMapCell *> organized_pattern;

		TileSetSource *source = *tile_set->get_source(E_source.key);
		TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
		if (atlas_source) {
			// Organize using coordinates.
			for (const TileMapCell *current : E_source.value) {
				if (current->alternative_tile == 0) {
					organized_pattern[current->get_atlas_coords()] = current;
				} else {
					unorganized.push_back(current);
				}
			}

			// Compute the encompassing rect for the organized pattern.
			HashMap<Vector2i, const TileMapCell *>::Iterator E_cell = organized_pattern.begin();
			if (E_cell) {
				encompassing_rect_coords = Rect2i(E_cell->key, Vector2i(1, 1));
				for (; E_cell; ++E_cell) {
					encompassing_rect_coords.expand_to(E_cell->key + Vector2i(1, 1));
					encompassing_rect_coords.expand_to(E_cell->key);
				}
			}
		} else {
			// Add everything unorganized.
			for (const TileMapCell *cell : E_source.value) {
				unorganized.push_back(cell);
			}
		}

		// Now add everything to the output pattern.
		for (const KeyValue<Vector2i, const TileMapCell *> &E_cell : organized_pattern) {
			selection_pattern->set_cell(E_cell.key - encompassing_rect_coords.position + Vector2i(0, vertical_offset), E_cell.value->source_id, E_cell.value->get_atlas_coords(), E_cell.value->alternative_tile);
		}
		Vector2i organized_size = selection_pattern->get_size();
		int unorganized_index = 0;
		for (const TileMapCell *cell : unorganized) {
			selection_pattern->set_cell(Vector2(organized_size.x + unorganized_index, vertical_offset), cell->source_id, cell->get_atlas_coords(), cell->alternative_tile);
			unorganized_index++;
		}
		vertical_offset += MAX(organized_size.y, 1);
	}
	CanvasItemEditor::get_singleton()->update_viewport();
	_update_transform_buttons();
}

void TileMapLayerEditorTilesPlugin::_update_selection_pattern_from_tileset_pattern_selection() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	// Clear the tilemap selection.
	tile_map_selection.clear();

	// Clear the selected pattern.
	selection_pattern.instantiate();

	if (patterns_item_list->get_selected_items().size() >= 1) {
		selection_pattern = patterns_item_list->get_item_metadata(patterns_item_list->get_selected_items()[0]);
	}

	CanvasItemEditor::get_singleton()->update_viewport();
}

void TileMapLayerEditorTilesPlugin::_update_tileset_selection_from_selection_pattern() {
	tile_set_selection.clear();
	TypedArray<Vector2i> used_cells = selection_pattern->get_used_cells();
	for (int i = 0; i < used_cells.size(); i++) {
		Vector2i coords = used_cells[i];
		if (selection_pattern->get_cell_source_id(coords) != TileSet::INVALID_SOURCE) {
			tile_set_selection.insert(TileMapCell(selection_pattern->get_cell_source_id(coords), selection_pattern->get_cell_atlas_coords(coords), selection_pattern->get_cell_alternative_tile(coords)));
		}
	}
	_update_source_display();
	tile_atlas_control->queue_redraw();
	alternative_tiles_control->queue_redraw();
	_update_transform_buttons();
}

void TileMapLayerEditorTilesPlugin::_tile_atlas_control_draw() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	int source_index = sources_list->get_current();
	if (source_index < 0 || source_index >= sources_list->get_item_count()) {
		return;
	}

	int source_id = sources_list->get_item_metadata(source_index);
	if (!tile_set->has_source(source_id)) {
		return;
	}

	TileSetAtlasSource *atlas = Object::cast_to<TileSetAtlasSource>(*tile_set->get_source(source_id));
	if (!atlas) {
		return;
	}

	// Draw the selection.
	Color grid_color = GET_EDITOR_SETTING("editors/tiles_editor/grid_color");
	Color selection_color = Color::from_hsv(Math::fposmod(grid_color.get_h() + 0.5, 1.0), grid_color.get_s(), grid_color.get_v(), 1.0);
	for (const TileMapCell &E : tile_set_selection) {
		int16_t untransformed_alternative_id = E.alternative_tile & TileSetAtlasSource::UNTRANSFORM_MASK;
		if (E.source_id == source_id && untransformed_alternative_id == 0) {
			for (int frame = 0; frame < atlas->get_tile_animation_frames_count(E.get_atlas_coords()); frame++) {
				Color color = selection_color;
				if (frame > 0) {
					color.a *= 0.3;
				}
				TilesEditorUtils::draw_selection_rect(tile_atlas_control, atlas->get_tile_texture_region(E.get_atlas_coords(), frame), color);
			}
		}
	}

	// Draw the hovered tile.
	if (hovered_tile.get_atlas_coords() != TileSetSource::INVALID_ATLAS_COORDS && hovered_tile.alternative_tile == 0 && !tile_set_dragging_selection) {
		for (int frame = 0; frame < atlas->get_tile_animation_frames_count(hovered_tile.get_atlas_coords()); frame++) {
			Color color = Color(1.0, 0.8, 0.0, frame == 0 ? 0.6 : 0.3);
			TilesEditorUtils::draw_selection_rect(tile_atlas_control, atlas->get_tile_texture_region(hovered_tile.get_atlas_coords(), frame), color);
		}
	}

	// Draw the selection rect.
	if (tile_set_dragging_selection) {
		Vector2i start_tile = tile_atlas_view->get_atlas_tile_coords_at_pos(tile_set_drag_start_mouse_pos, true);
		Vector2i end_tile = tile_atlas_view->get_atlas_tile_coords_at_pos(tile_atlas_control->get_local_mouse_position(), true);

		Rect2i region = Rect2i(start_tile, end_tile - start_tile).abs();
		region.size += Vector2i(1, 1);

		RBSet<Vector2i> to_draw;
		for (int x = region.position.x; x < region.get_end().x; x++) {
			for (int y = region.position.y; y < region.get_end().y; y++) {
				Vector2i tile = atlas->get_tile_at_coords(Vector2i(x, y));
				if (tile != TileSetSource::INVALID_ATLAS_COORDS) {
					to_draw.insert(tile);
				}
			}
		}
		for (const Vector2i &E : to_draw) {
			TilesEditorUtils::draw_selection_rect(tile_atlas_control, atlas->get_tile_texture_region(E));
		}
	}
}

void TileMapLayerEditorTilesPlugin::_tile_atlas_control_mouse_exited() {
	hovered_tile.source_id = TileSet::INVALID_SOURCE;
	hovered_tile.set_atlas_coords(TileSetSource::INVALID_ATLAS_COORDS);
	hovered_tile.alternative_tile = TileSetSource::INVALID_TILE_ALTERNATIVE;
	tile_atlas_control->queue_redraw();
}

void TileMapLayerEditorTilesPlugin::_tile_atlas_control_gui_input(const Ref<InputEvent> &in_event) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	int source_index = sources_list->get_current();
	if (source_index < 0 || source_index >= sources_list->get_item_count()) {
		return;
	}

	int source_id = sources_list->get_item_metadata(source_index);
	if (!tile_set->has_source(source_id)) {
		return;
	}

	TileSetAtlasSource *atlas = Object::cast_to<TileSetAtlasSource>(*tile_set->get_source(source_id));
	if (!atlas) {
		return;
	}

	// Update the hovered tile
	hovered_tile.source_id = source_id;
	hovered_tile.set_atlas_coords(TileSetSource::INVALID_ATLAS_COORDS);
	hovered_tile.alternative_tile = TileSetSource::INVALID_TILE_ALTERNATIVE;
	Vector2i coords = tile_atlas_view->get_atlas_tile_coords_at_pos(tile_atlas_control->get_local_mouse_position());
	if (coords != TileSetSource::INVALID_ATLAS_COORDS) {
		coords = atlas->get_tile_at_coords(coords);
		if (coords != TileSetSource::INVALID_ATLAS_COORDS) {
			hovered_tile.set_atlas_coords(coords);
			hovered_tile.alternative_tile = 0;
		}
	}

	Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid()) {
		tile_atlas_control->queue_redraw();
		alternative_tiles_control->queue_redraw();
	}

	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT) {
		if (mb->is_pressed()) { // Pressed
			tile_set_dragging_selection = true;
			tile_set_drag_start_mouse_pos = tile_atlas_control->get_local_mouse_position();
			if (!mb->is_shift_pressed()) {
				tile_set_selection.clear();
			}

			if (hovered_tile.get_atlas_coords() != TileSetSource::INVALID_ATLAS_COORDS && hovered_tile.alternative_tile == 0) {
				if (mb->is_shift_pressed() && tile_set_selection.has(TileMapCell(source_id, hovered_tile.get_atlas_coords(), 0))) {
					tile_set_selection.erase(TileMapCell(source_id, hovered_tile.get_atlas_coords(), 0));
				} else {
					tile_set_selection.insert(TileMapCell(source_id, hovered_tile.get_atlas_coords(), 0));
				}
			}
			_update_selection_pattern_from_tileset_tiles_selection();
		} else { // Released
			if (tile_set_dragging_selection) {
				if (!mb->is_shift_pressed()) {
					tile_set_selection.clear();
				}
				// Compute the covered area.
				Vector2i start_tile = tile_atlas_view->get_atlas_tile_coords_at_pos(tile_set_drag_start_mouse_pos, true);
				Vector2i end_tile = tile_atlas_view->get_atlas_tile_coords_at_pos(tile_atlas_control->get_local_mouse_position(), true);
				if (start_tile != TileSetSource::INVALID_ATLAS_COORDS && end_tile != TileSetSource::INVALID_ATLAS_COORDS) {
					Rect2i region = Rect2i(start_tile, end_tile - start_tile).abs();
					region.size += Vector2i(1, 1);

					// To update the selection, we copy the selected/not selected status of the tiles we drag from.
					Vector2i start_coords = atlas->get_tile_at_coords(start_tile);
					if (mb->is_shift_pressed() && start_coords != TileSetSource::INVALID_ATLAS_COORDS && !tile_set_selection.has(TileMapCell(source_id, start_coords, 0))) {
						// Remove from the selection.
						for (int x = region.position.x; x < region.get_end().x; x++) {
							for (int y = region.position.y; y < region.get_end().y; y++) {
								Vector2i tile_coords = atlas->get_tile_at_coords(Vector2i(x, y));
								if (tile_coords != TileSetSource::INVALID_ATLAS_COORDS && tile_set_selection.has(TileMapCell(source_id, tile_coords, 0))) {
									tile_set_selection.erase(TileMapCell(source_id, tile_coords, 0));
								}
							}
						}
					} else {
						// Insert in the selection.
						for (int x = region.position.x; x < region.get_end().x; x++) {
							for (int y = region.position.y; y < region.get_end().y; y++) {
								Vector2i tile_coords = atlas->get_tile_at_coords(Vector2i(x, y));
								if (tile_coords != TileSetSource::INVALID_ATLAS_COORDS) {
									tile_set_selection.insert(TileMapCell(source_id, tile_coords, 0));
								}
							}
						}
					}
				}
				_update_selection_pattern_from_tileset_tiles_selection();
			}
			tile_set_dragging_selection = false;
		}
		tile_atlas_control->queue_redraw();
	}
}

void TileMapLayerEditorTilesPlugin::_tile_alternatives_control_draw() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	int source_index = sources_list->get_current();
	if (source_index < 0 || source_index >= sources_list->get_item_count()) {
		return;
	}

	int source_id = sources_list->get_item_metadata(source_index);
	if (!tile_set->has_source(source_id)) {
		return;
	}

	TileSetAtlasSource *atlas = Object::cast_to<TileSetAtlasSource>(*tile_set->get_source(source_id));
	if (!atlas) {
		return;
	}

	// Draw the selection.
	for (const TileMapCell &E : tile_set_selection) {
		int16_t untransformed_alternative_id = E.alternative_tile & TileSetAtlasSource::UNTRANSFORM_MASK;
		if (E.source_id == source_id && E.get_atlas_coords() != TileSetSource::INVALID_ATLAS_COORDS && untransformed_alternative_id > 0) {
			Rect2i rect = tile_atlas_view->get_alternative_tile_rect(E.get_atlas_coords(), untransformed_alternative_id);
			if (rect != Rect2i()) {
				TilesEditorUtils::draw_selection_rect(alternative_tiles_control, rect);
			}
		}
	}

	// Draw hovered tile.
	if (hovered_tile.get_atlas_coords() != TileSetSource::INVALID_ATLAS_COORDS && hovered_tile.alternative_tile > 0) {
		Rect2i rect = tile_atlas_view->get_alternative_tile_rect(hovered_tile.get_atlas_coords(), hovered_tile.alternative_tile);
		if (rect != Rect2i()) {
			TilesEditorUtils::draw_selection_rect(alternative_tiles_control, rect, Color(1.0, 0.8, 0.0, 0.5));
		}
	}
}

void TileMapLayerEditorTilesPlugin::_tile_alternatives_control_mouse_exited() {
	hovered_tile.source_id = TileSet::INVALID_SOURCE;
	hovered_tile.set_atlas_coords(TileSetSource::INVALID_ATLAS_COORDS);
	hovered_tile.alternative_tile = TileSetSource::INVALID_TILE_ALTERNATIVE;
	alternative_tiles_control->queue_redraw();
}

void TileMapLayerEditorTilesPlugin::_tile_alternatives_control_gui_input(const Ref<InputEvent> &in_event) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	int source_index = sources_list->get_current();
	if (source_index < 0 || source_index >= sources_list->get_item_count()) {
		return;
	}

	int source_id = sources_list->get_item_metadata(source_index);
	if (!tile_set->has_source(source_id)) {
		return;
	}

	TileSetAtlasSource *atlas = Object::cast_to<TileSetAtlasSource>(*tile_set->get_source(source_id));
	if (!atlas) {
		return;
	}

	// Update the hovered tile
	hovered_tile.source_id = source_id;
	hovered_tile.set_atlas_coords(TileSetSource::INVALID_ATLAS_COORDS);
	hovered_tile.alternative_tile = TileSetSource::INVALID_TILE_ALTERNATIVE;
	Vector3i alternative_coords = tile_atlas_view->get_alternative_tile_at_pos(alternative_tiles_control->get_local_mouse_position());
	Vector2i coords = Vector2i(alternative_coords.x, alternative_coords.y);
	int alternative = alternative_coords.z;
	if (coords != TileSetSource::INVALID_ATLAS_COORDS && alternative != TileSetSource::INVALID_TILE_ALTERNATIVE) {
		hovered_tile.set_atlas_coords(coords);
		hovered_tile.alternative_tile = alternative;
	}

	Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid()) {
		tile_atlas_control->queue_redraw();
		alternative_tiles_control->queue_redraw();
	}

	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT) {
		if (mb->is_pressed()) { // Pressed
			// Left click pressed.
			if (!mb->is_shift_pressed()) {
				tile_set_selection.clear();
			}

			if (coords != TileSetSource::INVALID_ATLAS_COORDS && alternative != TileSetAtlasSource::INVALID_TILE_ALTERNATIVE) {
				if (mb->is_shift_pressed() && tile_set_selection.has(TileMapCell(source_id, hovered_tile.get_atlas_coords(), hovered_tile.alternative_tile))) {
					tile_set_selection.erase(TileMapCell(source_id, hovered_tile.get_atlas_coords(), hovered_tile.alternative_tile));
				} else {
					tile_set_selection.insert(TileMapCell(source_id, hovered_tile.get_atlas_coords(), hovered_tile.alternative_tile));
				}
			}
			_update_selection_pattern_from_tileset_tiles_selection();
		}
		tile_atlas_control->queue_redraw();
		alternative_tiles_control->queue_redraw();
	}
}

void TileMapLayerEditorTilesPlugin::_set_tile_map_selection(const TypedArray<Vector2i> &in_selection) {
	tile_map_selection.clear();
	for (int i = 0; i < in_selection.size(); i++) {
		tile_map_selection.insert(in_selection[i]);
	}
	_update_selection_pattern_from_tilemap_selection();
	_update_tileset_selection_from_selection_pattern();
	CanvasItemEditor::get_singleton()->update_viewport();
}

TypedArray<Vector2i> TileMapLayerEditorTilesPlugin::_get_tile_map_selection() const {
	TypedArray<Vector2i> output;
	for (const Vector2i &E : tile_map_selection) {
		output.push_back(E);
	}
	return output;
}

void TileMapLayerEditorTilesPlugin::_set_source_sort(int in_sort) {
	for (int i = 0; i != TilesEditorUtils::SOURCE_SORT_MAX; i++) {
		source_sort_button->get_popup()->set_item_checked(i, (i == (int)in_sort));
	}
	TilesEditorUtils::get_singleton()->set_sorting_option(in_sort);
	_update_tile_set_sources_list();
	EditorSettings::get_singleton()->set_project_metadata("editor_metadata", "tile_source_sort", in_sort);
}

void TileMapLayerEditorTilesPlugin::register_members() {
	ClassRegistry::bind_method(D_METHOD("_set_tile_map_selection", "selection"), &TileMapLayerEditorTilesPlugin::_set_tile_map_selection);
	ClassRegistry::bind_method(D_METHOD("_get_tile_map_selection"), &TileMapLayerEditorTilesPlugin::_get_tile_map_selection);
}

void TileMapLayerEditorTilesPlugin::edit(ObjectID in_tile_map_layer_id) {
	_stop_dragging(); // Avoids staying in a wrong drag state.

	// Disable sort button if the tileset is read-only
	TileMapLayer *edited_layer = _get_edited_layer();
	Ref<TileSet> tile_set;
	if (edited_layer) {
		tile_set = edited_layer->get_tile_set();
		if (tile_set.is_valid()) {
			source_sort_button->set_disabled(EditorNode::get_singleton()->is_resource_read_only(tile_set));
		}
	}

	TileMapLayer *new_tile_map_layer = ObjectRegistry::get_instance<TileMapLayer>(in_tile_map_layer_id);
	Ref<TileSet> new_tile_set;
	if (new_tile_map_layer) {
		new_tile_set = new_tile_map_layer->get_tile_set();
	}

	if (tile_set.is_valid() && tile_set != new_tile_set) {
		// Clear the selection.
		tile_set_selection.clear();
		patterns_item_list->deselect_all();
		tile_map_selection.clear();
		selection_pattern.instantiate();
	}

	edited_tile_map_layer_id = in_tile_map_layer_id;
}

void TileMapLayerEditorTilesPlugin::update_layout(EditorDock::DockLayout in_layout, int in_slot) {
	bool is_vertical = (in_layout == EditorDock::DOCK_LAYOUT_VERTICAL);
	atlas_sources_split_container->set_vertical(is_vertical);
	atlas_sources_split_container->move_child(split_container_left_side, is_vertical ? -1 : 0);
	split_container_left_side->set_vertical(!is_vertical);

	tilemap_tiles_tools_buttons->set_vertical(is_vertical);
	transform_toolbar->set_vertical(is_vertical);
	tools_settings->set_vertical(is_vertical);
	tools_settings_vsep->set_vertical(is_vertical);
	transform_separator->set_vertical(is_vertical);

	wide_toolbar->set_visible(is_vertical);
	bucket_contiguous_checkbox->reparent(is_vertical ? wide_toolbar : tools_settings);
	scatter_controls_container->reparent(is_vertical ? wide_toolbar : tools_settings);

	if (in_layout == EditorDock::DOCK_LAYOUT_FLOATING || (!is_vertical && in_slot != EditorDock::DOCK_SLOT_BOTTOM)) {
		patterns_mc->set_theme_type_variation("NoBorderHorizontalBottom");
		patterns_item_list->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_TOP);
	} else {
		patterns_mc->set_theme_type_variation(is_vertical ? "" : "NoBorderHorizontal");
		patterns_item_list->set_scroll_hint_mode(is_vertical ? ItemList::SCROLL_HINT_MODE_DISABLED : ItemList::SCROLL_HINT_MODE_BOTH);
	}
	patterns_item_list->set_theme_type_variation(is_vertical ? "ItemListSecondary" : "");
}

TileMapLayerEditorTilesPlugin::TileMapLayerEditorTilesPlugin() {
	CanvasItemEditor::get_singleton()
			->get_viewport_control()
			->connect(SCENE_NAME(mouse_exited), member_callable(this, &TileMapLayerEditorTilesPlugin::_mouse_exited_viewport));

	// --- Initialize references ---
	tile_map_clipboard.instantiate();
	selection_pattern.instantiate();

	erase_pattern.instantiate();
	erase_pattern->set_cell(Vector2i(0, 0), TileSet::INVALID_SOURCE, TileSetSource::INVALID_ATLAS_COORDS, TileSetSource::INVALID_TILE_ALTERNATIVE);

	// --- Toolbar ---
	wide_toolbar = heap_new(HBoxContainer);

	tilemap_tiles_tools_buttons = heap_new(BoxContainer);

	tool_buttons_group.instantiate();

	select_tool_button = heap_new(Button);
	select_tool_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	select_tool_button->set_toggle_mode(true);
	select_tool_button->set_button_group(tool_buttons_group);
	select_tool_button->set_shortcut(ED_SHORTCUT("tiles_editor/selection_tool", TTRC("Selection Tool"), Key::S));
	select_tool_button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_update_toolbar));
	select_tool_button->set_accessibility_name(TTRC("Selection Tool"));
	tilemap_tiles_tools_buttons->add_child(select_tool_button);
	viewport_shortcut_buttons.push_back(select_tool_button);

	paint_tool_button = heap_new(Button);
	paint_tool_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	paint_tool_button->set_toggle_mode(true);
	paint_tool_button->set_button_group(tool_buttons_group);
	paint_tool_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/paint_tool"));
	paint_tool_button->set_tooltip_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	paint_tool_button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_update_toolbar));
	paint_tool_button->set_accessibility_name(TTRC("Paint Tool"));
	tilemap_tiles_tools_buttons->add_child(paint_tool_button);
	viewport_shortcut_buttons.push_back(paint_tool_button);

	line_tool_button = heap_new(Button);
	line_tool_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	line_tool_button->set_toggle_mode(true);
	line_tool_button->set_button_group(tool_buttons_group);
	// TRANSLATORS: This refers to the line tool in the tilemap editor.
	line_tool_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/line_tool"));
	line_tool_button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_update_toolbar));
	line_tool_button->set_accessibility_name(TTRC("Line Tool"));
	tilemap_tiles_tools_buttons->add_child(line_tool_button);
	viewport_shortcut_buttons.push_back(line_tool_button);

	rect_tool_button = heap_new(Button);
	rect_tool_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	rect_tool_button->set_toggle_mode(true);
	rect_tool_button->set_button_group(tool_buttons_group);
	rect_tool_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/rect_tool"));
	rect_tool_button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_update_toolbar));
	rect_tool_button->set_accessibility_name(TTRC("Rect Tool"));
	tilemap_tiles_tools_buttons->add_child(rect_tool_button);
	viewport_shortcut_buttons.push_back(rect_tool_button);

	bucket_tool_button = heap_new(Button);
	bucket_tool_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	bucket_tool_button->set_toggle_mode(true);
	bucket_tool_button->set_button_group(tool_buttons_group);
	bucket_tool_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/bucket_tool"));
	bucket_tool_button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_update_toolbar));
	bucket_tool_button->set_accessibility_name(TTRC("Bucket Tool"));
	tilemap_tiles_tools_buttons->add_child(bucket_tool_button);
	viewport_shortcut_buttons.push_back(bucket_tool_button);

	// -- TileMap tool settings --
	tools_settings = heap_new(BoxContainer);
	tools_settings_vsep = heap_new(SwitchSeparator);
	tools_settings_vsep->set_vertical(false);

	// Picker
	picker_button = heap_new(Button);
	picker_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	picker_button->set_toggle_mode(true);
	picker_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/picker"));
	picker_button->set_tooltip_text(vformat(TTRC("Alternatively hold %s with other tools to pick tile."), keycode_get_string(Key::CMD_OR_CTRL)));
	picker_button->connect(SCENE_NAME(pressed), member_callable(CanvasItemEditor::get_singleton(), &CanvasItemEditor::update_viewport));
	picker_button->set_accessibility_name(TTRC("Pick"));
	tools_settings->add_child(picker_button);
	viewport_shortcut_buttons.push_back(picker_button);

	// Erase button.
	erase_button = heap_new(Button);
	erase_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	erase_button->set_toggle_mode(true);
	erase_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/eraser"));
	erase_button->set_tooltip_text(TTRC("Alternatively use RMB to erase tiles."));
	erase_button->connect(SCENE_NAME(pressed), member_callable(CanvasItemEditor::get_singleton(), &CanvasItemEditor::update_viewport));
	erase_button->set_accessibility_name(TTRC("Erase"));
	tools_settings->add_child(erase_button);
	viewport_shortcut_buttons.push_back(erase_button);

	// Transform toolbar.
	transform_toolbar = heap_new(BoxContainer);
	tools_settings->add_child(transform_toolbar);
	transform_separator = heap_new(SwitchSeparator);
	transform_separator->set_vertical(false);
	transform_toolbar->add_child(transform_separator);

	transform_button_rotate_left = heap_new(Button);
	transform_button_rotate_left->set_theme_type_variation(SCENE_NAME(FlatButton));
	transform_button_rotate_left->set_shortcut(ED_SHORTCUT("tiles_editor/rotate_tile_left", TTRC("Rotate Tile Left"), Key::Z));
	transform_toolbar->add_child(transform_button_rotate_left);
	transform_button_rotate_left->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_apply_transform).bind(TRANSFORM_ROTATE_LEFT));
	transform_button_rotate_left->set_accessibility_name(TTRC("Rotate Tile Left"));
	viewport_shortcut_buttons.push_back(transform_button_rotate_left);

	transform_button_rotate_right = heap_new(Button);
	transform_button_rotate_right->set_theme_type_variation(SCENE_NAME(FlatButton));
	transform_button_rotate_right->set_shortcut(ED_SHORTCUT("tiles_editor/rotate_tile_right", TTRC("Rotate Tile Right"), Key::X));
	transform_toolbar->add_child(transform_button_rotate_right);
	transform_button_rotate_right->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_apply_transform).bind(TRANSFORM_ROTATE_RIGHT));
	transform_button_rotate_right->set_accessibility_name(TTRC("Rotate Tile Right"));
	viewport_shortcut_buttons.push_back(transform_button_rotate_right);

	transform_button_flip_h = heap_new(Button);
	transform_button_flip_h->set_theme_type_variation(SCENE_NAME(FlatButton));
	transform_button_flip_h->set_shortcut(ED_SHORTCUT("tiles_editor/flip_tile_horizontal", TTRC("Flip Tile Horizontally"), Key::C));
	transform_toolbar->add_child(transform_button_flip_h);
	transform_button_flip_h->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_apply_transform).bind(TRANSFORM_FLIP_H));
	transform_button_flip_h->set_accessibility_name(TTRC("Flip Tile Horizontally"));
	viewport_shortcut_buttons.push_back(transform_button_flip_h);

	transform_button_flip_v = heap_new(Button);
	transform_button_flip_v->set_theme_type_variation(SCENE_NAME(FlatButton));
	transform_button_flip_v->set_shortcut(ED_SHORTCUT("tiles_editor/flip_tile_vertical", TTRC("Flip Tile Vertically"), Key::V));
	transform_toolbar->add_child(transform_button_flip_v);
	transform_button_flip_v->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_apply_transform).bind(TRANSFORM_FLIP_V));
	transform_button_flip_v->set_accessibility_name(TTRC("Flip Tile Vertically"));
	viewport_shortcut_buttons.push_back(transform_button_flip_v);

	// Continuous checkbox.
	bucket_contiguous_checkbox = heap_new(CheckBox);
	bucket_contiguous_checkbox->set_flat(true);
	bucket_contiguous_checkbox->set_text(TTRC("Contiguous"));
	bucket_contiguous_checkbox->set_pressed(true);
	bucket_contiguous_checkbox->hide();
	tools_settings->add_child(bucket_contiguous_checkbox);

	// Random tile checkbox.
	random_tile_toggle = heap_new(Button);
	random_tile_toggle->set_theme_type_variation(SCENE_NAME(FlatButton));
	random_tile_toggle->set_toggle_mode(true);
	random_tile_toggle->set_tooltip_text(TTRC("Place Random Tile"));
	random_tile_toggle->connect(SCENE_NAME(toggled), member_callable(this, &TileMapLayerEditorTilesPlugin::_on_random_tile_checkbox_toggled));
	tools_settings->add_child(random_tile_toggle);

	// Random tile scattering.
	scatter_controls_container = heap_new(BoxContainer);
	scatter_controls_container->set_vertical(false);

	scatter_label = heap_new(Label);
	scatter_label->set_tooltip_text(TTRC("Modifies the chance of painting nothing instead of a randomly selected tile."));
	scatter_label->set_text(TTRC("Scattering:"));
	scatter_controls_container->add_child(scatter_label);

	scatter_spinbox = heap_new(SpinBox);
	scatter_spinbox->set_min(0.0);
	scatter_spinbox->set_max(1000);
	scatter_spinbox->set_step(0.001);
	scatter_spinbox->set_tooltip_text(TTRC("Modifies the chance of painting nothing instead of a randomly selected tile."));
	scatter_spinbox->get_line_edit()->add_theme_constant_override("minimum_character_width", 4);
	scatter_spinbox->connect(SCENE_NAME(value_changed), member_callable(this, &TileMapLayerEditorTilesPlugin::_on_scattering_spinbox_changed));
	scatter_spinbox->set_accessibility_name(TTRC("Scattering:"));
	scatter_controls_container->add_child(scatter_spinbox);
	tools_settings->add_child(scatter_controls_container);

	_on_random_tile_checkbox_toggled(false);

	// Default tool.
	paint_tool_button->set_pressed(true);
	_update_toolbar();

	// --- Bottom panel tiles ---
	tiles_bottom_panel = heap_new(VBoxContainer);
	// FIXME: This can trigger theme updates when the nodes that we want to update are not yet available.
	// The toolbar should be extracted to a dedicated control and theme updates should be handled through
	// the notification.
	tiles_bottom_panel->connect(SCENE_NAME(theme_changed), member_callable(this, &TileMapLayerEditorTilesPlugin::_update_theme));
	tiles_bottom_panel->connect(SCENE_NAME(visibility_changed), member_callable(this, &TileMapLayerEditorTilesPlugin::_stop_dragging));
	tiles_bottom_panel->connect(SCENE_NAME(visibility_changed), member_callable(this, &TileMapLayerEditorTilesPlugin::_tab_changed));
	tiles_bottom_panel->set_name(TTRC("Tiles"));

	missing_source_label = heap_new(Label);
	missing_source_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	missing_source_label->set_text(TTRC("This TileMap's TileSet has no Tile Source configured. Go to the TileSet bottom panel to add one."));
	missing_source_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	missing_source_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	missing_source_label->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	missing_source_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	missing_source_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	missing_source_label->hide();
	tiles_bottom_panel->add_child(missing_source_label);

	atlas_sources_split_container = heap_new(SplitContainer);
	atlas_sources_split_container->set_vertical(false);
	atlas_sources_split_container->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	atlas_sources_split_container->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tiles_bottom_panel->add_child(atlas_sources_split_container);

	split_container_left_side = heap_new(BoxContainer);
	split_container_left_side->set_vertical(true);
	split_container_left_side->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	split_container_left_side->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	split_container_left_side->set_stretch_ratio(0.25);
	split_container_left_side->set_custom_minimum_size(Size2(70, 0) * EDSCALE);
	atlas_sources_split_container->add_child(split_container_left_side);

	source_sort_button = heap_new(MenuButton);
	source_sort_button->set_flat(false);
	source_sort_button->set_theme_type_variation("FlatMenuButton");
	source_sort_button->set_tooltip_text(TTRC("Sort sources"));
	source_sort_button->set_h_size_flags(Control::SIZE_SHRINK_END);
	source_sort_button->set_v_size_flags(Control::SIZE_SHRINK_END);

	PopupMenu *p = source_sort_button->get_popup();
	p->connect(SCENE_NAME(id_pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_set_source_sort));
	p->add_radio_check_item(TTRC("Sort by ID (Ascending)"), TilesEditorUtils::SOURCE_SORT_ID);
	p->add_radio_check_item(TTRC("Sort by ID (Descending)"), TilesEditorUtils::SOURCE_SORT_ID_REVERSE);
	p->add_radio_check_item(TTRC("Sort by Name (Ascending)"), TilesEditorUtils::SOURCE_SORT_NAME);
	p->add_radio_check_item(TTRC("Sort by Name (Descending)"), TilesEditorUtils::SOURCE_SORT_NAME_REVERSE);
	p->set_item_checked(TilesEditorUtils::SOURCE_SORT_ID, true);

	sources_list = heap_new(TileSetSourceItemList);
	sources_list->connect(SCENE_NAME(item_selected), member_callable(this, &TileMapLayerEditorTilesPlugin::_update_source_display).unbind(1));
	sources_list->connect(SCENE_NAME(item_selected), member_callable(TilesEditorUtils::get_singleton(), &TilesEditorUtils::set_sources_lists_current));
	sources_list->connect("item_activated", member_callable(TilesEditorUtils::get_singleton(), &TilesEditorUtils::display_tile_set_editor_panel).unbind(1));
	sources_list->connect(SCENE_NAME(visibility_changed), member_callable(TilesEditorUtils::get_singleton(), &TilesEditorUtils::synchronize_sources_list).bind(sources_list, source_sort_button));
	sources_list->connect("sort_request", member_callable(this, &TileMapLayerEditorTilesPlugin::_update_tile_set_sources_list));
	split_container_left_side->add_child(sources_list);
	split_container_left_side->add_child(source_sort_button);

	// Tile atlas source.
	tile_atlas_view = heap_new(TileAtlasView);
	tile_atlas_view->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	tile_atlas_view->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tile_atlas_view->set_texture_grid_visible(false);
	tile_atlas_view->set_tile_shape_grid_visible(false);
	tile_atlas_view->connect("transform_changed", member_callable(TilesEditorUtils::get_singleton(), &TilesEditorUtils::set_atlas_view_transform));
	atlas_sources_split_container->add_child(tile_atlas_view);

	tile_atlas_control = heap_new(Control);
	tile_atlas_control->connect(SCENE_NAME(draw), member_callable(this, &TileMapLayerEditorTilesPlugin::_tile_atlas_control_draw));
	tile_atlas_control->connect(SCENE_NAME(mouse_exited), member_callable(this, &TileMapLayerEditorTilesPlugin::_tile_atlas_control_mouse_exited));
	tile_atlas_control->connect(SCENE_NAME(gui_input), member_callable(this, &TileMapLayerEditorTilesPlugin::_tile_atlas_control_gui_input));
	tile_atlas_view->add_control_over_atlas_tiles(tile_atlas_control);

	alternative_tiles_control = heap_new(Control);
	alternative_tiles_control->connect(SCENE_NAME(draw), member_callable(this, &TileMapLayerEditorTilesPlugin::_tile_alternatives_control_draw));
	alternative_tiles_control->connect(SCENE_NAME(mouse_exited), member_callable(this, &TileMapLayerEditorTilesPlugin::_tile_alternatives_control_mouse_exited));
	alternative_tiles_control->connect(SCENE_NAME(gui_input), member_callable(this, &TileMapLayerEditorTilesPlugin::_tile_alternatives_control_gui_input));
	tile_atlas_view->add_control_over_alternative_tiles(alternative_tiles_control);

	// Scenes collection source.
	scene_tiles_list = heap_new(ItemList);
	scene_tiles_list->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	scene_tiles_list->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	scene_tiles_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	scene_tiles_list->set_select_mode(ItemList::SELECT_MULTI);
	scene_tiles_list->connect("multi_selected", member_callable(this, &TileMapLayerEditorTilesPlugin::_scenes_list_multi_selected));
	scene_tiles_list->connect("empty_clicked", member_callable(this, &TileMapLayerEditorTilesPlugin::_scenes_list_lmb_empty_clicked));
	scene_tiles_list->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
	atlas_sources_split_container->add_child(scene_tiles_list);

	// Invalid source label.
	invalid_source_label = heap_new(Label);
	invalid_source_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	invalid_source_label->set_text(TTRC("Invalid source selected."));
	invalid_source_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	invalid_source_label->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	invalid_source_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	invalid_source_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	invalid_source_label->hide();
	atlas_sources_split_container->add_child(invalid_source_label);

	// --- Bottom panel patterns ---
	patterns_mc = heap_new(MarginContainer);
	patterns_mc->set_name(TTRC("Patterns"));
	patterns_mc->connect(SCENE_NAME(visibility_changed), member_callable(this, &TileMapLayerEditorTilesPlugin::_tab_changed));

	int thumbnail_size = 64;
	patterns_item_list = heap_new(ItemList);
	patterns_item_list->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	patterns_item_list->set_max_columns(0);
	patterns_item_list->set_icon_mode(ItemList::ICON_MODE_TOP);
	patterns_item_list->set_fixed_column_width(thumbnail_size * 3 / 2);
	patterns_item_list->set_max_text_lines(2);
	patterns_item_list->set_fixed_icon_size(Size2(thumbnail_size, thumbnail_size));
	patterns_item_list->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_BOTH);
	patterns_item_list->connect(SCENE_NAME(gui_input), member_callable(this, &TileMapLayerEditorTilesPlugin::_patterns_item_list_gui_input));
	patterns_item_list->connect(SCENE_NAME(item_selected), member_callable(this, &TileMapLayerEditorTilesPlugin::_update_selection_pattern_from_tileset_pattern_selection).unbind(1));
	patterns_item_list->connect("item_activated", member_callable(this, &TileMapLayerEditorTilesPlugin::_update_selection_pattern_from_tileset_pattern_selection).unbind(1));
	patterns_item_list->connect("empty_clicked", member_callable(this, &TileMapLayerEditorTilesPlugin::patterns_item_list_empty_clicked));
	patterns_mc->add_child(patterns_item_list);

	patterns_help_label = heap_new(Label);
	patterns_help_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	patterns_help_label->set_text(TTRC("Drag and drop or paste a TileMap selection here to store a pattern."));
	patterns_help_label->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_ALWAYS);
	patterns_help_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	patterns_help_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	patterns_help_label->set_anchors_and_offsets_preset(Control::PRESET_HCENTER_WIDE);
	patterns_item_list->add_child(patterns_help_label);

	// Update.
	_update_source_display();

	_update_translation();
}

void TileMapLayerEditorTerrainsPlugin::_prune_last_selected_terrain_cache() {
	LocalVector<ObjectID> stale_ids;
	for (const KeyValue<ObjectID, Vector2i> &E : last_selected_terrain_by_layer) {
		if (ObjectRegistry::get_instance(E.key) == nullptr) {
			stale_ids.push_back(E.key);
		}
	}
	for (const ObjectID &id : stale_ids) {
		last_selected_terrain_by_layer.erase(id);
	}
}

void TileMapLayerEditorTerrainsPlugin::_restore_terrain_selection() {
	const Vector2i *cached = last_selected_terrain_by_layer.getptr(edited_tile_map_layer_id);
	if (!cached) {
		return;
	}

	// Attempt to select a cached terrain.
	for (TreeItem *item = terrains_tree->get_root()->get_first_child(); item; item = item->get_next_in_tree()) {
		Dictionary metadata_dict = item->get_metadata(0);
		if (metadata_dict.has("terrain_set") && metadata_dict.has("terrain_id")) {
			int terrain_set = metadata_dict["terrain_set"];
			int terrain_id = metadata_dict["terrain_id"];
			if (terrain_set == cached->x && terrain_id == cached->y) {
				// Terrain matches the cached value, select it.
				item->select(0);
				break;
			}
		}
	}
}

void TileMapLayerEditorTerrainsPlugin::tile_set_changed() {
	_update_terrains_cache();
	_update_terrains_tree();
	_prune_last_selected_terrain_cache();
	_restore_terrain_selection();
	_update_tiles_list();
}

void TileMapLayerEditorTerrainsPlugin::_update_toolbar() {
	bucket_contiguous_checkbox->set_visible(tool_buttons_group->get_pressed_button() == bucket_tool_button);
}

Vector<TileMapLayerSubEditorPlugin::TabData> TileMapLayerEditorTerrainsPlugin::get_tabs() const {
	Vector<TileMapLayerSubEditorPlugin::TabData> tabs;
	Vector<Control *> toolbar_controls;
	toolbar_controls.push_back(tilemap_tiles_tools_buttons);
	toolbar_controls.push_back(tools_settings);
	tabs.push_back({ toolbar_controls, wide_toolbar, main_box_container });
	return tabs;
}

HashMap<Vector2i, TileMapCell> TileMapLayerEditorTerrainsPlugin::_draw_terrain_path_or_connect(const Vector<Vector2i> &in_to_paint, int in_terrain_set, int in_terrain, bool in_connect) const {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return HashMap<Vector2i, TileMapCell>();
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return HashMap<Vector2i, TileMapCell>();
	}

	HashMap<Vector2i, TileSet::TerrainsPattern> terrain_fill_output;
	if (in_connect) {
		terrain_fill_output = edited_layer->terrain_fill_connect(in_to_paint, in_terrain_set, in_terrain, false);
	} else {
		terrain_fill_output = edited_layer->terrain_fill_path(in_to_paint, in_terrain_set, in_terrain, false);
	}

	// Make the painted path a set for faster lookups
	HashSet<Vector2i> painted_set;
	for (Vector2i coords : in_to_paint) {
		painted_set.insert(coords);
	}

	HashMap<Vector2i, TileMapCell> output;
	for (const KeyValue<Vector2i, TileSet::TerrainsPattern> &kv : terrain_fill_output) {
		if (painted_set.has(kv.key)) {
			// Paint a random tile with the correct terrain for the painted path.
			_add_to_output_if_tile_changed(output, edited_layer, kv.key, tile_set->get_random_tile_from_terrains_pattern(in_terrain_set, kv.value));
		} else {
			// Avoids updating the painted path from the output if the new pattern is the same as before.
			TileSet::TerrainsPattern in_map_terrain_pattern = TileSet::TerrainsPattern(*tile_set, in_terrain_set);
			TileMapCell cell = edited_layer->get_cell(kv.key);
			if (cell.source_id != TileSet::INVALID_SOURCE) {
				TileSetSource *source = *tile_set->get_source(cell.source_id);
				TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
				if (atlas_source) {
					// Get tile data.
					TileData *tile_data = atlas_source->get_tile_data(cell.get_atlas_coords(), cell.alternative_tile);
					if (tile_data && tile_data->get_terrain_set() == in_terrain_set) {
						in_map_terrain_pattern = tile_data->get_terrains_pattern();
					}
				}
			}
			if (in_map_terrain_pattern != kv.value) {
				_add_to_output_if_tile_changed(output, edited_layer, kv.key, tile_set->get_random_tile_from_terrains_pattern(in_terrain_set, kv.value));
			}
		}
	}
	return output;
}

HashMap<Vector2i, TileMapCell> TileMapLayerEditorTerrainsPlugin::_draw_terrain_pattern(const Vector<Vector2i> &in_to_paint, int in_terrain_set, TileSet::TerrainsPattern in_terrains_pattern) const {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return HashMap<Vector2i, TileMapCell>();
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return HashMap<Vector2i, TileMapCell>();
	}

	HashMap<Vector2i, TileSet::TerrainsPattern> terrain_fill_output = edited_layer->terrain_fill_pattern(in_to_paint, in_terrain_set, in_terrains_pattern, false);

	// Make the painted path a set for faster lookups
	HashSet<Vector2i> painted_set;
	for (Vector2i coords : in_to_paint) {
		painted_set.insert(coords);
	}

	HashMap<Vector2i, TileMapCell> output;
	for (const KeyValue<Vector2i, TileSet::TerrainsPattern> &kv : terrain_fill_output) {
		if (painted_set.has(kv.key)) {
			// Paint a random tile with the correct terrain for the painted path.
			_add_to_output_if_tile_changed(output, edited_layer, kv.key, tile_set->get_random_tile_from_terrains_pattern(in_terrain_set, kv.value));
		} else {
			// Avoids updating the painted path from the output if the new pattern is the same as before.
			TileSet::TerrainsPattern in_map_terrain_pattern = TileSet::TerrainsPattern(*tile_set, in_terrain_set);
			TileMapCell cell = edited_layer->get_cell(kv.key);
			if (cell.source_id != TileSet::INVALID_SOURCE) {
				TileSetSource *source = *tile_set->get_source(cell.source_id);
				TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source);
				if (atlas_source) {
					// Get tile data.
					TileData *tile_data = atlas_source->get_tile_data(cell.get_atlas_coords(), cell.alternative_tile);
					if (tile_data && tile_data->get_terrain_set() == in_terrain_set) {
						in_map_terrain_pattern = tile_data->get_terrains_pattern();
					}
				}
			}
			if (in_map_terrain_pattern != kv.value) {
				_add_to_output_if_tile_changed(output, edited_layer, kv.key, tile_set->get_random_tile_from_terrains_pattern(in_terrain_set, kv.value));
			}
		}
	}
	return output;
}

HashMap<Vector2i, TileMapCell> TileMapLayerEditorTerrainsPlugin::_draw_line(Vector2i in_start_cell, Vector2i in_end_cell, bool in_erase) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return HashMap<Vector2i, TileMapCell>();
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return HashMap<Vector2i, TileMapCell>();
	}

	if (in_erase) {
		return _draw_terrain_pattern(TileMapLayerEditor::get_line(edited_layer, in_start_cell, in_end_cell), selected_terrain_set, TileSet::TerrainsPattern(*tile_set, selected_terrain_set));
	} else {
		if (selected_type == SELECTED_TYPE_CONNECT) {
			return _draw_terrain_path_or_connect(TileMapLayerEditor::get_line(edited_layer, in_start_cell, in_end_cell), selected_terrain_set, selected_terrain, true);
		} else if (selected_type == SELECTED_TYPE_PATH) {
			return _draw_terrain_path_or_connect(TileMapLayerEditor::get_line(edited_layer, in_start_cell, in_end_cell), selected_terrain_set, selected_terrain, false);
		} else { // SELECTED_TYPE_PATTERN
			return _draw_terrain_pattern(TileMapLayerEditor::get_line(edited_layer, in_start_cell, in_end_cell), selected_terrain_set, selected_terrains_pattern);
		}
	}
}

HashMap<Vector2i, TileMapCell> TileMapLayerEditorTerrainsPlugin::_draw_rect(Vector2i in_start_cell, Vector2i in_end_cell, bool in_erase) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return HashMap<Vector2i, TileMapCell>();
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return HashMap<Vector2i, TileMapCell>();
	}

	Rect2i rect;
	rect.set_position(in_start_cell);
	rect.set_end(in_end_cell);
	rect = rect.abs();

	Vector<Vector2i> to_draw;
	for (int x = rect.position.x; x <= rect.get_end().x; x++) {
		for (int y = rect.position.y; y <= rect.get_end().y; y++) {
			to_draw.append(Vector2i(x, y));
		}
	}

	if (in_erase) {
		return _draw_terrain_pattern(to_draw, selected_terrain_set, TileSet::TerrainsPattern(*tile_set, selected_terrain_set));
	} else {
		if (selected_type == SELECTED_TYPE_CONNECT || selected_type == SELECTED_TYPE_PATH) {
			return _draw_terrain_path_or_connect(to_draw, selected_terrain_set, selected_terrain, true);
		} else { // SELECTED_TYPE_PATTERN
			return _draw_terrain_pattern(to_draw, selected_terrain_set, selected_terrains_pattern);
		}
	}
}

RBSet<Vector2i> TileMapLayerEditorTerrainsPlugin::_get_cells_for_bucket_fill(Vector2i in_coords, bool in_contiguous) {
	const TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return RBSet<Vector2i>();
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return RBSet<Vector2i>();
	}

	TileMapCell source_cell = edited_layer->get_cell(in_coords);

	TileSet::TerrainsPattern source_pattern(*tile_set, selected_terrain_set);
	if (source_cell.source_id != TileSet::INVALID_SOURCE) {
		TileData *tile_data = nullptr;
		Ref<TileSetSource> source = tile_set->get_source(source_cell.source_id);
		Ref<TileSetAtlasSource> atlas_source = source;
		if (atlas_source.is_valid()) {
			tile_data = atlas_source->get_tile_data(source_cell.get_atlas_coords(), source_cell.alternative_tile);
		}
		if (!tile_data) {
			return RBSet<Vector2i>();
		}
		source_pattern = tile_data->get_terrains_pattern();
	}

	// If we are filling empty tiles, compute the tilemap boundaries.
	Rect2i boundaries;
	if (source_cell.source_id == TileSet::INVALID_SOURCE) {
		boundaries = edited_layer->get_used_rect();
	}

	RBSet<Vector2i> output;
	if (in_contiguous) {
		// Replace continuous tiles like the source.
		RBSet<Vector2i> already_checked;
		List<Vector2i> to_check;
		to_check.push_back(in_coords);
		while (!to_check.is_empty()) {
			Vector2i coords = to_check.back()->get();
			to_check.pop_back();
			if (!already_checked.has(coords)) {
				// Get the candidate cell pattern.
				TileSet::TerrainsPattern candidate_pattern(*tile_set, selected_terrain_set);
				if (edited_layer->get_cell_source_id(coords) != TileSet::INVALID_SOURCE) {
					TileData *tile_data = nullptr;
					Ref<TileSetSource> source = tile_set->get_source(edited_layer->get_cell_source_id(coords));
					Ref<TileSetAtlasSource> atlas_source = source;
					if (atlas_source.is_valid()) {
						tile_data = atlas_source->get_tile_data(edited_layer->get_cell_atlas_coords(coords), edited_layer->get_cell_alternative_tile(coords));
					}
					if (tile_data) {
						candidate_pattern = tile_data->get_terrains_pattern();
					}
				}

				// Draw.
				if (candidate_pattern == source_pattern && (!source_pattern.is_erase_pattern() || boundaries.has_point(coords))) {
					output.insert(coords);

					// Get surrounding tiles (handles different tile shapes).
					TypedArray<Vector2i> around = tile_set->get_surrounding_cells(coords);
					for (int i = 0; i < around.size(); i++) {
						to_check.push_back(around[i]);
					}
				}
				already_checked.insert(coords);
			}
		}
	} else {
		// Replace all tiles like the source.
		TypedArray<Vector2i> to_check;
		if (source_cell.source_id == TileSet::INVALID_SOURCE) {
			Rect2i rect = edited_layer->get_used_rect();
			if (!rect.has_area()) {
				rect = Rect2i(in_coords, Vector2i(1, 1));
			}
			for (int x = boundaries.position.x; x < boundaries.get_end().x; x++) {
				for (int y = boundaries.position.y; y < boundaries.get_end().y; y++) {
					to_check.append(Vector2i(x, y));
				}
			}
		} else {
			to_check = edited_layer->get_used_cells();
		}
		for (int i = 0; i < to_check.size(); i++) {
			Vector2i coords = to_check[i];
			// Get the candidate cell pattern.
			TileSet::TerrainsPattern candidate_pattern;
			if (edited_layer->get_cell_source_id(coords) != TileSet::INVALID_SOURCE) {
				TileData *tile_data = nullptr;
				Ref<TileSetSource> source = tile_set->get_source(edited_layer->get_cell_source_id(coords));
				Ref<TileSetAtlasSource> atlas_source = source;
				if (atlas_source.is_valid()) {
					tile_data = atlas_source->get_tile_data(edited_layer->get_cell_atlas_coords(coords), edited_layer->get_cell_alternative_tile(coords));
				}
				if (tile_data) {
					candidate_pattern = tile_data->get_terrains_pattern();
				}
			}

			// Draw.
			if (candidate_pattern == source_pattern && (!source_pattern.is_erase_pattern() || boundaries.has_point(coords))) {
				output.insert(coords);
			}
		}
	}
	return output;
}

HashMap<Vector2i, TileMapCell> TileMapLayerEditorTerrainsPlugin::_draw_bucket_fill(Vector2i in_coords, bool in_contiguous, bool in_erase) {
	const TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return HashMap<Vector2i, TileMapCell>();
	}

	const Ref<TileSet> &tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return HashMap<Vector2i, TileMapCell>();
	}

	RBSet<Vector2i> cells_to_draw = _get_cells_for_bucket_fill(in_coords, in_contiguous);
	Vector<Vector2i> cells_to_draw_as_vector;
	for (Vector2i cell : cells_to_draw) {
		cells_to_draw_as_vector.append(cell);
	}

	if (in_erase) {
		return _draw_terrain_pattern(cells_to_draw_as_vector, selected_terrain_set, TileSet::TerrainsPattern(*tile_set, selected_terrain_set));
	} else {
		if (selected_type == SELECTED_TYPE_CONNECT || selected_type == SELECTED_TYPE_PATH) {
			return _draw_terrain_path_or_connect(cells_to_draw_as_vector, selected_terrain_set, selected_terrain, true);
		} else { // SELECTED_TYPE_PATTERN
			return _draw_terrain_pattern(cells_to_draw_as_vector, selected_terrain_set, selected_terrains_pattern);
		}
	}
}

void TileMapLayerEditorTerrainsPlugin::_stop_dragging() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	const Ref<TileSet> &tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited_layer->get_global_transform_with_canvas();
	Vector2 mpos = xform.affine_inverse().xform(CanvasItemEditor::get_singleton()->get_viewport_control()->get_local_mouse_position());

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	switch (drag_type) {
		case DRAG_TYPE_PICK: {
			Vector2i coords = tile_set->local_to_map(mpos);
			TileMapCell cell = edited_layer->get_cell(coords);
			TileData *tile_data = nullptr;

			Ref<TileSetSource> source = tile_set->get_source(cell.source_id);
			Ref<TileSetAtlasSource> atlas_source = source;
			if (atlas_source.is_valid()) {
				tile_data = atlas_source->get_tile_data(cell.get_atlas_coords(), cell.alternative_tile);
			}

			if (tile_data) {
				TileSet::TerrainsPattern terrains_pattern = tile_data->get_terrains_pattern();

				// Find the tree item for the right terrain set.
				bool need_tree_item_switch = true;
				TreeItem *tree_item = terrains_tree->get_selected();
				int new_terrain_set = -1;
				if (tree_item) {
					Dictionary metadata_dict = tree_item->get_metadata(0);
					if (metadata_dict.has("terrain_set") && metadata_dict.has("terrain_id")) {
						int terrain_set = metadata_dict["terrain_set"];
						int terrain_id = metadata_dict["terrain_id"];
						if (per_terrain_terrains_patterns[terrain_set][terrain_id].has(terrains_pattern)) {
							new_terrain_set = terrain_set;
							need_tree_item_switch = false;
						}
					}
				}

				if (need_tree_item_switch) {
					for (tree_item = terrains_tree->get_root()->get_first_child(); tree_item; tree_item = tree_item->get_next_visible()) {
						Dictionary metadata_dict = tree_item->get_metadata(0);
						if (metadata_dict.has("terrain_set") && metadata_dict.has("terrain_id")) {
							int terrain_set = metadata_dict["terrain_set"];
							int terrain_id = metadata_dict["terrain_id"];
							if (per_terrain_terrains_patterns[terrain_set][terrain_id].has(terrains_pattern)) {
								// Found
								new_terrain_set = terrain_set;
								tree_item->select(0);
								_update_tiles_list();
								break;
							}
						}
					}
				}

				// Find the list item for the given tile.
				if (tree_item) {
					for (int i = 0; i < terrains_tile_list->get_item_count(); i++) {
						Dictionary metadata_dict = terrains_tile_list->get_item_metadata(i);
						if (int(metadata_dict["type"]) == SELECTED_TYPE_PATTERN) {
							TileSet::TerrainsPattern in_meta_terrains_pattern(*tile_set, new_terrain_set);
							in_meta_terrains_pattern.from_array(metadata_dict["terrains_pattern"]);
							if (in_meta_terrains_pattern == terrains_pattern) {
								terrains_tile_list->select(i);
								break;
							}
						}
					}
				} else {
					PRINT_ERROR("Terrain tile not found.");
				}
			}
			picker_button->set_pressed(false);
		} break;
		case DRAG_TYPE_PAINT: {
			undo_redo->create_action(TTR("Paint terrain"));
			for (const KeyValue<Vector2i, TileMapCell> &E : drag_modified) {
				undo_redo->add_do_method(edited_layer, "set_cell", E.key, edited_layer->get_cell_source_id(E.key), edited_layer->get_cell_atlas_coords(E.key), edited_layer->get_cell_alternative_tile(E.key));
				undo_redo->add_undo_method(edited_layer, "set_cell", E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
			}
			undo_redo->commit_action(false);
		} break;
		case DRAG_TYPE_LINE: {
			HashMap<Vector2i, TileMapCell> to_draw = _draw_line(tile_set->local_to_map(drag_start_mouse_pos), tile_set->local_to_map(mpos), drag_erasing);
			undo_redo->create_action(TTR("Paint terrain"));
			for (const KeyValue<Vector2i, TileMapCell> &E : to_draw) {
				if (!drag_erasing && E.value.source_id == TileSet::INVALID_SOURCE) {
					continue;
				}
				undo_redo->add_do_method(edited_layer, "set_cell", E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
				undo_redo->add_undo_method(edited_layer, "set_cell", E.key, edited_layer->get_cell_source_id(E.key), edited_layer->get_cell_atlas_coords(E.key), edited_layer->get_cell_alternative_tile(E.key));
			}
			undo_redo->commit_action();
		} break;
		case DRAG_TYPE_RECT: {
			HashMap<Vector2i, TileMapCell> to_draw = _draw_rect(tile_set->local_to_map(drag_start_mouse_pos), tile_set->local_to_map(mpos), drag_erasing);
			undo_redo->create_action(TTR("Paint terrain"));
			for (const KeyValue<Vector2i, TileMapCell> &E : to_draw) {
				if (!drag_erasing && E.value.source_id == TileSet::INVALID_SOURCE) {
					continue;
				}
				undo_redo->add_do_method(edited_layer, "set_cell", E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
				undo_redo->add_undo_method(edited_layer, "set_cell", E.key, edited_layer->get_cell_source_id(E.key), edited_layer->get_cell_atlas_coords(E.key), edited_layer->get_cell_alternative_tile(E.key));
			}
			undo_redo->commit_action();
		} break;
		case DRAG_TYPE_BUCKET: {
			undo_redo->create_action(TTR("Paint terrain"));
			for (const KeyValue<Vector2i, TileMapCell> &E : drag_modified) {
				undo_redo->add_do_method(edited_layer, "set_cell", E.key, edited_layer->get_cell_source_id(E.key), edited_layer->get_cell_atlas_coords(E.key), edited_layer->get_cell_alternative_tile(E.key));
				undo_redo->add_undo_method(edited_layer, "set_cell", E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
			}
			undo_redo->commit_action(false);
		} break;

		default:
			break;
	}
	drag_type = DRAG_TYPE_NONE;
}

void TileMapLayerEditorTerrainsPlugin::_mouse_exited_viewport() {
	has_mouse = false;
	CanvasItemEditor::get_singleton()->update_viewport();
}

void TileMapLayerEditorTerrainsPlugin::_update_selection() {
	const TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	// Get the selected terrain.
	selected_terrain_set = -1;
	selected_terrains_pattern = TileSet::TerrainsPattern();

	TreeItem *selected_tree_item = terrains_tree->get_selected();
	if (selected_tree_item && selected_tree_item->get_metadata(0)) {
		Dictionary metadata_dict = selected_tree_item->get_metadata(0);
		// Selected terrain
		selected_terrain_set = metadata_dict["terrain_set"];
		selected_terrain = metadata_dict["terrain_id"];

		// Selected mode/terrain pattern
		if (erase_button->is_pressed()) {
			selected_type = SELECTED_TYPE_PATTERN;
			selected_terrains_pattern = TileSet::TerrainsPattern(*tile_set, selected_terrain_set);
		} else if (terrains_tile_list->is_anything_selected()) {
			metadata_dict = terrains_tile_list->get_item_metadata(terrains_tile_list->get_selected_items()[0]);
			if (int(metadata_dict["type"]) == SELECTED_TYPE_CONNECT) {
				selected_type = SELECTED_TYPE_CONNECT;
			} else if (int(metadata_dict["type"]) == SELECTED_TYPE_PATH) {
				selected_type = SELECTED_TYPE_PATH;
			} else if (int(metadata_dict["type"]) == SELECTED_TYPE_PATTERN) {
				selected_type = SELECTED_TYPE_PATTERN;
				selected_terrains_pattern = TileSet::TerrainsPattern(*tile_set, selected_terrain_set);
				selected_terrains_pattern.from_array(metadata_dict["terrains_pattern"]);
			} else {
				RETURN_AFTER_ERROR();
			}
		}
	}
}

bool TileMapLayerEditorTerrainsPlugin::forward_canvas_gui_input(const Ref<InputEvent> &in_event) {
	if (!main_box_container->is_visible_in_stage()) {
		// If the bottom editor is not visible, we ignore inputs.
		return false;
	}

	if (CanvasItemEditor::get_singleton()->get_current_tool() != CanvasItemManipulator::TOOL_SELECT) {
		return false;
	}

	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return false;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return false;
	}

	_update_selection();

	Ref<InputEventKey> k = in_event;
	if (k.is_valid() && k->is_pressed() && !k->is_echo()) {
		for (BaseButton *b : viewport_shortcut_buttons) {
			if (b->get_shortcut().is_valid() && b->get_shortcut()->matches_event(in_event)) {
				b->set_pressed(b->get_button_group().is_valid() || !b->is_pressed());
				return true;
			}
		}
	}

	Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid()) {
		has_mouse = true;
		Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited_layer->get_global_transform_with_canvas();
		Vector2 mpos = xform.affine_inverse().xform(mm->get_position());

		switch (drag_type) {
			case DRAG_TYPE_PAINT: {
				if (selected_terrain_set >= 0) {
					HashMap<Vector2i, TileMapCell> to_draw = _draw_line(tile_set->local_to_map(drag_last_mouse_pos), tile_set->local_to_map(mpos), drag_erasing);
					for (const KeyValue<Vector2i, TileMapCell> &E : to_draw) {
						if (!drag_modified.has(E.key)) {
							drag_modified[E.key] = edited_layer->get_cell(E.key);
						}
						edited_layer->set_cell(E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
					}
				}
			} break;
			default:
				break;
		}
		drag_last_mouse_pos = mpos;
		CanvasItemEditor::get_singleton()->update_viewport();

		return true;
	}

	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid()) {
		has_mouse = true;
		Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited_layer->get_global_transform_with_canvas();
		Vector2 mpos = xform.affine_inverse().xform(mb->get_position());

		if (mb->get_button_index() == MouseButton::LEFT || mb->get_button_index() == MouseButton::RIGHT) {
			if (mb->is_pressed()) {
				// Pressed
				if (erase_button->is_pressed() || mb->get_button_index() == MouseButton::RIGHT) {
					drag_erasing = true;
				}

				if (picker_button->is_pressed()) {
					drag_type = DRAG_TYPE_PICK;
				} else {
					// Paint otherwise.
					const BaseButton *pressed_tool = tool_buttons_group->get_pressed_button();
					if (pressed_tool == paint_tool_button && !Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL) && !Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
						if (selected_terrain_set < 0 || selected_terrain < 0 || (selected_type == SELECTED_TYPE_PATTERN && !selected_terrains_pattern.is_valid())) {
							return true;
						}

						drag_type = DRAG_TYPE_PAINT;
						drag_start_mouse_pos = mpos;

						drag_modified.clear();
						Vector2i cell = tile_set->local_to_map(mpos);
						HashMap<Vector2i, TileMapCell> to_draw = _draw_line(cell, cell, drag_erasing);
						for (const KeyValue<Vector2i, TileMapCell> &E : to_draw) {
							drag_modified[E.key] = edited_layer->get_cell(E.key);
							edited_layer->set_cell(E.key, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
						}
					} else if (pressed_tool == line_tool_button || (pressed_tool == paint_tool_button && Input::get_singleton()->is_key_pressed(Key::SHIFT) && !Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL))) {
						if (selected_terrain_set < 0 || selected_terrain < 0 || (selected_type == SELECTED_TYPE_PATTERN && !selected_terrains_pattern.is_valid())) {
							return true;
						}
						drag_type = DRAG_TYPE_LINE;
						drag_start_mouse_pos = mpos;
						drag_modified.clear();
					} else if (pressed_tool == rect_tool_button || (pressed_tool == paint_tool_button && Input::get_singleton()->is_key_pressed(Key::SHIFT) && Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL))) {
						if (selected_terrain_set < 0 || selected_terrain < 0 || (selected_type == SELECTED_TYPE_PATTERN && !selected_terrains_pattern.is_valid())) {
							return true;
						}
						drag_type = DRAG_TYPE_RECT;
						drag_start_mouse_pos = mpos;
						drag_modified.clear();
					} else if (pressed_tool == bucket_tool_button) {
						if (selected_terrain_set < 0 || selected_terrain < 0 || (selected_type == SELECTED_TYPE_PATTERN && !selected_terrains_pattern.is_valid())) {
							return true;
						}
						drag_type = DRAG_TYPE_BUCKET;
						drag_start_mouse_pos = mpos;
						drag_modified.clear();
						Vector<Vector2i> line = TileMapLayerEditor::get_line(edited_layer, tile_set->local_to_map(drag_last_mouse_pos), tile_set->local_to_map(mpos));
						for (int i = 0; i < line.size(); i++) {
							if (!drag_modified.has(line[i])) {
								HashMap<Vector2i, TileMapCell> to_draw = _draw_bucket_fill(line[i], bucket_contiguous_checkbox->is_pressed(), drag_erasing);
								for (const KeyValue<Vector2i, TileMapCell> &E : to_draw) {
									if (!drag_erasing && E.value.source_id == TileSet::INVALID_SOURCE) {
										continue;
									}
									Vector2i coords = E.key;
									if (!drag_modified.has(coords)) {
										drag_modified.insert(coords, edited_layer->get_cell(coords));
									}
									edited_layer->set_cell(coords, E.value.source_id, E.value.get_atlas_coords(), E.value.alternative_tile);
								}
							}
						}
					}
				}
			} else {
				// Released
				_stop_dragging();
				drag_erasing = false;
			}

			CanvasItemEditor::get_singleton()->update_viewport();

			return true;
		}
		drag_last_mouse_pos = mpos;
	}

	return false;
}

void TileMapLayerEditorTerrainsPlugin::forward_canvas_draw_over_viewport(Control *in_overlay) {
	const TileMapLayer *edited_layer = _get_edited_layer();
	Ref<TileSet> tile_set = edited_layer->get_tile_set();

	Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited_layer->get_global_transform_with_canvas();
	Vector2 mpos = edited_layer->get_local_mouse_position();
	Vector2i tile_shape_size = tile_set->get_tile_size();
	bool drawing_rect = false;

	// Handle the preview of the tiles to be placed.
	if (main_box_container->is_visible_in_stage() && has_mouse) { // Only if the tilemap editor is opened and the viewport is hovered.
		RBSet<Vector2i> preview;
		Rect2i drawn_grid_rect;

		if (drag_type == DRAG_TYPE_PICK) {
			// Draw the area being picked.
			Vector2i coords = tile_set->local_to_map(mpos);
			if (edited_layer->get_cell_source_id(coords) != TileSet::INVALID_SOURCE) {
				Transform2D tile_xform;
				tile_xform.set_origin(tile_set->map_to_local(coords));
				tile_xform.set_scale(tile_shape_size);
				tile_set->draw_tile_shape(in_overlay, xform * tile_xform, Color(1.0, 1.0, 1.0), false);
			}
		} else if (!picker_button->is_pressed() && !(drag_type == DRAG_TYPE_NONE && Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL) && !Input::get_singleton()->is_key_pressed(Key::SHIFT))) {
			bool expand_grid = false;
			const BaseButton *pressed_tool = tool_buttons_group->get_pressed_button();
			if (pressed_tool == paint_tool_button && drag_type == DRAG_TYPE_NONE) {
				// Preview for a single tile.
				preview.insert(tile_set->local_to_map(mpos));
				expand_grid = true;
			} else if (pressed_tool == line_tool_button || drag_type == DRAG_TYPE_LINE) {
				if (drag_type == DRAG_TYPE_NONE) {
					// Preview for a single tile.
					preview.insert(tile_set->local_to_map(mpos));
				} else if (drag_type == DRAG_TYPE_LINE) {
					// Preview for a line.
					Vector<Vector2i> line = TileMapLayerEditor::get_line(edited_layer, tile_set->local_to_map(drag_start_mouse_pos), tile_set->local_to_map(mpos));
					for (int i = 0; i < line.size(); i++) {
						preview.insert(line[i]);
					}
					expand_grid = true;
				}
			} else if (drag_type == DRAG_TYPE_RECT) {
				// Preview for a rect.
				Rect2i rect;
				rect.set_position(tile_set->local_to_map(drag_start_mouse_pos));
				rect.set_end(tile_set->local_to_map(mpos));
				rect = rect.abs();

				for (int x = rect.position.x; x <= rect.get_end().x; x++) {
					for (int y = rect.position.y; y <= rect.get_end().y; y++) {
						preview.insert(Vector2i(x, y));
					}
				}

				drawing_rect = !preview.is_empty();
				expand_grid = true;
			} else if (pressed_tool == bucket_tool_button && drag_type == DRAG_TYPE_NONE) {
				// Preview for a fill.
				preview = _get_cells_for_bucket_fill(tile_set->local_to_map(mpos), bucket_contiguous_checkbox->is_pressed());
			}

			// Expand the grid if needed
			if (expand_grid && !preview.is_empty()) {
				drawn_grid_rect = Rect2i(preview.front()->get(), Vector2i(1, 1));
				for (const Vector2i &E : preview) {
					drawn_grid_rect.expand_to(E);
				}
			}
		}

		if (!preview.is_empty()) {
			const int fading = 5;

			// Draw the lines of the grid behind the preview.
			bool display_grid = GET_EDITOR_SETTING("editors/tiles_editor/display_grid");
			if (display_grid) {
				Color grid_color = GET_EDITOR_SETTING("editors/tiles_editor/grid_color");
				if (drawn_grid_rect.size.x > 0 && drawn_grid_rect.size.y > 0) {
					drawn_grid_rect = drawn_grid_rect.grow(fading);
					for (int x = drawn_grid_rect.position.x; x < (drawn_grid_rect.position.x + drawn_grid_rect.size.x); x++) {
						for (int y = drawn_grid_rect.position.y; y < (drawn_grid_rect.position.y + drawn_grid_rect.size.y); y++) {
							Vector2i pos_in_rect = Vector2i(x, y) - drawn_grid_rect.position;

							// Fade out the border of the grid.
							float left_opacity = CLAMP(Math::inverse_lerp(0.0f, (float)fading, (float)pos_in_rect.x), 0.0f, 1.0f);
							float right_opacity = CLAMP(Math::inverse_lerp((float)drawn_grid_rect.size.x, (float)(drawn_grid_rect.size.x - fading), (float)(pos_in_rect.x + 1)), 0.0f, 1.0f);
							float top_opacity = CLAMP(Math::inverse_lerp(0.0f, (float)fading, (float)pos_in_rect.y), 0.0f, 1.0f);
							float bottom_opacity = CLAMP(Math::inverse_lerp((float)drawn_grid_rect.size.y, (float)(drawn_grid_rect.size.y - fading), (float)(pos_in_rect.y + 1)), 0.0f, 1.0f);
							float opacity = CLAMP(MIN(left_opacity, MIN(right_opacity, MIN(top_opacity, bottom_opacity))) + 0.1, 0.0f, 1.0f);

							Transform2D tile_xform;
							tile_xform.set_origin(tile_set->map_to_local(Vector2(x, y)));
							tile_xform.set_scale(tile_shape_size);
							Color color = grid_color;
							color.a = color.a * opacity;
							tile_set->draw_tile_shape(in_overlay, xform * tile_xform, color, false);
						}
					}
				}
			}

			// Draw the preview.
			for (const Vector2i &E : preview) {
				Transform2D tile_xform;
				tile_xform.set_origin(tile_set->map_to_local(E));
				tile_xform.set_scale(tile_set->get_tile_size());
				if (drag_erasing || erase_button->is_pressed()) {
					tile_set->draw_tile_shape(in_overlay, xform * tile_xform, Color(0.0, 0.0, 0.0, 0.5), true);
				} else {
					tile_set->draw_tile_shape(in_overlay, xform * tile_xform, Color(1.0, 1.0, 1.0, 0.5), true);
				}
			}
		}

		draw_tile_coords_over_viewport(in_overlay, edited_layer, tile_set, drawing_rect, drag_start_mouse_pos);
	}
}

void TileMapLayerEditorTerrainsPlugin::_update_terrains_cache() {
	const TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	// Organizes tiles into structures.
	per_terrain_terrains_patterns.resize(tile_set->get_terrain_sets_count());
	for (int i = 0; i < tile_set->get_terrain_sets_count(); i++) {
		per_terrain_terrains_patterns[i].resize(tile_set->get_terrains_count(i));
		for (RBSet<TileSet::TerrainsPattern> &pattern : per_terrain_terrains_patterns[i]) {
			pattern.clear();
		}
	}

	for (int source_index = 0; source_index < tile_set->get_source_count(); source_index++) {
		int source_id = tile_set->get_source_id(source_index);
		Ref<TileSetSource> source = tile_set->get_source(source_id);

		Ref<TileSetAtlasSource> atlas_source = source;
		if (atlas_source.is_valid()) {
			for (int tile_index = 0; tile_index < source->get_tiles_count(); tile_index++) {
				Vector2i tile_id = source->get_tile_id(tile_index);
				for (int alternative_index = 0; alternative_index < source->get_alternative_tiles_count(tile_id); alternative_index++) {
					int alternative_id = source->get_alternative_tile_id(tile_id, alternative_index);

					TileData *tile_data = atlas_source->get_tile_data(tile_id, alternative_id);
					int terrain_set = tile_data->get_terrain_set();
					if (terrain_set >= 0) {
						RETURN_IF_BAD_INDEX(terrain_set, (int)per_terrain_terrains_patterns.size());

						TileMapCell cell;
						cell.source_id = source_id;
						cell.set_atlas_coords(tile_id);
						cell.alternative_tile = alternative_id;

						TileSet::TerrainsPattern terrains_pattern = tile_data->get_terrains_pattern();

						// Terrain center bit
						int terrain = terrains_pattern.get_terrain();
						if (terrain >= 0 && terrain < (int)per_terrain_terrains_patterns[terrain_set].size()) {
							per_terrain_terrains_patterns[terrain_set][terrain].insert(terrains_pattern);
						}

						// Terrain bits.
						for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
							TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
							if (tile_set->is_valid_terrain_peering_bit(terrain_set, bit)) {
								terrain = terrains_pattern.get_terrain_peering_bit(bit);
								if (terrain >= 0 && terrain < (int)per_terrain_terrains_patterns[terrain_set].size()) {
									per_terrain_terrains_patterns[terrain_set][terrain].insert(terrains_pattern);
								}
							}
						}
					}
				}
			}
		}
	}
}

void TileMapLayerEditorTerrainsPlugin::_update_terrains_tree() {
	terrains_tree->clear();
	terrains_tree->create_item();

	const TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	// Fill in the terrain list.
	Vector<Vector<Ref<Texture2D>>> icons = tile_set->generate_terrains_icons(Size2(16, 16) * EDSCALE);
	for (int terrain_set_index = 0; terrain_set_index < tile_set->get_terrain_sets_count(); terrain_set_index++) {
		// Add an item for the terrain set.
		TreeItem *terrain_set_tree_item = terrains_tree->create_item();
		String matches;
		if (tile_set->get_terrain_set_mode(terrain_set_index) == TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES) {
			terrain_set_tree_item->set_icon(0, main_box_container->get_editor_theme_icon(CACHED_NAME("TerrainMatchCornersAndSides")));
			matches = String(TTR("Matches Corners and Sides"));
		} else if (tile_set->get_terrain_set_mode(terrain_set_index) == TileSet::TERRAIN_MODE_MATCH_CORNERS) {
			terrain_set_tree_item->set_icon(0, main_box_container->get_editor_theme_icon(CACHED_NAME("TerrainMatchCorners")));
			matches = String(TTR("Matches Corners Only"));
		} else {
			terrain_set_tree_item->set_icon(0, main_box_container->get_editor_theme_icon(CACHED_NAME("TerrainMatchSides")));
			matches = String(TTR("Matches Sides Only"));
		}
		terrain_set_tree_item->set_text(0, vformat(TTR("Terrain Set %d (%s)"), terrain_set_index, matches));
		terrain_set_tree_item->set_selectable(0, false);

		for (int terrain_index = 0; terrain_index < tile_set->get_terrains_count(terrain_set_index); terrain_index++) {
			// Add the item to the terrain list.
			TreeItem *terrain_tree_item = terrains_tree->create_item(terrain_set_tree_item);
			terrain_tree_item->set_text(0, tile_set->get_terrain_name(terrain_set_index, terrain_index));
			terrain_tree_item->set_icon_max_width(0, 32 * EDSCALE);
			terrain_tree_item->set_icon(0, icons[terrain_set_index][terrain_index]);

			Dictionary metadata_dict;
			metadata_dict["terrain_set"] = terrain_set_index;
			metadata_dict["terrain_id"] = terrain_index;
			terrain_tree_item->set_metadata(0, metadata_dict);
		}
	}
}

void TileMapLayerEditorTerrainsPlugin::_update_tiles_list() {
	terrains_tile_list->clear();

	const TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	TreeItem *selected_tree_item = terrains_tree->get_selected();
	if (selected_tree_item && selected_tree_item->get_metadata(0)) {
		Dictionary metadata_dict = selected_tree_item->get_metadata(0);
		int sel_terrain_set = metadata_dict["terrain_set"];
		int sel_terrain_id = metadata_dict["terrain_id"];
		last_selected_terrain_by_layer[edited_tile_map_layer_id] = Vector2i(sel_terrain_set, sel_terrain_id);
		RETURN_IF_BAD_INDEX(sel_terrain_set, tile_set->get_terrain_sets_count());
		RETURN_IF_BAD_INDEX(sel_terrain_id, tile_set->get_terrains_count(sel_terrain_set));

		// Add the two first generic modes
		int item_index = terrains_tile_list->add_icon_item(main_box_container->get_editor_theme_icon(CACHED_NAME("TerrainConnect")));
		terrains_tile_list->set_item_tooltip(item_index, TTRC("Connect mode: paints a terrain, then connects it with the surrounding tiles with the same terrain."));
		Dictionary list_metadata_dict;
		list_metadata_dict["type"] = SELECTED_TYPE_CONNECT;
		terrains_tile_list->set_item_metadata(item_index, list_metadata_dict);

		item_index = terrains_tile_list->add_icon_item(main_box_container->get_editor_theme_icon(CACHED_NAME("TerrainPath")));
		terrains_tile_list->set_item_tooltip(item_index, TTRC("Path mode: paints a terrain, then connects it to the previous tile painted within the same stroke."));
		list_metadata_dict = Dictionary();
		list_metadata_dict["type"] = SELECTED_TYPE_PATH;
		terrains_tile_list->set_item_metadata(item_index, list_metadata_dict);

		// Sort the items in a map by the number of corresponding terrains.
		RBMap<int, RBSet<TileSet::TerrainsPattern>> sorted;

		for (const TileSet::TerrainsPattern &E : per_terrain_terrains_patterns[sel_terrain_set][sel_terrain_id]) {
			// Count the number of matching sides/terrains.
			int count = 0;

			for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
				TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
				if (tile_set->is_valid_terrain_peering_bit(sel_terrain_set, bit) && E.get_terrain_peering_bit(bit) == sel_terrain_id) {
					count++;
				}
			}
			sorted[count].insert(E);
		}

		for (RBMap<int, RBSet<TileSet::TerrainsPattern>>::Element *E_set = sorted.back(); E_set; E_set = E_set->prev()) {
			for (const TileSet::TerrainsPattern &E : E_set->get()) {
				TileSet::TerrainsPattern terrains_pattern = E;

				// Get the icon.
				Ref<Texture2D> icon;
				Rect2 region;
				bool transpose = false;

				double max_probability = -1.0;
				for (const TileMapCell &cell : tile_set->get_tiles_for_terrains_pattern(sel_terrain_set, terrains_pattern)) {
					Ref<TileSetSource> source = tile_set->get_source(cell.source_id);

					Ref<TileSetAtlasSource> atlas_source = source;
					if (atlas_source.is_valid()) {
						TileData *tile_data = atlas_source->get_tile_data(cell.get_atlas_coords(), cell.alternative_tile);
						if (tile_data->get_probability() > max_probability) {
							icon = atlas_source->get_texture();
							region = atlas_source->get_tile_texture_region(cell.get_atlas_coords());
							if (tile_data->get_flip_h()) {
								region.size.x = -region.size.x;
							}
							if (tile_data->get_flip_v()) {
								region.size.y = -region.size.y;
							}
							transpose = tile_data->get_transpose();
							max_probability = tile_data->get_probability();
						}
					}
				}

				// Create the ItemList's item.
				item_index = terrains_tile_list->add_item("");
				terrains_tile_list->set_item_icon(item_index, icon);
				terrains_tile_list->set_item_icon_region(item_index, region);
				terrains_tile_list->set_item_icon_transposed(item_index, transpose);
				list_metadata_dict = Dictionary();
				list_metadata_dict["type"] = SELECTED_TYPE_PATTERN;
				list_metadata_dict["terrains_pattern"] = terrains_pattern.as_array();
				terrains_tile_list->set_item_metadata(item_index, list_metadata_dict);
			}
		}
		if (terrains_tile_list->get_item_count() > 0) {
			terrains_tile_list->select(0);
		}
	}
}

void TileMapLayerEditorTerrainsPlugin::_update_theme() {
	paint_tool_button->set_button_icon(main_box_container->get_editor_theme_icon(CACHED_NAME("Edit")));
	line_tool_button->set_button_icon(main_box_container->get_editor_theme_icon(CACHED_NAME("Line")));
	rect_tool_button->set_button_icon(main_box_container->get_editor_theme_icon(CACHED_NAME("Rectangle")));
	bucket_tool_button->set_button_icon(main_box_container->get_editor_theme_icon(CACHED_NAME("Bucket")));

	picker_button->set_button_icon(main_box_container->get_editor_theme_icon(CACHED_NAME("ColorPick")));
	erase_button->set_button_icon(main_box_container->get_editor_theme_icon(CACHED_NAME("Eraser")));

	_update_tiles_list();
}

void TileMapLayerEditorTerrainsPlugin::_update_translation() {
	_update_terrains_tree();
}

void TileMapLayerEditorTerrainsPlugin::edit(ObjectID in_edited_tile_map_layer_id) {
	_stop_dragging(); // Avoids staying in a wrong drag state.

	if (edited_tile_map_layer_id != in_edited_tile_map_layer_id) {
		edited_tile_map_layer_id = in_edited_tile_map_layer_id;

		// Clear the selection.
		_update_terrains_cache();
		_update_terrains_tree();
		_update_tiles_list();
	}
}

void TileMapLayerEditorTerrainsPlugin::update_layout(EditorDock::DockLayout in_layout, int in_slot) {
	bool is_vertical = (in_layout == EditorDock::DockLayout::DOCK_LAYOUT_VERTICAL);
	// Main Panel.
	main_box_container->set_vertical(is_vertical);
	tilemap_tab_terrains->move_child(terrains_tree, is_vertical ? 1 : 0);
	tilemap_tab_terrains->set_vertical(is_vertical);

	// Toolbar.
	tilemap_tiles_tools_buttons->set_vertical(is_vertical);
	tools_settings->set_vertical(is_vertical);
	tools_settings_vsep->set_vertical(is_vertical);

	wide_toolbar->set_visible(is_vertical);
	bucket_contiguous_checkbox->reparent(is_vertical ? wide_toolbar : tools_settings);
}

TileMapLayerEditorTerrainsPlugin::TileMapLayerEditorTerrainsPlugin() {
	wide_toolbar = heap_new(HBoxContainer);
	main_box_container = heap_new(BoxContainer);
	main_box_container->set_vertical(true);
	// FIXME: This can trigger theme updates when the nodes that we want to update are not yet available.
	// The toolbar should be extracted to a dedicated control and theme updates should be handled through
	// the notification.
	main_box_container->connect(SCENE_NAME(theme_changed), member_callable(this, &TileMapLayerEditorTerrainsPlugin::_update_theme));
	main_box_container->set_name(TTRC("Terrains"));

	tilemap_tab_terrains = heap_new(SplitContainer);
	tilemap_tab_terrains->set_vertical(false);
	tilemap_tab_terrains->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	tilemap_tab_terrains->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	main_box_container->add_child(tilemap_tab_terrains);

	terrains_tree = heap_new(Tree);
	terrains_tree->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	terrains_tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	terrains_tree->set_stretch_ratio(0.25);
	terrains_tree->set_custom_minimum_size(Size2(70, 0) * EDSCALE);
	terrains_tree->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
	terrains_tree->set_hide_root(true);
	terrains_tree->set_theme_type_variation("TreeSecondary");
	terrains_tree->connect(SCENE_NAME(item_selected), member_callable(this, &TileMapLayerEditorTerrainsPlugin::_update_tiles_list));
	tilemap_tab_terrains->add_child(terrains_tree);

	terrains_tile_list = heap_new(ItemList);
	terrains_tile_list->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	terrains_tile_list->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	terrains_tile_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	terrains_tile_list->set_max_columns(0);
	terrains_tile_list->set_same_column_width(true);
	terrains_tile_list->set_fixed_icon_size(Size2(32, 32) * EDSCALE);
	terrains_tile_list->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
	terrains_tile_list->set_theme_type_variation("ItemListSecondary");
	tilemap_tab_terrains->add_child(terrains_tile_list);

	// --- Toolbar ---
	tilemap_tiles_tools_buttons = heap_new(BoxContainer);
	tool_buttons_group.instantiate();

	paint_tool_button = heap_new(Button);
	paint_tool_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	paint_tool_button->set_toggle_mode(true);
	paint_tool_button->set_button_group(tool_buttons_group);
	paint_tool_button->set_pressed(true);
	paint_tool_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/paint_tool"));
	paint_tool_button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTerrainsPlugin::_update_toolbar));
	paint_tool_button->set_accessibility_name(TTRC("Paint Tool"));
	tilemap_tiles_tools_buttons->add_child(paint_tool_button);
	viewport_shortcut_buttons.push_back(paint_tool_button);

	line_tool_button = heap_new(Button);
	line_tool_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	line_tool_button->set_toggle_mode(true);
	line_tool_button->set_button_group(tool_buttons_group);
	line_tool_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/line_tool"));
	line_tool_button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTerrainsPlugin::_update_toolbar));
	line_tool_button->set_accessibility_name(TTRC("Line Tool"));
	tilemap_tiles_tools_buttons->add_child(line_tool_button);
	viewport_shortcut_buttons.push_back(line_tool_button);

	rect_tool_button = heap_new(Button);
	rect_tool_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	rect_tool_button->set_toggle_mode(true);
	rect_tool_button->set_button_group(tool_buttons_group);
	rect_tool_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/rect_tool"));
	rect_tool_button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTerrainsPlugin::_update_toolbar));
	rect_tool_button->set_accessibility_name(TTRC("Rect Tool"));
	tilemap_tiles_tools_buttons->add_child(rect_tool_button);
	viewport_shortcut_buttons.push_back(rect_tool_button);

	bucket_tool_button = heap_new(Button);
	bucket_tool_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	bucket_tool_button->set_toggle_mode(true);
	bucket_tool_button->set_button_group(tool_buttons_group);
	bucket_tool_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/bucket_tool"));
	bucket_tool_button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTerrainsPlugin::_update_toolbar));
	bucket_tool_button->set_accessibility_name(TTRC("Bucket Tool"));
	tilemap_tiles_tools_buttons->add_child(bucket_tool_button);
	viewport_shortcut_buttons.push_back(bucket_tool_button);

	// -- TileMap tool settings --
	tools_settings = heap_new(BoxContainer);

	tools_settings_vsep = heap_new(SwitchSeparator);
	tools_settings_vsep->set_vertical(false);
	tools_settings->add_child(tools_settings_vsep);

	// Picker
	picker_button = heap_new(Button);
	picker_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	picker_button->set_toggle_mode(true);
	picker_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/picker"));
	picker_button->connect(SCENE_NAME(pressed), member_callable(CanvasItemEditor::get_singleton(), &CanvasItemEditor::update_viewport));
	picker_button->set_accessibility_name(TTRC("Pick"));
	tools_settings->add_child(picker_button);
	viewport_shortcut_buttons.push_back(picker_button);

	// Erase button.
	erase_button = heap_new(Button);
	erase_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	erase_button->set_toggle_mode(true);
	erase_button->set_shortcut(ED_GET_SHORTCUT("tiles_editor/eraser"));
	erase_button->connect(SCENE_NAME(pressed), member_callable(CanvasItemEditor::get_singleton(), &CanvasItemEditor::update_viewport));
	erase_button->set_accessibility_name(TTRC("Erase"));
	tools_settings->add_child(erase_button);
	viewport_shortcut_buttons.push_back(erase_button);

	// Continuous checkbox.
	bucket_contiguous_checkbox = heap_new(CheckBox);
	bucket_contiguous_checkbox->set_flat(true);
	bucket_contiguous_checkbox->set_text(TTRC("Contiguous"));
	bucket_contiguous_checkbox->set_pressed(true);
	bucket_contiguous_checkbox->hide();
	tools_settings->add_child(bucket_contiguous_checkbox);

	_update_translation();
}

TileMapLayer *TileMapLayerEditor::_get_edited_layer() const {
	return ObjectRegistry::get_instance<TileMapLayer>(edited_tile_map_layer_id);
}

void TileMapLayerEditor::_find_tile_map_layers_in_scene(Entity *in_current, const Entity *in_owner, Vector<TileMapLayer *> &out_list) const {
	RETURN_IF(!in_current || !in_owner);

	if (in_current != in_owner) {
		if (!in_current->get_owner()) {
			return;
		}
		if (in_current->get_owner() != in_owner && !in_owner->is_editable_instance(in_current->get_owner())) {
			return;
		}
	}

	TileMapLayer *layer = Object::cast_to<TileMapLayer>(in_current);
	if (layer) {
		out_list.append(layer);
	}
	for (int i = 0; i < in_current->get_child_count(); i++) {
		Entity *child = in_current->get_child(i);
		_find_tile_map_layers_in_scene(child, in_owner, out_list);
	}
}

void TileMapLayerEditor::_update_tile_map_layers_in_scene_list_cache() {
	if (!layers_in_scene_list_cache_needs_update) {
		return;
	}
	EditorNode *en = EditorNode::get_singleton();
	Entity *edited_scene_root = en->get_edited_scene();
	if (!edited_scene_root) {
		return;
	}

	tile_map_layers_in_scene_cache.clear();
	_find_tile_map_layers_in_scene(edited_scene_root, edited_scene_root, tile_map_layers_in_scene_cache);
	layers_in_scene_list_cache_needs_update = false;
}

void TileMapLayerEditor::_node_change(Entity *in_node_arg) {
	if (!layers_in_scene_list_cache_needs_update && in_node_arg->is_part_of_edited_scene() && Object::cast_to<TileMapLayer>(in_node_arg)) {
		layers_in_scene_list_cache_needs_update = true;
	}
}

void TileMapLayerEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			toggle_grid_button->set_pressed_no_signal(GET_EDITOR_SETTING("editors/tiles_editor/display_grid"));
			toggle_highlight_selected_layer_button->set_pressed_no_signal(GET_EDITOR_SETTING("editors/tiles_editor/highlight_selected_layer"));
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			get_stage()->connect("entity_added", member_callable(this, &TileMapLayerEditor::_node_change));
			get_stage()->connect("entity_removed", member_callable(this, &TileMapLayerEditor::_node_change));
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			get_stage()->disconnect("entity_added", member_callable(this, &TileMapLayerEditor::_node_change));
			get_stage()->disconnect("entity_removed", member_callable(this, &TileMapLayerEditor::_node_change));
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (custom_overlay) {
				custom_overlay->set_visible(is_visible_in_stage());
			}
			if (is_visible()) {
				// Fix: Don't change the tool if we are in scene paint mode.
				if (CanvasItemEditor::get_singleton()->get_current_tool() != CanvasItemManipulator::TOOL_SCENE_PAINT) {
					CanvasItemEditor::get_singleton()->set_current_tool(CanvasItemManipulator::TOOL_SELECT);
				}
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			missing_tile_texture = get_editor_theme_icon(CACHED_NAME("StatusWarning"));
			warning_pattern_texture = get_editor_theme_icon(CACHED_NAME("WarningPattern"));
			advanced_menu_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Tools")));
			select_previous_layer->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveUp")));
			select_next_layer->set_button_icon(get_editor_theme_icon(CACHED_NAME("MoveDown")));
			select_all_layers->set_button_icon(get_editor_theme_icon(CACHED_NAME("FileList")));
			toggle_grid_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Grid")));
			toggle_highlight_selected_layer_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("TileMapHighlightSelected")));
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			if (is_visible_in_stage() && tile_map_layer_changed_needs_update) {
				_update_bottom_panel();
				_update_layers_selector();
				tabs_plugins[tabs_bar->get_current_tab()]->tile_set_changed();

				const TileMapLayer *edited_layer = _get_edited_layer();
				if (edited_layer && custom_overlay) {
					custom_overlay->set_texture_filter(edited_layer->get_texture_filter_in_tree());
				}

				CanvasItemEditor::get_singleton()->update_viewport();
				tile_map_layer_changed_needs_update = false;
			}
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/tiles_editor")) {
				toggle_grid_button->set_pressed_no_signal(GET_EDITOR_SETTING("editors/tiles_editor/display_grid"));
				toggle_highlight_selected_layer_button->set_pressed_no_signal(GET_EDITOR_SETTING("editors/tiles_editor/highlight_selected_layer"));
			}
		} break;

		case NOTIFICATION_APPLICATION_FOCUS_OUT: {
			// Simulate mouse released event to stop drawing when editor focus exits.
			Ref<InputEventMouseButton> release;
			release.instantiate();
			release->set_button_index(MouseButton::LEFT);
			forward_canvas_gui_input(release);
		} break;
	}
}

void TileMapLayerEditor::_on_grid_toggled(bool in_pressed) {
	EditorSettings::get_singleton()->set("editors/tiles_editor/display_grid", in_pressed);
	CanvasItemEditor::get_singleton()->update_viewport();
}

void TileMapLayerEditor::_select_previous_layer_pressed() {
	_layers_select_next_or_previous(false);
}

void TileMapLayerEditor::_select_next_layer_pressed() {
	_layers_select_next_or_previous(true);
}

void TileMapLayerEditor::_select_all_layers_pressed() {
	EditorNode *en = EditorNode::get_singleton();
	Entity *edited_scene_root = en->get_edited_scene();
	RETURN_IF_NULL(edited_scene_root);

	en->get_editor_selection()->clear();
	if (tile_map_layers_in_scene_cache.size() == 1) {
		en->edit_entity(tile_map_layers_in_scene_cache[0]);
		en->get_editor_selection()->add_entity(tile_map_layers_in_scene_cache[0]);
	} else {
		_update_tile_map_layers_in_scene_list_cache();
		Ref<MultiEntityEdit> multi_node_edit = heap_new(MultiEntityEdit);
		for (TileMapLayer *layer : tile_map_layers_in_scene_cache) {
			multi_node_edit->add_node(edited_scene_root->get_path_to(layer));
			en->get_editor_selection()->add_entity(layer);
		}
		en->push_item(multi_node_edit.ptr());
	}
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
	EditorNode *en = EditorNode::get_singleton();
	Entity *edited_scene_root = en->get_edited_scene();
	if (!edited_scene_root) {
		return;
	}

	// Get selected layer.
	TileMapLayer *edited_layer = _get_edited_layer();

	bool highlight_selected_layer = GET_EDITOR_SETTING("editors/tiles_editor/highlight_selected_layer");
	if (edited_layer && highlight_selected_layer) {
		int edited_z_index = edited_layer->get_z_index();

		_update_tile_map_layers_in_scene_list_cache();
		bool passed = false;
		for (TileMapLayer *layer : tile_map_layers_in_scene_cache) {
			if (layer == edited_layer) {
				passed = true;
				layer->set_highlight_mode(TileMapLayer::HIGHLIGHT_MODE_DEFAULT);
			} else {
				if (passed || layer->get_z_index() > edited_z_index) {
					layer->set_highlight_mode(TileMapLayer::HIGHLIGHT_MODE_ABOVE);
				} else {
					layer->set_highlight_mode(TileMapLayer::HIGHLIGHT_MODE_BELOW);
				}
			}
		}
	}
}

void TileMapLayerEditor::_highlight_selected_layer_button_toggled(bool in_pressed) {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	EditorSettings::get_singleton()->set("editors/tiles_editor/highlight_selected_layer", in_pressed);
	if (in_pressed) {
		_update_all_layers_highlighting();
	} else {
		_clear_all_layers_highlighting();
	}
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

	if (in_id_arg == ADVANCED_MENU_REPLACE_WITH_PROXIES) { // Replace Tile Proxies
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(TTRC("Replace Tiles with Proxies"));
		TypedArray<Vector2i> used_cells = edited_layer->get_used_cells();
		for (int i = 0; i < used_cells.size(); i++) {
			Vector2i cell_coords = used_cells[i];
			TileMapCell from = edited_layer->get_cell(cell_coords);
			Array to_array = tile_set->map_tile_proxy(from.source_id, from.get_atlas_coords(), from.alternative_tile);
			TileMapCell to;
			to.source_id = to_array[0];
			to.set_atlas_coords(to_array[1]);
			to.alternative_tile = to_array[2];
			if (from != to) {
				undo_redo->add_do_method(edited_layer, "set_cell", cell_coords, to.source_id, to.get_atlas_coords(), to.alternative_tile);
				undo_redo->add_undo_method(edited_layer, "set_cell", cell_coords, from.source_id, from.get_atlas_coords(), from.alternative_tile);
			}
		}

		undo_redo->commit_action();
	}
}

void TileMapLayerEditor::_update_bottom_panel() {
	const TileMapLayer *edited_layer = _get_edited_layer();
	Ref<TileSet> tile_set;
	if (edited_layer) {
		tile_set = edited_layer->get_tile_set();
	}

	// Update state labels.
	if (is_multi_node_edit) {
		cant_edit_label->set_text(TTRC("Can't edit multiple layers at once."));
		cant_edit_label->show();
	} else if (!edited_layer) {
		cant_edit_label->set_text(TTRC("The selected TileMap has no layer to edit."));
		cant_edit_label->show();
	} else if (!edited_layer->is_enabled() || !edited_layer->is_visible_in_stage()) {
		cant_edit_label->set_text(TTRC("The edited layer is disabled or invisible"));
		cant_edit_label->show();
	} else if (tile_set.is_null()) {
		cant_edit_label->set_text(TTRC("The edited TileMap or TileMapLayer node has no TileSet resource.\nCreate or load a TileSet resource in the Tile Set property in the inspector."));
		cant_edit_label->show();
	} else {
		cant_edit_label->hide();
	}

	// Update tabs visibility.
	for (int i = 0; i < int(tabs_data.size()); i++) {
		TileMapLayerSubEditorPlugin::TabData &tab_data = tabs_data[i];
		if (i == tabs_bar->get_current_tab()) {
			tab_data.panel->set_visible(!cant_edit_label->is_visible());
		} else {
			tab_data.panel->hide();
		}
	}
}

Vector<Vector2i> TileMapLayerEditor::get_line(const TileMapLayer *in_tile_map_layer, Vector2i in_from_cell, Vector2i in_to_cell) {
	RETURN_VALUE_IF_NULL(in_tile_map_layer, Vector<Vector2i>());

	Ref<TileSet> tile_set = in_tile_map_layer->get_tile_set();
	RETURN_VALUE_IF(tile_set.is_null(), Vector<Vector2i>());

	if (tile_set->get_tile_shape() == TileSet::TILE_SHAPE_SQUARE) {
		return Geometry2D::bresenham_line(in_from_cell, in_to_cell);
	} else {
		// Adapt the bresenham line algorithm to half-offset shapes.
		// See this blog post: http://zvold.blogspot.com/2010/01/bresenhams-line-drawing-algorithm-on_26.html
		Vector<Point2i> points;

		bool transposed = tile_set->get_tile_offset_axis() == TileSet::TILE_OFFSET_AXIS_VERTICAL;
		in_from_cell = TileSet::transform_coords_layout(in_from_cell, tile_set->get_tile_offset_axis(), tile_set->get_tile_layout(), TileSet::TILE_LAYOUT_STACKED);
		in_to_cell = TileSet::transform_coords_layout(in_to_cell, tile_set->get_tile_offset_axis(), tile_set->get_tile_layout(), TileSet::TILE_LAYOUT_STACKED);
		if (transposed) {
			SWAP(in_from_cell.x, in_from_cell.y);
			SWAP(in_to_cell.x, in_to_cell.y);
		}

		Vector2i delta = in_to_cell - in_from_cell;
		delta = Vector2i(2 * delta.x + Math::abs(in_to_cell.y % 2) - Math::abs(in_from_cell.y % 2), delta.y);
		Vector2i sign = delta.sign();

		Vector2i current = in_from_cell;
		points.push_back(TileSet::transform_coords_layout(transposed ? Vector2i(current.y, current.x) : current, tile_set->get_tile_offset_axis(), TileSet::TILE_LAYOUT_STACKED, tile_set->get_tile_layout()));

		int err = 0;
		if (Math::abs(delta.y) < Math::abs(delta.x)) {
			Vector2i err_step = 3 * delta.abs();
			while (current != in_to_cell) {
				err += err_step.y;
				if (err > Math::abs(delta.x)) {
					if (sign.x == 0) {
						current += Vector2(sign.y, 0);
					} else {
						current += Vector2(bool(current.y % 2) != (sign.x < 0) ? sign.x : 0, sign.y);
					}
					err -= err_step.x;
				} else {
					current += Vector2i(sign.x, 0);
					err += err_step.y;
				}
				points.push_back(TileSet::transform_coords_layout(transposed ? Vector2i(current.y, current.x) : current, tile_set->get_tile_offset_axis(), TileSet::TILE_LAYOUT_STACKED, tile_set->get_tile_layout()));
			}
		} else {
			Vector2i err_step = delta.abs();
			while (current != in_to_cell) {
				err += err_step.x;
				if (err > 0) {
					if (sign.x == 0) {
						current += Vector2(0, sign.y);
					} else {
						current += Vector2(bool(current.y % 2) != (sign.x < 0) ? sign.x : 0, sign.y);
					}
					err -= err_step.y;
				} else {
					if (sign.x == 0) {
						current += Vector2(0, sign.y);
					} else {
						current += Vector2(bool(current.y % 2) ^ (sign.x > 0) ? -sign.x : 0, sign.y);
					}
					err += err_step.y;
				}
				points.push_back(TileSet::transform_coords_layout(transposed ? Vector2i(current.y, current.x) : current, tile_set->get_tile_offset_axis(), TileSet::TILE_LAYOUT_STACKED, tile_set->get_tile_layout()));
			}
		}

		return points;
	}
}

void TileMapLayerEditor::_tile_map_layer_changed() {
	tile_map_layer_changed_needs_update = true;
}

void TileMapLayerEditor::_tab_changed(int in_tab_id) {
	// Make the plugin edit the correct tilemap.
	tabs_plugins[tabs_bar->get_current_tab()]->edit(edited_tile_map_layer_id);

	// Update toolbar.
	for (TileMapLayerSubEditorPlugin::TabData &tab_data : tabs_data) {
		for (Control *toolbar_control : tab_data.toolbar) {
			toolbar_control->hide();
		}
		tab_data.wide_toolbar->hide();
	}

	for (Control *toolbar_control : tabs_data[in_tab_id].toolbar) {
		toolbar_control->show();
	}
	tabs_data[in_tab_id].wide_toolbar->show();

	// Update visible panel.
	for (TileMapLayerSubEditorPlugin::TabData &tab_data : tabs_data) {
		tab_data.panel->hide();
	}

	TileMapLayer *tile_map_layer = _get_edited_layer();
	if (tile_map_layer) {
		if (tile_map_layer->get_tile_set().is_valid()) {
			tabs_data[tabs_bar->get_current_tab()].panel->show();
		}
	}

	// Graphical update.
	tabs_data[tabs_bar->get_current_tab()].panel->queue_redraw();
	CanvasItemEditor::get_singleton()->update_viewport();
	_update_bottom_panel();
}

void TileMapLayerEditor::_layers_select_next_or_previous(bool in_next) {
	const TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	EditorNode *en = EditorNode::get_singleton();
	Entity *edited_scene_root = en->get_edited_scene();
	RETURN_IF_NULL(edited_scene_root);

	int inc = in_next ? 1 : -1;
	_update_tile_map_layers_in_scene_list_cache();
	int edited_index = -1;
	for (int i = 0; i < tile_map_layers_in_scene_cache.size(); i++) {
		if (tile_map_layers_in_scene_cache[i] == edited_layer) {
			edited_index = i;
			break;
		}
	}
	TileMapLayer *new_selected_layer = tile_map_layers_in_scene_cache[Math::posmod(edited_index + inc, tile_map_layers_in_scene_cache.size())];
	RETURN_IF_NULL(new_selected_layer);

	en->edit_entity(new_selected_layer);
	en->get_editor_selection()->clear();
	en->get_editor_selection()->add_entity(new_selected_layer);
}

bool TileMapLayerEditor::forward_canvas_gui_input(const Ref<InputEvent> &in_event) {
	if (ED_IS_SHORTCUT("tiles_editor/select_next_layer", in_event) && in_event->is_pressed()) {
		_layers_select_next_or_previous(true);
		return true;
	}

	if (ED_IS_SHORTCUT("tiles_editor/select_previous_layer", in_event) && in_event->is_pressed()) {
		_layers_select_next_or_previous(false);
		return true;
	}

	return tabs_plugins[tabs_bar->get_current_tab()]->forward_canvas_gui_input(in_event);
}

void TileMapLayerEditor::forward_canvas_draw_over_viewport(Control *in_overlay) {
	if (!custom_overlay) {
		custom_overlay = heap_new(Control);
		custom_overlay->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
		custom_overlay->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
		custom_overlay->set_clip_contents(true);
		custom_overlay->set_draw_behind_parent(true);
		in_overlay->add_child(custom_overlay);
		custom_overlay->connect(SCENE_NAME(draw), member_callable(this, &TileMapLayerEditor::_draw_overlay));
	}
	custom_overlay->queue_redraw();
}

void TileMapLayerEditor::_draw_overlay() {
	const TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer || !edited_layer->is_visible_in_stage()) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited_layer->get_global_transform_with_canvas();
	Transform2D xform_inv = xform.affine_inverse();
	Vector2i tile_shape_size = tile_set->get_tile_size();

	// Fade the overlay out when size too small.
	Vector2 hint_distance = xform.get_scale() * tile_shape_size;
	float scale_fading = MIN(1, (MIN(hint_distance.x, hint_distance.y) - 5) / 5);
	if (scale_fading > 0) {
		// Draw tiles with invalid IDs in the grid.
		TypedArray<Vector2i> used_cells = edited_layer->get_used_cells();
		for (int i = 0; i < used_cells.size(); i++) {
			Vector2i coords = used_cells[i];
			int tile_source_id = edited_layer->get_cell_source_id(coords);
			if (tile_source_id >= 0) {
				Vector2i tile_atlas_coords = edited_layer->get_cell_atlas_coords(coords);
				int tile_alternative_tile = edited_layer->get_cell_alternative_tile(coords);

				TileSetSource *source = nullptr;
				if (tile_set->has_source(tile_source_id)) {
					source = *tile_set->get_source(tile_source_id);
				}

				if (!source || !source->has_tile(tile_atlas_coords) || !source->has_alternative_tile(tile_atlas_coords, tile_alternative_tile)) {
					// Generate a random color from the hashed identifier of the tiles.
					Array to_hash = { tile_source_id, tile_atlas_coords, tile_alternative_tile };
					uint32_t hash = RandomPCG(to_hash.hash()).rand();

					Color color;
					color = color.from_hsv(
							(float)((hash >> 24) & 0xFF) / 256.0,
							Math::lerp(0.5, 1.0, (float)((hash >> 16) & 0xFF) / 256.0),
							Math::lerp(0.5, 1.0, (float)((hash >> 8) & 0xFF) / 256.0),
							0.8 * scale_fading);

					// Display the warning pattern.
					Transform2D tile_xform;
					tile_xform.set_origin(tile_set->map_to_local(coords));
					tile_xform.set_scale(tile_shape_size);
					tile_set->draw_tile_shape(custom_overlay, xform * tile_xform, color, true, warning_pattern_texture);

					// Draw the warning icon.
					Vector2::Axis min_axis = missing_tile_texture->get_size().min_axis_index();
					Vector2 icon_size;
					icon_size[min_axis] = tile_set->get_tile_size()[min_axis] / 3;
					icon_size[(min_axis + 1) % 2] = (icon_size[min_axis] * missing_tile_texture->get_size()[(min_axis + 1) % 2] / missing_tile_texture->get_size()[min_axis]);
					Rect2 rect = Rect2(xform.xform(tile_set->map_to_local(coords)) - (icon_size * xform.get_scale() / 2), icon_size * xform.get_scale());
					custom_overlay->draw_texture_rect(missing_tile_texture, rect, false, Color(1, 1, 1, scale_fading));
				}
			}
		}

		// Fading on the border.
		const int fading = 5;

		// Determine the drawn area.
		Size2 screen_size = custom_overlay->get_size();
		Rect2i screen_rect;
		screen_rect.position = tile_set->local_to_map(xform_inv.xform(Vector2()));
		screen_rect.expand_to(tile_set->local_to_map(xform_inv.xform(Vector2(0, screen_size.height))));
		screen_rect.expand_to(tile_set->local_to_map(xform_inv.xform(Vector2(screen_size.width, 0))));
		screen_rect.expand_to(tile_set->local_to_map(xform_inv.xform(screen_size)));
		screen_rect = screen_rect.grow(1);

		Rect2i tilemap_used_rect = edited_layer->get_used_rect();

		Rect2i displayed_rect = tilemap_used_rect.intersection(screen_rect);
		displayed_rect = displayed_rect.grow(fading);

		// Reduce the drawn area to avoid crashes if needed.
		int max_size = 100;
		if (displayed_rect.size.x > max_size) {
			displayed_rect = displayed_rect.grow_individual(-(displayed_rect.size.x - max_size) / 2, 0, -(displayed_rect.size.x - max_size) / 2, 0);
		}
		if (displayed_rect.size.y > max_size) {
			displayed_rect = displayed_rect.grow_individual(0, -(displayed_rect.size.y - max_size) / 2, 0, -(displayed_rect.size.y - max_size) / 2);
		}

		// Draw the grid.
		bool display_grid = GET_EDITOR_SETTING("editors/tiles_editor/display_grid");
		if (display_grid) {
			Color grid_color = GET_EDITOR_SETTING("editors/tiles_editor/grid_color");
			for (int x = displayed_rect.position.x; x < (displayed_rect.position.x + displayed_rect.size.x); x++) {
				for (int y = displayed_rect.position.y; y < (displayed_rect.position.y + displayed_rect.size.y); y++) {
					Vector2i pos_in_rect = Vector2i(x, y) - displayed_rect.position;

					// Fade out the border of the grid.
					float left_opacity = CLAMP(Math::inverse_lerp(0.0f, (float)fading, (float)pos_in_rect.x), 0.0f, 1.0f);
					float right_opacity = CLAMP(Math::inverse_lerp((float)displayed_rect.size.x, (float)(displayed_rect.size.x - fading), (float)(pos_in_rect.x + 1)), 0.0f, 1.0f);
					float top_opacity = CLAMP(Math::inverse_lerp(0.0f, (float)fading, (float)pos_in_rect.y), 0.0f, 1.0f);
					float bottom_opacity = CLAMP(Math::inverse_lerp((float)displayed_rect.size.y, (float)(displayed_rect.size.y - fading), (float)(pos_in_rect.y + 1)), 0.0f, 1.0f);
					float opacity = CLAMP(MIN(left_opacity, MIN(right_opacity, MIN(top_opacity, bottom_opacity))) + 0.1, 0.0f, 1.0f);

					Transform2D tile_xform;
					tile_xform.set_origin(tile_set->map_to_local(Vector2(x, y)));
					tile_xform.set_scale(tile_shape_size);
					Color color = grid_color;
					color.a = color.a * opacity * scale_fading;
					tile_set->draw_tile_shape(custom_overlay, xform * tile_xform, color, false);
				}
			}
		}

		// Draw the IDs for debug.
		/*Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
		for (int x = displayed_rect.position.x; x < (displayed_rect.position.x + displayed_rect.size.x); x++) {
			for (int y = displayed_rect.position.y; y < (displayed_rect.position.y + displayed_rect.size.y); y++) {
				custom_overlay->draw_string(font, xform.xform(tile_set->map_to_local(Vector2(x, y))) + Vector2i(-tile_shape_size.x / 2, 0), vformat("%s", Vector2(x, y)));
			}
		}*/
	}

	// Draw the plugins.
	tabs_plugins[tabs_bar->get_current_tab()]->forward_canvas_draw_over_viewport(custom_overlay);
}

void TileMapLayerEditor::edit(Object *in_edited) {
	if (in_edited && in_edited->get_instance_id() == edited_tile_map_layer_id) {
		return;
	}

	_clear_all_layers_highlighting();

	// Disconnect to changes.
	TileMapLayer *tile_map_layer = _get_edited_layer();
	if (tile_map_layer) {
		tile_map_layer->disconnect(CoreStringName(changed), member_callable(this, &TileMapLayerEditor::_tile_map_layer_changed));
		tile_map_layer->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &TileMapLayerEditor::_tile_map_layer_changed));
	}

	// Update the edited layer.
	TileMapLayer *new_layer = Object::cast_to<TileMapLayer>(in_edited);
	if (new_layer) {
		// Change the edited object.
		edited_tile_map_layer_id = new_layer->get_instance_id();

		tile_map_layer = _get_edited_layer();
		// Connect to changes.
		if (!tile_map_layer->is_connected(CoreStringName(changed), member_callable(this, &TileMapLayerEditor::_tile_map_layer_changed))) {
			tile_map_layer->connect(CoreStringName(changed), member_callable(this, &TileMapLayerEditor::_tile_map_layer_changed));
			tile_map_layer->connect(SCENE_NAME(visibility_changed), member_callable(this, &TileMapLayerEditor::_tile_map_layer_changed));
		}
	} else {
		edited_tile_map_layer_id = ObjectID();
	}

	// Check if we are trying to use a MultiEntityEdit.
	is_multi_node_edit = Object::cast_to<MultiEntityEdit>(in_edited);

	// Call the plugins and update everything.
	tabs_plugins[tabs_bar->get_current_tab()]->edit(edited_tile_map_layer_id);
	_update_layers_selector();
	_update_all_layers_highlighting();

	_tile_map_layer_changed();
}

void TileMapLayerEditor::_update_layer_selector_layout(bool in_is_vertical) {
	layer_selection_hbox->reparent(tile_map_toolbar);
	tile_map_toolbar->move_child(layer_selection_hbox, -5);
	layer_selection_hbox->set_vertical(in_is_vertical);
}

void TileMapLayerEditor::update_layout(DockLayout in_layout, int in_slot) {
	bool is_vertical = (in_layout == EditorDock::DockLayout::DOCK_LAYOUT_VERTICAL);
	tile_map_toolbar->set_vertical(is_vertical);
	layer_selector_separator->set_vertical(is_vertical);
	tile_map_toolbar->set_h_size_flags(is_vertical ? SIZE_SHRINK_BEGIN : SIZE_EXPAND_FILL);
	tile_map_toolbar->set_v_size_flags(is_vertical ? SIZE_EXPAND_FILL : SIZE_SHRINK_BEGIN);

	main_box_container->move_child(padding_control, is_vertical ? 0 : 2);
	if (is_vertical) {
		main_box_container->remove_theme_constant_override(CACHED_NAME("h_separation"));
	} else {
		main_box_container->add_theme_constant_override(CACHED_NAME("h_separation"), 0);
	}

	if (is_vertical) {
		tabs_panel->reparent(tile_map_wide_toolbar);
		tile_map_wide_toolbar->move_child(tabs_panel, 0);
	} else {
		tabs_panel->reparent(tile_map_toolbar);
		tile_map_toolbar->move_child(tabs_panel, 0);
	}

	_update_layer_selector_layout(is_vertical);

	// Propagate layout change to sub plugins
	for (TileMapLayerSubEditorPlugin *tab_plugin : tabs_plugins) {
		tab_plugin->update_layout(in_layout, in_slot);
	}
}

TileMapLayerEditor::TileMapLayerEditor() {
	set_internal_frame_enabled(true);
	set_name(TTRC("TileMap"));
	set_icon_name("TileMapDock");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_tile_map_bottom_panel", TTRC("Open TileMap Dock")));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_ALL);
	set_global(false);
	set_transient(true);

	main_box_container = heap_new(GridContainer);
	main_box_container->set_columns(2);
	add_child(main_box_container);

	// Shortcuts.
	ED_SHORTCUT("tiles_editor/select_next_layer", TTRC("Select Next Tile Map Layer"), Key::PAGEDOWN);
	ED_SHORTCUT("tiles_editor/select_previous_layer", TTRC("Select Previous Tile Map Layer"), Key::PAGEUP);

	// TileMap editor plugins
	tile_map_editor_plugins.push_back(heap_new(TileMapLayerEditorTilesPlugin));
	tile_map_editor_plugins.push_back(heap_new(TileMapLayerEditorTerrainsPlugin));

	// TabBar.
	tabs_bar = heap_new(TabBar);
	tabs_bar->set_theme_type_variation("TabBarInner");
	tabs_bar->set_clip_tabs(false);
	for (int plugin_index = 0; plugin_index < tile_map_editor_plugins.size(); plugin_index++) {
		Vector<TileMapLayerSubEditorPlugin::TabData> tabs_vector = tile_map_editor_plugins[plugin_index]->get_tabs();
		for (int tab_index = 0; tab_index < tabs_vector.size(); tab_index++) {
			tabs_bar->add_tab(tabs_vector[tab_index].panel->get_name());
			tabs_data.push_back(tabs_vector[tab_index]);
			tabs_plugins.push_back(tile_map_editor_plugins[plugin_index]);
		}
	}
	tabs_bar->connect("tab_changed", member_callable(this, &TileMapLayerEditor::_tab_changed));

	// --- TileMap toolbar ---
	tile_map_wide_toolbar = heap_new(VBoxContainer);
	main_box_container->add_child(tile_map_wide_toolbar);

	tile_map_toolbar = heap_new(FlowContainer);
	tile_map_toolbar->set_h_size_flags(SIZE_EXPAND_FILL);
	main_box_container->add_child(tile_map_toolbar);

	padding_control = heap_new(Control);
	main_box_container->add_child(padding_control);

	// Tabs.
	tabs_panel = heap_new(PanelContainer);
	tabs_panel->set_theme_type_variation("PanelContainerTabbarInner");
	tabs_panel->add_child(tabs_bar);
	tile_map_toolbar->add_child(tabs_panel);

	// Tabs toolbars.
	for (TileMapLayerSubEditorPlugin::TabData &tab_data : tabs_data) {
		for (Control *toolbar_control : tab_data.toolbar) {
			toolbar_control->hide();
			if (!toolbar_control->get_parent()) {
				tile_map_toolbar->add_child(toolbar_control);
			}
		}

		tab_data.wide_toolbar->hide();
		if (!tab_data.wide_toolbar->get_parent()) {
			tile_map_wide_toolbar->add_child(tab_data.wide_toolbar);
		}
	}

	// Wide empty separation control. (like BoxContainer::add_spacer())
	Control *c = heap_new(Control);
	c->set_mouse_filter(MOUSE_FILTER_PASS);
	c->set_h_size_flags(SIZE_EXPAND_FILL);
	tile_map_toolbar->add_child(c);

	// Layer selector.
	layer_selection_hbox = heap_new(BoxContainer);
	tile_map_toolbar->add_child(layer_selection_hbox);

	select_previous_layer = heap_new(Button);
	select_previous_layer->set_theme_type_variation(SCENE_NAME(FlatButton));
	select_previous_layer->set_tooltip_text(TTRC("Select previous layer"));
	select_previous_layer->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditor::_select_previous_layer_pressed));
	layer_selection_hbox->add_child(select_previous_layer);

	select_next_layer = heap_new(Button);
	select_next_layer->set_theme_type_variation(SCENE_NAME(FlatButton));
	select_next_layer->set_tooltip_text(TTRC("Select next layer"));
	select_next_layer->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditor::_select_next_layer_pressed));
	layer_selection_hbox->add_child(select_next_layer);

	select_all_layers = heap_new(Button);
	select_all_layers->set_theme_type_variation(SCENE_NAME(FlatButton));
	select_all_layers->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditor::_select_all_layers_pressed));
	select_all_layers->set_tooltip_text(TTRC("Select all TileMapLayers in scene"));
	layer_selection_hbox->add_child(select_all_layers);

	// Highlighting selected layer.
	toggle_highlight_selected_layer_button = heap_new(Button);
	toggle_highlight_selected_layer_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	toggle_highlight_selected_layer_button->set_toggle_mode(true);
	toggle_highlight_selected_layer_button->connect(SCENE_NAME(toggled), member_callable(this, &TileMapLayerEditor::_highlight_selected_layer_button_toggled));
	toggle_highlight_selected_layer_button->set_tooltip_text(TTRC("Highlight Selected TileMap Layer"));
	tile_map_toolbar->add_child(toggle_highlight_selected_layer_button);

	layer_selector_separator = heap_new(SwitchSeparator);
	layer_selector_separator->set_vertical(false);
	tile_map_toolbar->add_child(layer_selector_separator);

	// Grid toggle.
	toggle_grid_button = heap_new(Button);
	toggle_grid_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	toggle_grid_button->set_toggle_mode(true);
	toggle_grid_button->set_tooltip_text(TTRC("Toggle grid visibility."));
	toggle_grid_button->connect(SCENE_NAME(toggled), member_callable(this, &TileMapLayerEditor::_on_grid_toggled));
	tile_map_toolbar->add_child(toggle_grid_button);

	// Advanced settings menu button.
	advanced_menu_button = heap_new(MenuButton);
	advanced_menu_button->set_flat(false);
	advanced_menu_button->set_tooltip_text(TTRC("Advanced settings."));
	advanced_menu_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	advanced_menu_button->get_popup()->add_item(TTRC("Automatically Replace Tiles with Proxies"), ADVANCED_MENU_REPLACE_WITH_PROXIES);
	advanced_menu_button->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &TileMapLayerEditor::_advanced_menu_button_id_pressed));
	tile_map_toolbar->add_child(advanced_menu_button);

	// A label for editing errors.
	cant_edit_label = heap_new(Label);
	cant_edit_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	cant_edit_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	cant_edit_label->set_anchors_and_offsets_preset(Control::PRESET_HCENTER_WIDE);
	cant_edit_label->set_h_size_flags(SIZE_EXPAND_FILL);
	cant_edit_label->set_v_size_flags(SIZE_EXPAND_FILL);
	cant_edit_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	cant_edit_label->set_vertical_alignment(VERTICAL_ALIGNMENT_CENTER);
	cant_edit_label->hide();
	main_box_container->add_child(cant_edit_label);

	for (unsigned int tab_index = 0; tab_index < tabs_data.size(); tab_index++) {
		main_box_container->add_child(tabs_data[tab_index].panel);
		tabs_data[tab_index].panel->set_v_size_flags(SIZE_EXPAND_FILL);
		tabs_data[tab_index].panel->set_visible(tab_index == 0);
		tabs_data[tab_index].panel->set_h_size_flags(SIZE_EXPAND_FILL);
	}

	_tab_changed(0);
}

TileMapLayerEditor::~TileMapLayerEditor() {
	for (int i = 0; i < tile_map_editor_plugins.size(); i++) {
		heap_delete(tile_map_editor_plugins[i]);
	}
}
