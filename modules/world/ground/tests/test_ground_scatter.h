/**************************************************************************/
/*  test_ground_scatter.h                                                 */

#pragma once

#include "../cover_texel.h"
#include "../ground_prop.h"
#include "../ground_spatial.h"
#include "../ground_tile.h"

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/multimesh_instance_spatial.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestGroundScatter {

static constexpr int TILE = 64;

static Array emitted(int in_count) {
	Array entries;
	for (int i = 0; i < in_count; i++) {
		entries.push_back(Array());
	}
	return entries;
}

static Ref<GroundTile> make_tile(int in_tile_x, float in_height_arg, float in_slope_x = 0.0f) {
	Ref<GroundTile> tile;
	tile.instantiate();
	tile->set_size(TILE);
	for (int y = 0; y < TILE; y++) {
		for (int x = 0; x < TILE; x++) {
			tile->set_height(x, y, in_height_arg + in_slope_x * (in_tile_x * TILE + x));
		}
	}
	return tile;
}

static Ground3D *make_ground(float in_spacing = 1.0f) {
	Ground3D *ground = heap_new(Ground3D);
	ground->set_tile_size(TILE);
	ground->set_vertex_spacing(in_spacing);
	return ground;
}

static Ref<GroundProp> make_prop(float in_density = 0.5f) {
	Ref<BoxMesh> mesh;
	mesh.instantiate();
	Ref<GroundProp> prop;
	prop.instantiate();
	prop->set_mesh(mesh);
	prop->set_density(in_density);
	return prop;
}

struct Drawn {
	int nodes = 0;
	Vector<Transform3D> transforms;
};

static Drawn drawn(const Ground3D *in_ground) {
	Drawn result;
	for (int i = 0; i < in_ground->get_child_count(true); i++) {
		const MultiMeshInstance3D *node = Object::cast_to<MultiMeshInstance3D>(in_ground->get_child(i, true));
		if (node == nullptr) {
			continue;
		}
		result.nodes++;
		// Twelve floats an instance: three rows of a basis row and an origin.
		const Vector<float> buffer = node->get_multimesh()->get_buffer();
		for (int j = 0; j + 12 <= buffer.size(); j += 12) {
			Transform3D transform;
			for (int row = 0; row < 3; row++) {
				transform.basis.rows[row] = Vector3(buffer[j + row * 4], buffer[j + row * 4 + 1], buffer[j + row * 4 + 2]);
				transform.origin[row] = buffer[j + row * 4 + 3];
			}
			result.transforms.push_back(transform);
		}
	}
	return result;
}

TEST_CASE("[Ground][GroundProp] A bad value is refused and the old one stays") {
	Ref<GroundProp> prop = make_prop(0.5f);
	MUTE_ERROR_PRINTING;
	prop->set_density(-1.0f);
	prop->set_density(Math::NaN);
	prop->set_scale_min(0.0f);
	prop->set_scale_max(Math::INF);
	prop->set_slope_max(91.0f);
	prop->set_visibility_range(-1.0f);
	prop->set_height_offset(Math::NaN);
	UNMUTE_ERROR_PRINTING;
	CHECK(prop->get_density() == 0.5f);
	CHECK(prop->get_scale_min() == 1.0f);
	CHECK(prop->get_scale_max() == 1.0f);
	CHECK(prop->get_slope_max() == 90.0f);
	CHECK(prop->get_visibility_range() == 0.0f);
	CHECK(prop->get_height_offset() == 0.0f);
}

TEST_CASE("[Ground][GroundProp] A change emits changed once") {
	Ref<GroundProp> prop = make_prop();
	SIGNAL_WATCH(prop.ptr(), "changed");
	prop->set_height_offset(2.0f);
	SIGNAL_CHECK("changed", emitted(1));
	SIGNAL_UNWATCH(prop.ptr(), "changed");
}

TEST_CASE("[Ground][GroundTile] Instances are checked when stored") {
	Ref<GroundTile> tile = make_tile(0, 0.0f);
	Vector<float> good = { 1.0f, 2.0f, 0.5f, 1.5f, 63.0f, 63.0f, 0.0f, 1.0f };
	tile->set_instances(0, good);
	CHECK(tile->get_instances(0) == good);
	CHECK(tile->get_instances(1).is_empty());

	MUTE_ERROR_PRINTING;
	tile->set_instances(1, Vector<float>{ 1.0f, 2.0f, 0.5f });
	tile->set_instances(1, Vector<float>{ 1.0f, 2.0f, Math::NaN, 1.0f });
	tile->set_instances(1, Vector<float>{ 64.0f, 2.0f, 0.0f, 1.0f });
	tile->set_instances(1, Vector<float>{ 1.0f, -0.5f, 0.0f, 1.0f });
	tile->set_instances(-1, good);
	UNMUTE_ERROR_PRINTING;
	CHECK(tile->get_instances(1).is_empty());
	CHECK(tile->get_instances(-1).is_empty());

	tile->set_instances(0, Vector<float>());
	CHECK(tile->get_instances(0).is_empty());
}

TEST_CASE("[Ground][GroundTile] Erasing a prop shifts the ids above it") {
	Ref<GroundTile> tile = make_tile(0, 0.0f);
	const Vector<float> first = { 1.0f, 1.0f, 0.0f, 1.0f };
	const Vector<float> second = { 2.0f, 2.0f, 0.0f, 1.0f };
	const Vector<float> third = { 3.0f, 3.0f, 0.0f, 1.0f };
	tile->set_instances(0, first);
	tile->set_instances(1, second);
	tile->set_instances(2, third);
	tile->erase_instances(1);
	CHECK(tile->get_instances(0) == first);
	CHECK(tile->get_instances(1) == third);
	CHECK(tile->get_instances(2).is_empty());
}

TEST_CASE("[Ground][GroundTile] Instances survive the binary format") {
	Ref<GroundTile> tile = make_tile(0, 1.0f);
	const Vector<float> first = { 1.0f, 2.0f, 0.5f, 1.5f, 40.25f, 8.5f, 3.0f, 0.75f };
	const Vector<float> third = { 10.0f, 10.0f, 1.0f, 2.0f };
	tile->set_instances(0, first);
	tile->set_instances(2, third);

	const String path = TestUtils::get_temp_path("ground_tile_instances.oresb");
	CHECK(ResourceSaver::save(tile, path) == OK);
	const Ref<GroundTile> loaded = ResourceLoader::load(path);
	REQUIRE(loaded.is_valid());
	CHECK(loaded->get_instances(0) == first);
	CHECK(loaded->get_instances(1).is_empty());
	CHECK(loaded->get_instances(2) == third);
}

TEST_CASE("[Ground][Ground3D] A scatter fills a circle to the density of the prop") {
	Ground3D *ground = make_ground(2.0f);
	ground->add_tile(Vector2i(0, 0), make_tile(0, 3.0f));
	Ref<GroundProp> prop = make_prop(0.5f);
	prop->set_height_offset(0.5f);
	ground->add_prop(prop);

	ground->scatter(0, Vector2(60, 60), 10.0f, 1);
	const Vector<float> data = ground->get_prop_instances(Vector2i(0, 0), 0);
	// 0.5 per unit squared over a circle of area 100 pi.
	CHECK(data.size() / 4 == 157);
	bool inside = true;
	for (int i = 0; i < data.size(); i += 4) {
		inside = inside && Vector2(data[i] * 2.0f - 60.0f, data[i + 1] * 2.0f - 60.0f).length() <= 10.0f + 0.001f;
	}
	CHECK(inside);

	const Drawn shown = drawn(ground);
	CHECK(shown.transforms.size() == 157);
	bool on_surface = true;
	for (const Transform3D &transform : shown.transforms) {
		on_surface = on_surface && Math::is_equal_approx(transform.origin.y, real_t(3.5));
	}
	CHECK(on_surface);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] The same seed places the same props and another seed does not") {
	Ground3D *first = make_ground();
	Ground3D *second = make_ground();
	Ground3D *third = make_ground();
	for (Ground3D *ground : { first, second, third }) {
		ground->add_tile(Vector2i(0, 0), make_tile(0, 0.0f));
		ground->add_prop(make_prop());
	}
	first->scatter(0, Vector2(32, 32), 10.0f, 7);
	second->scatter(0, Vector2(32, 32), 10.0f, 7);
	third->scatter(0, Vector2(32, 32), 10.0f, 8);
	CHECK(first->get_prop_instances(Vector2i(0, 0), 0) == second->get_prop_instances(Vector2i(0, 0), 0));
	CHECK(first->get_prop_instances(Vector2i(0, 0), 0) != third->get_prop_instances(Vector2i(0, 0), 0));
	heap_delete(first);
	heap_delete(second);
	heap_delete(third);
}

TEST_CASE("[Ground][Ground3D] A second scatter over the same circle adds nothing") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0, 0.0f));
	ground->add_prop(make_prop());
	ground->scatter(0, Vector2(32, 32), 10.0f, 1);
	const Vector<float> once = ground->get_prop_instances(Vector2i(0, 0), 0);
	ground->scatter(0, Vector2(32, 32), 10.0f, 2);
	CHECK(ground->get_prop_instances(Vector2i(0, 0), 0) == once);

	// A smaller circle inside is already full. A wider one only adds the rest.
	ground->scatter(0, Vector2(32, 32), 14.0f, 3);
	CHECK(ground->get_prop_instances(Vector2i(0, 0), 0).size() / 4 == 308);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] A scatter that is too large or has bad numbers does nothing") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0, 0.0f));
	ground->add_prop(make_prop(10.0f));
	MUTE_ERROR_PRINTING;
	ground->scatter(0, Vector2(32, 32), 30.0f, 1);
	ground->scatter(0, Vector2(32, 32), -1.0f, 1);
	ground->scatter(0, Vector2(Math::NaN, 32), 5.0f, 1);
	ground->scatter(3, Vector2(32, 32), 5.0f, 1);
	ground->scatter(-1, Vector2(32, 32), 5.0f, 1);
	UNMUTE_ERROR_PRINTING;
	CHECK(ground->get_prop_instances(Vector2i(0, 0), 0).is_empty());
	CHECK(drawn(ground).nodes == 0);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] No prop lands on a hole") {
	Ground3D *ground = make_ground();
	Ref<GroundTile> tile = make_tile(0, 0.0f);
	const uint32_t hole = CoverTexel::from_bits(0).with_hole(true).to_bits();
	for (int y = 0; y < TILE; y++) {
		for (int x = 0; x < 32; x++) {
			tile->set_cover(x, y, hole);
		}
	}
	ground->add_tile(Vector2i(0, 0), tile);
	ground->add_prop(make_prop());
	ground->scatter(0, Vector2(32, 32), 12.0f, 1);

	const Vector<float> data = ground->get_prop_instances(Vector2i(0, 0), 0);
	CHECK(data.size() > 0);
	CHECK(data.size() / 4 < 226);
	bool solid = true;
	for (int i = 0; i < data.size(); i += 4) {
		solid = solid && data[i] >= 32.0f;
	}
	CHECK(solid);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] No prop lands on a slope over the limit") {
	Ground3D *ground = make_ground();
	// One unit up for each unit along, 45 degrees.
	ground->add_tile(Vector2i(0, 0), make_tile(0, 0.0f, 1.0f));
	Ref<GroundProp> prop = make_prop();
	prop->set_slope_max(30.0f);
	ground->add_prop(prop);
	ground->scatter(0, Vector2(32, 32), 10.0f, 1);
	CHECK(ground->get_prop_instances(Vector2i(0, 0), 0).is_empty());

	prop->set_slope_max(60.0f);
	ground->scatter(0, Vector2(32, 32), 10.0f, 1);
	CHECK(ground->get_prop_instances(Vector2i(0, 0), 0).size() / 4 == 157);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] A scatter across a seam fills both tiles") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0, 0.0f));
	ground->add_tile(Vector2i(1, 0), make_tile(1, 0.0f));
	ground->add_prop(make_prop());
	ground->scatter(0, Vector2(64, 32), 8.0f, 1);

	const Vector<float> left = ground->get_prop_instances(Vector2i(0, 0), 0);
	const Vector<float> right = ground->get_prop_instances(Vector2i(1, 0), 0);
	CHECK(left.size() > 0);
	CHECK(right.size() > 0);
	CHECK((left.size() + right.size()) / 4 == 101);
	bool in_tile = true;
	for (int i = 0; i < left.size(); i += 4) {
		in_tile = in_tile && left[i] >= 56.0f && left[i] < 64.0f;
	}
	for (int i = 0; i < right.size(); i += 4) {
		in_tile = in_tile && right[i] >= 0.0f && right[i] < 8.0f;
	}
	CHECK(in_tile);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] Erase removes the props inside the circle and no others") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0, 0.0f));
	ground->add_prop(make_prop());
	ground->scatter(0, Vector2(32, 32), 14.0f, 1);

	ground->erase_props(0, Vector2(32, 32), 7.0f);
	const Vector<float> data = ground->get_prop_instances(Vector2i(0, 0), 0);
	CHECK(data.size() > 0);
	bool outside = true;
	for (int i = 0; i < data.size(); i += 4) {
		outside = outside && Vector2(data[i] - 32.0f, data[i + 1] - 32.0f).length() > 7.0f;
	}
	CHECK(outside);
	CHECK(drawn(ground).transforms.size() == data.size() / 4);

	ground->erase_props(0, Vector2(32, 32), 40.0f);
	CHECK(ground->get_prop_instances(Vector2i(0, 0), 0).is_empty());
	CHECK(drawn(ground).nodes == 0);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] Props follow a sculpt and a change of the prop") {
	Ground3D *ground = make_ground();
	Ref<GroundTile> tile = make_tile(0, 3.0f);
	ground->add_tile(Vector2i(0, 0), tile);
	Ref<GroundProp> prop = make_prop();
	ground->add_prop(prop);
	ground->scatter(0, Vector2(32, 32), 10.0f, 1);

	for (int y = 0; y < TILE; y++) {
		for (int x = 0; x < TILE; x++) {
			tile->set_height(x, y, 8.0f);
		}
	}
	tile->emit_changed();
	bool raised = true;
	for (const Transform3D &transform : drawn(ground).transforms) {
		raised = raised && Math::is_equal_approx(transform.origin.y, real_t(8.0));
	}
	CHECK(raised);

	prop->set_height_offset(2.0f);
	bool lifted = true;
	for (const Transform3D &transform : drawn(ground).transforms) {
		lifted = lifted && Math::is_equal_approx(transform.origin.y, real_t(10.0));
	}
	CHECK(lifted);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] A sculpt on a tile moves the props at the edge of the tile before it") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0, 1.0f));
	Ref<GroundTile> next = make_tile(1, 1.0f);
	ground->add_tile(Vector2i(1, 0), next);
	ground->add_prop(make_prop(2.0f));
	// Between texel 63 of the first tile and texel 0 of the next, so its height borrows from the next tile.
	ground->set_prop_instances(Vector2i(0, 0), 0, Vector<float>{ 63.5f, 30.0f, 0.0f, 1.0f });
	CHECK(Math::is_equal_approx(drawn(ground).transforms[0].origin.y, real_t(1.0)));

	for (int y = 0; y < TILE; y++) {
		next->set_height(0, y, 5.0f);
	}
	next->emit_changed();
	CHECK(Math::is_equal_approx(drawn(ground).transforms[0].origin.y, real_t(3.0)));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] A prop can lean on the normal of the surface") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0, 0.0f, 0.5f));
	Ref<GroundProp> prop = make_prop();
	prop->set_align_to_normal(true);
	ground->add_prop(prop);
	ground->set_prop_instances(Vector2i(0, 0), 0, Vector<float>{ 32.0f, 32.0f, 1.0f, 1.0f });

	const Vector3 normal = Vector3(-0.5f, 1.0f, 0.0f).normalized();
	const Drawn shown = drawn(ground);
	REQUIRE(shown.transforms.size() == 1);
	CHECK(shown.transforms[0].basis.get_column(1).is_equal_approx(normal));

	prop->set_align_to_normal(false);
	CHECK(drawn(ground).transforms[0].basis.get_column(1).is_equal_approx(Vector3(0, 1, 0)));
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] Each cell is one node and the prop sets its view range and shadows") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0, 0.0f));
	Ref<GroundProp> prop = make_prop();
	prop->set_visibility_range(50.0f);
	prop->set_cast_shadows(false);
	ground->add_prop(prop);
	// Cells are 32 texels. These three fall in two cells.
	ground->set_prop_instances(Vector2i(0, 0), 0, Vector<float>{ 4.0f, 4.0f, 0.0f, 1.0f, 20.0f, 20.0f, 0.0f, 1.0f, 40.0f, 4.0f, 0.0f, 1.0f });

	CHECK(drawn(ground).nodes == 2);
	CHECK(drawn(ground).transforms.size() == 3);
	for (int i = 0; i < ground->get_child_count(true); i++) {
		const MultiMeshInstance3D *node = Object::cast_to<MultiMeshInstance3D>(ground->get_child(i, true));
		if (node != nullptr) {
			CHECK(node->get_visibility_range_end() == 50.0f);
			CHECK(node->get_cast_shadows_setting() == GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
		}
	}

	ground->set_prop_instances(Vector2i(0, 0), 0, Vector<float>{ 4.0f, 4.0f, 0.0f, 1.0f });
	CHECK(drawn(ground).nodes == 1);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] Removing a prop shifts the ids and removing a tile frees its nodes") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0, 0.0f));
	ground->add_prop(make_prop());
	ground->add_prop(make_prop());
	ground->scatter(0, Vector2(16, 16), 6.0f, 1);
	ground->scatter(1, Vector2(48, 48), 6.0f, 1);
	const Vector<float> second = ground->get_prop_instances(Vector2i(0, 0), 1);
	REQUIRE(second.size() > 0);

	ground->remove_prop(0);
	CHECK(ground->get_props().size() == 1);
	CHECK(ground->get_prop_instances(Vector2i(0, 0), 0) == second);
	CHECK(ground->get_prop_instances(Vector2i(0, 0), 1).is_empty());
	CHECK(drawn(ground).transforms.size() == second.size() / 4);

	ground->remove_tile(Vector2i(0, 0));
	CHECK(drawn(ground).nodes == 0);
	heap_delete(ground);
}

TEST_CASE("[Ground][Ground3D] Instances are refused for a tile or a prop that is not there") {
	Ground3D *ground = make_ground();
	ground->add_tile(Vector2i(0, 0), make_tile(0, 0.0f));
	ground->add_prop(make_prop());
	MUTE_ERROR_PRINTING;
	ground->set_prop_instances(Vector2i(3, 3), 0, Vector<float>{ 1.0f, 1.0f, 0.0f, 1.0f });
	ground->set_prop_instances(Vector2i(0, 0), 1, Vector<float>{ 1.0f, 1.0f, 0.0f, 1.0f });
	ground->remove_prop(4);
	UNMUTE_ERROR_PRINTING;
	CHECK(ground->get_prop_instances(Vector2i(0, 0), 1).is_empty());
	CHECK(ground->get_prop_instances(Vector2i(3, 3), 0).is_empty());
	CHECK(ground->get_props().size() == 1);
	CHECK(drawn(ground).nodes == 0);
	heap_delete(ground);
}

} // namespace TestGroundScatter
