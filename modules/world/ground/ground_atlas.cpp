/**************************************************************************/
/*  ground_atlas.cpp                                                      */

#include "ground_atlas.h"

#include "core/math/math_funcs_binary.h"

namespace {

Image::Format format_of(GroundBrush::Layer in_layer) {
	return in_layer == GroundBrush::LAYER_COLOR ? Image::FORMAT_RGBA8 : Image::FORMAT_RF;
}

Ref<Image> map_of(const GroundTile &in_tile, GroundBrush::Layer in_layer) {
	switch (in_layer) {
		case GroundBrush::LAYER_COVER:
			return in_tile.get_cover_map();
		case GroundBrush::LAYER_COLOR:
			return in_tile.get_color_map();
		default:
			return in_tile.get_height_map();
	}
}

} // namespace

bool GroundAtlas::is_in_window(const Vector2i &in_coord) {
	return in_coord.x >= -REGION_HALF && in_coord.x < REGION_HALF && in_coord.y >= -REGION_HALF && in_coord.y < REGION_HALF;
}

void GroundAtlas::clear() {
	for (Ref<Texture2DArray> &texture : textures) {
		texture.unref();
	}
	occupants.clear();
	layers.clear();
	region_image = Image::create_empty(REGION_SIDE, REGION_SIDE, false, Image::FORMAT_RF);
	if (regions.is_valid()) {
		regions->update(region_image);
	} else {
		regions = ImageTexture::create_from_image(region_image);
	}
}

void GroundAtlas::_publish_region(const Vector2i &in_coord, int in_layer) {
	// Layer 0 is stored as 1, so that 0 means no tile.
	region_image->set_pixel(in_coord.x + REGION_HALF, in_coord.y + REGION_HALF, Color(in_layer + 1.0f, 0.0f, 0.0f));
	regions->update(region_image);
}

int GroundAtlas::_find_free_layer() const {
	for (uint32_t i = 0; i < occupants.size(); i++) {
		if (occupants[i].is_null()) {
			return i;
		}
	}
	return -1;
}

// Grows the arrays to hold in_count layers. Growth doubles, so uploading the
// whole arrays happens a handful of times in the life of a ground.
bool GroundAtlas::_reserve(int in_count, int in_size_arg) {
	if (in_count <= (int)occupants.size()) {
		return true;
	}
	occupants.resize(Math::next_power_of_2((uint32_t)MAX(4, in_count)));
	for (int layer = 0; layer < LAYER_COUNT; layer++) {
		if (!_grow((GroundBrush::Layer)layer, in_size_arg)) {
			return false;
		}
	}
	return true;
}

bool GroundAtlas::_grow(GroundBrush::Layer in_layer, int in_size_arg) {
	const Ref<Image> blank = Image::create_empty(in_size_arg, in_size_arg, false, format_of(in_layer));
	Vector<Ref<Image>> images;
	for (const Ref<GroundTile> &tile : occupants) {
		images.push_back(tile.is_valid() ? map_of(**tile, in_layer) : blank);
	}
	Ref<Texture2DArray> &texture = textures[in_layer];
	if (texture.is_null()) {
		texture.instantiate();
	}
	RETURN_VALUE_IF_MSG(texture->create_from_images(images) != OK, false, "Could not build a ground array.");
	return true;
}

void GroundAtlas::_upload(const Ref<GroundTile> &in_tile, int in_layer) {
	for (int layer = 0; layer < LAYER_COUNT; layer++) {
		textures[layer]->update_layer(map_of(**in_tile, (GroundBrush::Layer)layer), in_layer);
	}
}

bool GroundAtlas::add(const Vector2i &in_coord, const Ref<GroundTile> &in_tile) {
	RETURN_VALUE_IF_MSG(in_tile.is_null(), false, "Tile is null.");
	RETURN_VALUE_IF_MSG(!is_in_window(in_coord), false, vformat("Tile %s is outside the window of %d tiles each way from the origin.", in_coord, REGION_HALF));
	RETURN_VALUE_IF_MSG(layers.has(in_coord), false, vformat("Tile %s already exists.", in_coord));
	RETURN_VALUE_IF_MSG((int)layers.size() >= MAX_TILES, false, vformat("A ground holds at most %d tiles.", MAX_TILES));
	RETURN_VALUE_IF_MSG(textures[GroundBrush::LAYER_HEIGHT].is_valid() && in_tile->get_size() != textures[GroundBrush::LAYER_HEIGHT]->get_width(), false, vformat("Tile size %d does not match the %d of the tiles already held.", in_tile->get_size(), textures[GroundBrush::LAYER_HEIGHT]->get_width()));
	if (region_image.is_null()) {
		clear();
	}
	int layer = _find_free_layer();
	if (layer < 0) {
		layer = occupants.size();
		if (!_reserve(layer + 1, in_tile->get_size())) {
			return false;
		}
	}
	occupants[layer] = in_tile;
	layers.insert(in_coord, layer);
	_upload(in_tile, layer);
	_publish_region(in_coord, layer);
	return true;
}

void GroundAtlas::remove(const Vector2i &in_coord) {
	const HashMap<Vector2i, int>::Iterator found = layers.find(in_coord);
	if (found == layers.end()) {
		return;
	}
	occupants[found->value] = Ref<GroundTile>();
	layers.remove(found);
	if (layers.is_empty()) {
		clear();
		return;
	}
	region_image->set_pixel(in_coord.x + REGION_HALF, in_coord.y + REGION_HALF, Color(0.0f, 0.0f, 0.0f));
	regions->update(region_image);
}

void GroundAtlas::refresh(const Vector2i &in_coord) {
	const HashMap<Vector2i, int>::ConstIterator found = layers.find(in_coord);
	RETURN_IF_MSG(found == layers.end(), vformat("Tile %s is not in the atlas.", in_coord));
	_upload(occupants[found->value], found->value);
}

int GroundAtlas::get_layer(const Vector2i &in_coord) const {
	const HashMap<Vector2i, int>::ConstIterator found = layers.find(in_coord);
	return found == layers.end() ? -1 : found->value;
}

int GroundAtlas::get_layer_count() const {
	return occupants.size();
}
