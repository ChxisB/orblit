/**************************************************************************/
/*  tile_set_atlas_source_editor_build.cpp                                */

#include "tile_set_atlas_source_editor.h"
#include "tile_set_editor.h"
#include "tiles_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/control.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/tree.h"

namespace {

// Both inspectors of the editor look the same. Only the tile inspector folds its groups.
EditorInspector *make_atlas_inspector() {
	EditorInspector *inspector = heap_new(EditorInspector);
	inspector->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	inspector->set_show_categories(false, true);
	inspector->set_use_doc_hints(true);
	inspector->set_theme_type_variation("ScrollContainerSecondary");
	return inspector;
}

struct AdvancedMenuEntry {
	const char *text;
	int id;
};

} // namespace

Button *TileSetAtlasSourceEditor::_make_tool_button(const char *in_text) {
	Button *button = heap_new(Button);
	button->set_text(in_text);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_toggle_mode(true);
	return button;
}

void TileSetAtlasSourceEditor::_build_tool_row(VBoxContainer *in_column) {
	// Every tool change refreshes the panels in this order.
	using Refresh = void (TileSetAtlasSourceEditor::*)();
	const Refresh on_tool_change[] = {
		&TileSetAtlasSourceEditor::_update_fix_selected_and_hovered_tiles,
		&TileSetAtlasSourceEditor::_update_tile_id_label,
		&TileSetAtlasSourceEditor::_update_atlas_source_inspector,
		&TileSetAtlasSourceEditor::_update_tile_inspector,
		&TileSetAtlasSourceEditor::_update_tile_data_editors,
		&TileSetAtlasSourceEditor::_update_current_tile_data_editor,
		&TileSetAtlasSourceEditor::_update_atlas_view,
		&TileSetAtlasSourceEditor::_update_toolbar,
	};
	tools.group.instantiate();
	for (const Refresh handler : on_tool_change) {
		tools.group->connect(SCENE_NAME(pressed), member_callable(this, handler).unbind(1));
	}

	HBoxContainer *row = heap_new(HBoxContainer);
	in_column->add_child(row);

	// The setup button is pressed before it joins the group, so the group does not announce it yet.
	tools.setup = _make_tool_button(TTRC("Setup"));
	tools.setup->set_pressed(true);
	tools.setup->set_button_group(tools.group);
	tools.setup->set_tooltip_text(TTRC("Atlas setup. Add/Remove tiles tool (use the shift key to create big tiles, control for rectangle editing)."));
	row->add_child(tools.setup);

	tools.select = _make_tool_button(TTRC("Select"));
	tools.select->set_button_group(tools.group);
	tools.select->set_tooltip_text(TTRC("Select tiles."));
	row->add_child(tools.select);

	tools.paint = _make_tool_button(TTRC("Paint"));
	tools.paint->set_button_group(tools.group);
	row->add_child(tools.paint);
}

void TileSetAtlasSourceEditor::_build_tile_inspector(VBoxContainer *in_column) {
	tile_inspector = make_atlas_inspector();
	tile_inspector->set_use_folding(true);
	tile_inspector->connect("property_selected", member_callable(this, &TileSetAtlasSourceEditor::_inspector_property_selected));
	in_column->add_child(tile_inspector);

	no_tile_label = heap_new(Label);
	no_tile_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	no_tile_label->set_v_size_flags(SIZE_EXPAND | SIZE_SHRINK_CENTER);
	no_tile_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	no_tile_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	no_tile_label->set_text(TTRC("No tiles selected.\nSelect one or more tiles from the palette to edit its properties."));
	in_column->add_child(no_tile_label);
}

void TileSetAtlasSourceEditor::_build_palette(VBoxContainer *in_column) {
	palette.scroll = heap_new(ScrollContainer);
	palette.scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	palette.scroll->set_v_size_flags(SIZE_EXPAND_FILL);
	palette.scroll->set_theme_type_variation("ScrollContainerSecondary");
	in_column->add_child(palette.scroll);

	VBoxContainer *stack = heap_new(VBoxContainer);
	stack->set_h_size_flags(SIZE_EXPAND_FILL);
	palette.scroll->add_child(stack);

	palette.popup = heap_new(Popup);

	palette.title = heap_new(Label);
	palette.title->set_text(TTRC("Paint Properties:"));
	palette.title->set_theme_type_variation("HeaderSmall");
	stack->add_child(palette.title);

	palette.dropdown = heap_new(Button);
	palette.dropdown->connect(SCENE_NAME(draw), member_callable(this, &TileSetAtlasSourceEditor::_tile_data_editor_dropdown_button_draw));
	palette.dropdown->connect(SCENE_NAME(pressed), member_callable(this, &TileSetAtlasSourceEditor::_tile_data_editor_dropdown_button_pressed));
	stack->add_child(palette.dropdown);
	palette.dropdown->add_child(palette.popup);

	palette.tree = heap_new(Tree);
	palette.tree->set_hide_root(true);
	palette.tree->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	palette.tree->set_h_scroll_enabled(false);
	palette.tree->set_v_scroll_enabled(false);
	palette.tree->connect(SCENE_NAME(item_selected), member_callable(this, &TileSetAtlasSourceEditor::_tile_data_editors_tree_selected));
	palette.popup->add_child(palette.tree);

	palette.editor_host = heap_new(VBoxContainer);
	palette.editor_host->set_h_size_flags(SIZE_EXPAND_FILL);
	stack->add_child(palette.editor_host);
}

void TileSetAtlasSourceEditor::_build_source_inspector(VBoxContainer *in_column) {
	source_inspector = make_atlas_inspector();
	in_column->add_child(source_inspector);
}

void TileSetAtlasSourceEditor::_build_settings_row(VBoxContainer *in_column) {
	tools.settings_row = heap_new(HBoxContainer);
	in_column->add_child(tools.settings_row);

	tools.data_toolbar_host = heap_new(HBoxContainer);
	tools.settings_row->add_child(tools.data_toolbar_host);

	tools.erase = heap_new(Button);
	tools.erase->set_theme_type_variation(SCENE_NAME(FlatButton));
	tools.erase->set_toggle_mode(true);
	tools.erase->set_shortcut(ED_GET_SHORTCUT("tiles_editor/eraser"));
	tools.erase->set_shortcut_context(this);
	tools.settings_row->add_child(tools.erase);

	static const AdvancedMenuEntry ADVANCED_ENTRIES[] = {
		{ TTRC("Create Tiles in Non-Transparent Texture Regions"), ADVANCED_AUTO_CREATE_TILES },
		{ TTRC("Remove Tiles in Fully Transparent Texture Regions"), ADVANCED_AUTO_REMOVE_TILES },
		{ TTRC("Remove Tiles Outside the Texture"), ADVANCED_CLEANUP_TILES },
	};
	tools.advanced = heap_new(MenuButton);
	tools.advanced->set_flat(false);
	tools.advanced->set_theme_type_variation("FlatMenuButton");
	PopupMenu *advanced_popup = tools.advanced->get_popup();
	for (const AdvancedMenuEntry &entry : ADVANCED_ENTRIES) {
		advanced_popup->add_item(entry.text, entry.id);
	}
	advanced_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &TileSetAtlasSourceEditor::_menu_option));
	tools.settings_row->add_child(tools.advanced);

	tools.outside_warning = heap_new(TextureRect);
	tools.outside_warning->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	tools.outside_warning->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tools.outside_warning->hide();
	tools.settings_row->add_child(tools.outside_warning);

	_update_toolbar();
	_update_buttons();

	// Whatever comes after the spacer sits against the right edge.
	Control *spacer = heap_new(Control);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	tools.settings_row->add_child(spacer);

	tools.tile_id = heap_new(Label);
	tools.tile_id->set_focus_mode(FOCUS_ACCESSIBILITY);
	tools.tile_id->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	tools.settings_row->add_child(tools.tile_id);
	_update_tile_id_label();
}

void TileSetAtlasSourceEditor::_build_atlas_panel(VBoxContainer *in_column) {
	VBoxContainer *panel = heap_new(VBoxContainer);
	panel->set_h_size_flags(SIZE_EXPAND_FILL);
	panel->set_v_size_flags(SIZE_EXPAND_FILL);
	in_column->add_child(panel);

	atlas_view = heap_new(TileAtlasView);
	atlas_view->set_h_size_flags(SIZE_EXPAND_FILL);
	atlas_view->set_v_size_flags(SIZE_EXPAND_FILL);
	atlas_view->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	atlas_view->connect("transform_changed", member_callable(TilesEditorUtils::get_singleton(), &TilesEditorUtils::set_atlas_view_transform));
	atlas_view->connect("transform_changed", member_callable(this, &TileSetAtlasSourceEditor::_tile_atlas_view_transform_changed).unbind(2));
	panel->add_child(atlas_view);

	help_label = heap_new(Label);
	help_label->set_focus_mode(FOCUS_ACCESSIBILITY);
	help_label->set_mouse_filter(MOUSE_FILTER_IGNORE);
	help_label->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	help_label->set_vertical_alignment(VERTICAL_ALIGNMENT_BOTTOM);
	help_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	help_label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	atlas_view->add_child(help_label);

	_build_popup_menus();
	_build_atlas_overlays();
	_build_alternatives_overlays();
}

void TileSetAtlasSourceEditor::_build_popup_menus() {
	const auto make_menu = [this]() {
		PopupMenu *menu = heap_new(PopupMenu);
		menu->connect(SCENE_NAME(id_pressed), member_callable(this, &TileSetAtlasSourceEditor::_menu_option));
		return menu;
	};

	menus.base_tile = make_menu();
	menus.base_tile->add_shortcut(ED_GET_SHORTCUT("tiles_editor/delete"), TILE_DELETE);
	menus.base_tile->add_item(TTRC("Create an Alternative Tile"), TILE_CREATE_ALTERNATIVE);
	atlas_view->add_child(menus.base_tile);

	menus.empty_cell = make_menu();
	menus.empty_cell->add_item(TTRC("Create a Tile"), TILE_CREATE);
	atlas_view->add_child(menus.empty_cell);

	menus.alternative = make_menu();
	menus.alternative->add_shortcut(ED_GET_SHORTCUT("tiles_editor/delete"), TILE_DELETE);
	atlas_view->add_child(menus.alternative);
}

void TileSetAtlasSourceEditor::_build_atlas_overlays() {
	atlas_overlay.scaled = heap_new(TileAtlasControl(this));
	atlas_overlay.scaled->connect(SCENE_NAME(draw), member_callable(this, &TileSetAtlasSourceEditor::_tile_atlas_control_draw));
	atlas_overlay.scaled->connect(SCENE_NAME(mouse_exited), member_callable(this, &TileSetAtlasSourceEditor::_tile_atlas_control_mouse_exited));
	atlas_overlay.scaled->connect(SCENE_NAME(gui_input), member_callable(this, &TileSetAtlasSourceEditor::_tile_atlas_control_gui_input));
	atlas_view->add_control_over_atlas_tiles(atlas_overlay.scaled);

	atlas_overlay.unscaled = heap_new(Control);
	atlas_overlay.unscaled->connect(SCENE_NAME(draw), member_callable(this, &TileSetAtlasSourceEditor::_tile_atlas_control_unscaled_draw));
	atlas_view->add_control_over_atlas_tiles(atlas_overlay.unscaled, false);
	atlas_overlay.unscaled->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
}

void TileSetAtlasSourceEditor::_build_alternatives_overlays() {
	alternatives_overlay.scaled = heap_new(Control);
	alternatives_overlay.scaled->connect(SCENE_NAME(draw), member_callable(this, &TileSetAtlasSourceEditor::_tile_alternatives_control_draw));
	alternatives_overlay.scaled->connect(SCENE_NAME(mouse_exited), member_callable(this, &TileSetAtlasSourceEditor::_tile_alternatives_control_mouse_exited));
	alternatives_overlay.scaled->connect(SCENE_NAME(gui_input), member_callable(this, &TileSetAtlasSourceEditor::_tile_alternatives_control_gui_input));
	atlas_view->add_control_over_alternative_tiles(alternatives_overlay.scaled);

	alternatives_overlay.unscaled = heap_new(Control);
	alternatives_overlay.unscaled->connect(SCENE_NAME(draw), member_callable(this, &TileSetAtlasSourceEditor::_tile_alternatives_control_unscaled_draw));
	atlas_view->add_control_over_alternative_tiles(alternatives_overlay.unscaled, false);
	alternatives_overlay.unscaled->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
}

void TileSetAtlasSourceEditor::_build_confirm_dialog() {
	confirm_auto_create = heap_new(AcceptDialog);
	confirm_auto_create->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	confirm_auto_create->set_title(TTRC("Auto Create Tiles in Non-Transparent Texture Regions?"));
	confirm_auto_create->set_text(TTRC("The atlas's texture was modified.\nWould you like to automatically create tiles in the atlas?"));
	confirm_auto_create->set_ok_button_text(TTRC("Yes"));
	confirm_auto_create->add_cancel_button()->set_text(TTRC("No"));
	confirm_auto_create->connect(SCENE_NAME(confirmed), member_callable(this, &TileSetAtlasSourceEditor::_auto_create_tiles));
	confirm_auto_create->connect("canceled", member_callable(this, &TileSetAtlasSourceEditor::_cancel_auto_create_tiles));
	add_child(confirm_auto_create);
}
