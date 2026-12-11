/**************************************************************************/
/*  tile_map_layer_editor_tiles_sources.cpp                               */

#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_rules.h"
#include "tile_map_layer_editor_widgets.h"
#include "tiles_editor_plugin.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"

namespace {
namespace Rules = TileMapLayerEditorRules;

struct SourceEntry {
	String text;
	Ref<Texture2D> texture;
};

// The label and icon of a source in the list. A source without a name is described by its content.
SourceEntry describe_source(const Ref<TileSet> &in_tile_set, int in_source_id, Control *in_theme_source, const Ref<Texture2D> &in_missing_icon) {
	TileSetSource *source = *in_tile_set->get_source(in_source_id);
	SourceEntry entry;
	entry.text = source->get_name();

	if (TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(source)) {
		entry.texture = atlas_source->get_texture();
		if (entry.text.is_empty()) {
			entry.text = entry.texture.is_valid() ? entry.texture->get_path().get_file() : vformat(TTR("No Texture Atlas Source (ID: %d)"), in_source_id);
		}
	}

	if (TileSetScenesCollectionSource *collection_source = Object::cast_to<TileSetScenesCollectionSource>(source)) {
		entry.texture = in_theme_source->get_editor_theme_icon(CACHED_NAME("Prefab"));
		if (entry.text.is_empty()) {
			entry.text = collection_source->get_scene_tiles_count() > 0 ? vformat(TTR("Scene Collection Source (ID: %d)"), in_source_id) : vformat(TTR("Empty Scene Collection Source (ID: %d)"), in_source_id);
		}
	}

	if (entry.text.is_empty()) {
		entry.text = vformat(TTR("Unknown Type Source (ID: %d)"), in_source_id);
	}
	if (entry.texture.is_null()) {
		entry.texture = in_missing_icon;
	}
	return entry;
}

constexpr int NO_SOURCE = -1;
} // namespace

void TileMapLayerEditorTilesPlugin::_update_tile_set_sources_list() {
	// The old source is kept in a meta while the list is empty, so it can be selected again later.
	const int old_current = sources_list->get_current();
	int old_source = old_current > -1 ? int(sources_list->get_item_metadata(old_current)) : int(sources_list->get_meta("old_source", NO_SOURCE));
	sources_list->set_meta("old_source", old_source);
	sources_list->clear();
	sources_list->tile_set = Ref<TileSet>();

	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}
	sources_list->tile_set = edited.tile_set;
	if (!edited.tile_set->has_source(old_source)) {
		old_source = NO_SOURCE;
	}

	for (const int &source_id : TilesEditorUtils::get_singleton()->get_sorted_sources(edited.tile_set)) {
		const SourceEntry entry = describe_source(edited.tile_set, source_id, tiles_bottom_panel, missing_atlas_texture_icon);
		sources_list->add_item(entry.text, entry.texture);
		sources_list->set_item_metadata(-1, source_id);
	}

	if (sources_list->get_item_count() > 0) {
		_restore_source_selection(old_source);
		sources_list->emit_signal(SCENE_NAME(item_selected), sources_list->get_current());
	}
	TilesEditorUtils::get_singleton()->set_sources_lists_current(sources_list->get_current());
}

void TileMapLayerEditorTilesPlugin::_restore_source_selection(int in_old_source) {
	if (in_old_source < 0) {
		sources_list->set_current(0);
		return;
	}
	for (int i = 0; i < sources_list->get_item_count(); i++) {
		if ((int)sources_list->get_item_metadata(i) == in_old_source) {
			sources_list->set_current(i);
			sources_list->ensure_current_is_visible();
			break;
		}
	}
}

void TileMapLayerEditorTilesPlugin::_show_only_source_view(Control *in_view) {
	for (Control *view : std::initializer_list<Control *>{ tile_atlas_view, scene_tiles_list, invalid_source_label }) {
		if (view != in_view) {
			view->hide();
		}
	}
	if (in_view) {
		in_view->show();
	}
}

void TileMapLayerEditorTilesPlugin::_update_source_display() {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	const int source_index = sources_list->get_current();
	if (source_index < 0 || source_index >= sources_list->get_item_count()) {
		atlas_sources_split_container->hide();
		missing_source_label->show();
		_show_only_source_view(nullptr);
		return;
	}

	atlas_sources_split_container->show();
	missing_source_label->hide();
	TileSetSource *source = *edited.tile_set->get_source(int(sources_list->get_item_metadata(source_index)));
	if (Object::cast_to<TileSetAtlasSource>(source)) {
		_show_only_source_view(tile_atlas_view);
		_update_atlas_view();
	} else if (Object::cast_to<TileSetScenesCollectionSource>(source)) {
		_show_only_source_view(scene_tiles_list);
		_update_scenes_collection_view();
	} else {
		_show_only_source_view(invalid_source_label);
	}
}

void TileMapLayerEditorTilesPlugin::_add_pattern_to_tile_set(const Ref<TileSet> &in_tile_set, const Ref<TileMapPattern> &in_pattern) {
	select_last_pattern = true;
	const int new_pattern_index = in_tile_set->get_patterns_count();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add TileSet pattern"));
	undo_redo->add_do_method(*in_tile_set, "add_pattern", in_pattern, new_pattern_index);
	undo_redo->add_undo_method(*in_tile_set, "remove_pattern", new_pattern_index);
	undo_redo->commit_action();
}

void TileMapLayerEditorTilesPlugin::_patterns_item_list_gui_input(const Ref<InputEvent> &in_event) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	const bool fresh_press = in_event->is_pressed() && !in_event->is_echo();
	if (fresh_press && ED_IS_SHORTCUT("tiles_editor/paste", in_event)) {
		_add_pattern_to_tile_set(edited.tile_set, tile_map_clipboard);
		patterns_item_list->accept_event();
	}

	if (fresh_press && ED_IS_SHORTCUT("tiles_editor/delete", in_event)) {
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(TTR("Remove TileSet patterns"));
		for (const int pattern_index : patterns_item_list->get_selected_items()) {
			undo_redo->add_do_method(*edited.tile_set, "remove_pattern", pattern_index);
			undo_redo->add_undo_method(*edited.tile_set, "add_pattern", edited.tile_set->get_pattern(pattern_index), pattern_index);
		}
		undo_redo->commit_action();
		patterns_item_list->accept_event();
	}
}

void TileMapLayerEditorTilesPlugin::_pattern_preview_done(Ref<TileMapPattern> in_pattern, Ref<Texture2D> in_texture) {
	for (int i = 0; i < patterns_item_list->get_item_count(); i++) {
		if (patterns_item_list->get_item_metadata(i) == in_pattern) {
			patterns_item_list->set_item_icon(i, in_texture);
			break;
		}
	}
}

void TileMapLayerEditorTilesPlugin::_update_patterns_list() {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	patterns_item_list->clear();
	for (int i = 0; i < edited.tile_set->get_patterns_count(); i++) {
		const int item_index = patterns_item_list->add_item("");
		patterns_item_list->set_item_metadata(item_index, edited.tile_set->get_pattern(i));
		patterns_item_list->set_item_tooltip(item_index, vformat(TTR("Index: %d"), i));
		TilesEditorUtils::get_singleton()->queue_pattern_preview(edited.tile_set, edited.tile_set->get_pattern(i), member_callable(this, &TileMapLayerEditorTilesPlugin::_pattern_preview_done));
	}
	patterns_help_label->set_visible(patterns_item_list->get_item_count() == 0);

	// A pattern that was just added gets selected, and it is the last one.
	if (select_last_pattern) {
		patterns_item_list->select(edited.tile_set->get_patterns_count() - 1);
		patterns_item_list->grab_focus(true);
		_update_selection_pattern_from_tileset_pattern_selection();
	}
	select_last_pattern = false;
}

void TileMapLayerEditorTilesPlugin::_update_atlas_view() {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	const int source_id = sources_list->get_item_metadata(sources_list->get_current());
	TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(*edited.tile_set->get_source(source_id));
	RETURN_IF_NULL(atlas_source);

	tile_atlas_view->set_atlas_source(*edited.tile_set, atlas_source, source_id);
	TilesEditorUtils::get_singleton()->synchronize_atlas_view(tile_atlas_view);
	tile_atlas_control->queue_redraw();
}

void TileMapLayerEditorTilesPlugin::_add_scene_tile_item(TileSetScenesCollectionSource *in_source, int in_source_id, int in_index) {
	const int scene_id = in_source->get_scene_tile_id(in_index);
	Ref<Prefab> scene = in_source->get_scene_tile_scene(scene_id);

	int item_index = 0;
	if (scene.is_valid()) {
		item_index = scene_tiles_list->add_item(vformat("%s (Path: %s, ID: %d)", scene->get_path().get_file().get_basename(), scene->get_path(), scene_id));
		EditorResourcePreview::get_singleton()->queue_edited_resource_preview(scene, member_callable(this, &TileMapLayerEditorTilesPlugin::_scene_thumbnail_done).bind(in_index));
	} else {
		item_index = scene_tiles_list->add_item(TTR("Tile with Invalid Scene"), tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("Prefab")));
	}
	scene_tiles_list->set_item_metadata(item_index, scene_id);

	if (tile_set_selection.has(TileMapCell(in_source_id, Vector2i(), scene_id))) {
		scene_tiles_list->select(item_index, false);
	}
}

void TileMapLayerEditorTilesPlugin::_update_scenes_collection_view() {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	const int source_id = sources_list->get_item_metadata(sources_list->get_current());
	TileSetScenesCollectionSource *collection_source = Object::cast_to<TileSetScenesCollectionSource>(*edited.tile_set->get_source(source_id));
	RETURN_IF_NULL(collection_source);

	scene_tiles_list->clear();
	for (int i = 0; i < collection_source->get_scene_tiles_count(); i++) {
		_add_scene_tile_item(collection_source, source_id, i);
	}
	if (scene_tiles_list->get_item_count() == 0) {
		scene_tiles_list->add_item(TTR("The selected scene collection source has no scenes. Add scenes in the TileSet bottom tab."));
		scene_tiles_list->set_item_disabled(-1, true);
	}

	const int icon_size = int(GET_EDITOR_SETTING("filesystem/file_dialog/thumbnail_size")) * EDSCALE;
	scene_tiles_list->set_fixed_icon_size(Vector2(icon_size, icon_size));
}

void TileMapLayerEditorTilesPlugin::_scene_thumbnail_done(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_index) {
	if (in_index >= 0 && in_index < scene_tiles_list->get_item_count()) {
		scene_tiles_list->set_item_icon(in_index, in_preview);
	}
}

void TileMapLayerEditorTilesPlugin::_scenes_list_multi_selected(int in_index, bool in_selected) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	const int scene_id = scene_tiles_list->get_item_metadata(in_index);
	const int source_id = sources_list->get_item_metadata(sources_list->get_current());
	TileSetScenesCollectionSource *collection_source = Object::cast_to<TileSetScenesCollectionSource>(*edited.tile_set->get_source(source_id));
	RETURN_IF_NULL(collection_source);

	const TileMapCell selected = TileMapCell(source_id, Vector2i(), scene_id);
	if (!Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		tile_set_selection.clear();
	}
	if (in_selected) {
		tile_set_selection.insert(selected);
	} else if (tile_set_selection.has(selected)) {
		tile_set_selection.erase(selected);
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
	const std::initializer_list<std::pair<Button *, const char *>> icons = {
		{ source_sort_button, "Sort" },
		{ select_tool_button, "ToolSelect" },
		{ paint_tool_button, "Edit" },
		{ line_tool_button, "Line" },
		{ rect_tool_button, "Rectangle" },
		{ bucket_tool_button, "Bucket" },
		{ picker_button, "ColorPick" },
		{ erase_button, "Eraser" },
		{ random_tile_toggle, "RandomNumberGenerator" },
		{ transform_button_rotate_left, "RotateLeft" },
		{ transform_button_rotate_right, "RotateRight" },
		{ transform_button_flip_h, "MirrorX" },
		{ transform_button_flip_v, "MirrorY" },
	};
	for (const auto &icon : icons) {
		icon.first->set_button_icon(tiles_bottom_panel->get_editor_theme_icon(icon.second));
	}

	missing_atlas_texture_icon = tiles_bottom_panel->get_editor_theme_icon(CACHED_NAME("TileSet"));
	_update_tile_set_sources_list();
}

void TileMapLayerEditorTilesPlugin::_set_source_sort(int in_sort) {
	for (int i = 0; i != TilesEditorUtils::SOURCE_SORT_MAX; i++) {
		source_sort_button->get_popup()->set_item_checked(i, (i == (int)in_sort));
	}
	TilesEditorUtils::get_singleton()->set_sorting_option(in_sort);
	_update_tile_set_sources_list();
	EditorSettings::get_singleton()->set_project_metadata("editor_metadata", "tile_source_sort", in_sort);
}
