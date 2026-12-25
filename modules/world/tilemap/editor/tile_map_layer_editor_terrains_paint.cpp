/**************************************************************************/
/*  tile_map_layer_editor_terrains_paint.cpp                              */

#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_cells.h"
#include "tile_map_layer_editor_rules.h"
#include "tile_map_layer_editor_widgets.h"

#include "editor/scene/canvas_item_editor_plugin.h"

namespace {
namespace Cells = TileMapLayerEditorCells;
namespace Rules = TileMapLayerEditorRules;
using TileMapLayerEditorWidgets::read_terrain_ids;

using CellMap = HashMap<Vector2i, TileMapCell>;

// The tile data of a cell, or null for a missing tile and for tiles that do not come from an atlas.
TileData *atlas_tile_data(const Ref<TileSet> &in_tile_set, const TileMapCell &in_cell) {
	Ref<TileSetAtlasSource> atlas_source = in_tile_set->get_source(in_cell.source_id);
	return atlas_source.is_valid() ? atlas_source->get_tile_data(in_cell.get_atlas_coords(), in_cell.alternative_tile) : nullptr;
}

// The terrain pattern a cell has, or an empty pattern of the set when it has none from that set.
TileSet::TerrainsPattern pattern_in_map(const Ref<TileSet> &in_tile_set, const TileMapCell &in_cell, int in_terrain_set) {
	TileSet::TerrainsPattern pattern = TileSet::TerrainsPattern(*in_tile_set, in_terrain_set);
	if (in_cell.source_id == TileSet::INVALID_SOURCE) {
		return pattern;
	}
	TileData *tile_data = atlas_tile_data(in_tile_set, in_cell);
	return tile_data && tile_data->get_terrain_set() == in_terrain_set ? tile_data->get_terrains_pattern() : pattern;
}
} // namespace

CellMap TileMapLayerEditorTerrainsPlugin::_cells_from_terrain_fill(const EditedTiles &in_edited, const Vector<Vector2i> &in_painted, int in_terrain_set, const HashMap<Vector2i, TileSet::TerrainsPattern> &in_fill) const {
	HashSet<Vector2i> painted_set;
	for (const Vector2i &coords : in_painted) {
		painted_set.insert(coords);
	}

	CellMap output;
	for (const KeyValue<Vector2i, TileSet::TerrainsPattern> &fill : in_fill) {
		// Cells next to the path only change when their pattern is not the one that is wanted already.
		const bool on_path = painted_set.has(fill.key);
		if (on_path || pattern_in_map(in_edited.tile_set, in_edited.layer->get_cell(fill.key), in_terrain_set) != fill.value) {
			_add_to_output_if_tile_changed(output, in_edited.layer, fill.key, in_edited.tile_set->get_random_tile_from_terrains_pattern(in_terrain_set, fill.value));
		}
	}
	return output;
}

CellMap TileMapLayerEditorTerrainsPlugin::_draw_terrain_path_or_connect(const Vector<Vector2i> &in_to_paint, int in_terrain_set, int in_terrain, bool in_connect) const {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return CellMap();
	}
	const HashMap<Vector2i, TileSet::TerrainsPattern> fill = in_connect
			? edited.layer->terrain_fill_connect(in_to_paint, in_terrain_set, in_terrain, false)
			: edited.layer->terrain_fill_path(in_to_paint, in_terrain_set, in_terrain, false);
	return _cells_from_terrain_fill(edited, in_to_paint, in_terrain_set, fill);
}

CellMap TileMapLayerEditorTerrainsPlugin::_draw_terrain_pattern(const Vector<Vector2i> &in_to_paint, int in_terrain_set, TileSet::TerrainsPattern in_terrains_pattern) const {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return CellMap();
	}
	return _cells_from_terrain_fill(edited, in_to_paint, in_terrain_set, edited.layer->terrain_fill_pattern(in_to_paint, in_terrain_set, in_terrains_pattern, false));
}

CellMap TileMapLayerEditorTerrainsPlugin::_draw_terrain_cells(const Ref<TileSet> &in_tile_set, const Vector<Vector2i> &in_cells, bool in_erase, bool in_path_connects) const {
	if (in_erase) {
		return _draw_terrain_pattern(in_cells, selected_terrain_set, TileSet::TerrainsPattern(*in_tile_set, selected_terrain_set));
	}
	if (selected_type == SELECTED_TYPE_PATTERN) {
		return _draw_terrain_pattern(in_cells, selected_terrain_set, selected_terrains_pattern);
	}
	return _draw_terrain_path_or_connect(in_cells, selected_terrain_set, selected_terrain, selected_type == SELECTED_TYPE_CONNECT || in_path_connects);
}

CellMap TileMapLayerEditorTerrainsPlugin::_draw_line(Vector2i in_start_cell, Vector2i in_end_cell, bool in_erase) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return CellMap();
	}
	return _draw_terrain_cells(edited.tile_set, TileMapLayerEditor::get_line(edited.layer, in_start_cell, in_end_cell), in_erase, false);
}

CellMap TileMapLayerEditorTerrainsPlugin::_draw_rect(Vector2i in_start_cell, Vector2i in_end_cell, bool in_erase) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return CellMap();
	}

	Vector<Vector2i> to_draw;
	Rules::for_each_cell(Rules::inclusive_rect(in_start_cell, in_end_cell), [&](const Vector2i &coords) {
		to_draw.append(coords);
	});
	return _draw_terrain_cells(edited.tile_set, to_draw, in_erase, true);
}

RBSet<Vector2i> TileMapLayerEditorTerrainsPlugin::_get_cells_for_bucket_fill(Vector2i in_coords, bool in_contiguous) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return RBSet<Vector2i>();
	}
	const TileMapLayer *layer = edited.layer;
	const Ref<TileSet> &tile_set = edited.tile_set;

	const TileMapCell source_cell = layer->get_cell(in_coords);
	const bool filling_empty = source_cell.source_id == TileSet::INVALID_SOURCE;

	TileSet::TerrainsPattern source_pattern(*tile_set, selected_terrain_set);
	if (!filling_empty) {
		TileData *tile_data = atlas_tile_data(tile_set, source_cell);
		if (!tile_data) {
			return RBSet<Vector2i>();
		}
		source_pattern = tile_data->get_terrains_pattern();
	}

	// Empty cells have no end, so filling them stays inside the used area.
	const Rect2i boundaries = filling_empty ? layer->get_used_rect() : Rect2i();

	// A cell without a terrain tile counts as the fallback pattern. The two fills use different ones.
	const auto matches = [&](const Vector2i &coords, const TileSet::TerrainsPattern &in_fallback) {
		TileSet::TerrainsPattern candidate = in_fallback;
		const TileMapCell cell = layer->get_cell(coords);
		TileData *tile_data = cell.source_id != TileSet::INVALID_SOURCE ? atlas_tile_data(tile_set, cell) : nullptr;
		if (tile_data) {
			candidate = tile_data->get_terrains_pattern();
		}
		return candidate == source_pattern && (!source_pattern.is_erase_pattern() || boundaries.has_point(coords));
	};

	RBSet<Vector2i> output;
	if (in_contiguous) {
		const TileSet::TerrainsPattern set_pattern(*tile_set, selected_terrain_set);
		Rules::flood_visit(
				in_coords,
				[&](const Vector2i &coords) { return matches(coords, set_pattern); },
				[&](const Vector2i &coords) { return tile_set->get_surrounding_cells(coords); },
				[&](const Vector2i &coords) { output.insert(coords); });
		return output;
	}

	const auto add_if_matching = [&](const Vector2i &coords) {
		if (matches(coords, TileSet::TerrainsPattern())) {
			output.insert(coords);
		}
	};
	if (filling_empty) {
		Rules::for_each_cell(boundaries, add_if_matching);
		return output;
	}
	TypedArray<Vector2i> used_cells = layer->get_used_cells();
	for (int i = 0; i < used_cells.size(); i++) {
		add_if_matching(used_cells[i]);
	}
	return output;
}

CellMap TileMapLayerEditorTerrainsPlugin::_draw_bucket_fill(Vector2i in_coords, bool in_contiguous, bool in_erase) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return CellMap();
	}

	Vector<Vector2i> cells_to_draw;
	for (const Vector2i &cell : _get_cells_for_bucket_fill(in_coords, in_contiguous)) {
		cells_to_draw.append(cell);
	}
	return _draw_terrain_cells(edited.tile_set, cells_to_draw, in_erase, true);
}

void TileMapLayerEditorTerrainsPlugin::_stop_dragging() {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	const Vector2 mouse_pos = _to_layer_space(edited.layer, CanvasItemEditor::get_singleton()->get_viewport_control()->get_local_mouse_position());
	const Vector2i start_cell = edited.tile_set->local_to_map(drag_start_mouse_pos);
	const Vector2i end_cell = edited.tile_set->local_to_map(mouse_pos);

	switch (drag_type) {
		case DRAG_TYPE_PICK:
			_pick_terrain_at(edited.layer, edited.tile_set, mouse_pos);
			break;
		case DRAG_TYPE_PAINT:
		case DRAG_TYPE_BUCKET:
			Cells::record_modified(TTR("Paint terrain"), edited.layer, drag_modified);
			break;
		case DRAG_TYPE_LINE:
			Cells::record_drawn(TTR("Paint terrain"), edited.layer, _draw_line(start_cell, end_cell, drag_erasing), drag_erasing);
			break;
		case DRAG_TYPE_RECT:
			Cells::record_drawn(TTR("Paint terrain"), edited.layer, _draw_rect(start_cell, end_cell, drag_erasing), drag_erasing);
			break;
		default:
			break;
	}
	drag_type = DRAG_TYPE_NONE;
}

void TileMapLayerEditorTerrainsPlugin::_pick_terrain_at(const TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos) {
	TileData *tile_data = atlas_tile_data(in_tile_set, in_layer->get_cell(in_tile_set->local_to_map(in_mouse_pos)));
	if (tile_data) {
		const TileSet::TerrainsPattern terrains_pattern = tile_data->get_terrains_pattern();
		int terrain_set = -1;
		if (_find_terrain_item(terrains_pattern, terrain_set)) {
			_select_pattern_in_list(in_tile_set, terrains_pattern, terrain_set);
		} else {
			PRINT_ERROR("Terrain tile not found.");
		}
	}
	picker_button->set_pressed(false);
}

TreeItem *TileMapLayerEditorTerrainsPlugin::_find_terrain_item(const TileSet::TerrainsPattern &in_pattern, int &out_terrain_set) {
	int terrain_set = 0;
	int terrain_id = 0;

	// The selected terrain wins when it already holds the pattern.
	TreeItem *selected = terrains_tree->get_selected();
	if (selected && read_terrain_ids(selected, terrain_set, terrain_id) && per_terrain_terrains_patterns[terrain_set][terrain_id].has(in_pattern)) {
		out_terrain_set = terrain_set;
		return selected;
	}

	for (TreeItem *item = terrains_tree->get_root()->get_first_child(); item; item = item->get_next_visible()) {
		if (read_terrain_ids(item, terrain_set, terrain_id) && per_terrain_terrains_patterns[terrain_set][terrain_id].has(in_pattern)) {
			out_terrain_set = terrain_set;
			item->select(0);
			_update_tiles_list();
			return item;
		}
	}
	return nullptr;
}

void TileMapLayerEditorTerrainsPlugin::_select_pattern_in_list(const Ref<TileSet> &in_tile_set, const TileSet::TerrainsPattern &in_pattern, int in_terrain_set) {
	for (int i = 0; i < terrains_tile_list->get_item_count(); i++) {
		Dictionary item_meta = terrains_tile_list->get_item_metadata(i);
		if (int(item_meta["type"]) != SELECTED_TYPE_PATTERN) {
			continue;
		}
		TileSet::TerrainsPattern listed(*in_tile_set, in_terrain_set);
		listed.from_array(item_meta["terrains_pattern"]);
		if (listed == in_pattern) {
			terrains_tile_list->select(i);
			break;
		}
	}
}
