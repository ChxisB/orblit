/**************************************************************************/
/*  world_palette.h                                                       */

#pragma once

#include "world_grid.h"

#include "core/containers/hash_map.h"
#include "core/io/resource.h"
#include "core/math/vector4i.h"

class GridMap;
class TileMapLayer;

// Maps the cell ids of a grid to tiles and to grid map items, and paints a layer of a grid into a target.
// A cell that is empty, or has an id with no entry, erases what is in the target.
class WorldPalette : public Resource {
	ORBLIT_CLASS(WorldPalette, Resource);

	// Packed as (source id, atlas x, atlas y, alternative).
	HashMap<int, Vector4i> tiles;
	// Packed as (item, orientation).
	HashMap<int, Vector2i> items;

protected:
	static void register_members();

public:
	void set_tile(int in_id_arg, int in_source_id, const Vector2i &in_atlas_coords, int in_alternative = 0);
	void erase_tile(int in_id_arg) { tiles.erase(in_id_arg); }
	bool has_tile(int in_id_arg) const { return tiles.has(in_id_arg); }
	void set_item(int in_id_arg, int in_item, int in_orientation = 0);
	void erase_item(int in_id_arg) { items.erase(in_id_arg); }
	bool has_item(int in_id_arg) const { return items.has(in_id_arg); }

	// Paints the plane of the grid at the z of its origin.
	void paint_tiles(const Ref<WorldGrid> &in_grid, int in_layer, TileMapLayer *in_target) const;
	void paint_items(const Ref<WorldGrid> &in_grid, int in_layer, GridMap *in_target) const;

	void set_tiles(const Dictionary &in_tiles);
	Dictionary get_tiles() const;
	void set_items(const Dictionary &in_items);
	Dictionary get_items() const;
};
