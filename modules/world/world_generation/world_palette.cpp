/**************************************************************************/
/*  world_palette.cpp                                                     */

#include "world_palette.h"

#include "core/object/class_registry.h"

#include "modules/world/gridmap/grid_map.h"
#include "modules/world/tilemap/tile_map_layer.h"

void WorldPalette::set_tile(int p_id, int p_source_id, const Vector2i &p_atlas_coords, int p_alternative) {
	ERR_FAIL_COND_MSG(p_id < 0, "A palette id is 0 or more.");
	tiles[p_id] = Vector4i(p_source_id, p_atlas_coords.x, p_atlas_coords.y, p_alternative);
}

void WorldPalette::set_item(int p_id, int p_item, int p_orientation) {
	ERR_FAIL_COND_MSG(p_id < 0, "A palette id is 0 or more.");
	items[p_id] = Vector2i(p_item, p_orientation);
}

void WorldPalette::paint_tiles(const Ref<WorldGrid> &p_grid, int p_layer, TileMapLayer *p_target) const {
	ERR_FAIL_COND_MSG(p_grid.is_null(), "A palette needs a grid.");
	ERR_FAIL_INDEX_MSG(p_layer, p_grid->get_layer_count(), "The layer is not in the grid.");
	ERR_FAIL_NULL_MSG(p_target, "A palette needs a tile map layer.");
	const int *ids = p_grid->get_layer_ptr(p_layer);
	const int plane = p_grid->get_origin().z;
	p_grid->for_each_cell([&](int p_index, const Vector3i &p_position) {
		if (p_position.z != plane) {
			return;
		}
		const Vector2i at(p_position.x, p_position.y);
		const HashMap<int, Vector4i>::ConstIterator tile = tiles.find(ids[p_index]);
		if (tile) {
			p_target->set_cell(at, tile->value.x, Vector2i(tile->value.y, tile->value.z), tile->value.w);
		} else {
			p_target->erase_cell(at);
		}
	});
}

void WorldPalette::paint_items(const Ref<WorldGrid> &p_grid, int p_layer, GridMap *p_target) const {
	ERR_FAIL_COND_MSG(p_grid.is_null(), "A palette needs a grid.");
	ERR_FAIL_INDEX_MSG(p_layer, p_grid->get_layer_count(), "The layer is not in the grid.");
	ERR_FAIL_NULL_MSG(p_target, "A palette needs a grid map.");
	const int *ids = p_grid->get_layer_ptr(p_layer);
	p_grid->for_each_cell([&](int p_index, const Vector3i &p_position) {
		const HashMap<int, Vector2i>::ConstIterator item = items.find(ids[p_index]);
		if (item) {
			p_target->set_cell_item(p_position, item->value.x, item->value.y);
		} else {
			p_target->set_cell_item(p_position, GridMap::INVALID_CELL_ITEM);
		}
	});
}

// The two dictionaries are the saved form. The hash maps answer the per-cell lookups while painting.
void WorldPalette::set_tiles(const Dictionary &p_tiles) {
	tiles.clear();
	for (const KeyValue<Variant, Variant> &entry : p_tiles) {
		ERR_CONTINUE_MSG(entry.key.get_type() != Variant::INT || entry.value.get_type() != Variant::VECTOR4I, "A palette tile maps an int id to a Vector4i.");
		ERR_CONTINUE_MSG(int(entry.key) < 0, "A palette id is 0 or more.");
		tiles[int(entry.key)] = entry.value;
	}
}

Dictionary WorldPalette::get_tiles() const {
	Dictionary result;
	for (const KeyValue<int, Vector4i> &entry : tiles) {
		result[entry.key] = entry.value;
	}
	return result;
}

void WorldPalette::set_items(const Dictionary &p_items) {
	items.clear();
	for (const KeyValue<Variant, Variant> &entry : p_items) {
		ERR_CONTINUE_MSG(entry.key.get_type() != Variant::INT || entry.value.get_type() != Variant::VECTOR2I, "A palette item maps an int id to a Vector2i.");
		ERR_CONTINUE_MSG(int(entry.key) < 0, "A palette id is 0 or more.");
		items[int(entry.key)] = entry.value;
	}
}

Dictionary WorldPalette::get_items() const {
	Dictionary result;
	for (const KeyValue<int, Vector2i> &entry : items) {
		result[entry.key] = entry.value;
	}
	return result;
}

void WorldPalette::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_tile", "id", "source_id", "atlas_coords", "alternative"), &WorldPalette::set_tile, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("erase_tile", "id"), &WorldPalette::erase_tile);
	ClassRegistry::bind_method(D_METHOD("has_tile", "id"), &WorldPalette::has_tile);
	ClassRegistry::bind_method(D_METHOD("set_item", "id", "item", "orientation"), &WorldPalette::set_item, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("erase_item", "id"), &WorldPalette::erase_item);
	ClassRegistry::bind_method(D_METHOD("has_item", "id"), &WorldPalette::has_item);
	ClassRegistry::bind_method(D_METHOD("paint_tiles", "grid", "layer", "target"), &WorldPalette::paint_tiles);
	ClassRegistry::bind_method(D_METHOD("paint_items", "grid", "layer", "target"), &WorldPalette::paint_items);

	ClassRegistry::bind_method(D_METHOD("set_tiles", "tiles"), &WorldPalette::set_tiles);
	ClassRegistry::bind_method(D_METHOD("get_tiles"), &WorldPalette::get_tiles);
	ClassRegistry::bind_method(D_METHOD("set_items", "items"), &WorldPalette::set_items);
	ClassRegistry::bind_method(D_METHOD("get_items"), &WorldPalette::get_items);

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "tiles"), "set_tiles", "get_tiles");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "items"), "set_items", "get_items");
}
