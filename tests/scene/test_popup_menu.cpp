/**************************************************************************/
/*  test_popup_menu.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_popup_menu)

#ifndef ADVANCED_GUI_DISABLED

#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "core/object/message_queue.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/popup_menu.h"
#include "tests/display_system_mock.h"

namespace TestPopupMenu {

TEST_CASE("[Stage][PopupMenu] The close delay ends after the row behind a submenu was replaced") {
	PopupMenu *top = heap_new(PopupMenu);
	PopupMenu *middle = heap_new(PopupMenu);
	PopupMenu *leaf = heap_new(PopupMenu);
	leaf->add_item("Leaf");
	middle->add_submenu_entity_item("Deeper", leaf);
	middle->add_item("Below");
	top->add_submenu_entity_item("Open", middle);
	Stage::get_singleton()->get_root()->add_child(top);
	top->popup(Rect2i(20, 20, 0, 0));
	MessageQueue::get_singleton()->flush();
	top->set_focused_item(0);
	SEND_GUI_ACTION("ui_right");
	MessageQueue::get_singleton()->flush();
	SEND_GUI_ACTION("ui_right");
	MessageQueue::get_singleton()->flush();
	REQUIRE(leaf->is_visible());

	// `leaf` stays open, but the row that opened it now holds no submenu.
	middle->remove_item(0);
	middle->add_item("Other");

	// Moving onto another row of `middle` starts its close delay.
	const Point2 last_row = Point2(middle->get_position()) + Point2(10, middle->get_size().y - 8);
	Ref<InputEventMouseMotion> motion;
	motion.instantiate();
	motion->set_position(last_row);
	motion->set_global_position(last_row);
	// A menu ignores motion that has no speed.
	motion->set_relative(Vector2(1, 9));
	motion->set_velocity(Vector2(60, 540));
	_SEND_DISPLAYSYSTEM_EVENT(motion);
	MessageQueue::get_singleton()->flush();
	Stage::get_singleton()->process(1.0);
	MessageQueue::get_singleton()->flush();
	CHECK(leaf->is_visible());

	heap_delete(top);
}

} // namespace TestPopupMenu

#endif // ADVANCED_GUI_DISABLED
