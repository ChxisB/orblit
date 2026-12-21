/**************************************************************************/
/*  tile_map_layer_editor_tiles_panel.cpp                                 */

#include "../tile_map_layer.h"
#include "tile_map_layer_editor.h"
#include "tiles_editor_plugin.h"

#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/editor_node.h"
#include "editor/scene/canvas_item_editor_plugin.h"

void TileMapLayerEditorTilesPlugin::register_members() {
	ClassRegistry::bind_method(D_METHOD("_set_tile_map_selection", "selection"), &TileMapLayerEditorTilesPlugin::_set_tile_map_selection);
	ClassRegistry::bind_method(D_METHOD("_get_tile_map_selection"), &TileMapLayerEditorTilesPlugin::_get_tile_map_selection);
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
	_stop_dragging();

	// The select tool has no brush, so the brush settings are hidden for it.
	const BaseButton *pressed_tool = tool_buttons_group->get_pressed_button();
	const bool using_select = (pressed_tool == select_tool_button);
	for (Control *setting : std::initializer_list<Control *>{ tools_settings_vsep, picker_button, erase_button, random_tile_toggle }) {
		setting->set_visible(!using_select);
	}
	bucket_contiguous_checkbox->set_visible(!using_select && pressed_tool == bucket_tool_button);
	scatter_controls_container->set_visible(!using_select && random_tile_toggle->is_pressed());
	CanvasItemEditor::get_singleton()->set_current_tool(CanvasItemManipulator::TOOL_SELECT);
}

void TileMapLayerEditorTilesPlugin::_update_transform_buttons() {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited || selection_pattern.is_null()) {
		return;
	}

	const bool rotation_blocked = edited.tile_set->get_tile_shape() != TileSet::TILE_SHAPE_SQUARE && selection_pattern->get_size() != Vector2i(1, 1);
	if (rotation_blocked) {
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
	const Vector<Control *> toolbar_controls = { tilemap_tiles_tools_buttons, tools_settings, tools_settings_vsep };
	return { { toolbar_controls, wide_toolbar, tiles_bottom_panel }, { toolbar_controls, wide_toolbar, patterns_mc } };
}

void TileMapLayerEditorTilesPlugin::_tab_changed() {
	if (tiles_bottom_panel->is_visible_in_stage()) {
		_update_selection_pattern_from_tileset_tiles_selection();
	} else if (patterns_mc->is_visible_in_stage()) {
		_update_selection_pattern_from_tileset_pattern_selection();
	}
}

void TileMapLayerEditorTilesPlugin::_mouse_exited_viewport() {
	has_mouse = false;
	CanvasItemEditor::get_singleton()->update_viewport();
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
	for (const Vector2i &coords : tile_map_selection) {
		output.push_back(coords);
	}
	return output;
}

void TileMapLayerEditorTilesPlugin::edit(ObjectID in_tile_map_layer_id) {
	_stop_dragging(); // Avoids staying in a wrong drag state.

	const EditedTiles current = _get_edited_tiles();
	if (current) {
		source_sort_button->set_disabled(EditorNode::get_singleton()->is_resource_read_only(current.tile_set));
	}

	const TileMapLayer *next_layer = ObjectRegistry::get_instance<TileMapLayer>(in_tile_map_layer_id);
	const Ref<TileSet> next_tile_set = next_layer ? next_layer->get_tile_set() : Ref<TileSet>();
	if (current && current.tile_set != next_tile_set) {
		_clear_selection_state();
	}
	edited_tile_map_layer_id = in_tile_map_layer_id;
}

void TileMapLayerEditorTilesPlugin::update_layout(EditorDock::DockLayout in_layout, int in_slot) {
	const bool is_vertical = (in_layout == EditorDock::DOCK_LAYOUT_VERTICAL);
	atlas_sources_split_container->set_vertical(is_vertical);
	atlas_sources_split_container->move_child(split_container_left_side, is_vertical ? -1 : 0);
	split_container_left_side->set_vertical(!is_vertical);

	for (BoxContainer *box : std::initializer_list<BoxContainer *>{ tilemap_tiles_tools_buttons, transform_toolbar, tools_settings }) {
		box->set_vertical(is_vertical);
	}
	for (SwitchSeparator *separator : { tools_settings_vsep, transform_separator }) {
		separator->set_vertical(is_vertical);
	}

	wide_toolbar->set_visible(is_vertical);
	for (Control *setting : std::initializer_list<Control *>{ bucket_contiguous_checkbox, scatter_controls_container }) {
		setting->reparent(is_vertical ? wide_toolbar : tools_settings);
	}

	// A floating or side dock draws a border below the patterns.
	if (in_layout == EditorDock::DOCK_LAYOUT_FLOATING || (!is_vertical && in_slot != EditorDock::DOCK_SLOT_BOTTOM)) {
		patterns_mc->set_theme_type_variation("NoBorderHorizontalBottom");
		patterns_item_list->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_TOP);
	} else {
		patterns_mc->set_theme_type_variation(is_vertical ? "" : "NoBorderHorizontal");
		patterns_item_list->set_scroll_hint_mode(is_vertical ? ItemList::SCROLL_HINT_MODE_DISABLED : ItemList::SCROLL_HINT_MODE_BOTH);
	}
	patterns_item_list->set_theme_type_variation(is_vertical ? "ItemListSecondary" : "");
}
