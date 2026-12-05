/**************************************************************************/
/*  test_interactor.h                                                     */

#pragma once

#include "../interactable.h"
#include "../interactor.h"

#include "core/input/input.h"
#include "core/input/input_map.h"
#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/spatial/physics/collision_shape_spatial.h"
#include "scene/spatial/physics/static_body_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestInteractor {

#ifndef PHYSICS_SPATIAL_DISABLED
// The test run uses the real physics system, so these cases cast real rays and spheres.

static CollisionShape3D *make_box(const Vector3 &in_size_arg) {
	CollisionShape3D *shape = heap_new(CollisionShape3D);
	Ref<BoxShape3D> box = heap_new(BoxShape3D);
	box->set_size(in_size_arg);
	shape->set_shape(box);
	return shape;
}

// The interactor stands at the origin and looks along -Z, the way a camera does.
struct Rig {
	Interactor3D *interactor = heap_new(Interactor3D);
	Vector<Entity3D *> things;

	Rig() {
		// A test has no input action, so it drives the button with press and release.
		interactor->set_action(StringName());
	}

	~Rig() {
		heap_delete(interactor);
		for (Entity3D *thing : things) {
			heap_delete(thing);
		}
	}

	Interactable3D *add_interactable(const Vector3 &in_position, const String &in_prompt = String(), const Vector3 &in_size_arg = Vector3(1, 1, 1)) {
		Interactable3D *item = heap_new(Interactable3D);
		item->add_child(make_box(in_size_arg));
		item->set_position(in_position);
		item->set_prompt(in_prompt);
		Stage::get_singleton()->get_root()->add_child(item);
		things.push_back(item);
		return item;
	}

	// A plain area, such as a room trigger. It is not an interactable.
	Area3D *add_trigger(const Vector3 &in_position) {
		Area3D *zone = heap_new(Area3D);
		zone->add_child(make_box(Vector3(1, 1, 1)));
		zone->set_position(in_position);
		Stage::get_singleton()->get_root()->add_child(zone);
		things.push_back(zone);
		return zone;
	}

	StaticBody3D *add_wall(const Vector3 &in_position) {
		StaticBody3D *wall = heap_new(StaticBody3D);
		wall->add_child(make_box(Vector3(10, 10, 0.5f)));
		wall->set_position(in_position);
		Stage::get_singleton()->get_root()->add_child(wall);
		things.push_back(wall);
		return wall;
	}

	void enter() {
		Stage::get_singleton()->get_root()->add_child(interactor);
		interactor->rescan();
	}

	void tick(int in_count = 1, float in_delta_arg = 1.0f / 60.0f) {
		for (int i = 0; i < in_count; i++) {
			interactor->tick(in_delta_arg);
		}
	}
};

TEST_CASE("[Stage][Interactor] A ray targets the interactable in front and tells its prompt") {
	Rig rig;
	Interactable3D *door = rig.add_interactable(Vector3(0, 0, -2), "Open the door");
	rig.enter();

	CHECK(rig.interactor->get_target() == door);
	CHECK(rig.interactor->get_prompt() == "Open the door");
}

TEST_CASE("[Stage][Interactor] A ray misses what is beyond the reach and what is off to the side") {
	Rig rig;
	rig.add_interactable(Vector3(0, 0, -6));
	rig.add_interactable(Vector3(4, 0, -2));
	rig.enter();

	CHECK(rig.interactor->get_target() == nullptr);
	CHECK(rig.interactor->get_prompt().is_empty());
}

TEST_CASE("[Stage][Interactor] A wall in the way hides the interactable behind it") {
	Rig rig;
	rig.add_wall(Vector3(0, 0, -1.5f));
	rig.add_interactable(Vector3(0, 0, -2.5f));
	rig.enter();

	CHECK(rig.interactor->get_target() == nullptr);
}

TEST_CASE("[Stage][Interactor] A ray looks through a trigger zone and a disabled interactable") {
	Rig rig;
	Interactable3D *locked = rig.add_interactable(Vector3(0, 0, -1), "Locked", Vector3(1, 1, 0.2f));
	locked->set_enabled(false);
	rig.add_trigger(Vector3(0, 0, -2));
	Interactable3D *chest = rig.add_interactable(Vector3(0, 0, -2.8f), "Open the chest", Vector3(1, 1, 0.2f));
	rig.enter();

	CHECK(rig.interactor->get_target() == chest);
}

TEST_CASE("[Stage][Interactor] The collision mask hides interactables on other layers") {
	Rig rig;
	Interactable3D *door = rig.add_interactable(Vector3(0, 0, -2));
	door->set_collision_layer(1 << 4);
	rig.interactor->set_collision_mask(1 << 0);
	rig.enter();
	CHECK(rig.interactor->get_target() == nullptr);

	rig.interactor->set_collision_mask(1 << 4);
	rig.interactor->rescan();
	CHECK(rig.interactor->get_target() == door);
}

TEST_CASE("[Stage][Interactor] A target change tells both interactables and the interactor") {
	Rig rig;
	rig.interactor->set_scan_mode(Interactor3D::SCAN_NEARBY);
	rig.interactor->set_view_angle(360.0f);
	Interactable3D *near_one = rig.add_interactable(Vector3(0, 0, -1.5f));
	Interactable3D *far_one = rig.add_interactable(Vector3(0, 0, -2.5f));
	rig.enter();
	REQUIRE(rig.interactor->get_target() == near_one);

	SIGNAL_WATCH(near_one, "unfocused");
	SIGNAL_WATCH(far_one, "focused");
	SIGNAL_WATCH(rig.interactor, "target_changed");
	far_one->set_rank(1);
	rig.interactor->rescan();
	CHECK(rig.interactor->get_target() == far_one);

	Array interactor_args;
	interactor_args.push_back(rig.interactor);
	Array interactor_fired;
	interactor_fired.push_back(interactor_args);
	SIGNAL_CHECK("unfocused", interactor_fired);
	SIGNAL_CHECK("focused", interactor_fired);
	Array target_args;
	target_args.push_back(far_one);
	Array target_fired;
	target_fired.push_back(target_args);
	SIGNAL_CHECK("target_changed", target_fired);
	SIGNAL_UNWATCH(near_one, "unfocused");
	SIGNAL_UNWATCH(far_one, "focused");
	SIGNAL_UNWATCH(rig.interactor, "target_changed");

	// The same scan again changes nothing and sends nothing.
	SIGNAL_WATCH(rig.interactor, "target_changed");
	rig.interactor->rescan();
	SIGNAL_CHECK_FALSE("target_changed");
	SIGNAL_UNWATCH(rig.interactor, "target_changed");
}

TEST_CASE("[Stage][Interactor] A press uses the target and a spent one is dropped at once") {
	Rig rig;
	Interactable3D *chest = rig.add_interactable(Vector3(0, 0, -2), "Open the chest");
	chest->set_single_use(true);
	rig.enter();
	REQUIRE(rig.interactor->get_target() == chest);

	SIGNAL_WATCH(chest, "interacted");
	rig.interactor->press();
	Array chest_args;
	chest_args.push_back(rig.interactor);
	Array chest_fired;
	chest_fired.push_back(chest_args);
	SIGNAL_CHECK("interacted", chest_fired);
	SIGNAL_UNWATCH(chest, "interacted");

	// A prompt must not stay on screen for a chest that is empty.
	CHECK(rig.interactor->get_target() == nullptr);
}

TEST_CASE("[Stage][Interactor] A press with no target does nothing") {
	Rig rig;
	rig.enter();
	SIGNAL_WATCH(rig.interactor, "interacted");
	rig.interactor->press();
	SIGNAL_CHECK_FALSE("interacted");
	SIGNAL_UNWATCH(rig.interactor, "interacted");
}

TEST_CASE("[Stage][Interactor] A hold fires after its time and reports progress on the way") {
	Rig rig;
	Interactable3D *door = rig.add_interactable(Vector3(0, 0, -2));
	door->set_hold_time(1.0f);
	rig.enter();

	SIGNAL_WATCH(door, "interacted");
	rig.interactor->press();
	SIGNAL_CHECK_FALSE("interacted");
	CHECK(rig.interactor->get_hold_progress() == doctest::Approx(0.0f));

	rig.tick(30);
	CHECK(rig.interactor->get_hold_progress() == doctest::Approx(0.5f).epsilon(0.05));
	SIGNAL_CHECK_FALSE("interacted");

	rig.tick(31);
	CHECK(rig.interactor->get_hold_progress() == doctest::Approx(0.0f));
	Array args;
	args.push_back(rig.interactor);
	Array fired;
	fired.push_back(args);
	SIGNAL_CHECK("interacted", fired);
	SIGNAL_UNWATCH(door, "interacted");
}

TEST_CASE("[Stage][Interactor] Letting go early cancels a hold") {
	Rig rig;
	Interactable3D *door = rig.add_interactable(Vector3(0, 0, -2));
	door->set_hold_time(1.0f);
	rig.enter();

	SIGNAL_WATCH(door, "hold_cancelled");
	SIGNAL_WATCH(door, "interacted");
	rig.interactor->press();
	rig.tick(10);
	rig.interactor->release();
	Array args;
	args.push_back(rig.interactor);
	Array cancelled;
	cancelled.push_back(args);
	SIGNAL_CHECK("hold_cancelled", cancelled);
	SIGNAL_CHECK_FALSE("interacted");
	CHECK(rig.interactor->get_hold_progress() == doctest::Approx(0.0f));

	rig.tick(120);
	SIGNAL_CHECK_FALSE("interacted");
	SIGNAL_UNWATCH(door, "hold_cancelled");
	SIGNAL_UNWATCH(door, "interacted");
}

TEST_CASE("[Stage][Interactor] Losing the target cancels a hold") {
	Rig rig;
	Interactable3D *door = rig.add_interactable(Vector3(0, 0, -2));
	door->set_hold_time(1.0f);
	rig.enter();

	SIGNAL_WATCH(door, "hold_cancelled");
	rig.interactor->press();
	rig.tick(10);
	door->set_enabled(false);
	rig.tick(1);
	Array args;
	args.push_back(rig.interactor);
	Array cancelled;
	cancelled.push_back(args);
	SIGNAL_CHECK("hold_cancelled", cancelled);
	SIGNAL_UNWATCH(door, "hold_cancelled");
}

TEST_CASE("[Stage][Interactor] A cooldown takes the target away and gives it back") {
	Rig rig;
	Interactable3D *lever = rig.add_interactable(Vector3(0, 0, -2));
	lever->set_cooldown(1.0f);
	rig.enter();

	rig.interactor->press();
	CHECK(rig.interactor->get_target() == nullptr);

	lever->advance_cooldown(1.0f);
	rig.interactor->rescan();
	CHECK(rig.interactor->get_target() == lever);
}

TEST_CASE("[Stage][Interactor] The scan runs at its rate and not every step") {
	Rig rig;
	rig.interactor->set_scan_rate(10.0f);
	rig.enter();
	CHECK(rig.interactor->get_target() == nullptr);

	Interactable3D *door = rig.add_interactable(Vector3(0, 0, -2));
	rig.tick(1, 1.0f / 60.0f);
	CHECK(rig.interactor->get_target() == nullptr);

	rig.tick(1, 0.1f);
	CHECK(rig.interactor->get_target() == door);
}

TEST_CASE("[Stage][Interactor] A nearby scan finds interactables all round inside the view cone") {
	Rig rig;
	rig.interactor->set_scan_mode(Interactor3D::SCAN_NEARBY);
	rig.interactor->set_reach(5.0f);
	rig.interactor->set_view_angle(90.0f);
	Interactable3D *behind = rig.add_interactable(Vector3(0, 0, 2));
	rig.enter();
	CHECK(rig.interactor->get_target() == nullptr);

	rig.interactor->set_view_angle(360.0f);
	rig.interactor->rescan();
	CHECK(rig.interactor->get_target() == behind);

	Interactable3D *ahead = rig.add_interactable(Vector3(0, 0, -3));
	rig.interactor->rescan();
	CHECK(rig.interactor->get_target() == behind);
	rig.interactor->set_view_angle(90.0f);
	rig.interactor->rescan();
	CHECK(rig.interactor->get_target() == ahead);
}

TEST_CASE("[Stage][Interactor] A nearby scan prefers the higher rank and then the nearer one") {
	Rig rig;
	rig.interactor->set_scan_mode(Interactor3D::SCAN_NEARBY);
	rig.interactor->set_reach(6.0f);
	rig.interactor->set_view_angle(360.0f);
	Interactable3D *crate = rig.add_interactable(Vector3(0, 0, -1.5f));
	Interactable3D *giver = rig.add_interactable(Vector3(2, 0, -2));
	Interactable3D *far_crate = rig.add_interactable(Vector3(-3, 0, -3));
	rig.enter();
	CHECK(rig.interactor->get_target() == crate);

	giver->set_rank(1);
	rig.interactor->rescan();
	CHECK(rig.interactor->get_target() == giver);

	giver->set_max_distance(1.0f);
	rig.interactor->rescan();
	CHECK(rig.interactor->get_target() == crate);
	CHECK(far_crate->is_available());
}

TEST_CASE("[Stage][Interactor] A nearby scan sees through a wall") {
	Rig rig;
	rig.interactor->set_scan_mode(Interactor3D::SCAN_NEARBY);
	rig.interactor->set_view_angle(360.0f);
	rig.add_wall(Vector3(0, 0, -1.0f));
	Interactable3D *door = rig.add_interactable(Vector3(0, 0, -2));
	rig.enter();

	CHECK(rig.interactor->get_target() == door);
}

TEST_CASE("[Stage][Interactor] The input action presses and releases the button") {
	InputMap::get_singleton()->add_action("test_interact");
	Rig rig;
	rig.interactor->set_action("test_interact");
	Interactable3D *door = rig.add_interactable(Vector3(0, 0, -2));
	door->set_hold_time(1.0f);
	rig.enter();

	SIGNAL_WATCH(door, "hold_cancelled");
	Input::get_singleton()->action_press("test_interact");
	rig.tick(5);
	CHECK(rig.interactor->get_hold_progress() > 0.0f);

	Input::get_singleton()->action_release("test_interact");
	rig.tick(1);
	CHECK(rig.interactor->get_hold_progress() == doctest::Approx(0.0f));
	Array args;
	args.push_back(rig.interactor);
	Array cancelled;
	cancelled.push_back(args);
	SIGNAL_CHECK("hold_cancelled", cancelled);
	SIGNAL_UNWATCH(door, "hold_cancelled");
	InputMap::get_singleton()->erase_action("test_interact");
}

TEST_CASE("[Stage][Interactor] An action missing from the Input Map is a warning") {
	Interactor3D *interactor = heap_new(Interactor3D);
	CHECK(interactor->get_configuration_warnings().size() == 1);
	interactor->set_action(StringName());
	CHECK(interactor->get_configuration_warnings().is_empty());
	heap_delete(interactor);
}

TEST_CASE("[Stage][Interactor] The settings are clamped") {
	Interactor3D *interactor = heap_new(Interactor3D);
	interactor->set_reach(-5.0f);
	CHECK(interactor->get_reach() == doctest::Approx(0.1f));
	interactor->set_view_angle(1000.0f);
	CHECK(interactor->get_view_angle() == doctest::Approx(360.0f));
	interactor->set_scan_rate(0.0f);
	CHECK(interactor->get_scan_rate() == doctest::Approx(1.0f));
	heap_delete(interactor);
}

#endif // PHYSICS_SPATIAL_DISABLED

} // namespace TestInteractor
