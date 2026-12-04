/**************************************************************************/
/*  world_palette.cpp                                                     */

#include "world_palette.h"

#include "core/object/class_registry.h"

#include "modules/world/gridmap/grid_map.h"
#include "modules/world/tilemap/tile_map_layer.h"

void WorldPalette::set_tile(int in_id_arg, int in_source_id, const Vector2i &in_atlas_coords, int in_alternative) {
	RETURN_IF_MSG(in_id_arg < 0, "A palette id is 0 or more.");
	tiles[in_id_arg] = Vector4i(in_source_id, in_atlas_coords.x, in_atlas_coords.y, in_alternative);
}

void WorldPalette::set_item(int in_id_arg, int in_item, int in_orientation) {
	RETURN_IF_MSG(in_id_arg < 0, "A palette id is 0 or more.");
	items[in_id_arg] = Vector2i(in_item, in_orientation);
}

void WorldPalette::paint_tiles(const Ref<WorldGrid> &in_grid, int in_layer, TileMapLayer *in_target) const {
	RETURN_IF_MSG(in_grid.is_null(), "A palette needs a grid.");
	RETURN_IF_BAD_INDEX_MSG(in_layer, in_grid->get_layer_count(), "The layer is not in the grid.");
	RETURN_IF_NULL_MSG(in_target, "A palette needs a tile map layer.");
	const int *ids = in_grid->get_layer_ptr(in_layer);
	const int plane = in_grid->get_origin().z;
	in_grid->for_each_cell([&](int in_index, const Vector3i &in_position) {
		if (in_position.z != plane) {
			return;
		}
		const Vector2i at(in_position.x, in_position.y);
		const HashMap<int, Vector4i>::ConstIterator tile = tiles.find(ids[in_index]);
		if (tile) {
			in_target->set_cell(at, tile->value.x, Vector2i(tile->value.y, tile->value.z), tile->value.w);
		} else {
			in_target->erase_cell(at);
		}
	});
}

void WorldPalette::paint_items(const Ref<WorldGrid> &in_grid, int in_layer, GridMap *in_target) const {
	RETURN_IF_MSG(in_grid.is_null(), "A palette needs a grid.");
	RETURN_IF_BAD_INDEX_MSG(in_layer, in_grid->get_layer_count(), "The layer is not in the grid.");
	RETURN_IF_NULL_MSG(in_target, "A palette needs a grid map.");
	const int *ids = in_grid->get_layer_ptr(in_layer);
	in_grid->for_each_cell([&](int in_index, const Vector3i &in_position) {
		const HashMap<int, Vector2i>::ConstIterator item = items.find(ids[in_index]);
		if (item) {
			in_target->set_cell_item(in_position, item->value.x, item->value.y);
		} else {
			in_target->set_cell_item(in_position, GridMap::INVALID_CELL_ITEM);
		}
	});
}

// The two dictionaries are the saved form. The hash maps answer the per-cell lookups while painting.
void WorldPalette::set_tiles(const Dictionary &in_tiles) {
	tiles.clear();
	for (const KeyValue<Variant, Variant> &entry : in_tiles) {
		CONTINUE_IF_MSG(entry.key.get_type() != Variant::INT || entry.value.get_type() != Variant::VECTOR4I, "A palette tile maps an int id to a Vector4i.");
		CONTINUE_IF_MSG(int(entry.key) < 0, "A palette id is 0 or more.");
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

void WorldPalette::set_items(const Dictionary &in_items) {
	items.clear();
	for (const KeyValue<Variant, Variant> &entry : in_items) {
		CONTINUE_IF_MSG(entry.key.get_type() != Variant::INT || entry.value.get_type() != Variant::VECTOR2I, "A palette item maps an int id to a Vector2i.");
		CONTINUE_IF_MSG(int(entry.key) < 0, "A palette id is 0 or more.");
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
