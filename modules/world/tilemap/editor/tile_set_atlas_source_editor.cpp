/**************************************************************************/
/*  tile_set_atlas_source_editor.cpp                                      */

#include "tile_set_atlas_source_editor.h"

#include "tile_data_inspector_plugin.h"
#include "tile_set_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/tree.h"

void TileSetAtlasSourceEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_set_selection_from_array"), &TileSetAtlasSourceEditor::_set_selection_from_array);
	ClassRegistry::bind_method(D_METHOD("_check_outside_tiles"), &TileSetAtlasSourceEditor::_check_outside_tiles);

	ADD_SIGNAL(MethodInfo("source_id_changed", PropertyInfo(Variant::INT, "source_id")));
}

TileSetAtlasSourceEditor::TileSetAtlasSourceEditor() {
	set_shortcut_context(this);
	set_shortcut_input_enabled(true);
	set_internal_frame_enabled(true);
	TileSetEditor::get_singleton()->register_split(this);

	VBoxContainer *middle_column = heap_new(VBoxContainer);
	middle_column->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	add_child(middle_column);
	_build_tool_row(middle_column);
	_build_tile_inspector(middle_column);
	_build_palette(middle_column);
	_build_source_inspector(middle_column);

	VBoxContainer *right_column = heap_new(VBoxContainer);
	add_child(right_column);
	_build_settings_row(right_column);
	_build_atlas_panel(right_column);

	EditorNode::get_editor_data().add_undo_redo_inspector_hook_callback(member_callable(this, &TileSetAtlasSourceEditor::_undo_redo_inspector_callback));
	_build_confirm_dialog();

	EditorInspector::add_inspector_plugin(heap_new(EditorInspectorPluginTileData));
	EditorInspector::add_inspector_plugin(heap_new(TileSourceInspectorPlugin));
}

TileSetAtlasSourceEditor::~TileSetAtlasSourceEditor() {
	// The tile set outlives this editor and would otherwise call into freed memory on its next change.
	if (edited_set.is_valid()) {
		edited_set->disconnect_changed(member_callable(this, &TileSetAtlasSourceEditor::_tile_set_changed));
	}
}

bool TileSetAtlasSourceEditor::_paint_active() const {
	return tools.group->get_pressed_button() == tools.paint;
}

bool TileSetAtlasSourceEditor::_select_active() const {
	return tools.group->get_pressed_button() == tools.select;
}

bool TileSetAtlasSourceEditor::_setup_active() const {
	return tools.group->get_pressed_button() == tools.setup;
}

bool TileSetAtlasSourceEditor::_tile_is_selected(const Vector2i &in_tile, int in_alternative) const {
	return selected_tiles.has({ in_tile, in_alternative });
}

void TileSetAtlasSourceEditor::_refresh_all() {
	_update_source_inspector();
	_update_fix_selected_and_hovered_tiles();
	_update_tile_id_label();
	_update_atlas_view();
	_update_atlas_source_inspector();
	_update_tile_inspector();
	_update_tile_data_editors();
	_update_current_tile_data_editor();
}

void TileSetAtlasSourceEditor::_refresh_selection_views() {
	_update_tile_inspector();
	_update_tile_id_label();
	_update_current_tile_data_editor();
}

void TileSetAtlasSourceEditor::_queue_redraw_all() {
	atlas_overlay.queue_redraw();
	alternatives_overlay.queue_redraw();
	atlas_view->queue_redraw();
}

void TileSetAtlasSourceEditor::edit(Ref<TileSet> in_tile_set, TileSetAtlasSource *in_tile_set_source, int in_source_id) {
	RETURN_IF(in_tile_set.is_null());
	RETURN_IF_NULL(in_tile_set_source);
	RETURN_IF(in_source_id < 0);
	if (in_tile_set->get_source(in_source_id) != in_tile_set_source) {
		return;
	}

	const bool new_read_only = EditorNode::get_singleton()->is_resource_read_only(in_tile_set);
	const bool same_target = in_tile_set == edited_set && in_tile_set_source == edited_source && in_source_id == edited_source_id;
	if (same_target && new_read_only == read_only) {
		return;
	}

	if (edited_set.is_valid()) {
		edited_set->disconnect_changed(member_callable(this, &TileSetAtlasSourceEditor::_tile_set_changed));
	}
	if (edited_source) {
		edited_source->disconnect_changed(member_callable(this, &TileSetAtlasSourceEditor::_update_source_texture));
		if (watched_texture.is_valid()) {
			watched_texture->disconnect_changed(member_callable(this, &TileSetAtlasSourceEditor::_check_outside_tiles));
			watched_texture = Ref<Texture2D>();
		}
	}

	selected_tiles.clear();
	edited_set = in_tile_set;
	edited_source = in_tile_set_source;
	edited_source_id = in_source_id;
	read_only = new_read_only;

	edited_set->connect_changed(member_callable(this, &TileSetAtlasSourceEditor::_tile_set_changed));
	edited_source->connect_changed(member_callable(this, &TileSetAtlasSourceEditor::_update_source_texture));
	_update_source_texture();

	// Painting changes the tile set, which a read-only set does not allow.
	if (read_only && _paint_active()) {
		tools.paint->set_pressed(false);
		tools.setup->set_pressed(true);
	}

	_update_buttons();
	_refresh_all();
}

void TileSetAtlasSourceEditor::init_new_atlases(const Vector<Ref<TileSetAtlasSource>> &in_atlases) {
	tools.setup->set_pressed(true);
	pending_auto_create = in_atlases;
	confirm_auto_create->popup_centered();
}

void TileSetAtlasSourceEditor::_apply_editor_theme() {
	const auto set_icon = [this](Button *in_button, const StringName &in_icon) {
		in_button->set_button_icon(get_editor_theme_icon(in_icon));
	};
	set_icon(tools.setup, CACHED_NAME("Tools"));
	set_icon(tools.select, CACHED_NAME("ToolSelect"));
	set_icon(tools.paint, CACHED_NAME("Paint"));
	set_icon(tools.erase, CACHED_NAME("Eraser"));
	tools.advanced->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));
	tools.outside_warning->set_texture(get_editor_theme_icon(CACHED_NAME("StatusWarning")));

	handle_icon = get_editor_theme_icon(CACHED_NAME("EditorHandle"));
	handle_icon_disabled = get_editor_theme_icon(CACHED_NAME("EditorHandleDisabled"));

	palette.tree->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), "PopupPanel"));
}

void TileSetAtlasSourceEditor::_refresh_if_set_changed() {
	if (!needs_refresh) {
		return;
	}
	// A set that was made unique can leave read-only mode, so the state is read again.
	read_only = edited_set.is_valid() && EditorNode::get_singleton()->is_resource_read_only(edited_set);
	_update_buttons();
	_refresh_all();
	needs_refresh = false;
}

void TileSetAtlasSourceEditor::_detach_data_toolbars() {
	for (const KeyValue<String, TileDataEditor *> &entry : data_editors) {
		Control *toolbar = entry.value->get_toolbar();
		if (toolbar->get_parent() == tools.data_toolbar_host) {
			tools.data_toolbar_host->remove_child(toolbar);
		}
	}
}

void TileSetAtlasSourceEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			_describe_inspector_properties();
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			tools.outside_warning->set_tooltip_text(vformat(TTR("The current atlas source has tiles outside the texture.\nYou can clear it using \"%s\" option in the 3 dots menu."), TTR("Remove Tiles Outside the Texture")));
			if (edited_set.is_valid()) {
				_update_tile_data_editors();
				_update_atlas_view();
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_apply_editor_theme();
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			_refresh_if_set_changed();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_detach_data_toolbars();
		} break;
	}
}

void TileSetAtlasSourceEditor::shortcut_input(const Ref<InputEvent> &in_event) {
	if (ED_IS_SHORTCUT("tiles_editor/delete", in_event) && _select_active() && !selected_tiles.is_empty()) {
		_menu_option(TILE_DELETE);
		accept_event();
	}
}

void TileSetAtlasSourceEditor::_inspector_property_selected(const String &in_property) {
	selected_property = in_property;
	_update_atlas_view();
	_update_current_tile_data_editor();
}

void TileSetAtlasSourceEditor::_tile_set_changed() {
	if (edited_set->get_source_count() == 0) {
		// With no sources left there is nothing to show, so the editor lets go of the set.
		edited_set->disconnect_changed(member_callable(this, &TileSetAtlasSourceEditor::_tile_set_changed));
		edited_set = Ref<TileSet>();
		return;
	}
	needs_refresh = true;
}

void TileSetAtlasSourceEditor::_tile_proxy_object_changed(const String &in_what) {
	// The proxy already updated what it changed, so a full refresh would repeat the work.
	needs_refresh = false;
	_update_atlas_view();
}

void TileSetAtlasSourceEditor::_atlas_source_proxy_object_changed(const String &in_what, const Ref<TileSetAtlasSourceProxyObject> &in_object) {
	if (in_what == "id") {
		emit_signal(CACHED_NAME("source_id_changed"), in_object->get_id());
	} else if (in_what == "texture" && !in_object->get("texture").is_null()) {
		pending_auto_create.clear();
		pending_auto_create.append(in_object->get_edited());
		confirm_auto_create->popup_centered();
	}
}

void TileSetAtlasSourceEditor::_undo_redo_inspector_callback(Object *in_undo_redo, Object *in_edited, const String &in_property, const Variant &in_new_value) {
	EditorUndoRedoManager *undo_redo_manager = Object::cast_to<EditorUndoRedoManager>(in_undo_redo);
	RETURN_IF_NULL(undo_redo_manager);

	AtlasTileProxyObject *proxy = Object::cast_to<AtlasTileProxyObject>(in_edited);
	if (!proxy) {
		return;
	}

	// Values that the edit is about to drop are saved first, so undo can bring them back.
	const auto remember = [&](const String &in_name) {
		undo_redo_manager->add_undo_property(proxy, in_name, proxy->get(in_name));
	};

	UndoRedo *history = undo_redo_manager->get_history_for_object(proxy).undo_redo;
	history->start_force_keep_in_merge_ends();

	const Vector<String> parts = in_property.split("/", true, 2);
	if (parts.size() == 2 && parts[1] == "polygons_count") {
		const int layer = parts[0].trim_prefix("physics_layer_").to_int();
		const int old_count = proxy->get(vformat("physics_layer_%d/polygons_count", layer));
		for (int polygon = in_new_value; polygon < old_count; polygon++) {
			for (const char *field : { "points", "one_way", "one_way_margin" }) {
				remember(vformat("physics_layer_%d/polygon_%d/%s", layer, polygon, field));
			}
		}
	} else if (in_property == "terrain_set") {
		const int terrain_set = proxy->get("terrain_set");
		remember("terrain");
		for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
			if (edited_set->is_valid_terrain_peering_bit(terrain_set, TileSet::CellNeighbor(i))) {
				remember("terrains_peering_bit/" + String(TileSet::CELL_NEIGHBOR_ENUM_TO_TEXT[i]));
			}
		}
	}
	history->end_force_keep_in_merge_ends();
}
