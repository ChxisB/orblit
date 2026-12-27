/**************************************************************************/
/*  test_tool_dock.cpp                                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_tool_dock)

#ifdef TOOLS_ENABLED

#include "editor/widgets/editor_toolbar_group.h"
#include "editor/widgets/tool_dock.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/flow_container.h"

namespace TestToolDock {

static void add_group(ToolDock *in_dock, int in_tools) {
	BoxContainer *box = EditorToolbarGroup::create(in_dock->get_flow());
	for (int i = 0; i < in_tools; i++) {
		Control *tool = heap_new(Control);
		tool->set_custom_minimum_size(Size2(40, 20));
		box->add_child(tool);
	}
}

// A wrapped flow reports its depth after one sort and the dock sorts again with it.
static void settle() {
	for (int i = 0; i < 3; i++) {
		MessageQueue::get_singleton()->flush();
		Stage::get_singleton()->process(0);
	}
}

TEST_CASE("[Stage][Editor] The tool dock runs its toolbar along a side") {
	ToolDock *dock = heap_new(ToolDock);
	Control *content = heap_new(Control);
	dock->set_content(content);
	add_group(dock, 3);
	add_group(dock, 3);
	Stage::get_singleton()->get_root()->add_child(dock);
	dock->set_size(Size2(800, 600));

	SUBCASE("the content fills the dock") {
		dock->set_side(SIDE_BOTTOM);
		settle();
		CHECK(content->get_size() == Size2(800, 600));
	}

	SUBCASE("the bottom side sits against the bottom edge") {
		dock->set_side(SIDE_BOTTOM);
		settle();
		const Rect2 flow = dock->get_flow()->get_rect();
		CHECK(flow.get_end().y < 600);
		CHECK(flow.get_end().y > 580);
		CHECK(dock->get_inset() > flow.size.y);
	}

	SUBCASE("the top side sits against the top edge") {
		dock->set_side(SIDE_TOP);
		settle();
		const Rect2 flow = dock->get_flow()->get_rect();
		CHECK(flow.position.y > 0);
		CHECK(flow.position.y < 20);
		CHECK(dock->get_inset() > flow.size.y);
	}

	SUBCASE("the left side stacks the tools down a column") {
		dock->set_side(SIDE_LEFT);
		settle();
		const Rect2 flow = dock->get_flow()->get_rect();
		CHECK(flow.position.x > 0);
		CHECK(flow.position.x < 20);
		CHECK(dock->get_inset() > flow.size.x);
		const Control *group = Object::cast_to<Control>(dock->get_flow()->get_child(0));
		CHECK(group->get_size().y > group->get_size().x);
	}

	SUBCASE("the right side sits against the right edge") {
		dock->set_side(SIDE_RIGHT);
		settle();
		const Rect2 flow = dock->get_flow()->get_rect();
		CHECK(flow.get_end().x < 800);
		CHECK(flow.get_end().x > 780);
	}

	SUBCASE("moving to a side and back restores a row") {
		dock->set_side(SIDE_LEFT);
		settle();
		dock->set_side(SIDE_BOTTOM);
		settle();
		const Control *group = Object::cast_to<Control>(dock->get_flow()->get_child(0));
		CHECK(group->get_size().x > group->get_size().y);
		CHECK(dock->get_side() == SIDE_BOTTOM);
	}

	SUBCASE("a narrow dock wraps the groups and the inset grows") {
		dock->set_side(SIDE_BOTTOM);
		settle();
		const int wide = dock->get_inset();
		dock->set_size(Size2(160, 600));
		settle();
		CHECK(dock->get_inset() > wide);
	}

	SUBCASE("only the groups take the mouse") {
		CHECK(dock->get_mouse_filter() == Control::MOUSE_FILTER_IGNORE);
		CHECK(dock->get_flow()->get_mouse_filter() == Control::MOUSE_FILTER_IGNORE);
	}

	heap_delete(dock);
}

TEST_CASE("[Stage][Editor] The tool dock keeps its toolbar inside the clear part") {
	ToolDock *dock = heap_new(ToolDock);
	Control *content = heap_new(Control);
	dock->set_content(content);
	add_group(dock, 3);
	Stage::get_singleton()->get_root()->add_child(dock);
	dock->set_size(Size2(800, 600));
	dock->set_side(SIDE_BOTTOM);
	dock->set_clear_rect(Rect2(200, 40, 400, 500));
	settle();

	const Rect2 flow = dock->get_flow()->get_rect();
	CHECK(content->get_size() == Size2(800, 600));
	CHECK(Rect2(200, 40, 400, 500).encloses(flow));
	CHECK(dock->get_margin(SIDE_LEFT) == 200);
	CHECK(dock->get_margin(SIDE_TOP) == 40);
	CHECK(dock->get_margin(SIDE_BOTTOM) == 60 + dock->get_inset());

	heap_delete(dock);
}

TEST_CASE("[Stage][Editor] An empty tool dock reserves no space") {
	ToolDock *dock = heap_new(ToolDock);
	dock->set_content(heap_new(Control));
	Stage::get_singleton()->get_root()->add_child(dock);
	dock->set_size(Size2(800, 600));
	settle();

	CHECK(dock->get_inset() == 0);

	heap_delete(dock);
}

} // namespace TestToolDock

#endif // TOOLS_ENABLED
