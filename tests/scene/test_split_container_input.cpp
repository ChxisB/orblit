/**************************************************************************/
/*  test_split_container_input.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_split_container_input)

#ifndef ADVANCED_GUI_DISABLED

#include "core/input/input_map.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/split_container.h"
#include "scene/ui/texture_rect.h"
#include "tests/display_system_mock.h"
#include "tests/scene/message_delivery.h"
#include "tests/signal_watcher.h"

namespace TestSplitContainerInput {

// Two panes that share the container's length, with the divider between them.
struct Rig {
	SplitContainer *split = nullptr;
	SplitContainerDragger *divider = nullptr;
};

static Control *make_pane() {
	Control *pane = heap_new(Control);
	pane->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	pane->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	return pane;
}

static SplitContainerDragger *divider_at(SplitContainer *in_split, int in_index) {
	const TypedArray<Control> dividers = in_split->get_drag_area_controls();
	Object *divider = dividers[in_index];
	return Object::cast_to<SplitContainerDragger>(divider);
}

static Rig make_rig(bool in_vertical) {
	Rig rig;
	rig.split = heap_new(SplitContainer(in_vertical));
	rig.split->set_size(Size2(400, 400));
	Stage::get_singleton()->get_root()->add_child(rig.split);
	rig.split->add_child(make_pane());
	rig.split->add_child(make_pane());
	deliver_messages();
	rig.divider = divider_at(rig.split, 0);
	return rig;
}

static void press_action(Control *in_target, const char *in_action) {
	const List<Ref<InputEvent>> *events = InputMap::get_singleton()->action_get_events(in_action);
	Ref<InputEventKey> event = events->front()->get()->duplicate();
	event->set_pressed(true);
	in_target->gui_input(event);
}

static void send_button(Control *in_target, const Point2 &in_position, bool in_pressed) {
	Ref<InputEventMouseButton> event;
	event.instantiate();
	event->set_button_index(MouseButton::LEFT);
	event->set_pressed(in_pressed);
	event->set_position(in_position);
	in_target->gui_input(event);
}

static void send_motion(Control *in_target, const Point2 &in_position) {
	Ref<InputEventMouseMotion> event;
	event.instantiate();
	event->set_position(in_position);
	in_target->gui_input(event);
}

TEST_CASE("[Stage][SplitContainer] Arrow keys move the divider by a tenth of the length") {
	struct Layout {
		bool vertical;
		bool right_to_left;
		const char *toward_end;
		const char *toward_start;
	};
	const Layout layouts[] = {
		{ false, false, "ui_right", "ui_left" },
		{ true, false, "ui_down", "ui_up" },
		// The arrow keeps pointing the way the bar moves.
		{ false, true, "ui_left", "ui_right" },
	};

	for (const Layout &layout : layouts) {
		CAPTURE(layout.toward_end);
		Rig rig = make_rig(layout.vertical);
		if (layout.right_to_left) {
			rig.split->set_layout_direction(Control::LAYOUT_DIRECTION_RTL);
			deliver_messages();
		}

		press_action(rig.divider, layout.toward_end);
		CHECK(rig.split->get_split_offset() == 40);
		press_action(rig.divider, layout.toward_end);
		CHECK(rig.split->get_split_offset() == 80);
		press_action(rig.divider, layout.toward_start);
		press_action(rig.divider, layout.toward_start);
		CHECK(rig.split->get_split_offset() == 0);

		// The divider stops at the end of the container.
		for (int i = 0; i < 12; i++) {
			press_action(rig.divider, layout.toward_end);
		}
		const int furthest = rig.split->get_split_offset();
		CHECK(furthest > 80);
		CHECK(furthest < 400);
		press_action(rig.divider, layout.toward_end);
		CHECK(rig.split->get_split_offset() == furthest);

		heap_delete(rig.split);
	}
}

TEST_CASE("[Stage][SplitContainer] Arrow keys do nothing while dragging is off") {
	Rig rig = make_rig(false);
	rig.split->set_dragging_enabled(false);
	press_action(rig.divider, "ui_right");
	CHECK(rig.split->get_split_offset() == 0);
	heap_delete(rig.split);
}

TEST_CASE("[Stage][SplitContainer] Accessibility actions move the divider") {
	Rig rig = make_rig(false);

	rig.divider->on_accessibility_increment(Variant());
	CHECK(rig.split->get_split_offset() == -40);
	rig.divider->on_accessibility_decrement(Variant());
	rig.divider->on_accessibility_decrement(Variant());
	CHECK(rig.split->get_split_offset() == 40);

	rig.divider->on_accessibility_set_value(25);
	CHECK(rig.split->get_split_offset() == 25);

	// A value outside the container is pulled back inside.
	rig.divider->on_accessibility_set_value(100000);
	CHECK(rig.split->get_split_offset() > 25);
	CHECK(rig.split->get_split_offset() < 400);
	rig.divider->on_accessibility_set_value(-100000);
	CHECK(rig.split->get_split_offset() < 0);

	rig.divider->on_accessibility_set_value(10);
	rig.split->set_dragging_enabled(false);
	rig.divider->on_accessibility_set_value(60);
	rig.divider->on_accessibility_increment(Variant());
	CHECK(rig.split->get_split_offset() == 10);

	heap_delete(rig.split);
}

TEST_CASE("[Stage][SplitContainer] Dragging a divider with the pointer") {
	Rig rig = make_rig(false);
	SIGNAL_WATCH(rig.split, "drag_started");
	SIGNAL_WATCH(rig.split, "dragged");
	SIGNAL_WATCH(rig.split, "drag_ended");

	// Motion before a press changes nothing.
	send_motion(rig.divider, Point2(3, 3));
	SIGNAL_CHECK_FALSE("dragged");

	send_button(rig.divider, Point2(3, 3), true);
	SIGNAL_CHECK("drag_started", { {} });
	send_motion(rig.divider, Point2(33, 3));
	SIGNAL_CHECK("dragged", { { 30 } });
	CHECK(rig.split->get_split_offset() == 30);

	send_button(rig.divider, Point2(33, 3), false);
	SIGNAL_CHECK("drag_ended", { {} });
	send_motion(rig.divider, Point2(63, 3));
	SIGNAL_CHECK_FALSE("dragged");
	CHECK(rig.split->get_split_offset() == 30);

	SIGNAL_UNWATCH(rig.split, "drag_started");
	SIGNAL_UNWATCH(rig.split, "dragged");
	SIGNAL_UNWATCH(rig.split, "drag_ended");
	heap_delete(rig.split);
}

static int count_touch_draggers(SplitContainerDragger *in_divider) {
	int count = 0;
	for (Entity *child : in_divider->iterate_children()) {
		TextureRect *touch = Object::cast_to<TextureRect>(child);
		if (touch && !touch->is_queued_for_deletion()) {
			count++;
		}
	}
	return count;
}

static TextureRect *first_touch_dragger(SplitContainerDragger *in_divider) {
	for (Entity *child : in_divider->iterate_children()) {
		TextureRect *touch = Object::cast_to<TextureRect>(child);
		if (touch && !touch->is_queued_for_deletion()) {
			return touch;
		}
	}
	return nullptr;
}

TEST_CASE("[Stage][SplitContainer] Touch dragger") {
	const Color idle(0.1, 0.2, 0.3);
	const Color pressed(0.4, 0.5, 0.6);
	const Color hover(0.7, 0.8, 0.9);

	Rig rig = make_rig(false);
	rig.split->add_theme_color_override("touch_dragger_color", idle);
	rig.split->add_theme_color_override("touch_dragger_pressed_color", pressed);
	rig.split->add_theme_color_override("touch_dragger_hover_color", hover);
	rig.split->set_touch_dragger_enabled(true);
	deliver_messages();

	CHECK(count_touch_draggers(rig.divider) == 1);
	// Asking again must not leave a second node behind.
	rig.divider->set_touch_dragger_enabled(true);
	CHECK(count_touch_draggers(rig.divider) == 1);

	TextureRect *touch = first_touch_dragger(rig.divider);
	REQUIRE(touch != nullptr);
	CHECK(touch->get_modulate() == idle);

	Ref<InputEventMouseButton> press;
	press.instantiate();
	press->set_button_index(MouseButton::LEFT);
	press->set_pressed(true);
	Ref<InputEventMouseButton> release;
	release.instantiate();
	release->set_button_index(MouseButton::LEFT);
	Ref<InputEventMouseMotion> motion;
	motion.instantiate();

	touch->emit_signal("gui_input", motion);
	CHECK(touch->get_modulate() == hover);
	touch->emit_signal("gui_input", press);
	CHECK(touch->get_modulate() == pressed);
	touch->emit_signal("gui_input", release);
	CHECK(touch->get_modulate() == idle);
	touch->emit_signal("gui_input", motion);
	touch->emit_signal("mouse_exited");
	CHECK(touch->get_modulate() == idle);

	rig.split->set_dragging_enabled(false);
	CHECK_FALSE(touch->is_visible());
	rig.split->set_dragging_enabled(true);
	CHECK(touch->is_visible());

	SUBCASE("A removed touch dragger no longer reaches the divider") {
		touch->emit_signal("gui_input", press);
		rig.split->set_touch_dragger_enabled(false);
		CHECK(count_touch_draggers(rig.divider) == 0);

		// The node lives until the end of the frame, so these signals can still arrive.
		touch->emit_signal("mouse_exited");
		touch->emit_signal("gui_input", motion);
		CHECK(touch->get_modulate() == pressed);
	}

	SUBCASE("Switching it off and on again gives a fresh one") {
		rig.split->set_touch_dragger_enabled(false);
		rig.split->set_touch_dragger_enabled(true);
		CHECK(count_touch_draggers(rig.divider) == 1);
		CHECK(first_touch_dragger(rig.divider) != touch);
	}

	heap_delete(rig.split);
}

static int count_handles(SplitContainerDragger *in_divider) {
	int count = 0;
	for (Entity *child : in_divider->iterate_children()) {
		SplitContainerMultiDragger *handle = Object::cast_to<SplitContainerMultiDragger>(child);
		if (handle && !handle->is_queued_for_deletion()) {
			count++;
		}
	}
	return count;
}

static SplitContainerMultiDragger *first_handle(SplitContainerDragger *in_divider) {
	for (Entity *child : in_divider->iterate_children()) {
		SplitContainerMultiDragger *handle = Object::cast_to<SplitContainerMultiDragger>(child);
		if (handle && !handle->is_queued_for_deletion()) {
			return handle;
		}
	}
	return nullptr;
}

TEST_CASE("[Stage][SplitContainer] A nested container shares the divider it touches") {
	SplitContainer *outer = heap_new(SplitContainer(false));
	outer->set_size(Size2(400, 300));
	Stage::get_singleton()->get_root()->add_child(outer);
	SplitContainer *inner = heap_new(SplitContainer(true));
	inner->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	inner->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	inner->add_child(make_pane());
	inner->add_child(make_pane());
	outer->add_child(make_pane());
	outer->add_child(inner);
	deliver_messages();

	SplitContainerDragger *outer_divider = divider_at(outer, 0);
	CHECK(count_handles(outer_divider) == 0);

	// Both containers must opt in, the outer one to hold handles and the inner one to share its dividers.
	outer->set_drag_nested_intersections(true);
	inner->set_drag_nested_intersections(true);
	deliver_messages();
	REQUIRE(count_handles(outer_divider) == 1);
	SplitContainerMultiDragger *handle = first_handle(outer_divider);
	CHECK(handle->split_container == inner);
	CHECK(handle->dragger_index == 0);

	SUBCASE("Dragging the handle moves the nested divider") {
		SIGNAL_WATCH(inner, "drag_started");
		SIGNAL_WATCH(inner, "dragged");
		SIGNAL_WATCH(inner, "drag_ended");

		send_button(handle, Point2(2, 2), true);
		SIGNAL_CHECK("drag_started", { {} });
		send_motion(handle, Point2(2, 32));
		SIGNAL_CHECK("dragged", { { 30 } });
		CHECK(inner->get_split_offset() == 30);
		send_button(handle, Point2(2, 32), false);
		SIGNAL_CHECK("drag_ended", { {} });

		SIGNAL_UNWATCH(inner, "drag_started");
		SIGNAL_UNWATCH(inner, "dragged");
		SIGNAL_UNWATCH(inner, "drag_ended");
	}

	SUBCASE("Turning the option off removes the handle") {
		inner->set_drag_nested_intersections(false);
		CHECK(count_handles(outer_divider) == 0);
	}

	SUBCASE("A nested container that leaves the stage takes its handle away") {
		outer->remove_child(inner);
		deliver_messages();
		CHECK(count_handles(outer_divider) == 0);
		heap_delete(inner);
		heap_delete(outer);
		return;
	}

	SUBCASE("A nested container with the same direction has no handle") {
		inner->set_vertical(false);
		deliver_messages();
		CHECK(count_handles(outer_divider) == 0);
	}

	heap_delete(outer);
}

} // namespace TestSplitContainerInput

#endif // ADVANCED_GUI_DISABLED
