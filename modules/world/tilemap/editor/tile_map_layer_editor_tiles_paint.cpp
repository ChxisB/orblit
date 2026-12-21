/**************************************************************************/
/*  tile_map_layer_editor_tiles_paint.cpp                                 */

#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_cells.h"
#include "tile_map_layer_editor_rules.h"

namespace {
namespace Cells = TileMapLayerEditorCells;
namespace Rules = TileMapLayerEditorRules;

using CellMap = HashMap<Vector2i, TileMapCell>;

TileSetAtlasSource *atlas_source_of(const Ref<TileSet> &in_tile_set, int in_source_id) {
	return Object::cast_to<TileSetAtlasSource>(*in_tile_set->get_source(in_source_id));
}
} // namespace

TileMapCell TileMapLayerEditorTilesPlugin::_pick_random_tile(Ref<TileMapPattern> in_pattern) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return TileMapCell();
	}

	TypedArray<Vector2i> used_cells = in_pattern->get_used_cells();
	Vector<TileMapCell> candidates;
	for (int i = 0; i < used_cells.size(); i++) {
		candidates.push_back(Cells::from_pattern(in_pattern, used_cells[i]));
	}

	// Every tile weighs its probability. Tiles of a scene collection weigh one.
	double total_weight = 0.0;
	for (const TileMapCell &cell : candidates) {
		TileSetAtlasSource *atlas_source = atlas_source_of(edited.tile_set, cell.source_id);
		if (!atlas_source) {
			total_weight += 1.0;
			continue;
		}
		TileData *tile_data = atlas_source->get_tile_data(cell.get_atlas_coords(), cell.alternative_tile);
		RETURN_VALUE_IF_NULL(tile_data, TileMapCell());
		total_weight += tile_data->get_probability();
	}

	// Scattering adds an empty slot that is never drawn from the pattern.
	const double empty_weight = total_weight * scattering;
	const double roll = pattern_rng.random(0.0, total_weight + empty_weight);
	double reached = 0.0;
	for (const TileMapCell &cell : candidates) {
		TileSetAtlasSource *atlas_source = atlas_source_of(edited.tile_set, cell.source_id);
		reached += atlas_source ? atlas_source->get_tile_data(cell.get_atlas_coords(), cell.alternative_tile)->get_probability() : 1.0;
		if (reached >= roll) {
			return cell;
		}
	}
	return TileMapCell();
}

CellMap TileMapLayerEditorTilesPlugin::_draw_line(Vector2 in_start_drag_mouse_pos, Vector2 in_from_mouse_pos, Vector2 in_to_mouse_pos, bool in_erase) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return CellMap();
	}

	const Brush brush = { edited, in_erase ? erase_pattern : selection_pattern };
	if (brush.pattern->is_empty()) {
		return CellMap();
	}
	if (!in_erase && random_tile_toggle->is_pressed()) {
		return _draw_random_line(brush, in_from_mouse_pos, in_to_mouse_pos);
	}
	return _draw_pattern_line(brush, in_start_drag_mouse_pos, in_from_mouse_pos, in_to_mouse_pos);
}

CellMap TileMapLayerEditorTilesPlugin::_draw_random_line(const Brush &in_brush, const Vector2 &in_from_mouse_pos, const Vector2 &in_to_mouse_pos) {
	// The same seed on every redraw keeps the preview equal to what the release paints.
	pattern_rng.set_state(rng_base_state);
	const Ref<TileSet> &tile_set = in_brush.edited.tile_set;
	const Vector<Vector2i> line = TileMapLayerEditor::get_line(in_brush.edited.layer, tile_set->local_to_map(in_from_mouse_pos), tile_set->local_to_map(in_to_mouse_pos));

	CellMap output;
	for (const Vector2i &coords : line) {
		_add_to_output_if_tile_changed(output, in_brush.edited.layer, coords, _pick_random_tile(in_brush.pattern));
	}
	return output;
}

CellMap TileMapLayerEditorTilesPlugin::_draw_pattern_line(const Brush &in_brush, const Vector2 &in_start_drag_mouse_pos, const Vector2 &in_from_mouse_pos, const Vector2 &in_to_mouse_pos) {
	TileMapLayer *layer = in_brush.edited.layer;
	const Ref<TileSet> &tile_set = in_brush.edited.tile_set;
	const Ref<TileMapPattern> &pattern = in_brush.pattern;
	const Vector2i pattern_size = pattern->get_size();

	// A wide brush follows the mouse by its center instead of its corner.
	const Vector2 mouse_offset = (Vector2(pattern_size) / 2.0 - Vector2(0.5, 0.5)) * tile_set->get_tile_size();
	const Vector2i last_hovered_cell = tile_set->local_to_map(in_from_mouse_pos - mouse_offset);
	const Vector2i new_hovered_cell = tile_set->local_to_map(in_to_mouse_pos - mouse_offset);
	const Vector2i drag_start_cell = tile_set->local_to_map(in_start_drag_mouse_pos - mouse_offset);

	// Copies of the brush stay on the grid of the cell where the drag began.
	const Vector2i grid_offset = Rules::wrapped_pattern_cell(drag_start_cell, pattern_size);
	const Vector<Vector2i> line = TileMapLayerEditor::get_line(layer, (last_hovered_cell - grid_offset) / pattern_size, (new_hovered_cell - grid_offset) / pattern_size);

	TypedArray<Vector2i> used_cells = pattern->get_used_cells();
	CellMap output;
	for (const Vector2i &step : line) {
		const Vector2i top_left = step * pattern_size + grid_offset;
		for (int i = 0; i < used_cells.size(); i++) {
			const Vector2i coords = tile_set->map_pattern(top_left, used_cells[i], pattern);
			_add_to_output_if_tile_changed(output, layer, coords, Cells::from_pattern(pattern, used_cells[i]));
		}
	}
	return output;
}

CellMap TileMapLayerEditorTilesPlugin::_draw_rect(Vector2i in_start_cell, Vector2i in_end_cell, bool in_erase) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return CellMap();
	}

	const Rect2i rect = Rules::inclusive_rect(in_start_cell, in_end_cell);
	const Ref<TileMapPattern> pattern = in_erase ? erase_pattern : selection_pattern;
	CellMap output;
	if (pattern->is_empty()) {
		return output;
	}

	if (!in_erase && random_tile_toggle->is_pressed()) {
		pattern_rng.set_state(rng_base_state);
		Rules::for_each_cell(rect, [&](const Vector2i &coords) {
			_add_to_output_if_tile_changed(output, edited.layer, coords, _pick_random_tile(pattern));
		});
		return output;
	}

	TypedArray<Vector2i> used_cells = pattern->get_used_cells();
	Rules::for_each_pattern_origin(rect, pattern->get_size(), in_end_cell.x < in_start_cell.x, in_end_cell.y < in_start_cell.y, [&](const Vector2i &origin) {
		for (int i = 0; i < used_cells.size(); i++) {
			const Vector2i coords = origin + used_cells[i];
			if (rect.has_point(coords)) {
				_add_to_output_if_tile_changed(output, edited.layer, coords, Cells::from_pattern(pattern, used_cells[i]));
			}
		}
	});
	return output;
}

TileMapCell TileMapLayerEditorTilesPlugin::_bucket_cell_at(const Brush &in_brush, const Vector2i &in_coords, const Vector2i &in_origin, bool in_erase) {
	if (!in_erase && random_tile_toggle->is_pressed()) {
		return _pick_random_tile(in_brush.pattern);
	}
	const Vector2i pattern_coords = Rules::wrapped_pattern_cell(in_coords - in_origin, in_brush.pattern->get_size());
	return in_brush.pattern->has_cell(pattern_coords) ? Cells::from_pattern(in_brush.pattern, pattern_coords) : TileMapCell();
}

CellMap TileMapLayerEditorTilesPlugin::_draw_bucket_fill(Vector2i in_coords, bool in_contiguous, bool in_erase) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return CellMap();
	}

	const Brush brush = { edited, in_erase ? erase_pattern : selection_pattern };
	CellMap output;
	if (brush.pattern->is_empty()) {
		return output;
	}

	TileMapLayer *layer = edited.layer;
	const TileMapCell source_cell = layer->get_cell(in_coords);
	const bool filling_empty = source_cell.source_id == TileSet::INVALID_SOURCE;

	// Empty cells have no end, so filling them stays inside the used area.
	const Rect2i boundaries = filling_empty ? layer->get_used_rect() : Rect2i();
	const auto matches = [&](const Vector2i &coords) {
		return layer->get_cell(coords) == source_cell && (!filling_empty || boundaries.has_point(coords));
	};
	const auto paint = [&](const Vector2i &coords) {
		_add_to_output_if_tile_changed(output, layer, coords, _bucket_cell_at(brush, coords, in_coords, in_erase));
	};

	pattern_rng.set_state(rng_base_state);
	if (in_contiguous) {
		Rules::flood_visit(in_coords, matches, [&](const Vector2i &coords) { return edited.tile_set->get_surrounding_cells(coords); }, paint);
	} else if (filling_empty) {
		Rules::for_each_cell(boundaries, [&](const Vector2i &coords) {
			if (matches(coords)) {
				paint(coords);
			}
		});
	} else {
		TypedArray<Vector2i> used_cells = layer->get_used_cells();
		for (int i = 0; i < used_cells.size(); i++) {
			const Vector2i coords = used_cells[i];
			if (matches(coords)) {
				paint(coords);
			}
		}
	}
	return output;
}
