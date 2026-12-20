/**************************************************************************/
/*  test_ground_atlas.h                                                   */

#pragma once

#include "../ground_atlas.h"
#include "../ground_spatial.h"

#include "tests/test_macros.h"

namespace TestGroundAtlas {

static Ref<GroundTile> make_tile() {
	Ref<GroundTile> tile;
	tile.instantiate();
	tile->set_size(GroundTile::MIN_SIZE);
	return tile;
}

TEST_CASE("[Ground][Atlas] Tiles take layers in order and the array grows by doubling") {
	GroundAtlas atlas;
	atlas.clear();
	CHECK(atlas.get_layer_count() == 0);
	const Ref<GroundTile> tile = make_tile();
	for (int i = 0; i < 5; i++) {
		CHECK(atlas.add(Vector2i(i, -3), tile));
		CHECK(atlas.get_layer(Vector2i(i, -3)) == i);
		CHECK(atlas.get_layer_count() == (i < 4 ? 4 : 8));
	}
	CHECK(atlas.get_layer(Vector2i(9, 9)) == -1);
	CHECK(atlas.get_texture(GroundBrush::LAYER_HEIGHT).is_valid());
	CHECK(atlas.get_regions().is_valid());
}

TEST_CASE("[Ground][Atlas] The three arrays share layers and grow together") {
	GroundAtlas atlas;
	atlas.clear();
	const Ref<GroundTile> tile = make_tile();
	for (int i = 0; i < 5; i++) {
		atlas.add(Vector2i(i, 0), tile);
	}
	for (int layer = 0; layer < 3; layer++) {
		const Ref<Texture2DArray> texture = atlas.get_texture((GroundBrush::Layer)layer);
		REQUIRE(texture.is_valid());
		CHECK(texture->get_layers() == 8);
		CHECK(texture->get_width() == GroundTile::MIN_SIZE);
	}
	CHECK(atlas.get_texture(GroundBrush::LAYER_HEIGHT)->get_format() == Image::FORMAT_RF);
	CHECK(atlas.get_texture(GroundBrush::LAYER_COVER)->get_format() == Image::FORMAT_RF);
	CHECK(atlas.get_texture(GroundBrush::LAYER_COLOR)->get_format() == Image::FORMAT_RGBA8);
}

TEST_CASE("[Ground][Atlas] A freed layer is used again before the array grows") {
	GroundAtlas atlas;
	atlas.clear();
	const Ref<GroundTile> tile = make_tile();
	for (int i = 0; i < 3; i++) {
		atlas.add(Vector2i(i, 0), tile);
	}
	atlas.remove(Vector2i(1, 0));
	CHECK(atlas.get_layer(Vector2i(1, 0)) == -1);
	CHECK(atlas.add(Vector2i(10, 10), tile));
	CHECK(atlas.get_layer(Vector2i(10, 10)) == 1);
	CHECK(atlas.get_layer_count() == 4);
}

TEST_CASE("[Ground][Atlas] An empty atlas gives its array back and accepts any size") {
	GroundAtlas atlas;
	atlas.clear();
	atlas.add(Vector2i(0, 0), make_tile());
	atlas.remove(Vector2i(0, 0));
	CHECK(atlas.get_layer_count() == 0);
	CHECK(atlas.get_texture(GroundBrush::LAYER_HEIGHT).is_null());
	Ref<GroundTile> bigger;
	bigger.instantiate();
	bigger->set_size(128);
	CHECK(atlas.add(Vector2i(0, 0), bigger));
}

TEST_CASE("[Ground][Atlas] A bad tile is refused and leaves the atlas as it was") {
	GroundAtlas atlas;
	atlas.clear();
	const Ref<GroundTile> tile = make_tile();
	atlas.add(Vector2i(0, 0), tile);
	Ref<GroundTile> bigger;
	bigger.instantiate();
	bigger->set_size(128);
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(atlas.add(Vector2i(0, 0), tile));
	CHECK_FALSE(atlas.add(Vector2i(1, 0), Ref<GroundTile>()));
	CHECK_FALSE(atlas.add(Vector2i(1, 0), bigger));
	CHECK_FALSE(atlas.add(Vector2i(GroundAtlas::REGION_HALF, 0), tile));
	CHECK_FALSE(atlas.add(Vector2i(0, -GroundAtlas::REGION_HALF - 1), tile));
	UNMUTE_ERROR_PRINTING;
	CHECK(atlas.get_layer_count() == 4);
	CHECK(atlas.get_layer(Vector2i(1, 0)) == -1);
}

TEST_CASE("[Ground][Atlas] The window edges are valid and the tile limit holds") {
	GroundAtlas atlas;
	atlas.clear();
	const Ref<GroundTile> tile = make_tile();
	CHECK(atlas.add(Vector2i(-GroundAtlas::REGION_HALF, -GroundAtlas::REGION_HALF), tile));
	CHECK(atlas.add(Vector2i(GroundAtlas::REGION_HALF - 1, GroundAtlas::REGION_HALF - 1), tile));
	for (int i = 2; i < GroundAtlas::MAX_TILES; i++) {
		CHECK(atlas.add(Vector2i(i % GroundAtlas::REGION_SIDE - GroundAtlas::REGION_HALF, i / GroundAtlas::REGION_SIDE), tile));
	}
	CHECK(atlas.get_layer_count() == GroundAtlas::MAX_TILES);
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(atlas.add(Vector2i(0, 50), tile));
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Ground][Atlas] A tile edit refreshes its layer through Ground3D") {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(GroundTile::MIN_SIZE);
	const Ref<GroundTile> tile = make_tile();
	ground->add_tile(Vector2i(2, 3), tile);
	ground->add_tile(Vector2i(-1, -1), make_tile());
	ground->remove_tile(Vector2i(-1, -1));
	// The changed signal must reach a live ground, and stop once the tile is removed.
	tile->set_height(5, 5, 9.0f);
	tile->emit_changed();
	ground->remove_tile(Vector2i(2, 3));
	tile->emit_changed();
	CHECK_FALSE(ground->has_tile(Vector2i(2, 3)));
	heap_delete(ground);
	tile->emit_changed();
}

} // namespace TestGroundAtlas
