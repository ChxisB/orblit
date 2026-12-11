/**************************************************************************/
/*  tile_map_layer_editor_terrains_panel.cpp                              */

#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_widgets.h"

#include "core/object/callable_mp.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/split_container.h"

namespace {
using TileMapLayerEditorWidgets::fill_parent;
using TileMapLayerEditorWidgets::make_flat_button;
using TileMapLayerEditorWidgets::read_terrain_ids;

using PatternCache = LocalVector<LocalVector<RBSet<TileSet::TerrainsPattern>>>;

// Files the pattern under the terrain it uses. A terrain that does not exist is left out.
void add_pattern_to_terrain(PatternCache &io_cache, int in_terrain_set, int in_terrain, const TileSet::TerrainsPattern &in_pattern) {
	if (in_terrain >= 0 && in_terrain < (int)io_cache[in_terrain_set].size()) {
		io_cache[in_terrain_set][in_terrain].insert(in_pattern);
	}
}

// False when the tile names a terrain set that the tile set does not have.
bool cache_tile_terrains(const Ref<TileSet> &in_tile_set, const TileData *in_tile_data, PatternCache &io_cache) {
	const int terrain_set = in_tile_data->get_terrain_set();
	if (terrain_set < 0) {
		return true;
	}
	RETURN_VALUE_IF_BAD_INDEX(terrain_set, (int)io_cache.size(), false);

	const TileSet::TerrainsPattern pattern = in_tile_data->get_terrains_pattern();
	add_pattern_to_terrain(io_cache, terrain_set, pattern.get_terrain(), pattern);
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		const TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
		if (in_tile_set->is_valid_terrain_peering_bit(terrain_set, bit)) {
			add_pattern_to_terrain(io_cache, terrain_set, pattern.get_terrain_peering_bit(bit), pattern);
		}
	}
	return true;
}

bool cache_atlas_terrains(const Ref<TileSet> &in_tile_set, const Ref<TileSetAtlasSource> &in_atlas_source, PatternCache &io_cache) {
	for (int tile_index = 0; tile_index < in_atlas_source->get_tiles_count(); tile_index++) {
		const Vector2i tile_id = in_atlas_source->get_tile_id(tile_index);
		for (int alternative_index = 0; alternative_index < in_atlas_source->get_alternative_tiles_count(tile_id); alternative_index++) {
			const int alternative_id = in_atlas_source->get_alternative_tile_id(tile_id, alternative_index);
			if (!cache_tile_terrains(in_tile_set, in_atlas_source->get_tile_data(tile_id, alternative_id), io_cache)) {
				return false;
			}
		}
	}
	return true;
}

// Adds the heading of a terrain set with the way its terrains match.
TreeItem *add_terrain_set_heading(Tree *in_tree, Control *in_theme_source, const Ref<TileSet> &in_tile_set, int in_terrain_set) {
	TreeItem *heading = in_tree->create_item();
	String matches;
	const TileSet::TerrainMode mode = in_tile_set->get_terrain_set_mode(in_terrain_set);
	if (mode == TileSet::TERRAIN_MODE_MATCH_CORNERS_AND_SIDES) {
		heading->set_icon(0, in_theme_source->get_editor_theme_icon(CACHED_NAME("TerrainMatchCornersAndSides")));
		matches = String(TTR("Matches Corners and Sides"));
	} else if (mode == TileSet::TERRAIN_MODE_MATCH_CORNERS) {
		heading->set_icon(0, in_theme_source->get_editor_theme_icon(CACHED_NAME("TerrainMatchCorners")));
		matches = String(TTR("Matches Corners Only"));
	} else {
		heading->set_icon(0, in_theme_source->get_editor_theme_icon(CACHED_NAME("TerrainMatchSides")));
		matches = String(TTR("Matches Sides Only"));
	}
	heading->set_text(0, vformat(TTR("Terrain Set %d (%s)"), in_terrain_set, matches));
	heading->set_selectable(0, false);
	return heading;
}

// How many sides and corners of the pattern belong to the terrain.
int count_terrain_bits(const Ref<TileSet> &in_tile_set, int in_terrain_set, int in_terrain_id, const TileSet::TerrainsPattern &in_pattern) {
	int count = 0;
	for (int i = 0; i < TileSet::CELL_NEIGHBOR_MAX; i++) {
		const TileSet::CellNeighbor bit = TileSet::CellNeighbor(i);
		if (in_tile_set->is_valid_terrain_peering_bit(in_terrain_set, bit) && in_pattern.get_terrain_peering_bit(bit) == in_terrain_id) {
			count++;
		}
	}
	return count;
}

struct PatternIcon {
	Ref<Texture2D> texture;
	Rect2 region;
	bool transpose = false;
};

// The icon of the most likely tile that has the pattern.
PatternIcon pattern_icon(const Ref<TileSet> &in_tile_set, int in_terrain_set, const TileSet::TerrainsPattern &in_pattern) {
	PatternIcon best;
	double max_probability = -1.0;
	for (const TileMapCell &cell : in_tile_set->get_tiles_for_terrains_pattern(in_terrain_set, in_pattern)) {
		Ref<TileSetAtlasSource> atlas_source = in_tile_set->get_source(cell.source_id);
		if (atlas_source.is_null()) {
			continue;
		}
		TileData *tile_data = atlas_source->get_tile_data(cell.get_atlas_coords(), cell.alternative_tile);
		if (!(tile_data->get_probability() > max_probability)) {
			continue;
		}
		best.texture = atlas_source->get_texture();
		best.region = atlas_source->get_tile_texture_region(cell.get_atlas_coords());
		best.region.size.x *= tile_data->get_flip_h() ? -1 : 1;
		best.region.size.y *= tile_data->get_flip_v() ? -1 : 1;
		best.transpose = tile_data->get_transpose();
		max_probability = tile_data->get_probability();
	}
	return best;
}
} // namespace

void TileMapLayerEditorTerrainsPlugin::_prune_last_selected_terrain_cache() {
	LocalVector<ObjectID> stale_ids;
	for (const KeyValue<ObjectID, Vector2i> &cached : last_selected_terrain_by_layer) {
		if (ObjectRegistry::get_instance(cached.key) == nullptr) {
			stale_ids.push_back(cached.key);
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

	for (TreeItem *item = terrains_tree->get_root()->get_first_child(); item; item = item->get_next_in_tree()) {
		int terrain_set = 0;
		int terrain_id = 0;
		if (read_terrain_ids(item, terrain_set, terrain_id) && terrain_set == cached->x && terrain_id == cached->y) {
			item->select(0);
			break;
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
	tabs.push_back({ { tilemap_tiles_tools_buttons, tools_settings }, wide_toolbar, main_box_container });
	return tabs;
}

void TileMapLayerEditorTerrainsPlugin::_mouse_exited_viewport() {
	has_mouse = false;
	CanvasItemEditor::get_singleton()->update_viewport();
}

void TileMapLayerEditorTerrainsPlugin::_update_selection() {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	selected_terrain_set = -1;
	selected_terrains_pattern = TileSet::TerrainsPattern();

	TreeItem *selected_item = terrains_tree->get_selected();
	if (!selected_item || !selected_item->get_metadata(0)) {
		return;
	}
	Dictionary item_meta = selected_item->get_metadata(0);
	selected_terrain_set = item_meta["terrain_set"];
	selected_terrain = item_meta["terrain_id"];

	if (erase_button->is_pressed()) {
		selected_type = SELECTED_TYPE_PATTERN;
		selected_terrains_pattern = TileSet::TerrainsPattern(*edited.tile_set, selected_terrain_set);
		return;
	}
	if (!terrains_tile_list->is_anything_selected()) {
		return;
	}

	item_meta = terrains_tile_list->get_item_metadata(terrains_tile_list->get_selected_items()[0]);
	const int type = item_meta["type"];
	if (type == SELECTED_TYPE_CONNECT || type == SELECTED_TYPE_PATH) {
		selected_type = SelectedType(type);
	} else if (type == SELECTED_TYPE_PATTERN) {
		selected_type = SELECTED_TYPE_PATTERN;
		selected_terrains_pattern = TileSet::TerrainsPattern(*edited.tile_set, selected_terrain_set);
		selected_terrains_pattern.from_array(item_meta["terrains_pattern"]);
	} else {
		RETURN_AFTER_ERROR();
	}
}

void TileMapLayerEditorTerrainsPlugin::_update_terrains_cache() {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}
	const Ref<TileSet> &tile_set = edited.tile_set;

	per_terrain_terrains_patterns.resize(tile_set->get_terrain_sets_count());
	for (int i = 0; i < tile_set->get_terrain_sets_count(); i++) {
		per_terrain_terrains_patterns[i].resize(tile_set->get_terrains_count(i));
		for (RBSet<TileSet::TerrainsPattern> &patterns : per_terrain_terrains_patterns[i]) {
			patterns.clear();
		}
	}

	for (int source_index = 0; source_index < tile_set->get_source_count(); source_index++) {
		Ref<TileSetAtlasSource> atlas_source = tile_set->get_source(tile_set->get_source_id(source_index));
		if (atlas_source.is_valid() && !cache_atlas_terrains(tile_set, atlas_source, per_terrain_terrains_patterns)) {
			return;
		}
	}
}

void TileMapLayerEditorTerrainsPlugin::_update_terrains_tree() {
	terrains_tree->clear();
	terrains_tree->create_item();

	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	const Vector<Vector<Ref<Texture2D>>> icons = edited.tile_set->generate_terrains_icons(Size2(16, 16) * EDSCALE);
	for (int terrain_set = 0; terrain_set < edited.tile_set->get_terrain_sets_count(); terrain_set++) {
		TreeItem *heading = add_terrain_set_heading(terrains_tree, main_box_container, edited.tile_set, terrain_set);
		for (int terrain = 0; terrain < edited.tile_set->get_terrains_count(terrain_set); terrain++) {
			TreeItem *item = terrains_tree->create_item(heading);
			item->set_text(0, edited.tile_set->get_terrain_name(terrain_set, terrain));
			item->set_icon_max_width(0, 32 * EDSCALE);
			item->set_icon(0, icons[terrain_set][terrain]);

			Dictionary item_meta;
			item_meta["terrain_set"] = terrain_set;
			item_meta["terrain_id"] = terrain;
			item->set_metadata(0, item_meta);
		}
	}
}

void TileMapLayerEditorTerrainsPlugin::_add_mode_item(const Ref<Texture2D> &in_icon, const String &in_tooltip, SelectedType in_type) {
	const int item_index = terrains_tile_list->add_icon_item(in_icon);
	terrains_tile_list->set_item_tooltip(item_index, in_tooltip);
	Dictionary item_meta;
	item_meta["type"] = in_type;
	terrains_tile_list->set_item_metadata(item_index, item_meta);
}

void TileMapLayerEditorTerrainsPlugin::_add_pattern_items(const Ref<TileSet> &in_tile_set, int in_terrain_set, int in_terrain_id) {
	// Patterns with more sides and corners of the terrain come first.
	RBMap<int, RBSet<TileSet::TerrainsPattern>> by_bit_count;
	for (const TileSet::TerrainsPattern &pattern : per_terrain_terrains_patterns[in_terrain_set][in_terrain_id]) {
		by_bit_count[count_terrain_bits(in_tile_set, in_terrain_set, in_terrain_id, pattern)].insert(pattern);
	}

	for (RBMap<int, RBSet<TileSet::TerrainsPattern>>::Element *group = by_bit_count.back(); group; group = group->prev()) {
		for (const TileSet::TerrainsPattern &pattern : group->get()) {
			const PatternIcon icon = pattern_icon(in_tile_set, in_terrain_set, pattern);
			const int item_index = terrains_tile_list->add_item("");
			terrains_tile_list->set_item_icon(item_index, icon.texture);
			terrains_tile_list->set_item_icon_region(item_index, icon.region);
			terrains_tile_list->set_item_icon_transposed(item_index, icon.transpose);

			Dictionary item_meta;
			item_meta["type"] = SELECTED_TYPE_PATTERN;
			item_meta["terrains_pattern"] = pattern.as_array();
			terrains_tile_list->set_item_metadata(item_index, item_meta);
		}
	}
}

void TileMapLayerEditorTerrainsPlugin::_update_tiles_list() {
	terrains_tile_list->clear();

	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	TreeItem *selected_item = terrains_tree->get_selected();
	if (!selected_item || !selected_item->get_metadata(0)) {
		return;
	}
	int terrain_set = 0;
	int terrain_id = 0;
	read_terrain_ids(selected_item, terrain_set, terrain_id);
	last_selected_terrain_by_layer[edited_tile_map_layer_id] = Vector2i(terrain_set, terrain_id);
	RETURN_IF_BAD_INDEX(terrain_set, edited.tile_set->get_terrain_sets_count());
	RETURN_IF_BAD_INDEX(terrain_id, edited.tile_set->get_terrains_count(terrain_set));

	_add_mode_item(main_box_container->get_editor_theme_icon(CACHED_NAME("TerrainConnect")), TTRC("Connect mode: paints a terrain, then connects it with the surrounding tiles with the same terrain."), SELECTED_TYPE_CONNECT);
	_add_mode_item(main_box_container->get_editor_theme_icon(CACHED_NAME("TerrainPath")), TTRC("Path mode: paints a terrain, then connects it to the previous tile painted within the same stroke."), SELECTED_TYPE_PATH);
	_add_pattern_items(edited.tile_set, terrain_set, terrain_id);
	if (terrains_tile_list->get_item_count() > 0) {
		terrains_tile_list->select(0);
	}
}

void TileMapLayerEditorTerrainsPlugin::_update_theme() {
	const std::initializer_list<std::pair<Button *, const char *>> icons = {
		{ paint_tool_button, "Edit" },
		{ line_tool_button, "Line" },
		{ rect_tool_button, "Rectangle" },
		{ bucket_tool_button, "Bucket" },
		{ picker_button, "ColorPick" },
		{ erase_button, "Eraser" },
	};
	for (const auto &icon : icons) {
		icon.first->set_button_icon(main_box_container->get_editor_theme_icon(icon.second));
	}
	_update_tiles_list();
}

void TileMapLayerEditorTerrainsPlugin::_update_translation() {
	_update_terrains_tree();
}

void TileMapLayerEditorTerrainsPlugin::edit(ObjectID in_edited_tile_map_layer_id) {
	_stop_dragging(); // Avoids staying in a wrong drag state.

	if (edited_tile_map_layer_id != in_edited_tile_map_layer_id) {
		edited_tile_map_layer_id = in_edited_tile_map_layer_id;
		_update_terrains_cache();
		_update_terrains_tree();
		_update_tiles_list();
	}
}

void TileMapLayerEditorTerrainsPlugin::update_layout(EditorDock::DockLayout in_layout, int in_slot) {
	const bool is_vertical = (in_layout == EditorDock::DockLayout::DOCK_LAYOUT_VERTICAL);
	main_box_container->set_vertical(is_vertical);
	tilemap_tab_terrains->move_child(terrains_tree, is_vertical ? 1 : 0);
	tilemap_tab_terrains->set_vertical(is_vertical);

	tilemap_tiles_tools_buttons->set_vertical(is_vertical);
	tools_settings->set_vertical(is_vertical);
	tools_settings_vsep->set_vertical(is_vertical);

	wide_toolbar->set_visible(is_vertical);
	bucket_contiguous_checkbox->reparent(is_vertical ? wide_toolbar : tools_settings);
}

TileMapLayerEditorTerrainsPlugin::TileMapLayerEditorTerrainsPlugin() {
	wide_toolbar = heap_new(HBoxContainer);
	_build_terrain_panel();
	_build_toolbar();
	_update_translation();
}

void TileMapLayerEditorTerrainsPlugin::_build_terrain_panel() {
	main_box_container = heap_new(BoxContainer);
	main_box_container->set_vertical(true);
	// The toolbar is built before its parents exist, so a theme update can reach controls that are missing yet.
	// It needs its own control that handles the notification.
	main_box_container->connect(SCENE_NAME(theme_changed), member_callable(this, &TileMapLayerEditorTerrainsPlugin::_update_theme));
	main_box_container->set_name(TTRC("Terrains"));

	tilemap_tab_terrains = fill_parent(heap_new(SplitContainer));
	tilemap_tab_terrains->set_vertical(false);
	main_box_container->add_child(tilemap_tab_terrains);

	terrains_tree = fill_parent(heap_new(Tree));
	terrains_tree->set_stretch_ratio(0.25);
	terrains_tree->set_custom_minimum_size(Size2(70, 0) * EDSCALE);
	terrains_tree->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
	terrains_tree->set_hide_root(true);
	terrains_tree->set_theme_type_variation("TreeSecondary");
	terrains_tree->connect(SCENE_NAME(item_selected), member_callable(this, &TileMapLayerEditorTerrainsPlugin::_update_tiles_list));
	tilemap_tab_terrains->add_child(terrains_tree);

	terrains_tile_list = fill_parent(heap_new(ItemList));
	terrains_tile_list->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	terrains_tile_list->set_max_columns(0);
	terrains_tile_list->set_same_column_width(true);
	terrains_tile_list->set_fixed_icon_size(Size2(32, 32) * EDSCALE);
	terrains_tile_list->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
	terrains_tile_list->set_theme_type_variation("ItemListSecondary");
	tilemap_tab_terrains->add_child(terrains_tile_list);
}

Button *TileMapLayerEditorTerrainsPlugin::_add_tool_button(const Ref<Shortcut> &in_shortcut, const String &in_name) {
	Button *button = make_flat_button(in_shortcut, in_name, true);
	button->set_button_group(tool_buttons_group);
	button->connect(SCENE_NAME(pressed), member_callable(this, &TileMapLayerEditorTerrainsPlugin::_update_toolbar));
	tilemap_tiles_tools_buttons->add_child(button);
	viewport_shortcut_buttons.push_back(button);
	return button;
}

Button *TileMapLayerEditorTerrainsPlugin::_add_setting_toggle(const Ref<Shortcut> &in_shortcut, const String &in_name) {
	Button *button = make_flat_button(in_shortcut, in_name, true);
	button->connect(SCENE_NAME(pressed), member_callable(CanvasItemEditor::get_singleton(), &CanvasItemEditor::update_viewport));
	tools_settings->add_child(button);
	viewport_shortcut_buttons.push_back(button);
	return button;
}

void TileMapLayerEditorTerrainsPlugin::_build_toolbar() {
	tilemap_tiles_tools_buttons = heap_new(BoxContainer);
	tool_buttons_group.instantiate();

	paint_tool_button = _add_tool_button(ED_GET_SHORTCUT("tiles_editor/paint_tool"), TTRC("Paint Tool"));
	paint_tool_button->set_pressed(true);
	line_tool_button = _add_tool_button(ED_GET_SHORTCUT("tiles_editor/line_tool"), TTRC("Line Tool"));
	rect_tool_button = _add_tool_button(ED_GET_SHORTCUT("tiles_editor/rect_tool"), TTRC("Rect Tool"));
	bucket_tool_button = _add_tool_button(ED_GET_SHORTCUT("tiles_editor/bucket_tool"), TTRC("Bucket Tool"));

	tools_settings = heap_new(BoxContainer);
	tools_settings_vsep = heap_new(SwitchSeparator);
	tools_settings_vsep->set_vertical(false);
	tools_settings->add_child(tools_settings_vsep);

	picker_button = _add_setting_toggle(ED_GET_SHORTCUT("tiles_editor/picker"), TTRC("Pick"));
	erase_button = _add_setting_toggle(ED_GET_SHORTCUT("tiles_editor/eraser"), TTRC("Erase"));

	bucket_contiguous_checkbox = heap_new(CheckBox);
	bucket_contiguous_checkbox->set_flat(true);
	bucket_contiguous_checkbox->set_text(TTRC("Contiguous"));
	bucket_contiguous_checkbox->set_pressed(true);
	bucket_contiguous_checkbox->hide();
	tools_settings->add_child(bucket_contiguous_checkbox);
}
