/**************************************************************************/
/*  test_interactable.h                                                   */

#pragma once

#include "../interactable.h"

#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

namespace TestInteractable {

#ifndef PHYSICS_SPATIAL_DISABLED
// An interactable is an area, so each case needs the physics system that the Stage tag sets up.

TEST_CASE("[Stage][Interactable] The defaults make a usable, silent area") {
	Interactable3D *door = heap_new(Interactable3D);
	CHECK(door->is_available());
	CHECK(door->is_enabled());
	CHECK(door->get_prompt().is_empty());
	CHECK(door->get_hold_time() == 0.0f);
	CHECK_FALSE(door->is_single_use());
	CHECK(door->get_cooldown() == 0.0f);
	CHECK(door->get_rank() == 0);
	CHECK(door->get_max_distance() == 0.0f);
	// The interactable is only ever found by a query, so it tracks no overlaps.
	CHECK_FALSE(door->is_monitoring());
	heap_delete(door);
}

TEST_CASE("[Stage][Interactable] Negative times and distances are clamped to zero") {
	Interactable3D *door = heap_new(Interactable3D);
	door->set_hold_time(-1.0f);
	door->set_cooldown(-2.0f);
	door->set_max_distance(-3.0f);
	CHECK(door->get_hold_time() == 0.0f);
	CHECK(door->get_cooldown() == 0.0f);
	CHECK(door->get_max_distance() == 0.0f);
	heap_delete(door);
}

TEST_CASE("[Stage][Interactable] A disabled interactable is not available") {
	Interactable3D *door = heap_new(Interactable3D);
	door->set_enabled(false);
	CHECK_FALSE(door->is_available());
	door->set_enabled(true);
	CHECK(door->is_available());
	heap_delete(door);
}

TEST_CASE("[Stage][Interactable] A use sends interacted with the interactor") {
	Interactable3D *door = heap_new(Interactable3D);
	Object *who = heap_new(Object);
	SIGNAL_WATCH(door, "interacted");
	door->use(who);
	Array args;
	args.push_back(who);
	Array fired;
	fired.push_back(args);
	SIGNAL_CHECK("interacted", fired);
	SIGNAL_UNWATCH(door, "interacted");
	CHECK(door->is_available());
	heap_delete(who);
	heap_delete(door);
}

TEST_CASE("[Stage][Interactable] A single use interactable is spent until it is reset") {
	Interactable3D *chest = heap_new(Interactable3D);
	chest->set_single_use(true);
	chest->use(nullptr);
	CHECK_FALSE(chest->is_available());

	chest->reset();
	CHECK(chest->is_available());
	heap_delete(chest);
}

TEST_CASE("[Stage][Interactable] A cooldown blocks use until it has run down") {
	Interactable3D *lever = heap_new(Interactable3D);
	lever->set_cooldown(2.0f);
	lever->use(nullptr);
	CHECK_FALSE(lever->is_available());

	lever->advance_cooldown(1.5f);
	CHECK_FALSE(lever->is_available());
	lever->advance_cooldown(0.5f);
	CHECK(lever->is_available());
	heap_delete(lever);
}

TEST_CASE("[Stage][Interactable] A reset ends a cooldown early") {
	Interactable3D *lever = heap_new(Interactable3D);
	lever->set_cooldown(10.0f);
	lever->use(nullptr);
	lever->reset();
	CHECK(lever->is_available());
	heap_delete(lever);
}

#endif // PHYSICS_SPATIAL_DISABLED

} // namespace TestInteractable
