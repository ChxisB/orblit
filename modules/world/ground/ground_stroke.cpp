/**************************************************************************/
/*  ground_stroke.cpp                                                     */

#include "ground_stroke.h"

#include "ground_tile.h"

#include "core/object/class_registry.h"

Rect2i GroundStroke::_block_range(const Rect2i &in_texels) {
	const Vector2i first = in_texels.position / GroundTile::BLOCK_SIZE;
	const Vector2i last = (in_texels.get_end() - Vector2i(1, 1)) / GroundTile::BLOCK_SIZE;
	return Rect2i(first, last - first + Vector2i(1, 1));
}

Vector4i GroundStroke::_key(const Vector2i &in_tile, const Vector2i &in_index) {
	return Vector4i(in_tile.x, in_tile.y, in_index.x, in_index.y);
}

void GroundStroke::record_before(const Vector2i &in_tile, const GroundTile &in_source, const Rect2i &in_texels) {
	RETURN_IF(!in_texels.has_area());
	const Rect2i range = _block_range(in_texels);
	for (int y = range.position.y; y < range.get_end().y; y++) {
		for (int x = range.position.x; x < range.get_end().x; x++) {
			const Vector2i index(x, y);
			if (blocks.has(_key(in_tile, index))) {
				continue;
			}
			Block block;
			block.tile = in_tile;
			block.index = index;
			block.before = in_source.read_block(index);
			block.after = block.before;
			blocks.insert(_key(in_tile, index), block);
		}
	}
}

void GroundStroke::record_after(const Vector2i &in_tile, const GroundTile &in_source, const Rect2i &in_texels) {
	RETURN_IF(!in_texels.has_area());
	const Rect2i range = _block_range(in_texels);
	for (int y = range.position.y; y < range.get_end().y; y++) {
		for (int x = range.position.x; x < range.get_end().x; x++) {
			const HashMap<Vector4i, Block>::Iterator found = blocks.find(_key(in_tile, Vector2i(x, y)));
			CONTINUE_IF_MSG(found == blocks.end(), "Block was not recorded before the dab.");
			found->value.after = in_source.read_block(found->value.index);
		}
	}
}

const HashMap<Vector4i, GroundStroke::Block> &GroundStroke::get_blocks() const {
	return blocks;
}

int GroundStroke::get_block_count() const {
	return blocks.size();
}

int GroundStroke::get_byte_size() const {
	int bytes = 0;
	for (const KeyValue<Vector4i, Block> &entry : blocks) {
		bytes += int(sizeof(uint32_t)) * (entry.value.before.size() + entry.value.after.size());
	}
	return bytes;
}

void GroundStroke::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_block_count"), &GroundStroke::get_block_count);
	ClassRegistry::bind_method(D_METHOD("get_byte_size"), &GroundStroke::get_byte_size);
}
