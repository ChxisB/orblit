/**************************************************************************/
/*  test_rts_controller.h                                                 */

#pragma once

#include "../rts_camera_3d.h"
#include "../rts_controller_3d.h"
#include "../rts_resource_node_3d.h"
#include "test_rts_construction.h"
#include "test_rts_gather.h"
#include "test_rts_production.h"

#include "scene/spatial/camera_spatial.h"
#include "scene/stage/window.h"
#include "tests/signal_watcher.h"
#include "tests/test_tools.h"

namespace TestRtsController {

using TestRtsConstruction::make_builder;
using TestRtsConstruction::make_site;
using TestRtsGather::make_node;
using TestRtsGather::make_store;
using TestRtsGather::make_worker;
using TestRtsProduction::make_barracks;
using TestRtsProduction::make_product;
using TestRtsUnit::make_fighter;
using TestRtsUnit::make_peasant;
using TestRtsUnit::make_tower;
using TestRtsUnit::TICK;

// The camera looks straight at the origin, so a point on the ground has a screen spot that a click can aim at.
struct Rig : TestRtsUnit::Rig {
	RtsCamera3D *camera = heap_new(RtsCamera3D);
	RtsController3D *controller = heap_new(RtsController3D);

	Rig() {
		camera->set_name("Camera");
		camera->add_child(heap_new(Camera3D));
		match->add_child(camera);
		controller->set_camera(EntityPath("../Camera"));
		controller->set_edge_scroll(false);
		match->add_child(controller);
		camera->focus_on(Vector3());
		camera->update_view(0.016f);
	}

	Vector2 screen(const Vector3 &in_point) const {
		Vector2 at;
		REQUIRE(camera->get_screen_point(in_point, at));
		return at;
	}

	Rect2 around(const Vector3 &in_a_arg, const Vector3 &in_b_arg) const {
		Rect2 rect(screen(in_a_arg), Vector2());
		rect.expand_to(screen(in_b_arg));
		return rect.grow(8.0f);
	}

	Ref<InputEventMouseButton> button(MouseButton in_button, bool in_pressed, const Vector3 &in_point) const {
		Ref<InputEventMouseButton> event;
		event.instantiate();
		event->set_button_index(in_button);
		event->set_pressed(in_pressed);
		event->set_position(screen(in_point));
		return event;
	}

	void click(MouseButton in_button, const Vector3 &in_point) const {
		controller->handle_input(button(in_button, true, in_point));
		controller->handle_input(button(in_button, false, in_point));
	}

	void press_key(Key in_key, bool in_command = false) const {
		Ref<InputEventKey> event;
		event.instantiate();
		event->set_keycode(in_key);
		event->set_pressed(true);
		event->set_ctrl_pressed(in_command);
		event->set_meta_pressed(in_command);
		controller->handle_input(event);
	}
};

static Array no_arguments_once() {
	Array emits;
	emits.push_back(Array());
	return emits;
}

TEST_CASE("[Stage][RtsController] A click picks one unit of the team and bare ground clears the pick") {
	Rig rig;
	RtsUnit3D *mine = rig.spawn(make_fighter(), 0, Vector3(3, 0, 0));
	RtsUnit3D *theirs = rig.spawn(make_fighter(), 1, Vector3(-3, 0, 0));
	SIGNAL_WATCH(rig.controller, "selection_changed");
	rig.controller->select_at(rig.screen(Vector3(3, 0, 0)));
	CHECK(rig.controller->get_selection_count() == 1);
	CHECK(mine->is_selected());
	SIGNAL_CHECK("selection_changed", no_arguments_once());
	SIGNAL_UNWATCH(rig.controller, "selection_changed");

	rig.controller->select_at(rig.screen(Vector3(-3, 0, 0)));
	CHECK(rig.controller->get_selection_count() == 0);
	CHECK_FALSE(mine->is_selected());
	CHECK_FALSE(theirs->is_selected());
}

TEST_CASE("[Stage][RtsController] A held key adds a unit to the pick and takes it out again") {
	Rig rig;
	rig.spawn(make_fighter(), 0, Vector3(3, 0, 0));
	rig.spawn(make_fighter(), 0, Vector3(-3, 0, 0));
	rig.controller->select_at(rig.screen(Vector3(3, 0, 0)));
	rig.controller->select_at(rig.screen(Vector3(-3, 0, 0)), true);
	CHECK(rig.controller->get_selection_count() == 2);
	rig.controller->select_at(rig.screen(Vector3(3, 0, 0)), true);
	CHECK(rig.controller->get_selection_count() == 1);
	rig.controller->select_at(rig.screen(Vector3(0, 0, 6)), true);
	CHECK(rig.controller->get_selection_count() == 1);
}

TEST_CASE("[Stage][RtsController] A click reaches the edge of a structure, not only its center") {
	Rig rig;
	RtsUnit3D *barracks = rig.spawn(make_barracks(make_product("grunt", 1.0f, 1.0f)), 0, Vector3());
	// The footprint is two cells of 2 m, so its edge is 2 m from the center.
	rig.controller->select_at(rig.screen(Vector3(2.3f, 0, 0)));
	CHECK(barracks->is_selected());
	rig.controller->select_at(rig.screen(Vector3(3.5f, 0, 0)));
	CHECK_FALSE(barracks->is_selected());
}

TEST_CASE("[Stage][RtsController] A box picks the units inside it and leaves a structure out when units are in it") {
	Rig rig;
	rig.spawn(make_fighter(), 0, Vector3(-4, 0, 0));
	rig.spawn(make_fighter(), 0, Vector3(4, 0, 0));
	rig.spawn(make_fighter(), 1, Vector3(0, 0, 4));
	RtsUnit3D *tower = rig.spawn(make_tower(), 0, Vector3(0, 0, -4));
	rig.controller->select_in_rect(rig.around(Vector3(-4, 0, -4), Vector3(4, 0, 4)));
	CHECK(rig.controller->get_selection_count() == 2);
	CHECK_FALSE(tower->is_selected());

	rig.controller->select_in_rect(rig.around(Vector3(0, 0, -4), Vector3(0, 0, -4)));
	CHECK(rig.controller->get_selection_count() == 1);
	CHECK(tower->is_selected());
}

TEST_CASE("[Stage][RtsController] A double click picks every unit of that kind on screen") {
	Rig rig;
	rig.spawn(make_fighter(), 0, Vector3(-4, 0, 0));
	rig.spawn(make_fighter(), 0, Vector3(4, 0, 0));
	Ref<RtsUnitDefinition> peasant = make_peasant();
	peasant->set_unit_name("peasant");
	rig.spawn(peasant, 0, Vector3(0, 0, 4));
	rig.controller->select_same_kind(rig.screen(Vector3(4, 0, 0)));
	CHECK(rig.controller->get_selection_count() == 2);
	CHECK(Object::cast_to<RtsUnit3D>(rig.controller->get_selected()[0])->get_definition()->get_unit_name() == "fighter");
}

TEST_CASE("[Stage][RtsController] A command on an enemy attacks it and a command on ground walks in formation") {
	Rig rig;
	RtsUnit3D *first = rig.spawn(make_fighter(), 0, Vector3(-6, 0, 0));
	RtsUnit3D *second = rig.spawn(make_fighter(), 0, Vector3(-6, 0, 2));
	RtsUnit3D *enemy = rig.spawn(make_peasant(50.0f), 1, Vector3(-2, 0, 0));
	rig.match->refresh_vision();
	rig.controller->select_in_rect(rig.around(Vector3(-6, 0, 0), Vector3(-6, 0, 2)));
	rig.controller->command_at(rig.screen(Vector3(-2, 0, 0)));
	CHECK(first->get_order_count() == 1);
	rig.run(5.0f);
	CHECK(enemy->get_health() < 50.0f);

	rig.controller->command_at(rig.screen(Vector3(8, 0, 0)));
	rig.run(6.0f);
	const Vector3 a = first->get_global_position();
	const Vector3 b = second->get_global_position();
	CHECK(a.distance_to(b) > 1.5f);
	CHECK(((a + b) * 0.5f).distance_to(Vector3(8, 0, 0)) < 1.0f);
}

TEST_CASE("[Stage][RtsController] An enemy in the fog cannot be targeted") {
	Rig rig;
	RtsUnit3D *scout = rig.spawn(make_fighter(), 0, Vector3(-8, 0, 0));
	rig.spawn(make_peasant(), 1, Vector3(8, 0, 0));
	rig.match->refresh_vision();
	rig.controller->select_at(rig.screen(Vector3(-8, 0, 0)));
	rig.controller->command_at(rig.screen(Vector3(8, 0, 0)));
	// With no enemy to aim at, the click is a walk order, so the scout has a move order and not an attack.
	CHECK(scout->get_order_count() == 1);
	rig.run(0.5f);
	CHECK(scout->get_global_position().x > -8.0f);
}

TEST_CASE("[Stage][RtsController] A queued command goes after the orders a unit has") {
	Rig rig;
	RtsUnit3D *unit = rig.spawn(make_peasant(), 0, Vector3());
	rig.controller->select_at(rig.screen(Vector3()));
	rig.controller->command_at(rig.screen(Vector3(5, 0, 0)));
	rig.controller->command_at(rig.screen(Vector3(5, 0, 5)), true);
	CHECK(unit->get_order_count() == 2);
	rig.controller->command_at(rig.screen(Vector3(-5, 0, 0)));
	CHECK(unit->get_order_count() == 1);
}

TEST_CASE("[Stage][RtsController] A command on a structure that makes units sets its rally point") {
	Rig rig;
	RtsUnit3D *barracks = rig.spawn(make_barracks(make_product("grunt", 1.0f, 1.0f)), 0, Vector3(-8, 0, 0));
	rig.controller->select_at(rig.screen(Vector3(-8, 0, 0)));
	rig.controller->command_at(rig.screen(Vector3(6, 0, 3)));
	CHECK(barracks->has_rally_point());
	CHECK(barracks->get_rally_point().distance_to(Vector3(6, 0, 3)) < 0.1f);
	CHECK(barracks->get_order_count() == 0);
}

TEST_CASE("[Stage][RtsController] Stop and hold change the orders of the picked units") {
	Rig rig;
	RtsUnit3D *unit = rig.spawn(make_fighter(), 0, Vector3());
	rig.controller->select_at(rig.screen(Vector3()));
	rig.controller->command_at(rig.screen(Vector3(8, 0, 0)));
	rig.controller->stop();
	CHECK(unit->get_order_count() == 0);
	rig.controller->hold();
	CHECK(unit->get_order_count() == 1);
	rig.controller->attack_move_at(rig.screen(Vector3(8, 0, 0)));
	rig.run(1.0f);
	CHECK(unit->get_global_position().x > 3.0f);
}

TEST_CASE("[Stage][RtsController] A control group brings back its units and drops the dead") {
	Rig rig;
	RtsUnit3D *first = rig.spawn(make_fighter(), 0, Vector3(-4, 0, 0));
	rig.spawn(make_fighter(), 0, Vector3(4, 0, 0));
	rig.controller->select_in_rect(rig.around(Vector3(-4, 0, 0), Vector3(4, 0, 0)));
	rig.controller->assign_group(3);
	rig.controller->clear_selection();
	CHECK(rig.controller->get_selection_count() == 0);
	rig.controller->recall_group(3);
	CHECK(rig.controller->get_selection_count() == 2);

	first->take_damage(1000.0f);
	rig.controller->clear_selection();
	rig.controller->recall_group(3);
	CHECK(rig.controller->get_selection_count() == 1);
	SIGNAL_WATCH(rig.controller, "selection_changed");
	rig.controller->recall_group(7);
	CHECK(rig.controller->get_selection_count() == 1);
	SIGNAL_CHECK_FALSE("selection_changed");
	SIGNAL_UNWATCH(rig.controller, "selection_changed");
}

TEST_CASE("[Stage][RtsController] A unit that dies leaves the pick on the next frame") {
	Rig rig;
	RtsUnit3D *unit = rig.spawn(make_fighter(), 0, Vector3());
	rig.controller->select_at(rig.screen(Vector3()));
	unit->take_damage(1000.0f);
	CHECK(rig.controller->get_selected().is_empty());
	rig.controller->notification(Entity::NOTIFICATION_FRAME);
	CHECK(rig.controller->get_selection_count() == 0);
}

TEST_CASE("[Stage][RtsController] Focus moves the camera over the picked units") {
	Rig rig;
	rig.spawn(make_fighter(), 0, Vector3(4, 0, 4));
	rig.controller->select_at(rig.screen(Vector3(4, 0, 4)));
	rig.controller->focus_selection();
	CHECK(rig.camera->get_focus().distance_to(Vector3(4, 0, 4)) < 0.1f);
}

TEST_CASE("[Stage][RtsController] Placement shows where a structure fits and pays when it is placed") {
	Rig rig;
	rig.match->deposit(0, "gold", 100.0f);
	Ref<RtsUnitDefinition> wall = make_tower();
	Dictionary cost;
	cost["gold"] = 60.0f;
	wall->set_cost(cost);
	SIGNAL_WATCH(rig.controller, "structure_placed");
	rig.controller->begin_placement(wall);
	CHECK(rig.controller->is_placing());

	rig.controller->update_placement(rig.screen(Vector3(5, 0, 5)));
	CHECK(rig.controller->is_placement_valid());
	CHECK(Math::fmod(rig.controller->get_placement_point().x, real_t(2)) == doctest::Approx(0.0f).epsilon(0.01));
	RtsUnit3D *placed = rig.controller->confirm_placement(rig.screen(Vector3(5, 0, 5)));
	REQUIRE(placed != nullptr);
	CHECK(rig.match->get_amount(0, "gold") == doctest::Approx(40.0f));
	CHECK_FALSE(rig.controller->is_placing());
	SIGNAL_CHECK("structure_placed", TestRtsUnit::one_emit(Variant(placed)));
	SIGNAL_UNWATCH(rig.controller, "structure_placed");

	// The team cannot pay for a second one and the ground is taken anyway.
	rig.controller->begin_placement(wall);
	rig.controller->update_placement(rig.screen(Vector3(5, 0, 5)));
	CHECK_FALSE(rig.controller->is_placement_valid());
	CHECK(rig.controller->confirm_placement(rig.screen(Vector3(5, 0, 5))) == nullptr);
	CHECK(rig.controller->is_placing());
	rig.controller->cancel_placement();
	CHECK_FALSE(rig.controller->is_placing());
}

TEST_CASE("[Stage][RtsController] Placement refuses a definition that is not a structure") {
	Rig rig;
	ErrorDetector detector;
	rig.controller->begin_placement(make_fighter());
	CHECK(detector.has_error);
	CHECK_FALSE(rig.controller->is_placing());
}

TEST_CASE("[Stage][RtsController] The default input picks, drags a box, orders and recalls groups") {
	Rig rig;
	RtsUnit3D *left = rig.spawn(make_fighter(), 0, Vector3(-4, 0, 0));
	RtsUnit3D *right = rig.spawn(make_fighter(), 0, Vector3(4, 0, 0));
	rig.click(MouseButton::LEFT, Vector3(-4, 0, 0));
	CHECK(left->is_selected());
	CHECK_FALSE(right->is_selected());

	rig.controller->handle_input(rig.button(MouseButton::LEFT, true, Vector3(-8, 0, -4)));
	CHECK(rig.controller->is_dragging());
	rig.controller->handle_input(rig.button(MouseButton::LEFT, false, Vector3(8, 0, 4)));
	CHECK_FALSE(rig.controller->is_dragging());
	CHECK(rig.controller->get_selection_count() == 2);

	rig.press_key(Key::KEY_1, true);
	rig.controller->clear_selection();
	rig.press_key(Key::KEY_1);
	CHECK(rig.controller->get_selection_count() == 2);

	rig.click(MouseButton::RIGHT, Vector3(0, 0, 6));
	CHECK(left->get_order_count() == 1);
	rig.press_key(Key::S);
	CHECK(left->get_order_count() == 0);
	rig.press_key(Key::H);
	CHECK(right->get_order_count() == 1);
}

TEST_CASE("[Stage][RtsController] The attack-move key waits for a click, and escape or a right click puts it down") {
	Rig rig;
	RtsUnit3D *unit = rig.spawn(make_fighter(), 0, Vector3());
	rig.press_key(Key::A);
	CHECK_FALSE(rig.controller->is_attack_move_armed());
	rig.click(MouseButton::LEFT, Vector3());
	rig.press_key(Key::A);
	CHECK(rig.controller->is_attack_move_armed());
	rig.click(MouseButton::RIGHT, Vector3(5, 0, 0));
	CHECK_FALSE(rig.controller->is_attack_move_armed());
	CHECK(unit->get_order_count() == 0);

	rig.press_key(Key::A);
	rig.click(MouseButton::LEFT, Vector3(5, 0, 0));
	CHECK_FALSE(rig.controller->is_attack_move_armed());
	CHECK(unit->get_order_count() == 1);
}

TEST_CASE("[Stage][RtsController] The default input places a structure and the wheel zooms") {
	Rig rig;
	rig.match->deposit(0, "gold", 100.0f);
	Ref<RtsUnitDefinition> wall = make_tower();
	rig.controller->begin_placement(wall);
	rig.click(MouseButton::LEFT, Vector3(5, 0, 5));
	CHECK_FALSE(rig.controller->is_placing());
	CHECK(rig.match->get_unit_count(0) == 1);

	rig.controller->begin_placement(wall);
	rig.press_key(Key::ESCAPE);
	CHECK_FALSE(rig.controller->is_placing());

	const float zoom = rig.camera->get_zoom();
	rig.controller->handle_input(rig.button(MouseButton::WHEEL_UP, true, Vector3()));
	CHECK(rig.camera->get_zoom() < zoom);
}

TEST_CASE("[Stage][RtsController] An order on a resource node sends the workers to gather and leaves other units be") {
	Rig rig;
	rig.spawn(make_store("gold"), 0, Vector3(-6, 0, 0));
	RtsResourceNode3D *node = make_node(rig, "gold", 100.0f, Vector3(6, 0, 0));
	RtsUnit3D *worker = rig.spawn(make_worker(), 0, Vector3(1, 0, 3));
	RtsUnit3D *soldier = rig.spawn(make_fighter(), 0, Vector3(1, 0, -3));
	rig.match->refresh_vision();
	rig.controller->select_in_rect(rig.around(Vector3(1, 0, -3), Vector3(1, 0, 3)));
	CHECK(rig.controller->get_selection_count() == 2);
	rig.controller->command_at(rig.screen(Vector3(6, 0, 0)));
	CHECK(worker->get_order_count() == 1);
	CHECK(soldier->get_order_count() == 0);

	rig.run(30.0f);
	CHECK(rig.match->get_amount(0, "gold") > 0.0f);
	CHECK(node->get_amount() < 100.0f);
	CHECK(soldier->get_carried_amount() == doctest::Approx(0.0f));
}

TEST_CASE("[Stage][RtsController] A node nobody has explored is only ground to walk over") {
	Rig rig;
	RtsResourceNode3D *node = make_node(rig, "gold", 100.0f, Vector3(30, 0, 0));
	RtsUnit3D *worker = rig.spawn(make_worker(), 0, Vector3());
	rig.match->refresh_vision();
	rig.controller->select_at(rig.screen(Vector3()));
	rig.controller->command_at(rig.screen(Vector3(30, 0, 0)));
	CHECK(worker->get_order_count() == 1);
	rig.run(12.0f);
	// A walk order never harvests, so the node is untouched and the worker carries nothing.
	CHECK(worker->get_carried_amount() == doctest::Approx(0.0f));
	CHECK(node->get_amount() == doctest::Approx(100.0f));
}

TEST_CASE("[Stage][RtsController] A controller with no camera does nothing and warns") {
	RtsController3D *controller = heap_new(RtsController3D);
	Stage::get_singleton()->get_root()->add_child(controller);
	controller->select_at(Vector2(10, 10));
	controller->command_at(Vector2(10, 10));
	CHECK(controller->get_selection_count() == 0);
	CHECK(controller->get_configuration_warnings().size() > 0);
	heap_delete(controller);
}

TEST_CASE("[Stage][RtsController] A controller that lost its camera gives no orders") {
	Rig rig;
	RtsUnit3D *soldier = rig.spawn(make_fighter(), 0, Vector3());
	rig.controller->select_at(rig.screen(Vector3()));
	REQUIRE(rig.controller->get_selection_count() == 1);

	rig.controller->set_camera(EntityPath("../Missing"));
	rig.controller->command_at(Vector2(10, 10));
	rig.controller->attack_move_at(Vector2(10, 10));
	CHECK(soldier->get_order_count() == 0);
}

TEST_CASE("[Stage][RtsController] A command on an unfinished structure of the team sends the builders and leaves other units be") {
	Rig rig;
	RtsUnit3D *site = rig.match->place_structure(make_site(5.0f), 0, Vector3(6, 0, 0));
	REQUIRE(site != nullptr);
	RtsUnit3D *builder = rig.spawn(make_builder(), 0, Vector3(-4, 0, 0));
	RtsUnit3D *soldier = rig.spawn(make_fighter(), 0, Vector3(-4, 0, 3));
	rig.match->refresh_vision();
	rig.controller->select_in_rect(rig.around(Vector3(-4, 0, 0), Vector3(-4, 0, 3)));
	REQUIRE(rig.controller->get_selection_count() == 2);

	rig.controller->command_at(rig.screen(site->get_global_position()));
	CHECK(builder->is_working_on(site));
	CHECK(soldier->get_order_count() == 0);
	rig.run(12.0f);
	CHECK(site->get_construction_progress() > 0.0f);
}

TEST_CASE("[Stage][RtsController] A command on a finished structure that is not hurt is not a build order") {
	Rig rig;
	RtsUnit3D *site = rig.match->place_structure(make_site(0.0f), 0, Vector3(6, 0, 0));
	REQUIRE(site != nullptr);
	RtsUnit3D *builder = rig.spawn(make_builder(1.0f, 5.0f), 0, Vector3(-4, 0, 0));
	rig.controller->select_at(rig.screen(Vector3(-4, 0, 0)));
	rig.controller->command_at(rig.screen(site->get_global_position()));
	CHECK_FALSE(builder->is_working_on(site));
}

TEST_CASE("[Stage][RtsController] Placing a structure sends the selected builders to raise it") {
	Rig rig;
	RtsUnit3D *builder = rig.spawn(make_builder(), 0, Vector3(-4, 0, 0));
	rig.controller->select_at(rig.screen(Vector3(-4, 0, 0)));
	rig.controller->begin_placement(make_site(5.0f));
	RtsUnit3D *placed = rig.controller->confirm_placement(rig.screen(Vector3(8, 0, 0)));
	REQUIRE(placed != nullptr);
	CHECK_FALSE(placed->is_complete());
	CHECK(builder->is_working_on(placed));
}

TEST_CASE("[Stage][RtsController] Placing again with shift held queues the builders on each new structure in turn") {
	Rig rig;
	RtsUnit3D *builder = rig.spawn(make_builder(), 0, Vector3(-4, 0, 0));
	rig.controller->select_at(rig.screen(Vector3(-4, 0, 0)));
	rig.controller->begin_placement(make_site(2.0f));
	RtsUnit3D *first = rig.controller->confirm_placement(rig.screen(Vector3(8, 0, 0)), true);
	REQUIRE(first != nullptr);
	RtsUnit3D *second = rig.controller->confirm_placement(rig.screen(Vector3(8, 0, 6)), true);
	REQUIRE(second != nullptr);
	CHECK(builder->get_order_count() == 2);
	RtsUnit3D *third = rig.controller->confirm_placement(rig.screen(Vector3(8, 0, -6)));
	REQUIRE(third != nullptr);
	CHECK(builder->get_order_count() == 3);

	// A new placement run starts over and replaces the line.
	rig.controller->begin_placement(make_site(2.0f));
	RtsUnit3D *fourth = rig.controller->confirm_placement(rig.screen(Vector3(-8, 0, 8)));
	REQUIRE(fourth != nullptr);
	CHECK(builder->get_order_count() == 1);
	CHECK(builder->is_working_on(fourth));
}

TEST_CASE("[Stage][RtsController] A command on a unit of an allied team walks and does not attack") {
	Rig rig;
	rig.match->set_allied(0, 1, true);
	RtsUnit3D *unit = rig.spawn(make_fighter(), 0, Vector3(-6, 0, 0));
	RtsUnit3D *ally = rig.spawn(make_peasant(50.0f), 1, Vector3(-2, 0, 0));
	rig.match->refresh_vision();
	rig.controller->select_at(rig.screen(Vector3(-6, 0, 0)));
	rig.controller->command_at(rig.screen(Vector3(-2, 0, 0)));
	CHECK(unit->get_order_count() == 1);
	rig.run(5.0f);
	CHECK(ally->get_health() == doctest::Approx(50.0f));
	CHECK(unit->get_global_position().x > -6.0f);
}

} // namespace TestRtsController
