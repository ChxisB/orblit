/**************************************************************************/
/*  ground_stroke.h                                                       */

#pragma once

#include "core/containers/hash_map.h"
#include "core/math/rect2i.h"
#include "core/math/vector4i.h"
#include "core/object/ref_counted.h"

class GroundTile;

// What one stroke changed, kept as the blocks of texels it touched. Each
// block holds its words from before the first dab and from after the latest
// one. The record holds coordinates and words, never tiles, so a tile that
// is removed or replaced cannot be kept alive by it.
class GroundStroke : public RefCounted {
	ORBLIT_CLASS(GroundStroke, RefCounted);

public:
	struct Block {
		Vector2i tile;
		Vector2i index;
		Vector<uint32_t> before;
		Vector<uint32_t> after;
	};

private:
	HashMap<Vector4i, Block> blocks;

	// The blocks that cover a rectangle of tile texels.
	static Rect2i _block_range(const Rect2i &in_texels);
	static Vector4i _key(const Vector2i &in_tile, const Vector2i &in_index);

protected:
	static void register_members();

public:
	// Call before a dab edits `in_texels` of the tile. A block that is already
	// recorded keeps its first words.
	void record_before(const Vector2i &in_tile, const GroundTile &in_source, const Rect2i &in_texels);

	// Call after the dab. Refreshes the latest words of the same blocks.
	void record_after(const Vector2i &in_tile, const GroundTile &in_source, const Rect2i &in_texels);

	const HashMap<Vector4i, Block> &get_blocks() const;

	int get_block_count() const;

	// Bytes held by the recorded words.
	int get_byte_size() const;
};
