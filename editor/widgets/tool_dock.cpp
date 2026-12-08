/**************************************************************************/
/*  tool_dock.cpp                                                         */

#include "tool_dock.h"

#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_toolbar_group.h"
#include "scene/ui/flow_container.h"

// Matches the 10 px the viewport keeps its own corner items from the edge.
static constexpr int EDGE_GAP = 10;

ToolDock::ToolDock() {
	// Only the groups take the mouse, so a click beside them reaches the content.
	set_mouse_filter(MOUSE_FILTER_IGNORE);
	flow = heap_new(FlowContainer);
	flow->set_mouse_filter(MOUSE_FILTER_IGNORE);
	flow->set_alignment(FlowContainer::ALIGNMENT_CENTER);
	add_child(flow);
}

bool ToolDock::_is_horizontal() const {
	return side == SIDE_TOP || side == SIDE_BOTTOM;
}

void ToolDock::set_content(Control *in_content_arg) {
	content = in_content_arg;
	add_child(content);
	// The flow draws last, over the content.
	move_child(content, 0);
}

void ToolDock::set_side(Side in_side) {
	side = in_side;
	flow->set_vertical(!_is_horizontal());
	for (int i = 0; i < flow->get_child_count(); i++) {
		EditorToolbarGroup *group = Object::cast_to<EditorToolbarGroup>(flow->get_child(i));
		if (group) {
			group->set_vertical(!_is_horizontal());
		}
	}
	queue_sort();
}

int ToolDock::get_inset() const {
	const Size2 used = flow->get_size();
	const real_t depth = _is_horizontal() ? used.y : used.x;
	return depth > 0 ? depth + EDSCALE_RND(EDGE_GAP) : 0;
}

Size2 ToolDock::get_minimum_size() const {
	return content ? content->get_combined_minimum_size() : Size2();
}

// The flow's other size is its wrapped depth, which it knows only after sorting at the width given
// here. Its minimum size changes then, and that sorts the dock again with the depth.
void ToolDock::_place_flow() {
	const real_t gap = EDSCALE_RND(EDGE_GAP);
	const Size2 room = get_size() - Size2(gap, gap) * 2;
	const Size2 wanted = flow->get_combined_minimum_size();
	Rect2 rect(Point2(gap, gap), room);
	if (_is_horizontal()) {
		rect.size.y = MIN(wanted.y, room.y);
		rect.position.y = side == SIDE_TOP ? gap : get_size().y - gap - rect.size.y;
	} else {
		rect.size.x = MIN(wanted.x, room.x);
		rect.position.x = side == SIDE_LEFT ? gap : get_size().x - gap - rect.size.x;
	}
	fit_child_in_rect(flow, rect);
}

void ToolDock::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_SORT_CHILDREN: {
			if (content) {
				fit_child_in_rect(content, Rect2(Point2(), get_size()));
			}
			_place_flow();
		} break;
	}
}
