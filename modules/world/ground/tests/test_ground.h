/**************************************************************************/
/*  test_ground.h                                                         */

#pragma once

#include "../cover_texel.h"
#include "../ground_brush.h"
#include "../ground_shader.h"
#include "../ground_spatial.h"
#include "../ground_stroke.h"
#include "../ground_tile.h"

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestGround {

static Ref<GroundTile> make_tile(int in_size_arg, float in_base_x) {
	Ref<GroundTile> tile;
	tile.instantiate();
	tile->set_size(in_size_arg);
	for (int y = 0; y < in_size_arg; y++) {
		for (int x = 0; x < in_size_arg; x++) {
			tile->set_height(x, y, (in_base_x + x) * 0.5f);
		}
	}
	return tile;
}

TEST_CASE("[Ground][CoverTexel] Fields at their limits do not overlap") {
	CoverTexel::Fields all;
	all.base = CoverTexel::BASE_MAX;
	all.overlay = CoverTexel::OVERLAY_MAX;
	all.blend = CoverTexel::BLEND_MAX;
	all.uv_angle = CoverTexel::UV_ANGLE_MAX;
	all.uv_scale = CoverTexel::UV_SCALE_MAX;
	all.hole = true;
	all.navigation = true;
	all.automatic = true;
	const CoverTexel full = CoverTexel::make(all);

	// Bits 3 to 6 are reserved, so every other bit is set and no field shares one.
	CHECK(full.to_bits() == 0xFFFFFF87u);
	CHECK(full.get_base() == CoverTexel::BASE_MAX);
	CHECK(full.get_overlay() == CoverTexel::OVERLAY_MAX);
	CHECK(full.get_blend() == CoverTexel::BLEND_MAX);
	CHECK(full.get_uv_angle() == CoverTexel::UV_ANGLE_MAX);
	CHECK(full.get_uv_scale() == CoverTexel::UV_SCALE_MAX);
	CHECK(full.is_hole());
	CHECK(full.is_navigation());
	CHECK(full.is_automatic());

	// Each field set alone lands on its own bits and reads back alone.
	CoverTexel::Fields one;
	one.base = 5;
	CHECK(CoverTexel::make(one).to_bits() == (5u << 27));
	one = CoverTexel::Fields();
	one.overlay = 9;
	CHECK(CoverTexel::make(one).to_bits() == (9u << 22));
	one = CoverTexel::Fields();
	one.blend = 200;
	CHECK(CoverTexel::make(one).to_bits() == (200u << 14));
	one = CoverTexel::Fields();
	one.uv_angle = 11;
	CHECK(CoverTexel::make(one).to_bits() == (11u << 10));
	one = CoverTexel::Fields();
	one.uv_scale = 6;
	CHECK(CoverTexel::make(one).to_bits() == (6u << 7));
	one = CoverTexel::Fields();
	one.hole = true;
	CHECK(CoverTexel::make(one).to_bits() == 4u);
	one = CoverTexel::Fields();
	one.navigation = true;
	CHECK(CoverTexel::make(one).to_bits() == 2u);
	one = CoverTexel::Fields();
	one.automatic = true;
	CHECK(CoverTexel::make(one).to_bits() == 1u);
}

TEST_CASE("[Ground][CoverTexel] A field out of range is refused") {
	CoverTexel::Fields fields;
	fields.base = CoverTexel::BASE_MAX + 1;
	CHECK_FALSE(CoverTexel::is_valid(fields));

	MUTE_ERROR_PRINTING;
	const CoverTexel refused = CoverTexel::make(fields);
	UNMUTE_ERROR_PRINTING;
	CHECK(refused.to_bits() == 0u);
}

TEST_CASE("[Ground][CoverTexel] Bits that are a float NaN survive") {
	// Signaling NaN, quiet NaN with a payload, and every bit set.
	const uint32_t patterns[] = { 0x7F800001u, 0x7FC00001u, 0xFFFFFFFFu, 0xFFFFFC87u };
	for (const uint32_t bits : patterns) {
		const float stored = CoverTexel::from_bits(bits).to_float();
		CHECK(CoverTexel::from_float(stored).to_bits() == bits);
	}
}

TEST_CASE("[Ground][GroundTile] A new tile is empty and checks its size") {
	Ref<GroundTile> tile;
	tile.instantiate();
	CHECK(tile->get_height(3, 4) == 0.0f);
	CHECK(tile->get_cover(3, 4) == 0u);
	CHECK(tile->get_color(3, 4) == Color(0, 0, 0, 0));

	const int good[] = { 64, 128, 256, 512, 1024 };
	for (const int size : good) {
		CHECK(GroundTile::is_valid_size(size));
	}
	const int bad[] = { 0, 32, 100, 2048, -64 };
	for (const int size : bad) {
		CHECK_FALSE(GroundTile::is_valid_size(size));
	}

	MUTE_ERROR_PRINTING;
	tile->set_size(100);
	UNMUTE_ERROR_PRINTING;
	CHECK(tile->get_size() == 256);
}

TEST_CASE("[Ground][GroundTile] A texel outside the tile reads as zero") {
	Ref<GroundTile> tile;
	tile.instantiate();
	tile->set_size(64);

	MUTE_ERROR_PRINTING;
	tile->set_height(64, 0, 5.0f);
	CHECK(tile->get_height(64, 0) == 0.0f);
	CHECK(tile->get_height(0, -1) == 0.0f);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Ground][GroundTile] Height range covers every texel") {
	Ref<GroundTile> tile;
	tile.instantiate();
	tile->set_size(64);
	CHECK(tile->get_height_range() == Vector2(0, 0));

	tile->set_height(1, 1, -3.0f);
	tile->set_height(2, 2, 7.0f);
	CHECK(tile->get_height_range() == Vector2(-3, 7));
}

TEST_CASE("[Ground][GroundTile] Saved and loaded in the binary format") {
	Ref<GroundTile> tile;
	tile.instantiate();
	tile->set_size(64);
	for (int y = 0; y < 64; y++) {
		for (int x = 0; x < 64; x++) {
			tile->set_height(x, y, float((x * 31 + y * 17) % 97) * 0.25f);
			tile->set_cover(x, y, uint32_t(x) * 2654435761u ^ uint32_t(y) * 40503u);
			tile->set_color(x, y, Color::from_rgba8(x, y, x ^ y, 255));
		}
	}
	// A NaN pattern in the cover map is the case a conversion would break first.
	tile->set_cover(5, 6, 0xFFFFFFFFu);

	const String path = TestUtils::get_temp_path("ground_tile.oresb");
	CHECK(ResourceSaver::save(tile, path) == OK);
	const Ref<GroundTile> loaded = ResourceLoader::load(path);
	REQUIRE(loaded.is_valid());
	REQUIRE(loaded->get_size() == 64);

	bool equal = true;
	for (int y = 0; y < 64; y++) {
		for (int x = 0; x < 64; x++) {
			equal = equal && tile->get_height(x, y) == loaded->get_height(x, y);
			equal = equal && tile->get_cover(x, y) == loaded->get_cover(x, y);
			equal = equal && tile->get_color(x, y) == loaded->get_color(x, y);
		}
	}
	CHECK(equal);
	CHECK(loaded->get_cover(5, 6) == 0xFFFFFFFFu);
}

TEST_CASE("[Ground][GroundShader][Stage] The shader with weather compiles") {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code(GroundShader::get_code());

	CHECK_FALSE(GroundShader::get_code().contains("// weather"));
	List<PropertyInfo> uniforms;
	shader->get_shader_uniform_list(&uniforms);
	CHECK_FALSE(uniforms.is_empty());
}

TEST_CASE("[Ground][Ground3D] Height is exact at a texel and linear between") {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(64);
	ground->add_tile(Vector2i(0, 0), make_tile(64, 0.0f));

	CHECK(ground->get_height_at(Vector2(10, 5)) == doctest::Approx(5.0f));
	CHECK(ground->get_height_at(Vector2(10.5f, 5)) == doctest::Approx(5.25f));
	CHECK(ground->get_height_at(Vector2(10.5f, 5.5f)) == doctest::Approx(5.25f));

	ground->set_vertex_spacing(2.0f);
	CHECK(ground->get_height_at(Vector2(20, 10)) == doctest::Approx(5.0f));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] Height in a bent cell follows the drawn triangle") {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(64);
	Ref<GroundTile> tile = make_tile(64, 0.0f);
	// The cell at texel (10, 10) is split from (11, 10) to (10, 11).
	tile->set_height(10, 10, 0.0f);
	tile->set_height(11, 10, 10.0f);
	tile->set_height(10, 11, 20.0f);
	tile->set_height(11, 11, 0.0f);
	ground->add_tile(Vector2i(0, 0), tile);

	CHECK(ground->get_height_at(Vector2(10.25f, 10.25f)) == doctest::Approx(7.5f));
	CHECK(ground->get_height_at(Vector2(10.75f, 10.75f)) == doctest::Approx(7.5f));
	CHECK(ground->get_height_at(Vector2(11, 10)) == doctest::Approx(10.0f));
	CHECK(ground->get_height_at(Vector2(10, 11)) == doctest::Approx(20.0f));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] Height is NaN over a hole and for a position that is not finite") {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(64);
	Ref<GroundTile> tile = make_tile(64, 0.0f);
	tile->set_cover(20, 15, CoverTexel::from_bits(0).with_hole(true).to_bits());
	ground->add_tile(Vector2i(0, 0), tile);

	CHECK(Math::is_nan(ground->get_height_at(Vector2(19.8f, 14.8f))));
	CHECK(Math::is_nan(ground->get_height_at(Vector2(20.2f, 15.2f))));
	CHECK_FALSE(Math::is_nan(ground->get_height_at(Vector2(19.2f, 14.2f))));
	CHECK(Math::is_nan(ground->get_height_at(Vector2(Math::NaN, 5))));
	CHECK(Math::is_nan(ground->get_height_at(Vector2(Math::INF, 5))));
	CHECK(Math::is_nan(ground->get_height_at(Vector2(5, 1e30f))));
	heap_delete(ground);
}

TEST_CASE("[Ground][GroundTile] A hole texel has no solid height") {
	Ref<GroundTile> tile = make_tile(64, 0.0f);
	tile->set_cover(3, 4, CoverTexel::from_bits(0).with_hole(true).to_bits());

	CHECK(Math::is_nan(tile->get_solid_height(3, 4)));
	CHECK(tile->get_solid_height(4, 4) == doctest::Approx(2.0f));
	CHECK(tile->get_height(3, 4) == doctest::Approx(1.5f));

	Vector<real_t> out;
	out.resize(8);
	out.fill(-1.0f);
	tile->write_solid_heights(Vector2i(3, 2), 4, out.ptrw());
	CHECK(out[0] == doctest::Approx(0.0f));
	CHECK(out[2] == doctest::Approx(1.0f));
	CHECK(out[3] == doctest::Approx(-1.0f));
	CHECK(out[7] == doctest::Approx(-1.0f));

	tile->set_cover(1, 1, CoverTexel::from_bits(0).with_hole(true).to_bits());
	tile->write_solid_heights(Vector2i(3, 2), 4, out.ptrw());
	CHECK(Math::is_nan(out[5]));
	CHECK(out[6] == doctest::Approx(1.0f));
}

TEST_CASE("[Ground][Ground3D] Height is continuous across a tile seam") {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(64);
	ground->add_tile(Vector2i(0, 0), make_tile(64, 0.0f));
	ground->add_tile(Vector2i(1, 0), make_tile(64, 64.0f));
	ground->add_tile(Vector2i(2, 0), make_tile(64, 128.0f));

	CHECK(ground->get_height_at(Vector2(63.5f, 3)) == doctest::Approx(31.75f));
	CHECK(ground->get_height_at(Vector2(63.999f, 3)) == doctest::Approx(31.9995f));
	CHECK(ground->get_height_at(Vector2(64.001f, 3)) == doctest::Approx(32.0005f));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] Height is NaN over a missing tile and reads negative tiles") {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(64);
	ground->add_tile(Vector2i(0, 0), make_tile(64, 0.0f));

	CHECK(Math::is_nan(ground->get_height_at(Vector2(200, 5))));
	CHECK(Math::is_nan(ground->get_height_at(Vector2(-5, 5))));
	// The last cell borders a tile that is not there.
	CHECK(Math::is_nan(ground->get_height_at(Vector2(63.5f, 5))));

	ground->add_tile(Vector2i(-1, 0), make_tile(64, -64.0f));
	CHECK(ground->get_height_at(Vector2(-5, 5)) == doctest::Approx(-2.5f));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] Tiles are added, found and removed") {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(64);
	Ref<GroundTile> tile = make_tile(64, 0.0f);

	CHECK_FALSE(ground->has_tile(Vector2i(1, 2)));
	ground->add_tile(Vector2i(1, 2), tile);
	CHECK(ground->has_tile(Vector2i(1, 2)));
	CHECK(ground->get_tile(Vector2i(1, 2)) == tile);

	MUTE_ERROR_PRINTING;
	Ref<GroundTile> wrong_size = make_tile(128, 0.0f);
	ground->add_tile(Vector2i(5, 5), wrong_size);
	ground->add_tile(Vector2i(1, 2), make_tile(64, 0.0f));
	ground->set_vertex_spacing(0.0f);
	ground->set_tile_size(128);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(ground->has_tile(Vector2i(5, 5)));
	CHECK(ground->get_tile(Vector2i(1, 2)) == tile);
	CHECK(ground->get_vertex_spacing() == 1.0f);
	CHECK(ground->get_tile_size() == 64);

	ground->remove_tile(Vector2i(1, 2));
	CHECK_FALSE(ground->has_tile(Vector2i(1, 2)));
	heap_delete(ground);
}

static Ref<GroundBrush> make_brush(GroundBrush::Mode in_mode, float in_strength) {
	Ref<GroundBrush> brush;
	brush.instantiate();
	brush->set_mode(in_mode);
	brush->set_radius(8.0f);
	brush->set_strength(in_strength);
	brush->set_falloff(0.5f);
	return brush;
}

// Heights that differ from texel to texel, so every mode has something to change.
static Ref<GroundTile> make_bumpy_tile() {
	Ref<GroundTile> tile;
	tile.instantiate();
	tile->set_size(64);
	for (int y = 0; y < 64; y++) {
		for (int x = 0; x < 64; x++) {
			tile->set_height(x, y, float((x * 7 + y * 13) % 5));
		}
	}
	return tile;
}

// A ground of 64 texel bumpy tiles, `in_count` tiles on each side.
static Ground3D *make_ground(int in_count) {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(64);
	for (int z = 0; z < in_count; z++) {
		for (int x = 0; x < in_count; x++) {
			ground->add_tile(Vector2i(x, z), make_bumpy_tile());
		}
	}
	return ground;
}

static Ref<GroundStroke> make_stroke() {
	Ref<GroundStroke> stroke;
	stroke.instantiate();
	return stroke;
}

// Every layer of every texel as raw words, so two states compare bit for bit.
static Vector<uint32_t> snapshot(const Ref<GroundTile> &in_tile) {
	Vector<uint32_t> words;
	const int size = in_tile->get_size();
	for (int y = 0; y < size; y++) {
		for (int x = 0; x < size; x++) {
			words.push_back(CoverTexel::from_float(in_tile->get_height(x, y)).to_bits());
			words.push_back(in_tile->get_cover(x, y));
			words.push_back(in_tile->get_color(x, y).to_rgba32());
		}
	}
	return words;
}

static Vector<uint32_t> snapshot_all(const Ground3D *in_ground, int in_count) {
	Vector<uint32_t> words;
	for (int z = 0; z < in_count; z++) {
		for (int x = 0; x < in_count; x++) {
			words.append_array(snapshot(in_ground->get_tile(Vector2i(x, z))));
		}
	}
	return words;
}

static bool same_words(const Vector<uint32_t> &in_a_arg, const Vector<uint32_t> &in_b_arg) {
	return in_a_arg.size() == in_b_arg.size() && memcmp(in_a_arg.ptr(), in_b_arg.ptr(), in_a_arg.size() * sizeof(uint32_t)) == 0;
}

struct Changes {
	int inside = 0;
	int outside = 0;
};

// Counts the texels of one 64 texel tile that differ, by distance from a center.
static Changes count_changes(const Vector<uint32_t> &in_before, const Vector<uint32_t> &in_after, const Vector2 &in_center, float in_radius) {
	Changes changes;
	for (int i = 0; i < 64 * 64; i++) {
		const bool differs = in_before[i * 3] != in_after[i * 3] || in_before[i * 3 + 1] != in_after[i * 3 + 1] || in_before[i * 3 + 2] != in_after[i * 3 + 2];
		if (!differs) {
			continue;
		}
		const bool is_inside = (Vector2(i % 64, i / 64) - in_center).length() <= in_radius;
		(is_inside ? changes.inside : changes.outside)++;
	}
	return changes;
}

static Array emitted(int in_count) {
	Array entries;
	for (int i = 0; i < in_count; i++) {
		entries.push_back(Array());
	}
	return entries;
}

TEST_CASE("[Ground][GroundBrush] The weight is one inside, zero outside and falls with falloff") {
	Ref<GroundBrush> brush = make_brush(GroundBrush::MODE_RAISE, 1.0f);
	CHECK(brush->get_weight(0.0f) == 1.0f);
	CHECK(brush->get_weight(0.5f) == 1.0f);
	CHECK(brush->get_weight(0.75f) == doctest::Approx(0.5f));
	CHECK(brush->get_weight(1.0f) == doctest::Approx(0.0f));
	CHECK(brush->get_weight(1.01f) == 0.0f);
	CHECK(brush->get_weight(0.6f) > brush->get_weight(0.9f));

	brush->set_falloff(0.0f);
	CHECK(brush->get_weight(0.99f) == 1.0f);
	CHECK(brush->get_weight(1.01f) == 0.0f);
}

TEST_CASE("[Ground][GroundBrush] A bad value is refused and the old one stays") {
	Ref<GroundBrush> brush = make_brush(GroundBrush::MODE_RAISE, 0.25f);
	MUTE_ERROR_PRINTING;
	brush->set_radius(-1.0f);
	brush->set_radius(0.0f);
	brush->set_strength(Math::NaN);
	brush->set_strength(-0.5f);
	brush->set_falloff(2.0f);
	brush->set_texture_id(32);
	brush->set_height(Math::INF);
	UNMUTE_ERROR_PRINTING;
	CHECK(brush->get_radius() == 8.0f);
	CHECK(brush->get_strength() == 0.25f);
	CHECK(brush->get_falloff() == 0.5f);
	CHECK(brush->get_texture_id() == 0);
	CHECK(brush->get_height() == 0.0f);
}

TEST_CASE("[Ground][Ground3D] Every mode changes texels inside the radius and none outside") {
	const GroundBrush::Mode modes[] = {
		GroundBrush::MODE_RAISE, GroundBrush::MODE_LOWER, GroundBrush::MODE_SMOOTH, GroundBrush::MODE_FLATTEN,
		GroundBrush::MODE_SLOPE, GroundBrush::MODE_PAINT, GroundBrush::MODE_SPRAY, GroundBrush::MODE_REPLACE,
		GroundBrush::MODE_AUTO, GroundBrush::MODE_HOLE, GroundBrush::MODE_NAVIGATION, GroundBrush::MODE_COLOR
	};
	for (const GroundBrush::Mode mode : modes) {
		Ground3D *ground = make_ground(1);
		const Ref<GroundTile> tile = ground->get_tile(Vector2i(0, 0));
		Ref<GroundBrush> brush = make_brush(mode, 0.5f);
		brush->set_height(3.0f);
		brush->set_texture_id(4);
		brush->set_color(Color(1, 0, 0));
		brush->set_slope_start(Vector3(24, 0, 32));
		brush->set_slope_end(Vector3(40, 8, 32));

		const Vector<uint32_t> before = snapshot(tile);
		ground->apply_brush(brush, Vector2(32, 32), make_stroke());
		const Changes changes = count_changes(before, snapshot(tile), Vector2(32, 32), 8.0f);
		CAPTURE(mode);
		CHECK(changes.inside > 0);
		CHECK(changes.outside == 0);
		heap_delete(ground);
	}
}

TEST_CASE("[Ground][Ground3D] Height modes give the expected value at the center") {
	Ground3D *ground = make_ground(1);
	const Ref<GroundTile> tile = ground->get_tile(Vector2i(0, 0));
	const Ref<GroundStroke> stroke = make_stroke();
	const float start = tile->get_height(32, 32);

	ground->apply_brush(make_brush(GroundBrush::MODE_RAISE, 0.5f), Vector2(32, 32), stroke);
	CHECK(tile->get_height(32, 32) == doctest::Approx(start + 0.5f));
	// Past the radius nothing moves.
	CHECK(tile->get_height(41, 32) == make_bumpy_tile()->get_height(41, 32));

	ground->apply_brush(make_brush(GroundBrush::MODE_LOWER, 0.5f), Vector2(32, 32), stroke);
	CHECK(tile->get_height(32, 32) == doctest::Approx(start));

	float sum = 0.0f;
	for (int y = 31; y <= 33; y++) {
		for (int x = 31; x <= 33; x++) {
			sum += tile->get_height(x, y);
		}
	}
	ground->apply_brush(make_brush(GroundBrush::MODE_SMOOTH, 1.0f), Vector2(32, 32), stroke);
	CHECK(tile->get_height(32, 32) == doctest::Approx(sum / 9.0f));

	Ref<GroundBrush> flatten = make_brush(GroundBrush::MODE_FLATTEN, 1.0f);
	flatten->set_height(3.0f);
	ground->apply_brush(flatten, Vector2(32, 32), stroke);
	CHECK(tile->get_height(32, 32) == doctest::Approx(3.0f));

	Ref<GroundBrush> slope = make_brush(GroundBrush::MODE_SLOPE, 1.0f);
	slope->set_slope_start(Vector3(24, 0, 32));
	slope->set_slope_end(Vector3(40, 8, 32));
	ground->apply_brush(slope, Vector2(32, 32), stroke);
	CHECK(tile->get_height(32, 32) == doctest::Approx(4.0f));
	CHECK(tile->get_height(36, 32) == doctest::Approx(6.0f));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] Smooth gives the same result when the texel order is reversed") {
	const Ref<GroundTile> forward = make_bumpy_tile();
	Ref<GroundTile> backward;
	backward.instantiate();
	backward->set_size(64);
	for (int y = 0; y < 64; y++) {
		for (int x = 0; x < 64; x++) {
			backward->set_height(x, y, forward->get_height(63 - x, 63 - y));
		}
	}
	Ground3D *first = heap_new(Ground3D);
	first->set_tile_size(64);
	first->add_tile(Vector2i(0, 0), forward);
	Ground3D *second = heap_new(Ground3D);
	second->set_tile_size(64);
	second->add_tile(Vector2i(0, 0), backward);

	const Ref<GroundBrush> brush = make_brush(GroundBrush::MODE_SMOOTH, 1.0f);
	const Vector<uint32_t> before = snapshot(forward);
	first->apply_brush(brush, Vector2(32, 32), make_stroke());
	// The mirror of texel 32 is texel 31.
	second->apply_brush(brush, Vector2(31, 31), make_stroke());

	CHECK(count_changes(before, snapshot(forward), Vector2(32, 32), 8.0f).inside > 0);
	for (int y = 0; y < 64; y++) {
		for (int x = 0; x < 64; x++) {
			CHECK(forward->get_height(x, y) == doctest::Approx(backward->get_height(63 - x, 63 - y)));
		}
	}
	heap_delete(first);
	heap_delete(second);
}

TEST_CASE("[Ground][Ground3D] Cover modes set the fields they name") {
	Ground3D *ground = make_ground(1);
	const Ref<GroundTile> tile = ground->get_tile(Vector2i(0, 0));
	const Ref<GroundStroke> stroke = make_stroke();

	Ref<GroundBrush> paint = make_brush(GroundBrush::MODE_PAINT, 1.0f);
	paint->set_texture_id(5);
	ground->apply_brush(paint, Vector2(32, 32), stroke);
	CHECK(CoverTexel::from_bits(tile->get_cover(32, 32)).get_base() == 5);
	CHECK(CoverTexel::from_bits(tile->get_cover(41, 32)).get_base() == 0);

	Ref<GroundBrush> spray = make_brush(GroundBrush::MODE_SPRAY, 0.5f);
	spray->set_texture_id(3);
	ground->apply_brush(spray, Vector2(32, 32), stroke);
	CHECK(CoverTexel::from_bits(tile->get_cover(32, 32)).get_overlay() == 3);
	CHECK(CoverTexel::from_bits(tile->get_cover(32, 32)).get_blend() == 128);
	ground->apply_brush(spray, Vector2(32, 32), stroke);
	CHECK(CoverTexel::from_bits(tile->get_cover(32, 32)).get_blend() == CoverTexel::BLEND_MAX);

	CoverTexel::Fields other;
	other.base = 1;
	tile->set_cover(33, 32, CoverTexel::make(other).to_bits());
	Ref<GroundBrush> replace = make_brush(GroundBrush::MODE_REPLACE, 1.0f);
	replace->set_replace_id(5);
	replace->set_texture_id(7);
	ground->apply_brush(replace, Vector2(32, 32), stroke);
	CHECK(CoverTexel::from_bits(tile->get_cover(32, 32)).get_base() == 7);
	CHECK(CoverTexel::from_bits(tile->get_cover(33, 32)).get_base() == 1);

	Ref<GroundBrush> flag = make_brush(GroundBrush::MODE_HOLE, 1.0f);
	ground->apply_brush(flag, Vector2(32, 32), stroke);
	CHECK(CoverTexel::from_bits(tile->get_cover(32, 32)).is_hole());
	flag->set_erase(true);
	ground->apply_brush(flag, Vector2(32, 32), stroke);
	CHECK_FALSE(CoverTexel::from_bits(tile->get_cover(32, 32)).is_hole());
	// Clearing a flag leaves the texture alone.
	CHECK(CoverTexel::from_bits(tile->get_cover(32, 32)).get_base() == 7);

	Ref<GroundBrush> navigation = make_brush(GroundBrush::MODE_NAVIGATION, 1.0f);
	ground->apply_brush(navigation, Vector2(32, 32), stroke);
	CHECK(CoverTexel::from_bits(tile->get_cover(32, 32)).is_navigation());

	Ref<GroundBrush> automatic = make_brush(GroundBrush::MODE_AUTO, 1.0f);
	ground->apply_brush(automatic, Vector2(32, 32), stroke);
	CHECK(CoverTexel::from_bits(tile->get_cover(32, 32)).is_automatic());

	Ref<GroundBrush> colour = make_brush(GroundBrush::MODE_COLOR, 1.0f);
	colour->set_color(Color(1, 0, 0));
	ground->apply_brush(colour, Vector2(32, 32), stroke);
	CHECK(tile->get_color(32, 32).is_equal_approx(Color(1, 0, 0)));
	heap_delete(ground);
}

TEST_CASE("[Ground][GroundStroke] A dab across four tiles changes all four and records only their blocks") {
	Ground3D *ground = make_ground(2);
	const Ref<GroundStroke> stroke = make_stroke();
	const Vector<uint32_t> before = snapshot_all(ground, 2);

	for (int z = 0; z < 2; z++) {
		for (int x = 0; x < 2; x++) {
			SIGNAL_WATCH(ground->get_tile(Vector2i(x, z)).ptr(), "changed");
		}
	}
	ground->apply_brush(make_brush(GroundBrush::MODE_RAISE, 0.5f), Vector2(64, 64), stroke);
	SIGNAL_CHECK("changed", emitted(4));

	CHECK(stroke->get_block_count() == 4);
	CHECK(ground->get_tile(Vector2i(0, 0))->get_height(63, 63) == doctest::Approx(make_bumpy_tile()->get_height(63, 63) + 0.5f));
	CHECK(ground->get_tile(Vector2i(1, 1))->get_height(0, 0) == doctest::Approx(make_bumpy_tile()->get_height(0, 0) + 0.5f));
	CHECK_FALSE(same_words(before, snapshot_all(ground, 2)));

	ground->undo_stroke(stroke);
	SIGNAL_CHECK("changed", emitted(4));
	for (int z = 0; z < 2; z++) {
		for (int x = 0; x < 2; x++) {
			SIGNAL_UNWATCH(ground->get_tile(Vector2i(x, z)).ptr(), "changed");
		}
	}
	heap_delete(ground);
}

TEST_CASE("[Ground][GroundStroke] Undo restores every bit and redo restores the edit") {
	Ground3D *ground = make_ground(2);
	// A NaN pattern under the stroke must come back as the same bits.
	const uint32_t nan_bits = 0x7FC00123;
	ground->get_tile(Vector2i(0, 0))->set_cover(60, 60, nan_bits);

	const Ref<GroundStroke> stroke = make_stroke();
	const Vector<uint32_t> before = snapshot_all(ground, 2);
	for (const GroundBrush::Mode mode : { GroundBrush::MODE_RAISE, GroundBrush::MODE_PAINT, GroundBrush::MODE_COLOR }) {
		Ref<GroundBrush> brush = make_brush(mode, 1.0f);
		brush->set_texture_id(4);
		brush->set_color(Color(0, 1, 0));
		ground->apply_brush(brush, Vector2(64, 64), stroke);
	}
	const Vector<uint32_t> after = snapshot_all(ground, 2);
	CHECK_FALSE(same_words(before, after));
	CHECK(ground->get_tile(Vector2i(0, 0))->get_cover(60, 60) != nan_bits);

	ground->undo_stroke(stroke);
	CHECK(same_words(before, snapshot_all(ground, 2)));
	CHECK(ground->get_tile(Vector2i(0, 0))->get_cover(60, 60) == nan_bits);

	ground->redo_stroke(stroke);
	CHECK(same_words(after, snapshot_all(ground, 2)));

	ground->undo_stroke(stroke);
	ground->undo_stroke(stroke);
	CHECK(same_words(before, snapshot_all(ground, 2)));
	heap_delete(ground);
}

TEST_CASE("[Ground][GroundStroke] A tile removed after the stroke is skipped on undo") {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(64);
	ground->add_tile(Vector2i(0, 0), make_bumpy_tile());
	ground->add_tile(Vector2i(1, 0), make_bumpy_tile());
	const Ref<GroundTile> kept = ground->get_tile(Vector2i(0, 0));
	const Ref<GroundTile> removed = ground->get_tile(Vector2i(1, 0));
	const Vector<uint32_t> kept_before = snapshot(kept);

	const Ref<GroundStroke> stroke = make_stroke();
	ground->apply_brush(make_brush(GroundBrush::MODE_RAISE, 1.0f), Vector2(64, 32), stroke);
	const Vector<uint32_t> removed_after = snapshot(removed);
	CHECK_FALSE(same_words(kept_before, snapshot(kept)));

	ground->remove_tile(Vector2i(1, 0));
	ground->undo_stroke(stroke);
	CHECK(same_words(kept_before, snapshot(kept)));
	CHECK(same_words(removed_after, snapshot(removed)));
	heap_delete(ground);
}

TEST_CASE("[Ground][GroundStroke] The record of a small stroke is far smaller than whole tiles") {
	Ground3D *ground = heap_new(Ground3D);
	for (int z = 0; z < 2; z++) {
		for (int x = 0; x < 2; x++) {
			Ref<GroundTile> tile;
			tile.instantiate();
			ground->add_tile(Vector2i(x, z), tile);
		}
	}
	const Ref<GroundStroke> stroke = make_stroke();
	ground->apply_brush(make_brush(GroundBrush::MODE_RAISE, 0.5f), Vector2(256, 256), stroke);

	const int whole_tiles = 4 * 256 * 256 * 3 * int(sizeof(uint32_t));
	MESSAGE("Stroke record: " << stroke->get_byte_size() << " bytes. Whole tiles: " << whole_tiles << " bytes.");
	CHECK(stroke->get_block_count() == 4);
	CHECK(stroke->get_byte_size() * 20 < whole_tiles);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] A dab over no tile, or too wide, records nothing") {
	Ground3D *ground = make_ground(1);
	const Ref<GroundStroke> stroke = make_stroke();
	ground->apply_brush(make_brush(GroundBrush::MODE_RAISE, 1.0f), Vector2(500, 500), stroke);
	CHECK(stroke->get_block_count() == 0);

	Ref<GroundBrush> wide = make_brush(GroundBrush::MODE_RAISE, 1.0f);
	wide->set_radius(600.0f);
	MUTE_ERROR_PRINTING;
	ground->apply_brush(wide, Vector2(32, 32), stroke);
	ground->apply_brush(Ref<GroundBrush>(), Vector2(32, 32), stroke);
	ground->apply_brush(wide, Vector2(32, 32), Ref<GroundStroke>());
	UNMUTE_ERROR_PRINTING;
	CHECK(stroke->get_block_count() == 0);
	heap_delete(ground);
}

} // namespace TestGround
