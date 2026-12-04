/**************************************************************************/
/*  test_tile_set_atlas_source.h                                          */

#pragma once

#include "../tile_set.h"

#include "scene/resources/placeholder_textures.h"
#include "tests/test_macros.h"
#include "tests/test_tools.h"

namespace TestTileSetAtlasSource {

TEST_CASE("[TileSetAtlasSource] A stored tile outside the texture is not half created on load") {
	Ref<TileSetAtlasSource> source;
	source.instantiate();

	ErrorDetector errors;
	MUTE_ERROR_PRINTING;
	source->set("21:21/next_alternative_id", 1);
	source->set("21:21/0/probability", 0.5);
	source->set("21:21/1/probability", 0.5);
	UNMUTE_ERROR_PRINTING;

	CHECK(errors.has_error);
	CHECK_FALSE(source->has_tile(Vector2i(21, 21)));
	CHECK(source->get_tiles_count() == 0);
}

TEST_CASE("[TileSetAtlasSource] A saved alternative whose ID holds transform flags is skipped") {
	Ref<TileSetAtlasSource> source;
	source.instantiate();
	Ref<PlaceholderTexture2D> texture;
	texture.instantiate();
	texture->set_size(Vector2(64, 64));
	source->set_texture(texture);
	source->create_tile(Vector2i(0, 0));

	bool valid = false;
	source->set("0:0/" + itos(TileSetAtlasSource::TRANSFORM_FLIP_H | 5), 1, &valid);
	CHECK_FALSE(valid);
	CHECK(source->get_alternative_tiles_count(Vector2i(0, 0)) == 1);
}

TEST_CASE("[TileSetAtlasSource] A script cannot give an alternative an ID that holds transform flags") {
	Ref<TileSetAtlasSource> source;
	source.instantiate();
	Ref<PlaceholderTexture2D> texture;
	texture.instantiate();
	texture->set_size(Vector2(64, 64));
	source->set_texture(texture);
	source->create_tile(Vector2i(0, 0));
	const int flagged = TileSetAtlasSource::TRANSFORM_FLIP_H | 5;
	const int plain = source->create_alternative_tile(Vector2i(0, 0));

	MUTE_ERROR_PRINTING;
	CHECK(source->create_alternative_tile(Vector2i(0, 0), flagged) == TileSetSource::INVALID_TILE_ALTERNATIVE);
	source->set_alternative_tile_id(Vector2i(0, 0), plain, flagged);
	UNMUTE_ERROR_PRINTING;

	CHECK(source->get_alternative_tiles_count(Vector2i(0, 0)) == 2);
	CHECK(source->has_alternative_tile(Vector2i(0, 0), plain));
}

} // namespace TestTileSetAtlasSource
