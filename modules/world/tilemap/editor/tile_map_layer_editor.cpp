/**************************************************************************/
/*  tile_map_layer_editor.cpp                                             */

#include "tile_map_layer_editor.h"

#include "../tile_map_layer.h"
#include "tiles_editor_plugin.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/stage.h"

namespace {

// A shortcut that moves the edited layer through the layers of the scene.
struct LayerShortcut {
	const char *path;
	bool next;
};

constexpr LayerShortcut LAYER_SHORTCUTS[] = {
	{ "tiles_editor/select_next_layer", true },
	{ "tiles_editor/select_previous_layer", false },
};

} // namespace

void TileMapLayerEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START:
			_sync_toggle_buttons();
			break;
		case NOTIFICATION_ENTER_STAGE:
			_watch_stage(true);
			break;
		case NOTIFICATION_EXIT_STAGE:
			_watch_stage(false);
			break;
		case NOTIFICATION_VISIBILITY_CHANGED:
			_on_visibility_changed();
			break;
		case NOTIFICATION_THEME_CHANGED:
			_update_theme_icons();
			break;
		case NOTIFICATION_INTERNAL_FRAME:
			_refresh_after_layer_change();
			break;
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED:
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/tiles_editor")) {
				_sync_toggle_buttons();
			}
			break;
		case NOTIFICATION_APPLICATION_FOCUS_OUT:
			_release_left_button();
			break;
	}
}

void TileMapLayerEditor::_on_visibility_changed() {
	if (custom_overlay) {
		custom_overlay->set_visible(is_visible_in_stage());
	}
	if (!is_visible()) {
		return;
	}
	// Painting scenes owns the current tool, so only other tools are reset.
	CanvasItemEditor *canvas_editor = CanvasItemEditor::get_singleton();
	if (canvas_editor->get_current_tool() != CanvasItemManipulator::TOOL_SCENE_PAINT) {
		canvas_editor->set_current_tool(CanvasItemManipulator::TOOL_SELECT);
	}
}

void TileMapLayerEditor::_update_theme_icons() {
	missing_tile_texture = get_editor_theme_icon(CACHED_NAME("StatusWarning"));
	warning_pattern_texture = get_editor_theme_icon(CACHED_NAME("WarningPattern"));

	const std::initializer_list<std::pair<Button *, const char *>> icons = {
		{ advanced_menu_button, "Tools" },
		{ select_previous_layer, "MoveUp" },
		{ select_next_layer, "MoveDown" },
		{ select_all_layers, "FileList" },
		{ toggle_grid_button, "Grid" },
		{ toggle_highlight_selected_layer_button, "TileMapHighlightSelected" },
	};
	for (const auto &icon : icons) {
		icon.first->set_button_icon(get_editor_theme_icon(icon.second));
	}
}

void TileMapLayerEditor::_refresh_after_layer_change() {
	if (!tile_map_layer_changed_needs_update || !is_visible_in_stage()) {
		return;
	}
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

void TileMapLayerEditor::_release_left_button() {
	// A running stroke only ends on a release, and the release never arrives once focus is gone.
	Ref<InputEventMouseButton> release;
	release.instantiate();
	release->set_button_index(MouseButton::LEFT);
	forward_canvas_gui_input(release);
}

void TileMapLayerEditor::_tile_map_layer_changed() {
	tile_map_layer_changed_needs_update = true;
}

const char *TileMapLayerEditor::_get_cant_edit_reason() const {
	if (is_multi_node_edit) {
		return TTRC("Can't edit multiple layers at once.");
	}
	const TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return TTRC("The selected TileMap has no layer to edit.");
	}
	if (!edited_layer->is_enabled() || !edited_layer->is_visible_in_stage()) {
		return TTRC("The edited layer is disabled or invisible");
	}
	if (edited_layer->get_tile_set().is_null()) {
		return TTRC("The edited TileMap or TileMapLayer node has no TileSet resource.\nCreate or load a TileSet resource in the Tile Set property in the inspector.");
	}
	return nullptr;
}

void TileMapLayerEditor::_update_bottom_panel() {
	if (const char *reason = _get_cant_edit_reason()) {
		cant_edit_label->set_text(reason);
		cant_edit_label->show();
	} else {
		cant_edit_label->hide();
	}

	// Only the current tab shows its panel, and only when nothing blocks editing.
	const bool can_edit = !cant_edit_label->is_visible();
	const int current_tab = tabs_bar->get_current_tab();
	for (int i = 0; i < int(tabs_data.size()); i++) {
		tabs_data[i].panel->set_visible(can_edit && i == current_tab);
	}
}

void TileMapLayerEditor::_show_toolbars_of_tab(int in_tab) {
	for (TileMapLayerSubEditorPlugin::TabData &tab : tabs_data) {
		for (Control *toolbar_control : tab.toolbar) {
			toolbar_control->hide();
		}
		tab.wide_toolbar->hide();
	}
	for (Control *toolbar_control : tabs_data[in_tab].toolbar) {
		toolbar_control->show();
	}
	tabs_data[in_tab].wide_toolbar->show();
}

void TileMapLayerEditor::_show_panel_of_current_tab() {
	for (TileMapLayerSubEditorPlugin::TabData &tab : tabs_data) {
		tab.panel->hide();
	}
	const TileMapLayer *edited_layer = _get_edited_layer();
	if (edited_layer && edited_layer->get_tile_set().is_valid()) {
		tabs_data[tabs_bar->get_current_tab()].panel->show();
	}
}

void TileMapLayerEditor::_tab_changed(int in_tab_id) {
	// The plugin of the tab takes over the edited layer.
	tabs_plugins[tabs_bar->get_current_tab()]->edit(edited_tile_map_layer_id);
	_show_toolbars_of_tab(in_tab_id);
	_show_panel_of_current_tab();

	tabs_data[tabs_bar->get_current_tab()].panel->queue_redraw();
	CanvasItemEditor::get_singleton()->update_viewport();
	_update_bottom_panel();
}

bool TileMapLayerEditor::forward_canvas_gui_input(const Ref<InputEvent> &in_event) {
	if (in_event->is_pressed()) {
		for (const LayerShortcut &layer_shortcut : LAYER_SHORTCUTS) {
			if (ED_IS_SHORTCUT(layer_shortcut.path, in_event)) {
				_layers_select_next_or_previous(layer_shortcut.next);
				return true;
			}
		}
	}
	return tabs_plugins[tabs_bar->get_current_tab()]->forward_canvas_gui_input(in_event);
}

void TileMapLayerEditor::_create_overlay(Control *in_parent) {
	custom_overlay = heap_new(Control);
	custom_overlay->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	custom_overlay->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	custom_overlay->set_clip_contents(true);
	custom_overlay->set_draw_behind_parent(true);
	in_parent->add_child(custom_overlay);
	custom_overlay->connect(SCENE_NAME(draw), member_callable(this, &TileMapLayerEditor::_draw_overlay));
}

void TileMapLayerEditor::forward_canvas_draw_over_viewport(Control *in_overlay) {
	if (!custom_overlay) {
		_create_overlay(in_overlay);
	}
	custom_overlay->queue_redraw();
}

void TileMapLayerEditor::edit(Object *in_edited) {
	if (in_edited && in_edited->get_instance_id() == edited_tile_map_layer_id) {
		return;
	}

	_clear_all_layers_highlighting();

	if (TileMapLayer *previous_layer = _get_edited_layer()) {
		_watch_layer(previous_layer, false);
	}

	TileMapLayer *new_layer = Object::cast_to<TileMapLayer>(in_edited);
	if (new_layer) {
		edited_tile_map_layer_id = new_layer->get_instance_id();
		if (!new_layer->is_connected(CoreStringName(changed), member_callable(this, &TileMapLayerEditor::_tile_map_layer_changed))) {
			_watch_layer(new_layer, true);
		}
	} else {
		edited_tile_map_layer_id = ObjectID();
	}

	// A selection of several layers cannot be edited.
	is_multi_node_edit = Object::cast_to<MultiEntityEdit>(in_edited);

	tabs_plugins[tabs_bar->get_current_tab()]->edit(edited_tile_map_layer_id);
	_update_layers_selector();
	_update_all_layers_highlighting();
	_tile_map_layer_changed();
}

TileMapLayerEditor::~TileMapLayerEditor() {
	for (int i = 0; i < tile_map_editor_plugins.size(); i++) {
		heap_delete(tile_map_editor_plugins[i]);
	}
}
