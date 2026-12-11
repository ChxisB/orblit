/**************************************************************************/
/*  tile_map_layer_editor_dock_build.cpp                                  */

#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_widgets.h"
#include "tiles_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/ui_build_helpers.h"
#include "scene/ui/grid_container.h"

namespace {

// A flat toolbar button that reacts to one signal.
Button *make_toolbar_button(const char *in_tooltip, const SignalLink &in_link) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_tooltip_text(in_tooltip);
	connect_signal_links(button, { in_link });
	return button;
}

// Toolbar controls of a tab stay hidden until the tab is shown. A control that a plugin already
// parented is left where it is.
void adopt_hidden(Control *in_control, Control *in_parent) {
	in_control->hide();
	if (!in_control->get_parent()) {
		in_parent->add_child(in_control);
	}
}

} // namespace

void TileMapLayerEditor::_configure_dock() {
	set_internal_frame_enabled(true);
	set_name(TTRC("TileMap"));
	set_icon_name("TileMapDock");
	set_dock_shortcut(ED_SHORTCUT_AND_COMMAND("bottom_panels/toggle_tile_map_bottom_panel", TTRC("Open TileMap Dock")));
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_ALL);
	set_global(false);
	set_transient(true);
}

void TileMapLayerEditor::_build_tab_bar() {
	tile_map_editor_plugins.push_back(heap_new(TileMapLayerEditorTilesPlugin));
	tile_map_editor_plugins.push_back(heap_new(TileMapLayerEditorTerrainsPlugin));

	tabs_bar = heap_new(TabBar);
	tabs_bar->set_theme_type_variation("TabBarInner");
	tabs_bar->set_clip_tabs(false);
	for (TileMapLayerSubEditorPlugin *plugin : tile_map_editor_plugins) {
		for (const TileMapLayerSubEditorPlugin::TabData &tab : plugin->get_tabs()) {
			tabs_bar->add_tab(tab.panel->get_name());
			tabs_data.push_back(tab);
			tabs_plugins.push_back(plugin);
		}
	}
	connect_signal_links(tabs_bar, { { "tab_changed", member_callable(this, &TileMapLayerEditor::_tab_changed) } });
}

void TileMapLayerEditor::_build_toolbars() {
	tile_map_wide_toolbar = add_new_child<VBoxContainer>(main_box_container);
	tile_map_toolbar = add_new_child<FlowContainer>(main_box_container);
	tile_map_toolbar->set_h_size_flags(SIZE_EXPAND_FILL);
	padding_control = add_new_child<Control>(main_box_container);

	tabs_panel = add_new_child<PanelContainer>(tile_map_toolbar);
	tabs_panel->set_theme_type_variation("PanelContainerTabbarInner");
	tabs_panel->add_child(tabs_bar);

	for (TileMapLayerSubEditorPlugin::TabData &tab : tabs_data) {
		for (Control *toolbar_control : tab.toolbar) {
			adopt_hidden(toolbar_control, tile_map_toolbar);
		}
		adopt_hidden(tab.wide_toolbar, tile_map_wide_toolbar);
	}

	// This control takes the free width and pushes the layer buttons to the end of the toolbar.
	Control *spacer = add_new_child<Control>(tile_map_toolbar);
	spacer->set_mouse_filter(MOUSE_FILTER_PASS);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
}

void TileMapLayerEditor::_build_layer_selector() {
	layer_selection_hbox = add_new_child<BoxContainer>(tile_map_toolbar);

	select_previous_layer = make_toolbar_button(TTRC("Select previous layer"), { SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditor::_select_previous_layer_pressed) });
	select_next_layer = make_toolbar_button(TTRC("Select next layer"), { SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditor::_select_next_layer_pressed) });
	select_all_layers = make_toolbar_button(TTRC("Select all TileMapLayers in scene"), { SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditor::_select_all_layers_pressed) });
	for (Button *button : { select_previous_layer, select_next_layer, select_all_layers }) {
		layer_selection_hbox->add_child(button);
	}

	toggle_highlight_selected_layer_button = make_toolbar_button(TTRC("Highlight Selected TileMap Layer"), { SCENE_NAME(toggled), member_callable(this, &TileMapLayerEditor::_highlight_selected_layer_button_toggled) });
	toggle_highlight_selected_layer_button->set_toggle_mode(true);
	tile_map_toolbar->add_child(toggle_highlight_selected_layer_button);

	layer_selector_separator = add_new_child<SwitchSeparator>(tile_map_toolbar);
	layer_selector_separator->set_vertical(false);
}

void TileMapLayerEditor::_build_view_controls() {
	toggle_grid_button = make_toolbar_button(TTRC("Toggle grid visibility."), { SCENE_NAME(toggled), member_callable(this, &TileMapLayerEditor::_on_grid_toggled) });
	toggle_grid_button->set_toggle_mode(true);
	tile_map_toolbar->add_child(toggle_grid_button);

	advanced_menu_button = add_new_child<MenuButton>(tile_map_toolbar);
	advanced_menu_button->set_flat(false);
	advanced_menu_button->set_tooltip_text(TTRC("Advanced settings."));
	advanced_menu_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	PopupMenu *advanced_menu = advanced_menu_button->get_popup();
	advanced_menu->add_item(TTRC("Automatically Replace Tiles with Proxies"), ADVANCED_MENU_REPLACE_WITH_PROXIES);
	connect_signal_links(advanced_menu, { { SCENE_NAME(id_pressed), member_callable(this, &TileMapLayerEditor::_advanced_menu_button_id_pressed) } });
}

void TileMapLayerEditor::_build_edit_area() {
	cant_edit_label = TileMapLayerEditorWidgets::make_notice_label(String());
	cant_edit_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	cant_edit_label->set_anchors_and_offsets_preset(Control::PRESET_HCENTER_WIDE);
	main_box_container->add_child(cant_edit_label);

	for (uint32_t tab_index = 0; tab_index < tabs_data.size(); tab_index++) {
		Control *panel = TileMapLayerEditorWidgets::fill_parent(tabs_data[tab_index].panel);
		main_box_container->add_child(panel);
		panel->set_visible(tab_index == 0);
	}
}

TileMapLayerEditor::TileMapLayerEditor() {
	_configure_dock();

	main_box_container = add_new_child<GridContainer>(this);
	main_box_container->set_columns(2);

	ED_SHORTCUT("tiles_editor/select_next_layer", TTRC("Select Next Tile Map Layer"), Key::PAGEDOWN);
	ED_SHORTCUT("tiles_editor/select_previous_layer", TTRC("Select Previous Tile Map Layer"), Key::PAGEUP);

	_build_tab_bar();
	_build_toolbars();
	_build_layer_selector();
	_build_view_controls();
	_build_edit_area();

	_tab_changed(0);
}

void TileMapLayerEditor::_update_layer_selector_layout(bool in_is_vertical) {
	layer_selection_hbox->reparent(tile_map_toolbar);
	tile_map_toolbar->move_child(layer_selection_hbox, -5);
	layer_selection_hbox->set_vertical(in_is_vertical);
}

void TileMapLayerEditor::_orient_toolbars(bool in_is_vertical) {
	tile_map_toolbar->set_vertical(in_is_vertical);
	layer_selector_separator->set_vertical(in_is_vertical);
	tile_map_toolbar->set_h_size_flags(in_is_vertical ? SIZE_SHRINK_BEGIN : SIZE_EXPAND_FILL);
	tile_map_toolbar->set_v_size_flags(in_is_vertical ? SIZE_EXPAND_FILL : SIZE_SHRINK_BEGIN);

	main_box_container->move_child(padding_control, in_is_vertical ? 0 : 2);
	if (in_is_vertical) {
		main_box_container->remove_theme_constant_override(CACHED_NAME("h_separation"));
	} else {
		main_box_container->add_theme_constant_override(CACHED_NAME("h_separation"), 0);
	}
}

void TileMapLayerEditor::_place_tabs_panel(bool in_is_vertical) {
	Control *new_parent = in_is_vertical ? static_cast<Control *>(tile_map_wide_toolbar) : static_cast<Control *>(tile_map_toolbar);
	tabs_panel->reparent(new_parent);
	new_parent->move_child(tabs_panel, 0);
}

void TileMapLayerEditor::update_layout(DockLayout in_layout, int in_slot) {
	const bool is_vertical = in_layout == EditorDock::DockLayout::DOCK_LAYOUT_VERTICAL;
	_orient_toolbars(is_vertical);
	_place_tabs_panel(is_vertical);
	_update_layer_selector_layout(is_vertical);

	// The tabs belong to the plugins, so they lay themselves out too.
	for (TileMapLayerSubEditorPlugin *tab_plugin : tabs_plugins) {
		tab_plugin->update_layout(in_layout, in_slot);
	}
}
