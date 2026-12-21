/**************************************************************************/
/*  tile_map_layer_editor_tiles_build.cpp                                 */

#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_widgets.h"
#include "tiles_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/os/keyboard.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/popup_menu.h"

namespace {
using TileMapLayerEditorWidgets::fill_parent;
using TileMapLayerEditorWidgets::make_flat_button;
using TileMapLayerEditorWidgets::make_notice_label;

constexpr int PATTERN_THUMBNAIL_SIZE = 64;
} // namespace

TileMapLayerEditorTilesPlugin::TileMapLayerEditorTilesPlugin() {
	CanvasItemEditor::get_singleton()->get_viewport_control()->connect(SCENE_NAME(mouse_exited), member_callable(this, &TileMapLayerEditorTilesPlugin::_mouse_exited_viewport));

	tile_map_clipboard.instantiate();
	selection_pattern.instantiate();
	erase_pattern.instantiate();
	erase_pattern->set_cell(Vector2i(0, 0), TileSet::INVALID_SOURCE, TileSetSource::INVALID_ATLAS_COORDS, TileSetSource::INVALID_TILE_ALTERNATIVE);

	wide_toolbar = heap_new(HBoxContainer);
	_build_tool_buttons();
	_build_tool_settings();
	_build_scatter_controls();
	_on_random_tile_checkbox_toggled(false);

	paint_tool_button->set_pressed(true);
	_update_toolbar();

	_build_tiles_panel();
	_build_patterns_panel();

	_update_source_display();
	_update_translation();
}

Button *TileMapLayerEditorTilesPlugin::_add_tool_button(const Ref<Shortcut> &in_shortcut, const String &in_name) {
	Button *button = make_flat_button(in_shortcut, in_name, true);
	button->set_button_group(tool_buttons_group);
	button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_update_toolbar));
	tilemap_tiles_tools_buttons->add_child(button);
	viewport_shortcut_buttons.push_back(button);
	return button;
}

Button *TileMapLayerEditorTilesPlugin::_add_setting_toggle(const Ref<Shortcut> &in_shortcut, const String &in_tooltip, const String &in_name) {
	Button *button = make_flat_button(in_shortcut, in_name, true);
	button->set_tooltip_text(in_tooltip);
	button->connect(SCENE_NAME(pressed), member_callable(CanvasItemEditor::get_singleton(), &CanvasItemEditor::update_viewport));
	tools_settings->add_child(button);
	viewport_shortcut_buttons.push_back(button);
	return button;
}

Button *TileMapLayerEditorTilesPlugin::_add_transform_button(const Ref<Shortcut> &in_shortcut, TileTransformType in_type, const String &in_name) {
	Button *button = make_flat_button(in_shortcut, in_name, false);
	transform_toolbar->add_child(button);
	button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_apply_transform).bind(in_type));
	viewport_shortcut_buttons.push_back(button);
	return button;
}

void TileMapLayerEditorTilesPlugin::_build_tool_buttons() {
	tilemap_tiles_tools_buttons = heap_new(BoxContainer);
	tool_buttons_group.instantiate();

	select_tool_button = _add_tool_button(ED_SHORTCUT("tiles_editor/selection_tool", TTRC("Selection Tool"), Key::S), TTRC("Selection Tool"));
	paint_tool_button = _add_tool_button(ED_GET_SHORTCUT("tiles_editor/paint_tool"), TTRC("Paint Tool"));
	paint_tool_button->set_tooltip_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	// TRANSLATORS: This refers to the line tool in the tilemap editor.
	line_tool_button = _add_tool_button(ED_GET_SHORTCUT("tiles_editor/line_tool"), TTRC("Line Tool"));
	rect_tool_button = _add_tool_button(ED_GET_SHORTCUT("tiles_editor/rect_tool"), TTRC("Rect Tool"));
	bucket_tool_button = _add_tool_button(ED_GET_SHORTCUT("tiles_editor/bucket_tool"), TTRC("Bucket Tool"));
}

void TileMapLayerEditorTilesPlugin::_build_tool_settings() {
	tools_settings = heap_new(BoxContainer);
	tools_settings_vsep = heap_new(SwitchSeparator);
	tools_settings_vsep->set_vertical(false);

	picker_button = _add_setting_toggle(ED_GET_SHORTCUT("tiles_editor/picker"), vformat(TTRC("Alternatively hold %s with other tools to pick tile."), keycode_get_string(Key::CMD_OR_CTRL)), TTRC("Pick"));
	erase_button = _add_setting_toggle(ED_GET_SHORTCUT("tiles_editor/eraser"), TTRC("Alternatively use RMB to erase tiles."), TTRC("Erase"));

	transform_toolbar = heap_new(BoxContainer);
	tools_settings->add_child(transform_toolbar);
	transform_separator = heap_new(SwitchSeparator);
	transform_separator->set_vertical(false);
	transform_toolbar->add_child(transform_separator);

	transform_button_rotate_left = _add_transform_button(ED_SHORTCUT("tiles_editor/rotate_tile_left", TTRC("Rotate Tile Left"), Key::Z), TRANSFORM_ROTATE_LEFT, TTRC("Rotate Tile Left"));
	transform_button_rotate_right = _add_transform_button(ED_SHORTCUT("tiles_editor/rotate_tile_right", TTRC("Rotate Tile Right"), Key::X), TRANSFORM_ROTATE_RIGHT, TTRC("Rotate Tile Right"));
	transform_button_flip_h = _add_transform_button(ED_SHORTCUT("tiles_editor/flip_tile_horizontal", TTRC("Flip Tile Horizontally"), Key::C), TRANSFORM_FLIP_H, TTRC("Flip Tile Horizontally"));
	transform_button_flip_v = _add_transform_button(ED_SHORTCUT("tiles_editor/flip_tile_vertical", TTRC("Flip Tile Vertically"), Key::V), TRANSFORM_FLIP_V, TTRC("Flip Tile Vertically"));

	bucket_contiguous_checkbox = heap_new(CheckBox);
	bucket_contiguous_checkbox->set_flat(true);
	bucket_contiguous_checkbox->set_text(TTRC("Contiguous"));
	bucket_contiguous_checkbox->set_pressed(true);
	bucket_contiguous_checkbox->hide();
	tools_settings->add_child(bucket_contiguous_checkbox);

	random_tile_toggle = heap_new(Button);
	random_tile_toggle->set_theme_type_variation(SCENE_NAME(FlatButton));
	random_tile_toggle->set_toggle_mode(true);
	random_tile_toggle->set_tooltip_text(TTRC("Place Random Tile"));
	random_tile_toggle->connect(SCENE_NAME(toggled), member_callable(this, &TileMapLayerEditorTilesPlugin::_on_random_tile_checkbox_toggled));
	tools_settings->add_child(random_tile_toggle);
}

void TileMapLayerEditorTilesPlugin::_build_scatter_controls() {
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
}

void TileMapLayerEditorTilesPlugin::_build_tiles_panel() {
	tiles_bottom_panel = heap_new(VBoxContainer);
	// The toolbar is built before its parents exist, so a theme update can reach controls that are missing yet.
	// It needs its own control that handles the notification.
	tiles_bottom_panel->connect(SCENE_NAME(theme_changed), member_callable(this, &TileMapLayerEditorTilesPlugin::_update_theme));
	tiles_bottom_panel->connect(SCENE_NAME(visibility_changed), member_callable(this, &TileMapLayerEditorTilesPlugin::_stop_dragging));
	tiles_bottom_panel->connect(SCENE_NAME(visibility_changed), member_callable(this, &TileMapLayerEditorTilesPlugin::_tab_changed));
	tiles_bottom_panel->set_name(TTRC("Tiles"));

	missing_source_label = make_notice_label(TTRC("This TileMap's TileSet has no Tile Source configured. Go to the TileSet bottom panel to add one."));
	missing_source_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	tiles_bottom_panel->add_child(missing_source_label);

	atlas_sources_split_container = fill_parent(heap_new(SplitContainer));
	atlas_sources_split_container->set_vertical(false);
	tiles_bottom_panel->add_child(atlas_sources_split_container);

	split_container_left_side = fill_parent(heap_new(BoxContainer));
	split_container_left_side->set_vertical(true);
	split_container_left_side->set_stretch_ratio(0.25);
	split_container_left_side->set_custom_minimum_size(Size2(70, 0) * EDSCALE);
	atlas_sources_split_container->add_child(split_container_left_side);

	_build_source_sort_button();
	_build_sources_list();
	_build_atlas_controls();
	_build_scene_list();

	invalid_source_label = make_notice_label(TTRC("Invalid source selected."));
	atlas_sources_split_container->add_child(invalid_source_label);
}

void TileMapLayerEditorTilesPlugin::_build_source_sort_button() {
	source_sort_button = heap_new(MenuButton);
	source_sort_button->set_flat(false);
	source_sort_button->set_theme_type_variation("FlatMenuButton");
	source_sort_button->set_tooltip_text(TTRC("Sort sources"));
	source_sort_button->set_h_size_flags(Control::SIZE_SHRINK_END);
	source_sort_button->set_v_size_flags(Control::SIZE_SHRINK_END);

	PopupMenu *menu = source_sort_button->get_popup();
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &TileMapLayerEditorTilesPlugin::_set_source_sort));
	menu->add_radio_check_item(TTRC("Sort by ID (Ascending)"), TilesEditorUtils::SOURCE_SORT_ID);
	menu->add_radio_check_item(TTRC("Sort by ID (Descending)"), TilesEditorUtils::SOURCE_SORT_ID_REVERSE);
	menu->add_radio_check_item(TTRC("Sort by Name (Ascending)"), TilesEditorUtils::SOURCE_SORT_NAME);
	menu->add_radio_check_item(TTRC("Sort by Name (Descending)"), TilesEditorUtils::SOURCE_SORT_NAME_REVERSE);
	menu->set_item_checked(TilesEditorUtils::SOURCE_SORT_ID, true);
}

void TileMapLayerEditorTilesPlugin::_build_sources_list() {
	TilesEditorUtils *utils = TilesEditorUtils::get_singleton();
	sources_list = heap_new(TileSetSourceItemList);
	sources_list->connect(SCENE_NAME(item_selected), member_callable(this, &TileMapLayerEditorTilesPlugin::_update_source_display).unbind(1));
	sources_list->connect(SCENE_NAME(item_selected), member_callable(utils, &TilesEditorUtils::set_sources_lists_current));
	sources_list->connect("item_activated", member_callable(utils, &TilesEditorUtils::display_tile_set_editor_panel).unbind(1));
	sources_list->connect(SCENE_NAME(visibility_changed), member_callable(utils, &TilesEditorUtils::synchronize_sources_list).bind(sources_list, source_sort_button));
	sources_list->connect("sort_request", member_callable(this, &TileMapLayerEditorTilesPlugin::_update_tile_set_sources_list));
	split_container_left_side->add_child(sources_list);
	split_container_left_side->add_child(source_sort_button);
}

void TileMapLayerEditorTilesPlugin::_build_atlas_controls() {
	tile_atlas_view = fill_parent(heap_new(TileAtlasView));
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
}

void TileMapLayerEditorTilesPlugin::_build_scene_list() {
	scene_tiles_list = fill_parent(heap_new(ItemList));
	scene_tiles_list->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	scene_tiles_list->set_select_mode(ItemList::SELECT_MULTI);
	scene_tiles_list->connect("multi_selected", member_callable(this, &TileMapLayerEditorTilesPlugin::_scenes_list_multi_selected));
	scene_tiles_list->connect("empty_clicked", member_callable(this, &TileMapLayerEditorTilesPlugin::_scenes_list_lmb_empty_clicked));
	scene_tiles_list->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
	atlas_sources_split_container->add_child(scene_tiles_list);
}

void TileMapLayerEditorTilesPlugin::_build_patterns_panel() {
	patterns_mc = heap_new(MarginContainer);
	patterns_mc->set_name(TTRC("Patterns"));
	patterns_mc->connect(SCENE_NAME(visibility_changed), member_callable(this, &TileMapLayerEditorTilesPlugin::_tab_changed));

	patterns_item_list = heap_new(ItemList);
	patterns_item_list->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	patterns_item_list->set_max_columns(0);
	patterns_item_list->set_icon_mode(ItemList::ICON_MODE_TOP);
	patterns_item_list->set_fixed_column_width(PATTERN_THUMBNAIL_SIZE * 3 / 2);
	patterns_item_list->set_max_text_lines(2);
	patterns_item_list->set_fixed_icon_size(Size2(PATTERN_THUMBNAIL_SIZE, PATTERN_THUMBNAIL_SIZE));
	patterns_item_list->set_scroll_hint_mode(ItemList::SCROLL_HINT_MODE_BOTH);
	patterns_item_list->connect(SCENE_NAME(gui_input), member_callable(this, &TileMapLayerEditorTilesPlugin::_patterns_item_list_gui_input));
	const Callable pattern_selected = member_callable(this, &TileMapLayerEditorTilesPlugin::_update_selection_pattern_from_tileset_pattern_selection).unbind(1);
	patterns_item_list->connect(SCENE_NAME(item_selected), pattern_selected);
	patterns_item_list->connect("item_activated", pattern_selected);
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
}
