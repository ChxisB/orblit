/**************************************************************************/
/*  test_ground_heightmap.h                                               */

#pragma once

#include "../ground_spatial.h"
#include "../ground_stroke.h"
#include "../ground_tile.h"

#include "core/io/image.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestGroundHeightMap {

static constexpr int TILE = 64;

static Array emitted(int in_count) {
	Array entries;
	for (int i = 0; i < in_count; i++) {
		entries.push_back(Array());
	}
	return entries;
}

static Ref<GroundTile> make_tile(float in_height_arg) {
	Ref<GroundTile> tile;
	tile.instantiate();
	tile->set_size(TILE);
	for (int y = 0; y < TILE; y++) {
		for (int x = 0; x < TILE; x++) {
			tile->set_height(x, y, in_height_arg);
		}
	}
	return tile;
}

static Ref<GroundTile> make_bumpy_tile() {
	Ref<GroundTile> tile = make_tile(0.0f);
	for (int y = 0; y < TILE; y++) {
		for (int x = 0; x < TILE; x++) {
			tile->set_height(x, y, x * 0.5f + y);
		}
	}
	return tile;
}

static Ground3D *make_ground() {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(TILE);
	return ground;
}

static Ref<Image> make_image(int in_width_arg, int in_height_arg, float in_value) {
	Ref<Image> image = Image::create_empty(in_width_arg, in_height_arg, false, Image::FORMAT_RF);
	image->fill(Color(in_value, 0.0f, 0.0f, 1.0f));
	return image;
}

static Ref<GroundStroke> make_stroke() {
	Ref<GroundStroke> stroke;
	stroke.instantiate();
	return stroke;
}

static const Vector2 UNIT(0.0f, 1.0f);

TEST_CASE("[Ground][Ground3D] An export reads the heights of every tile it covers") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_bumpy_tile());
	ground->add_tile(Vector2i(1, 0), make_tile(100.0f));

	const Ref<Image> image = ground->get_height_image(Rect2i(60, 2, 8, 3));
	REQUIRE(image.is_valid());
	CHECK(image->get_format() == Image::FORMAT_RF);
	CHECK(image->get_size() == Vector2i(8, 3));
	CHECK(image->get_pixel(0, 0).r == doctest::Approx(60 * 0.5f + 2));
	CHECK(image->get_pixel(3, 2).r == doctest::Approx(63 * 0.5f + 4));
	CHECK(image->get_pixel(4, 0).r == doctest::Approx(100.0f));
	CHECK(image->get_pixel(7, 2).r == doctest::Approx(100.0f));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] A texel with no tile exports as NaN") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(3.0f));

	const Ref<Image> image = ground->get_height_image(Rect2i(-2, 0, 4, 1));
	REQUIRE(image.is_valid());
	CHECK(Math::is_nan(image->get_pixel(0, 0).r));
	CHECK(Math::is_nan(image->get_pixel(1, 0).r));
	CHECK(image->get_pixel(2, 0).r == doctest::Approx(3.0f));
	CHECK(image->get_pixel(3, 0).r == doctest::Approx(3.0f));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] An export refuses an empty area, a huge area and one outside the window") {
	Ground3D *ground = make_ground();
	MUTE_ERROR_PRINTING;
	CHECK(ground->get_height_image(Rect2i(0, 0, 0, 4)).is_null());
	CHECK(ground->get_height_image(Rect2i(64 * TILE - 1, 0, 2, 2)).is_null());
	CHECK(ground->get_height_image(Rect2i(INT32_MAX, 0, 2, 2)).is_null());
	// Inside the window of a ground with large tiles, but over the pixel limit of an image.
	Ground3D *large = heap_new(Ground3D);
	large->set_tile_size(GroundTile::MAX_SIZE);
	CHECK(large->get_height_image(Rect2i(0, 0, 16385, 16385)).is_null());
	UNMUTE_ERROR_PRINTING;
	heap_delete(large);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] An exported area imports back as the same ground") {
	Ground3D *source = make_ground();
	source->add_tile(Vector2i(0, 0), make_bumpy_tile());
	source->add_tile(Vector2i(1, 0), make_tile(7.0f));
	source->add_tile(Vector2i(0, 1), make_tile(-2.0f));
	const Ref<Image> image = source->get_height_image(Rect2i(0, 0, 2 * TILE, 2 * TILE));
	REQUIRE(image.is_valid());

	Ground3D *copy = make_ground();
	copy->import_height_image(image, Vector2i(0, 0), UNIT, Ref<GroundStroke>());
	CHECK(copy->has_tile(Vector2i(0, 0)));
	CHECK(copy->has_tile(Vector2i(1, 0)));
	CHECK(copy->has_tile(Vector2i(0, 1)));
	// The tile with no data in the export is not made.
	CHECK_FALSE(copy->has_tile(Vector2i(1, 1)));
	for (const Vector2i &coord : { Vector2i(0, 0), Vector2i(1, 0), Vector2i(0, 1) }) {
		for (int y = 0; y < TILE; y += 9) {
			for (int x = 0; x < TILE; x += 7) {
				CHECK(copy->get_tile(coord)->get_height(x, y) == source->get_tile(coord)->get_height(x, y));
			}
		}
	}
	heap_delete(copy);
	heap_delete(source);
}

TEST_CASE("[Ground][Ground3D] The range sets what value 0 and value 1 become") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0.0f));
	Ref<Image> image = Image::create_empty(3, 1, false, Image::FORMAT_RF);
	image->set_pixel(0, 0, Color(0.0f, 0.0f, 0.0f, 1.0f));
	image->set_pixel(1, 0, Color(0.5f, 0.0f, 0.0f, 1.0f));
	image->set_pixel(2, 0, Color(1.0f, 0.0f, 0.0f, 1.0f));

	ground->import_height_image(image, Vector2i(3, 4), Vector2(10.0f, 20.0f), Ref<GroundStroke>());
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(3, 4) == doctest::Approx(10.0f));
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(4, 4) == doctest::Approx(15.0f));
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(5, 4) == doctest::Approx(20.0f));
	// The texels around the image are not touched.
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(2, 4) == 0.0f);
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(6, 4) == 0.0f);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] A 16-bit image keeps its 16 bits") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0.0f));
	const uint16_t raw[3] = { 1, 32768, 65535 };
	Vector<uint8_t> bytes;
	bytes.resize(sizeof(raw));
	memcpy(bytes.ptrw(), raw, sizeof(raw));
	const Ref<Image> image = Image::create_from_data(3, 1, false, Image::FORMAT_R16, bytes);
	REQUIRE(image.is_valid());

	ground->import_height_image(image, Vector2i(0, 0), Vector2(0.0f, 65535.0f), Ref<GroundStroke>());
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(0, 0) == doctest::Approx(1.0f));
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(1, 0) == doctest::Approx(32768.0f));
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(2, 0) == doctest::Approx(65535.0f));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] An 8-bit gray image reads as its brightness") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0.0f));
	Vector<uint8_t> bytes;
	bytes.push_back(0);
	bytes.push_back(255);
	const Ref<Image> image = Image::create_from_data(2, 1, false, Image::FORMAT_L8, bytes);
	REQUIRE(image.is_valid());

	ground->import_height_image(image, Vector2i(0, 0), Vector2(0.0f, 2.0f), Ref<GroundStroke>());
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(0, 0) == doctest::Approx(0.0f));
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(1, 0) == doctest::Approx(2.0f));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] A pixel that is not finite writes nothing and makes no tile") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(5.0f));
	Ref<Image> image = Image::create_empty(3, 1, false, Image::FORMAT_RF);
	image->set_pixel(0, 0, Color(Math::NaN, 0.0f, 0.0f, 1.0f));
	image->set_pixel(1, 0, Color(Math::INF, 0.0f, 0.0f, 1.0f));
	image->set_pixel(2, 0, Color(3.0f, 0.0f, 0.0f, 1.0f));
	ground->import_height_image(image, Vector2i(0, 0), UNIT, Ref<GroundStroke>());
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(0, 0) == 5.0f);
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(1, 0) == 5.0f);
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(2, 0) == 3.0f);

	ground->import_height_image(make_image(4, 4, Math::NaN), Vector2i(TILE, 0), UNIT, Ref<GroundStroke>());
	CHECK_FALSE(ground->has_tile(Vector2i(1, 0)));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] An image over missing tiles makes them, and over the edge of one it makes both") {
	Ground3D *ground = make_ground();
	ground->import_height_image(make_image(8, 8, 4.0f), Vector2i(-4, TILE - 4), UNIT, Ref<GroundStroke>());
	CHECK(ground->has_tile(Vector2i(-1, 0)));
	CHECK(ground->has_tile(Vector2i(0, 0)));
	CHECK(ground->has_tile(Vector2i(-1, 1)));
	CHECK(ground->has_tile(Vector2i(0, 1)));
	CHECK(ground->get_tile(Vector2i(-1, 0))->get_height(TILE - 1, TILE - 1) == 4.0f);
	CHECK(ground->get_tile(Vector2i(0, 1))->get_height(3, 3) == 4.0f);
	// A tile made by the import is empty outside the image.
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(10, 10) == 0.0f);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] An import that does not fit changes nothing") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(1.0f));
	MUTE_ERROR_PRINTING;
	// Reaches tile 64, which is outside the window.
	ground->import_height_image(make_image(2, 2, 9.0f), Vector2i(64 * TILE - 1, 0), UNIT, Ref<GroundStroke>());
	ground->import_height_image(make_image(2, 2, 9.0f), Vector2i(INT32_MAX, 0), UNIT, Ref<GroundStroke>());
	// More missing tiles than a ground can hold.
	ground->import_height_image(make_image(33 * TILE, 32 * TILE, 9.0f), Vector2i(0, 0), UNIT, Ref<GroundStroke>());
	ground->import_height_image(Ref<Image>(), Vector2i(0, 0), UNIT, Ref<GroundStroke>());
	ground->import_height_image(make_image(2, 2, 9.0f), Vector2i(0, 0), Vector2(0.0f, Math::NaN), Ref<GroundStroke>());
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(ground->has_tile(Vector2i(63, 0)));
	CHECK_FALSE(ground->has_tile(Vector2i(1, 0)));
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(0, 0) == 1.0f);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] An import records the blocks it edits and undo puts the heights back") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_bumpy_tile());
	const Ref<GroundStroke> stroke = make_stroke();

	// Eight texels across the block edge at 32 touch four blocks.
	ground->import_height_image(make_image(8, 8, 7.0f), Vector2i(28, 28), UNIT, stroke);
	CHECK(stroke->get_block_count() == 4);
	const Ref<GroundTile> tile = ground->get_tile(Vector2i(0, 0));
	CHECK(tile->get_height(30, 30) == 7.0f);

	ground->undo_stroke(stroke);
	CHECK(tile->get_height(30, 30) == doctest::Approx(30 * 0.5f + 30));
	CHECK(tile->get_height(35, 35) == doctest::Approx(35 * 0.5f + 35));

	ground->redo_stroke(stroke);
	CHECK(tile->get_height(30, 30) == 7.0f);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] A tile an import made stays flat after undo") {
	Ground3D *ground = make_ground();
	const Ref<GroundStroke> stroke = make_stroke();
	ground->import_height_image(make_image(4, 4, 6.0f), Vector2i(0, 0), UNIT, stroke);
	REQUIRE(ground->has_tile(Vector2i(0, 0)));
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(1, 1) == 6.0f);
	ground->undo_stroke(stroke);
	CHECK(ground->has_tile(Vector2i(0, 0)));
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(1, 1) == 0.0f);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] An import signals each tile it edits once and the surface follows") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0.0f));
	ground->add_tile(Vector2i(1, 0), make_tile(0.0f));
	SIGNAL_WATCH(ground->get_tile(Vector2i(0, 0)).ptr(), "changed");
	SIGNAL_WATCH(ground->get_tile(Vector2i(1, 0)).ptr(), "changed");

	ground->import_height_image(make_image(8, 8, 7.0f), Vector2i(60, 4), UNIT, Ref<GroundStroke>());
	SIGNAL_CHECK("changed", emitted(2));
	CHECK(ground->get_height_at(Vector2(62.0f, 6.0f)) == doctest::Approx(7.0f));
	CHECK(ground->get_height_at(Vector2(66.0f, 6.0f)) == doctest::Approx(7.0f));

	SIGNAL_UNWATCH(ground->get_tile(Vector2i(0, 0)).ptr(), "changed");
	SIGNAL_UNWATCH(ground->get_tile(Vector2i(1, 0)).ptr(), "changed");
	heap_delete(ground);
}

} // namespace TestGroundHeightMap
