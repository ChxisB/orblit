/**************************************************************************/
/*  test_world_generation.h                                               */

#pragma once

#include "../world_falloff_pass.h"
#include "../world_generator.h"
#include "../world_grid.h"
#include "../world_noise_pass.h"
#include "../world_palette.h"
#include "../world_scatter_pass.h"
#include "../world_threshold_pass.h"

#include "tests/test_macros.h"

#include "modules/world/gridmap/grid_map.h"
#include "modules/world/noise/fastnoise_lite.h"
#include "modules/world/tilemap/tile_map_layer.h"

namespace TestWorldGeneration {

// Land from noise inside a circular falloff, with trees scattered over the land.
static Ref<WorldGenerator> make_island(int in_seed) {
	Ref<FastNoiseLite> noise;
	noise.instantiate();
	noise->set_frequency(0.08f);

	Ref<WorldNoisePass> shape;
	shape.instantiate();
	shape->set_noise(noise);

	Ref<WorldFalloffPass> falloff;
	falloff.instantiate();

	Ref<WorldThresholdPass> land;
	land.instantiate();
	land->set_minimum(0.4f);
	land->set_cell_id(1);

	Ref<WorldScatterPass> trees;
	trees.instantiate();
	trees->set_source_id(1);
	trees->set_layer(1);
	trees->set_cell_id(2);
	trees->set_chance(0.3f);

	Array passes;
	passes.push_back(shape);
	passes.push_back(falloff);
	passes.push_back(land);
	passes.push_back(trees);

	Ref<WorldGenerator> generator;
	generator.instantiate();
	generator->set_seed(in_seed);
	generator->set_world_size(Vector3i(48, 48, 1));
	generator->set_layer_count(2);
	generator->set_passes(passes);
	return generator;
}

static bool same_cells(const Ref<WorldGrid> &in_a_arg, const Ref<WorldGrid> &in_b_arg, int in_layer) {
	return in_a_arg->get_cells(in_layer) == in_b_arg->get_cells(in_layer);
}

static Ref<WorldGrid> filled_grid(const Vector3i &in_size_arg, float in_value) {
	Ref<WorldGrid> grid = WorldGrid::create(Vector3i(), in_size_arg, in_size_arg, 2);
	for (int i = 0; i < in_size_arg.x * in_size_arg.y * in_size_arg.z; i++) {
		grid->set_value(Vector3i(i % in_size_arg.x, (i / in_size_arg.x) % in_size_arg.y, i / (in_size_arg.x * in_size_arg.y)), in_value);
	}
	return grid;
}

TEST_CASE("[WorldGeneration][WorldGrid] Cells are addressed in world coordinates") {
	Ref<WorldGrid> grid = WorldGrid::create(Vector3i(10, 20, 0), Vector3i(4, 3, 1), Vector3i(100, 100, 1), 2);
	REQUIRE(grid.is_valid());

	CHECK(grid->has_cell(Vector3i(10, 20, 0)));
	CHECK(grid->has_cell(Vector3i(13, 22, 0)));
	CHECK_FALSE(grid->has_cell(Vector3i(9, 20, 0)));
	CHECK_FALSE(grid->has_cell(Vector3i(14, 20, 0)));
	CHECK_FALSE(grid->has_cell(Vector3i(10, 20, 1)));

	grid->set_value(Vector3i(12, 21, 0), 0.25f);
	grid->set_cell(Vector3i(12, 21, 0), 1, 7);
	CHECK(grid->get_value(Vector3i(12, 21, 0)) == 0.25f);
	CHECK(grid->get_cell(Vector3i(12, 21, 0), 1) == 7);
	CHECK(grid->get_cell(Vector3i(12, 21, 0), 0) == WorldGrid::EMPTY);
	CHECK(grid->count_cells(1) == 1);
	CHECK(grid->count_cells(0) == 0);
}

TEST_CASE("[WorldGeneration][WorldGrid] A position far from the grid does not wrap into it") {
	Ref<WorldGrid> grid = WorldGrid::create(Vector3i(-1, 0, 0), Vector3i(4, 1, 1), Vector3i(4, 1, 1), 1);
	REQUIRE(grid.is_valid());
	CHECK_FALSE(grid->has_cell(Vector3i(INT32_MAX, 0, 0)));
	CHECK_FALSE(grid->has_cell(Vector3i(INT32_MIN, 0, 0)));
	CHECK(grid->has_cell(Vector3i(-1, 0, 0)));
}

TEST_CASE("[WorldGeneration][WorldGrid] A bad shape or a bad access is refused") {
	MUTE_ERROR_PRINTING;
	CHECK(WorldGrid::create(Vector3i(), Vector3i(0, 4, 1), Vector3i(4, 4, 1), 1).is_null());
	CHECK(WorldGrid::create(Vector3i(), Vector3i(4, 4, 1), Vector3i(4, 0, 1), 1).is_null());
	CHECK(WorldGrid::create(Vector3i(), Vector3i(4, 4, 1), Vector3i(4, 4, 1), 0).is_null());
	CHECK(WorldGrid::create(Vector3i(), Vector3i(4, 4, 1), Vector3i(4, 4, 1), WorldGrid::MAX_LAYERS + 1).is_null());
	CHECK(WorldGrid::create(Vector3i(), Vector3i(5000, 5000, 1), Vector3i(5000, 5000, 1), 1).is_null());

	Ref<WorldGrid> grid = WorldGrid::create(Vector3i(), Vector3i(2, 2, 1), Vector3i(2, 2, 1), 1);
	grid->set_cell(Vector3i(0, 0, 0), 1, 3);
	grid->set_cell(Vector3i(5, 5, 0), 0, 3);
	CHECK(grid->count_cells(0) == 0);
	CHECK(grid->get_cell(Vector3i(0, 0, 0), 4) == WorldGrid::EMPTY);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[WorldGeneration][WorldNoisePass] The same seed gives the same values and another seed does not") {
	Ref<FastNoiseLite> noise;
	noise.instantiate();
	Ref<WorldNoisePass> pass;
	pass.instantiate();
	pass->set_noise(noise);

	Ref<WorldGrid> a = WorldGrid::create(Vector3i(), Vector3i(16, 16, 1), Vector3i(16, 16, 1), 1);
	Ref<WorldGrid> b = WorldGrid::create(Vector3i(), Vector3i(16, 16, 1), Vector3i(16, 16, 1), 1);
	Ref<WorldGrid> c = WorldGrid::create(Vector3i(), Vector3i(16, 16, 1), Vector3i(16, 16, 1), 1);
	pass->apply(a, 11);
	pass->apply(b, 11);
	pass->apply(c, 12);

	CHECK(a->get_values() == b->get_values());
	CHECK(a->get_values() != c->get_values());
	for (const float value : a->get_values()) {
		CHECK(value >= 0.0f);
		CHECK(value <= 1.0f);
	}
}

TEST_CASE("[WorldGeneration][WorldNoisePass] Without a noise nothing is written") {
	Ref<WorldNoisePass> pass;
	pass.instantiate();
	Ref<WorldGrid> grid = filled_grid(Vector3i(4, 4, 1), 0.5f);

	MUTE_ERROR_PRINTING;
	pass->apply(grid, 1);
	UNMUTE_ERROR_PRINTING;
	CHECK(grid->get_value(Vector3i(1, 1, 0)) == 0.5f);
}

TEST_CASE("[WorldGeneration][WorldFalloffPass] The circle zeroes the corners and the square keeps them") {
	Ref<WorldGrid> circle_grid = filled_grid(Vector3i(11, 11, 1), 1.0f);
	Ref<WorldGrid> square_grid = filled_grid(Vector3i(11, 11, 1), 1.0f);

	Ref<WorldFalloffPass> circle;
	circle.instantiate();
	circle->set_shape(WorldFalloffPass::SHAPE_CIRCLE);
	Ref<WorldFalloffPass> square;
	square.instantiate();
	square->set_shape(WorldFalloffPass::SHAPE_SQUARE);
	circle->apply(circle_grid, 0);
	square->apply(square_grid, 0);

	CHECK(circle_grid->get_value(Vector3i(5, 5, 0)) == 1.0f);
	CHECK(square_grid->get_value(Vector3i(5, 5, 0)) == 1.0f);
	CHECK(circle_grid->get_value(Vector3i(0, 0, 0)) == 0.0f);
	CHECK(square_grid->get_value(Vector3i(0, 0, 0)) > 0.0f);
	CHECK(square_grid->get_value(Vector3i(0, 0, 0)) < 0.5f);
}

TEST_CASE("[WorldGeneration][WorldFalloffPass] Start and end give the same result in either order") {
	Ref<WorldGrid> a = filled_grid(Vector3i(11, 11, 1), 1.0f);
	Ref<WorldGrid> b = filled_grid(Vector3i(11, 11, 1), 1.0f);
	Ref<WorldFalloffPass> sorted;
	sorted.instantiate();
	sorted->set_start(0.2f);
	sorted->set_end(0.8f);
	Ref<WorldFalloffPass> swapped;
	swapped.instantiate();
	swapped->set_start(0.8f);
	swapped->set_end(0.2f);
	sorted->apply(a, 0);
	swapped->apply(b, 0);

	CHECK(a->get_values() == b->get_values());
}

TEST_CASE("[WorldGeneration][WorldThresholdPass] Cells inside the range get the id") {
	Ref<WorldGrid> grid = WorldGrid::create(Vector3i(), Vector3i(4, 1, 1), Vector3i(4, 1, 1), 2);
	grid->set_value(Vector3i(0, 0, 0), 0.1f);
	grid->set_value(Vector3i(1, 0, 0), 0.4f);
	grid->set_value(Vector3i(2, 0, 0), 0.6f);
	grid->set_value(Vector3i(3, 0, 0), 0.9f);

	Ref<WorldThresholdPass> pass;
	pass.instantiate();
	pass->set_layer(1);
	pass->set_minimum(0.4f);
	pass->set_maximum(0.6f);
	pass->set_cell_id(5);
	pass->apply(grid, 0);

	CHECK(grid->get_cell(Vector3i(0, 0, 0), 1) == WorldGrid::EMPTY);
	CHECK(grid->get_cell(Vector3i(1, 0, 0), 1) == 5);
	CHECK(grid->get_cell(Vector3i(2, 0, 0), 1) == 5);
	CHECK(grid->get_cell(Vector3i(3, 0, 0), 1) == WorldGrid::EMPTY);
}

TEST_CASE("[WorldGeneration][WorldThresholdPass] Minimum and maximum give the same result in either order") {
	Ref<WorldGrid> grid = WorldGrid::create(Vector3i(), Vector3i(3, 1, 1), Vector3i(3, 1, 1), 1);
	grid->set_value(Vector3i(0, 0, 0), 0.1f);
	grid->set_value(Vector3i(1, 0, 0), 0.5f);
	grid->set_value(Vector3i(2, 0, 0), 0.9f);

	Ref<WorldThresholdPass> pass;
	pass.instantiate();
	pass->set_minimum(0.7f);
	pass->set_maximum(0.3f);
	pass->set_cell_id(2);
	pass->apply(grid, 0);

	CHECK(grid->get_cell(Vector3i(0, 0, 0), 0) == WorldGrid::EMPTY);
	CHECK(grid->get_cell(Vector3i(1, 0, 0), 0) == 2);
	CHECK(grid->get_cell(Vector3i(2, 0, 0), 0) == WorldGrid::EMPTY);
}

TEST_CASE("[WorldGeneration][WorldThresholdPass] A layer the grid does not have is refused") {
	Ref<WorldGrid> grid = filled_grid(Vector3i(2, 2, 1), 0.5f);
	Ref<WorldThresholdPass> pass;
	pass.instantiate();
	pass->set_layer(5);

	MUTE_ERROR_PRINTING;
	pass->apply(grid, 0);
	UNMUTE_ERROR_PRINTING;
	CHECK(grid->count_cells(0) == 0);
	CHECK(grid->count_cells(1) == 0);
}

TEST_CASE("[WorldGeneration][WorldScatterPass] Chance picks cells only over the source id") {
	Ref<WorldGrid> grid = WorldGrid::create(Vector3i(), Vector3i(16, 16, 1), Vector3i(16, 16, 1), 2);
	for (int y = 0; y < 16; y++) {
		for (int x = 0; x < 16; x++) {
			grid->set_cell(Vector3i(x, y, 0), 0, y < 8 ? 1 : WorldGrid::EMPTY);
		}
	}

	Ref<WorldScatterPass> pass;
	pass.instantiate();
	pass->set_source_id(1);
	pass->set_layer(1);
	pass->set_cell_id(2);

	pass->set_chance(0.0f);
	pass->apply(grid, 3);
	CHECK(grid->count_cells(1) == 0);

	pass->set_chance(1.0f);
	pass->apply(grid, 3);
	CHECK(grid->count_cells(1) == 128);
	CHECK(grid->get_cell(Vector3i(0, 8, 0), 1) == WorldGrid::EMPTY);

	Ref<WorldGrid> half = WorldGrid::create(Vector3i(), Vector3i(16, 16, 1), Vector3i(16, 16, 1), 2);
	for (int i = 0; i < 256; i++) {
		half->set_cell(Vector3i(i % 16, i / 16, 0), 0, 1);
	}
	pass->set_chance(0.5f);
	pass->apply(half, 3);
	CHECK(half->count_cells(1) > 90);
	CHECK(half->count_cells(1) < 166);
}

TEST_CASE("[WorldGeneration][WorldScatterPass] The same seed picks the same cells and another seed does not") {
	Ref<WorldScatterPass> pass;
	pass.instantiate();
	pass->set_source_id(WorldGrid::EMPTY);
	pass->set_layer(1);
	pass->set_cell_id(2);
	pass->set_chance(0.5f);

	Ref<WorldGrid> a = filled_grid(Vector3i(16, 16, 1), 0.0f);
	Ref<WorldGrid> b = filled_grid(Vector3i(16, 16, 1), 0.0f);
	Ref<WorldGrid> c = filled_grid(Vector3i(16, 16, 1), 0.0f);
	pass->apply(a, 5);
	pass->apply(b, 5);
	pass->apply(c, 6);

	CHECK(same_cells(a, b, 1));
	CHECK_FALSE(same_cells(a, c, 1));
}

TEST_CASE("[WorldGeneration][WorldGenerator] A chunk matches the same cells of the whole world") {
	Ref<WorldGenerator> generator = make_island(21);
	Ref<WorldGrid> whole = generator->generate();
	Ref<WorldGrid> chunk = generator->generate_area(Vector3i(16, 8, 0), Vector3i(20, 24, 1));
	REQUIRE(whole.is_valid());
	REQUIRE(chunk.is_valid());

	CHECK(whole->get_size() == Vector3i(48, 48, 1));
	CHECK(whole->count_cells(0) > 0);
	CHECK(whole->count_cells(1) > 0);
	for (int y = 8; y < 32; y++) {
		for (int x = 16; x < 36; x++) {
			const Vector3i at(x, y, 0);
			CHECK(chunk->get_value(at) == whole->get_value(at));
			CHECK(chunk->get_cell(at, 0) == whole->get_cell(at, 0));
			CHECK(chunk->get_cell(at, 1) == whole->get_cell(at, 1));
		}
	}
}

TEST_CASE("[WorldGeneration][WorldGenerator] The seed decides the world") {
	Ref<WorldGrid> a = make_island(1)->generate();
	Ref<WorldGrid> b = make_island(1)->generate();
	Ref<WorldGrid> c = make_island(2)->generate();

	CHECK(a->get_values() == b->get_values());
	CHECK(same_cells(a, b, 0));
	CHECK(same_cells(a, b, 1));
	CHECK(a->get_values() != c->get_values());
}

TEST_CASE("[WorldGeneration][WorldGenerator] Each pass draws from its own seed") {
	Ref<WorldScatterPass> first;
	first.instantiate();
	first->set_source_id(WorldGrid::EMPTY);
	first->set_layer(1);
	first->set_cell_id(1);
	first->set_chance(0.5f);
	Ref<WorldScatterPass> second;
	second.instantiate();
	second->set_source_id(WorldGrid::EMPTY);
	second->set_layer(2);
	second->set_cell_id(1);
	second->set_chance(0.5f);

	Array passes;
	passes.push_back(first);
	passes.push_back(second);
	Ref<WorldGenerator> generator;
	generator.instantiate();
	generator->set_world_size(Vector3i(16, 16, 1));
	generator->set_layer_count(3);
	generator->set_passes(passes);

	Ref<WorldGrid> grid = generator->generate();
	CHECK(grid->get_cells(1) != grid->get_cells(2));
}

TEST_CASE("[WorldGeneration][WorldGenerator] A disabled pass and an empty slot are skipped") {
	Ref<FastNoiseLite> noise;
	noise.instantiate();
	Ref<WorldNoisePass> shape;
	shape.instantiate();
	shape->set_noise(noise);
	shape->set_enabled(false);

	Array passes;
	passes.push_back(shape);
	passes.push_back(Ref<WorldPass>());
	Ref<WorldGenerator> generator;
	generator.instantiate();
	generator->set_world_size(Vector3i(8, 8, 1));
	generator->set_passes(passes);

	Ref<WorldGrid> grid = generator->generate();
	REQUIRE(grid.is_valid());
	CHECK(grid->get_value(Vector3i(3, 3, 0)) == 0.0f);

	shape->set_enabled(true);
	CHECK(generator->generate()->get_value(Vector3i(3, 3, 0)) != 0.0f);
}

TEST_CASE("[WorldGeneration][WorldGenerator] The settings are clamped and a bad area is refused") {
	Ref<WorldGenerator> generator;
	generator.instantiate();
	generator->set_world_size(Vector3i(0, -4, 2));
	generator->set_layer_count(99);
	CHECK(generator->get_world_size() == Vector3i(1, 1, 2));
	CHECK(generator->get_layer_count() == WorldGrid::MAX_LAYERS);
	generator->set_layer_count(0);
	CHECK(generator->get_layer_count() == 1);

	MUTE_ERROR_PRINTING;
	CHECK(generator->generate_area(Vector3i(), Vector3i(0, 1, 1)).is_null());
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[WorldGeneration][WorldPalette] The saved forms refuse a negative id") {
	Dictionary tiles;
	tiles[-1] = Vector4i(0, 1, 1, 0);
	tiles[3] = Vector4i(0, 2, 2, 0);
	Dictionary items;
	items[-1] = Vector2i(1, 0);
	items[4] = Vector2i(2, 0);

	Ref<WorldPalette> palette;
	palette.instantiate();
	MUTE_ERROR_PRINTING;
	palette->set_tiles(tiles);
	palette->set_items(items);
	UNMUTE_ERROR_PRINTING;

	CHECK_FALSE(palette->has_tile(-1));
	CHECK(palette->has_tile(3));
	CHECK_FALSE(palette->has_item(-1));
	CHECK(palette->has_item(4));
}

TEST_CASE("[Stage][WorldGeneration][WorldPalette] Tiles paint the first plane and empty cells erase") {
	Ref<WorldGrid> grid = WorldGrid::create(Vector3i(), Vector3i(3, 1, 2), Vector3i(3, 1, 2), 1);
	grid->set_cell(Vector3i(0, 0, 0), 0, 1);
	grid->set_cell(Vector3i(1, 0, 0), 0, 2);
	grid->set_cell(Vector3i(2, 0, 0), 0, 9);
	grid->set_cell(Vector3i(0, 0, 1), 0, 1);

	Ref<WorldPalette> palette;
	palette.instantiate();
	palette->set_tile(1, 0, Vector2i(3, 4), 0);
	palette->set_tile(2, 1, Vector2i(0, 1), 2);
	CHECK(palette->has_tile(1));
	CHECK_FALSE(palette->has_tile(9));

	TileMapLayer *layer = heap_new(TileMapLayer);
	layer->set_cell(Vector2i(2, 0), 0, Vector2i(7, 7), 0);
	palette->paint_tiles(grid, 0, layer);

	CHECK(layer->get_cell_source_id(Vector2i(0, 0)) == 0);
	CHECK(layer->get_cell_atlas_coords(Vector2i(0, 0)) == Vector2i(3, 4));
	CHECK(layer->get_cell_source_id(Vector2i(1, 0)) == 1);
	CHECK(layer->get_cell_alternative_tile(Vector2i(1, 0)) == 2);
	// Id 9 has no tile, so the old tile under it goes.
	CHECK(layer->get_cell_source_id(Vector2i(2, 0)) == TileSet::INVALID_SOURCE);
	CHECK(layer->get_used_cells().size() == 2);

	palette->erase_tile(1);
	palette->paint_tiles(grid, 0, layer);
	CHECK(layer->get_cell_source_id(Vector2i(0, 0)) == TileSet::INVALID_SOURCE);
	heap_delete(layer);
}

TEST_CASE("[Stage][WorldGeneration][WorldPalette] Items paint every plane and empty cells erase") {
	Ref<WorldGrid> grid = WorldGrid::create(Vector3i(), Vector3i(2, 1, 2), Vector3i(2, 1, 2), 1);
	grid->set_cell(Vector3i(0, 0, 0), 0, 1);
	grid->set_cell(Vector3i(1, 0, 1), 0, 1);

	Ref<WorldPalette> palette;
	palette.instantiate();
	palette->set_item(1, 4, 10);
	CHECK(palette->has_item(1));

	GridMap *map = heap_new(GridMap);
	map->set_cell_item(Vector3i(1, 0, 0), 4);
	palette->paint_items(grid, 0, map);

	CHECK(map->get_cell_item(Vector3i(0, 0, 0)) == 4);
	CHECK(map->get_cell_item_orientation(Vector3i(0, 0, 0)) == 10);
	CHECK(map->get_cell_item(Vector3i(1, 0, 1)) == 4);
	CHECK(map->get_cell_item(Vector3i(1, 0, 0)) == GridMap::INVALID_CELL_ITEM);
	heap_delete(map);
}

TEST_CASE("[Stage][WorldGeneration][WorldPalette] A missing layer or target is refused") {
	Ref<WorldGrid> grid = WorldGrid::create(Vector3i(), Vector3i(2, 2, 1), Vector3i(2, 2, 1), 1);
	Ref<WorldPalette> palette;
	palette.instantiate();
	TileMapLayer *layer = heap_new(TileMapLayer);
	layer->set_cell(Vector2i(0, 0), 0, Vector2i(1, 1), 0);

	MUTE_ERROR_PRINTING;
	palette->paint_tiles(grid, 3, layer);
	palette->paint_tiles(grid, 0, nullptr);
	palette->paint_items(grid, 0, nullptr);
	UNMUTE_ERROR_PRINTING;
	CHECK(layer->get_cell_source_id(Vector2i(0, 0)) == 0);
	heap_delete(layer);
}

} // namespace TestWorldGeneration
