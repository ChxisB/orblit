/**************************************************************************/
/*  test_swarm_view.h                                                     */

#pragma once

#include "../swarm_view.h"
#include "swarm_error_counter.h"

#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

namespace TestSwarmView {

using TestSwarmSupport::ErrorCounter;

// A view in the test stage, over a world with a transform, a position, a color and a tag. The view leaves the
// stage when the scene goes out of scope.
struct Scene {
	Ref<SwarmWorld> world = Stage::get_singleton()->get_swarm();
	Ref<MultiMesh> multimesh;
	SwarmView *view = heap_new(SwarmView);
	const ComponentId place = world->register_schema("Place", { { "transform", FIELD_TRANSFORM3D } });
	const ComponentId look = world->register_schema("Look", { { "tint", FIELD_COLOR } });
	const ComponentId spot = world->register_schema("Spot", { { "at", FIELD_VECTOR2 } });
	const ComponentId body = world->register_schema("Body", { { "weight", FIELD_FLOAT }, { "transform", FIELD_TRANSFORM3D }, { "tint", FIELD_COLOR } });
	const ComponentId hidden = world->register_schema("Hidden", {});

	explicit Scene(MultiMesh::TransformFormat in_format_arg = MultiMesh::TRANSFORM_3D, bool in_colors = false) {
		multimesh.instantiate();
		multimesh->set_transform_format(in_format_arg);
		multimesh->set_use_colors(in_colors);
		view->set_multimesh(multimesh);
	}

	~Scene() {
		if (view->is_inside_stage()) {
			Stage::get_singleton()->get_root()->remove_child(view);
		}
		heap_delete(view);
	}

	void enter() { Stage::get_singleton()->get_root()->add_child(view); }

	MoteId make(const LocalVector<ComponentId> &in_ids) const { return world->create_mote(ComponentSet(in_ids)); }

	MoteId place_at(const Transform3D &in_transform) const {
		const MoteId mote = make({ place });
		*world->get_component<Transform3D>(mote, place) = in_transform;
		return mote;
	}

	// The float at `in_index` of the buffer the view sent.
	float at(int in_index) const { return view->get_buffer()[in_index]; }
};

// Basis(1, 2, 3, 4, 5, 6, 7, 8, 9) has the rows 1 2 3, 4 5 6 and 7 8 9, so a layout that mixes rows and columns
// up shows in the numbers.
static Transform3D rows_at(const Vector3 &in_origin) {
	return Transform3D(Basis(1, 2, 3, 4, 5, 6, 7, 8, 9), in_origin);
}

TEST_CASE("[Stage][SwarmView] A 3D view writes each transform as three rows of four floats") {
	Scene scene;
	scene.place_at(rows_at(Vector3(10, 20, 30)));
	scene.place_at(rows_at(Vector3(11, 21, 31)));
	scene.view->set_transform_source("Place.transform");
	scene.enter();
	scene.view->refresh();

	CHECK(scene.view->get_drawn_count() == 2);
	CHECK(scene.multimesh->get_visible_instance_count() == 2);
	const float expected[] = { 1, 2, 3, 10, 4, 5, 6, 20, 7, 8, 9, 30, 1, 2, 3, 11, 4, 5, 6, 21, 7, 8, 9, 31 };
	for (int i = 0; i < 24; i++) {
		CHECK_MESSAGE(scene.at(i) == expected[i], "float ", i);
	}
}

TEST_CASE("[Stage][SwarmView] A destroyed mote leaves no gap") {
	Scene scene;
	scene.place_at(rows_at(Vector3(1, 0, 0)));
	const MoteId middle = scene.place_at(rows_at(Vector3(2, 0, 0)));
	scene.place_at(rows_at(Vector3(3, 0, 0)));
	scene.view->set_transform_source("Place.transform");
	scene.enter();
	scene.view->refresh();
	CHECK(scene.view->get_drawn_count() == 3);

	CHECK(scene.world->destroy_mote(middle));
	scene.view->refresh();
	CHECK(scene.view->get_drawn_count() == 2);
	CHECK(scene.multimesh->get_visible_instance_count() == 2);
	CHECK(scene.at(3) == 1);
	CHECK(scene.at(12 + 3) == 3);
}

TEST_CASE("[Stage][SwarmView] A world with no matching motes draws nothing and prints nothing") {
	Scene scene;
	scene.view->set_transform_source("Place.transform");
	scene.enter();
	ErrorCounter errors;
	scene.view->refresh();
	CHECK(errors.count == 0);
	CHECK(scene.view->get_drawn_count() == 0);
	CHECK(scene.multimesh->get_visible_instance_count() == 0);
}

TEST_CASE("[Stage][SwarmView] A color from another component follows the transform of the motes that have both") {
	Scene scene(MultiMesh::TRANSFORM_3D, true);
	const MoteId lit = scene.place_at(rows_at(Vector3(1, 2, 3)));
	CHECK(scene.world->add_component(lit, scene.look));
	*scene.world->get_component<Color>(lit, scene.look) = Color(0.25, 0.5, 0.75, 1);
	scene.place_at(rows_at(Vector3(9, 9, 9)));
	scene.view->set_transform_source("Place.transform");
	scene.view->set_color_source("Look.tint");
	scene.enter();
	scene.view->refresh();

	CHECK(scene.view->get_drawn_count() == 1);
	CHECK(scene.at(3) == 1);
	CHECK(scene.at(11) == 3);
	CHECK(scene.at(12) == 0.25f);
	CHECK(scene.at(13) == 0.5f);
	CHECK(scene.at(14) == 0.75f);
	CHECK(scene.at(15) == 1.0f);
}

TEST_CASE("[Stage][SwarmView] A color from the component of the transform is read at its field offset") {
	Scene scene(MultiMesh::TRANSFORM_3D, true);
	const MoteId one = scene.make({ scene.body });
	const SwarmComponent &info = scene.world->get_component_info(scene.body);
	uint8_t *data = scene.world->get_component_data(one, scene.body);
	*reinterpret_cast<Transform3D *>(data + info.find_field("transform")->offset) = rows_at(Vector3(4, 5, 6));
	*reinterpret_cast<Color *>(data + info.find_field("tint")->offset) = Color(1, 0, 0.5, 0.25);
	scene.view->set_transform_source("Body.transform");
	scene.view->set_color_source("Body.tint");
	scene.enter();
	scene.view->refresh();

	CHECK(scene.view->get_drawn_count() == 1);
	CHECK(scene.at(3) == 4);
	CHECK(scene.at(12) == 1.0f);
	CHECK(scene.at(14) == 0.5f);
	CHECK(scene.at(15) == 0.25f);
}

TEST_CASE("[Stage][SwarmView] A 2D view reads a Vector2 as a position") {
	Scene scene(MultiMesh::TRANSFORM_2D);
	const MoteId dot = scene.make({ scene.spot });
	*scene.world->get_component<Vector2>(dot, scene.spot) = Vector2(3, 4);
	scene.view->set_transform_source("Spot.at");
	scene.enter();
	scene.view->refresh();

	CHECK(scene.view->get_drawn_count() == 1);
	const float expected[] = { 1, 0, 0, 3, 0, 1, 0, 4 };
	for (int i = 0; i < 8; i++) {
		CHECK_MESSAGE(scene.at(i) == expected[i], "float ", i);
	}
}

TEST_CASE("[Stage][SwarmView] A 2D view reads the x and y rows of a transform") {
	Scene scene(MultiMesh::TRANSFORM_2D);
	scene.place_at(rows_at(Vector3(7, 8, 9)));
	scene.view->set_transform_source("Place.transform");
	scene.enter();
	scene.view->refresh();

	CHECK(scene.view->get_drawn_count() == 1);
	const float expected[] = { 1, 2, 0, 7, 4, 5, 0, 8 };
	for (int i = 0; i < 8; i++) {
		CHECK_MESSAGE(scene.at(i) == expected[i], "float ", i);
	}
}

TEST_CASE("[Stage][SwarmView] A mote with a component in without is not drawn") {
	Scene scene;
	scene.place_at(rows_at(Vector3(1, 0, 0)));
	const MoteId tagged = scene.place_at(rows_at(Vector3(2, 0, 0)));
	CHECK(scene.world->add_component(tagged, scene.hidden));
	scene.view->set_transform_source("Place.transform");
	PackedStringArray without;
	without.push_back("Hidden");
	scene.view->set_without(without);
	scene.enter();
	scene.view->refresh();
	CHECK(scene.view->get_drawn_count() == 1);
	CHECK(scene.at(3) == 1);
}

TEST_CASE("[Stage][SwarmView] The MultiMesh doubles to grow and shrinks only when it holds far more than it draws") {
	Scene scene;
	scene.view->set_transform_source("Place.transform");
	scene.enter();
	LocalVector<MoteId> motes;
	const auto fill_to = [&](uint32_t in_count) {
		while (motes.size() < in_count) {
			motes.push_back(scene.place_at(rows_at(Vector3(motes.size(), 0, 0))));
		}
		while (motes.size() > in_count) {
			CHECK(scene.world->destroy_mote(motes[motes.size() - 1]));
			motes.resize(motes.size() - 1);
		}
		scene.view->refresh();
		CHECK(scene.view->get_drawn_count() == in_count);
	};

	fill_to(100);
	CHECK(scene.multimesh->get_instance_count() == 128);
	fill_to(80);
	CHECK(scene.multimesh->get_instance_count() == 128);
	fill_to(1000);
	CHECK(scene.multimesh->get_instance_count() == 1024);
	CHECK(scene.at(999 * 12 + 3) == 999);
	fill_to(10);
	CHECK(scene.multimesh->get_instance_count() == 64);
	CHECK(scene.multimesh->get_visible_instance_count() == 10);
	CHECK(scene.at(9 * 12 + 3) == 9);
}

TEST_CASE("[Stage][SwarmView] A bad source prints one error, draws nothing and is tried again") {
	Scene scene(MultiMesh::TRANSFORM_3D, false);
	scene.place_at(rows_at(Vector3(1, 0, 0)));
	scene.enter();
	const struct {
		const char *transform;
		const char *color;
		const char *why;
	} bad[] = {
		{ "Place", "", "no field" },
		{ "Nothing.transform", "", "unknown component" },
		{ "Place.nothing", "", "unknown field" },
		{ "Look.tint", "", "a color is not a 3D transform" },
		{ "Place.transform", "Look.tint", "colors off" },
	};
	for (const auto &row : bad) {
		scene.view->set_transform_source(row.transform);
		scene.view->set_color_source(row.color);
		ErrorCounter errors;
		scene.view->refresh();
		scene.view->refresh();
		CHECK_MESSAGE(errors.count == 1, row.why);
		CHECK_MESSAGE(scene.view->get_drawn_count() == 0, row.why);
	}
}

TEST_CASE("[Stage][SwarmView] A view with no MultiMesh, or outside a stage, prints an error and draws nothing") {
	Scene scene;
	scene.view->set_transform_source("Place.transform");
	{
		ErrorCounter errors;
		scene.view->refresh();
		CHECK(errors.count == 1);
	}
	scene.enter();
	scene.view->set_multimesh(Ref<MultiMesh>());
	ErrorCounter errors;
	scene.view->refresh();
	CHECK(errors.count == 1);
	CHECK(scene.view->get_drawn_count() == 0);
}

TEST_CASE("[Stage][SwarmView] A component registered later is drawn once it exists") {
	Scene scene;
	scene.view->set_transform_source("Late.transform");
	scene.enter();
	{
		ErrorCounter errors;
		scene.view->refresh();
		scene.view->refresh();
		CHECK(errors.count == 1);
	}
	const ComponentId late = scene.world->register_schema("Late", { { "transform", FIELD_TRANSFORM3D } });
	const MoteId mote = scene.make({ late });
	*scene.world->get_component<Transform3D>(mote, late) = rows_at(Vector3(5, 0, 0));
	ErrorCounter errors;
	scene.view->refresh();
	CHECK(errors.count == 0);
	CHECK(scene.view->get_drawn_count() == 1);
	CHECK(scene.at(3) == 5);
}

TEST_CASE("[Stage][SwarmView] A frame of the stage draws the world") {
	Scene scene;
	scene.place_at(rows_at(Vector3(6, 0, 0)));
	scene.view->set_transform_source("Place.transform");
	scene.enter();
	Stage::get_singleton()->process(0.016);
	CHECK(scene.view->get_drawn_count() == 1);
	CHECK(scene.at(3) == 6);
}

TEST_CASE("[Stage][SwarmView] A view that leaves the stage and returns reads its sources again") {
	Scene scene;
	scene.place_at(rows_at(Vector3(1, 0, 0)));
	scene.view->set_transform_source("Place.transform");
	scene.enter();
	scene.view->refresh();
	CHECK(scene.view->get_drawn_count() == 1);

	Stage::get_singleton()->get_root()->remove_child(scene.view);
	CHECK(scene.view->get_drawn_count() == 0);
	scene.enter();
	scene.view->refresh();
	CHECK(scene.view->get_drawn_count() == 1);
}

} // namespace TestSwarmView
