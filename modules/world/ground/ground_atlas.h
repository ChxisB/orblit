/**************************************************************************/
/*  ground_atlas.h                                                        */

#pragma once

#include "ground_brush.h"
#include "ground_tile.h"

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "scene/resources/image_texture.h"

// The height, cover and colour of every tile on the graphics card. Each layer
// of the ground has one array texture, and a tile takes the same layer number
// in all of them. A small map texture tells the shader which layer holds the
// tile at a coordinate, so tiles can lie anywhere inside the window and cost
// nothing where they are missing.
class GroundAtlas final {
public:
	static constexpr int MAX_TILES = 1024;
	// Tile coordinates run from -REGION_HALF to REGION_HALF - 1 on each axis.
	static constexpr int REGION_HALF = 64;
	static constexpr int REGION_SIDE = REGION_HALF * 2;

private:
	static constexpr int LAYER_COUNT = 3;

	// Indexed by GroundBrush::Layer.
	Ref<Texture2DArray> textures[LAYER_COUNT];
	Ref<ImageTexture> regions;
	Ref<Image> region_image;
	// Indexed by layer. A null entry is a free layer.
	LocalVector<Ref<GroundTile>> occupants;
	HashMap<Vector2i, int> layers;

	void _publish_region(const Vector2i &in_coord, int in_layer);
	bool _reserve(int in_count, int in_size_arg);
	bool _grow(GroundBrush::Layer in_layer, int in_size_arg);
	void _upload(const Ref<GroundTile> &in_tile, int in_layer);
	int _find_free_layer() const;

public:
	static bool is_in_window(const Vector2i &in_coord);

	// Empties the atlas and publishes an empty map.
	void clear();

	// A tile that is outside the window, a second tile at one coordinate, or
	// a tile past the limit is refused with an error.
	bool add(const Vector2i &in_coord, const Ref<GroundTile> &in_tile);
	void remove(const Vector2i &in_coord);

	// Uploads all three layers of one tile.
	void refresh(const Vector2i &in_coord);

	// The layer that holds a tile, or -1.
	int get_layer(const Vector2i &in_coord) const;
	int get_layer_count() const;

	// Null until the first tile is added.
	Ref<Texture2DArray> get_texture(GroundBrush::Layer in_layer) const { return textures[in_layer]; }
	Ref<ImageTexture> get_regions() const { return regions; }
};
