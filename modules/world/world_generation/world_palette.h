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
	void set_tile(int p_id, int p_source_id, const Vector2i &p_atlas_coords, int p_alternative = 0);
	void erase_tile(int p_id) { tiles.erase(p_id); }
	bool has_tile(int p_id) const { return tiles.has(p_id); }
	void set_item(int p_id, int p_item, int p_orientation = 0);
	void erase_item(int p_id) { items.erase(p_id); }
	bool has_item(int p_id) const { return items.has(p_id); }

	// Paints the plane of the grid at the z of its origin.
	void paint_tiles(const Ref<WorldGrid> &p_grid, int p_layer, TileMapLayer *p_target) const;
	void paint_items(const Ref<WorldGrid> &p_grid, int p_layer, GridMap *p_target) const;

	void set_tiles(const Dictionary &p_tiles);
	Dictionary get_tiles() const;
	void set_items(const Dictionary &p_items);
	Dictionary get_items() const;
};
