/**************************************************************************/
/*  canvas_item_manipulator_snapping.cpp                                  */

// Pulls a dragged point onto nearby lines: parents, neighbors, guides and grid.

#if defined(DEBUG_ENABLED) && defined(TOOLS_ENABLED)
#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/planar/entity_planar.h"
#include "scene/stage/stage.h"
#include "scene/ui/control.h"

Point2 CanvasItemManipulator::anchor_to_position(const Control *in_control, const Point2 in_anchor) {
	RETURN_VALUE_IF_NULL(in_control, Point2());

	const Rect2 parent = in_control->get_parent_anchorable_rect();
	// Right to left layouts count horizontal anchors from the right.
	const real_t x = in_control->is_layout_rtl() ? parent.size.x - parent.size.x * in_anchor.x : parent.size.x * in_anchor.x;
	return in_control->get_transform().affine_inverse().xform(parent.position + Point2(x, parent.size.y * in_anchor.y));
}

Point2 CanvasItemManipulator::position_to_anchor(const Control *in_control, const Point2 &in_position) {
	RETURN_VALUE_IF_NULL(in_control, Vector2());

	const Rect2 parent = in_control->get_parent_anchorable_rect();
	const Point2 in_parent = in_control->get_transform().xform(in_position);
	const real_t from_left = in_control->is_layout_rtl() ? parent.size.x - in_parent.x - parent.position.x : in_parent.x - parent.position.x;

	Point2 anchor;
	anchor.x = parent.size.x == 0 ? 0.0 : from_left / parent.size.x;
	anchor.y = parent.size.y == 0 ? 0.0 : (in_parent.y - parent.position.y) / parent.size.y;
	return anchor;
}

// Takes the offer on one axis when it is in reach and beats the best so far.
void CanvasItemManipulator::_offer_snap_axis(SnapSearch &r_search, int in_axis, const SnapOffer &in_offer) {
	const real_t value = r_search.target[in_axis];
	const real_t candidate = in_offer.point[in_axis];
	const real_t distance = Math::abs(value - candidate);
	const bool in_reach = in_offer.radius < 0 || distance < in_offer.radius / zoom;
	const bool closer = snap_target[in_axis] == SNAP_TARGET_NONE || distance < Math::abs(r_search.best[in_axis] - value);
	if (in_reach && closer) {
		r_search.best[in_axis] = candidate;
		snap_target[in_axis] = in_offer.kind;
	}
}

// Compares in the offer's frame, so a turned item snaps along its own axes.
void CanvasItemManipulator::_offer_snap(SnapSearch &r_search, const SnapOffer &in_offer) {
	const Transform2D turn(in_offer.rotation, Point2());
	const Transform2D unturn = turn.inverse();

	SnapSearch turned = { unturn.xform(r_search.target), unturn.xform(r_search.best) };
	SnapOffer turned_offer = in_offer;
	turned_offer.point = unturn.xform(in_offer.point);
	_offer_snap_axis(turned, 0, turned_offer);
	_offer_snap_axis(turned, 1, turned_offer);

	r_search.best = turn.xform(turned.best);
}

void CanvasItemManipulator::_offer_snap_points(SnapSearch &r_search, std::initializer_list<Point2> in_points, SnapTarget in_kind, real_t in_rotation) {
	for (const Point2 &point : in_points) {
		_offer_snap(r_search, { point, in_kind, in_rotation });
	}
}

void CanvasItemManipulator::_snap_to_parent(SnapSearch &r_search, const CanvasItem *in_self) {
	const real_t rotation = in_self->get_screen_transform().get_rotation();

	if (const Control *control = Object::cast_to<Control>(in_self)) {
		const Point2 begin = control->get_screen_transform().xform(anchor_to_position(control, Point2(0, 0)));
		const Point2 end = control->get_screen_transform().xform(anchor_to_position(control, Point2(1, 1)));
		_offer_snap_points(r_search, { begin, (begin + end) / 2.0, end }, SNAP_TARGET_PARENT, rotation);
		return;
	}

	const CanvasItem *parent = Object::cast_to<CanvasItem>(in_self->get_parent());
	if (!parent) {
		return;
	}
	const Transform2D to_canvas = parent->get_screen_transform();
	if (parent->_edit_use_rect()) {
		const Rect2 rect = parent->_edit_get_rect();
		const Point2 begin = to_canvas.xform(rect.position);
		const Point2 end = to_canvas.xform(rect.position + rect.size);
		_offer_snap_points(r_search, { begin, (begin + end) / 2.0, end }, SNAP_TARGET_PARENT, rotation);
	} else {
		_offer_snap_points(r_search, { to_canvas.get_origin() }, SNAP_TARGET_PARENT, rotation);
	}
}

// The item's parent, then its own anchors, sides and center as they were when
// the drag began.
void CanvasItemManipulator::_snap_to_self(SnapSearch &r_search, const CanvasItem *in_self, unsigned int in_wanted) {
	if (in_wanted & SNAP_NODE_PARENT) {
		_snap_to_parent(r_search, in_self);
	}

	const Transform2D to_canvas = in_self->get_screen_transform();
	const real_t rotation = to_canvas.get_rotation();

	const Control *control = Object::cast_to<Control>(in_self);
	if (control && (in_wanted & SNAP_NODE_ANCHORS)) {
		const Point2 begin = to_canvas.xform(anchor_to_position(control, Point2(control->get_anchor(SIDE_LEFT), control->get_anchor(SIDE_TOP))));
		const Point2 end = to_canvas.xform(anchor_to_position(control, Point2(control->get_anchor(SIDE_RIGHT), control->get_anchor(SIDE_BOTTOM))));
		_offer_snap_points(r_search, { begin, end }, SNAP_TARGET_SELF_ANCHORS, rotation);
	}

	const bool boxed = in_self->_edit_use_rect();
	if (boxed && (in_wanted & SNAP_NODE_SIDES)) {
		const Rect2 rect = in_self->_edit_get_rect();
		_offer_snap_points(r_search, { to_canvas.xform(rect.position), to_canvas.xform(rect.position + rect.size) }, SNAP_TARGET_SELF, rotation);
	}
	if (in_wanted & SNAP_NODE_CENTER) {
		const Point2 center = boxed ? in_self->_edit_get_rect().get_center() : Point2();
		_offer_snap_points(r_search, { to_canvas.xform(center) }, SNAP_TARGET_SELF, rotation);
	}
}

// Offers the corners of every item in the branch that is turned like the reference.
void CanvasItemManipulator::_snap_to_items(SnapSearch &r_search, const Entity *in_node, const Transform2D &in_reference, const Array &in_exceptions) {
	const CanvasItem *item = Object::cast_to<CanvasItem>(in_node);
	bool excluded = false;
	for (const Variant &exception : in_exceptions) {
		excluded = excluded || Object::cast_to<CanvasItem>(exception) == in_node;
	}

	if (item && !excluded) {
		const Transform2D to_canvas = item->get_screen_transform();
		const real_t rotation = to_canvas.get_rotation();
		if (Math::fmod(rotation - in_reference.get_rotation(), (real_t)360.0) == 0.0) {
			if (item->_edit_use_rect()) {
				const Rect2 rect = item->_edit_get_rect();
				_offer_snap_points(r_search, { to_canvas.xform(rect.position), to_canvas.xform(rect.position + rect.size) }, SNAP_TARGET_OTHER_NODE, rotation);
			} else {
				_offer_snap_points(r_search, { to_canvas.xform(Point2()) }, SNAP_TARGET_OTHER_NODE, rotation);
			}
		}
	}

	for (const Entity *child : in_node->iterate_children()) {
		_snap_to_items(r_search, child, in_reference, in_exceptions);
	}
}

void CanvasItemManipulator::_snap_to_others(SnapSearch &r_search, const CanvasItem *in_self, const Array &in_exceptions) {
	const Entity *scene = Stage::get_singleton()->get_edited_scene_root();
	if (!scene) {
		return;
	}
	Array exceptions = in_exceptions.duplicate();
	if (in_self) {
		exceptions.push_back(in_self);
	}
	_snap_to_items(r_search, scene, in_self ? in_self->get_screen_transform() : Transform2D(), exceptions);
}

void CanvasItemManipulator::_snap_to_guides(SnapSearch &r_search) {
	const Entity *scene = Object::cast_to<Entity>(find_items_start_callback.call());
	if (!scene) {
		return;
	}
	static constexpr const char *LISTS[2] = { "_edit_vertical_guides_", "_edit_horizontal_guides_" };
	for (int axis = 0; axis < 2; axis++) {
		const Array guides = scene->get_meta(LISTS[axis], Array());
		for (int i = 0; i < guides.size(); i++) {
			SnapOffer offer;
			offer.point[axis] = guides[i];
			offer.kind = SNAP_TARGET_GUIDE;
			_offer_snap_axis(r_search, axis, offer);
		}
	}
}

void CanvasItemManipulator::_snap_to_grid(SnapSearch &r_search) {
	Point2 origin = grid.offset;
	// A relative grid starts at what is being dragged.
	if (snapping.relative && !drag_selection.is_empty()) {
		const Entity2D *planar = drag_selection.size() == 1 ? Object::cast_to<Entity2D>(drag_selection.front()) : nullptr;
		origin = planar ? planar->get_global_position() : _get_bounds(drag_selection).position;
	}

	const Point2 cell = grid.get_cell();
	Point2 line;
	line.x = Math::snapped(r_search.target.x - origin.x, cell.x) + origin.x;
	line.y = Math::snapped(r_search.target.y - origin.y, cell.y) + origin.y;
	_offer_snap(r_search, { line, SNAP_TARGET_GRID, 0, -1 });
}

// Forced modes apply whatever the user's settings say.
Point2 CanvasItemManipulator::snap_point(Point2 in_target, unsigned int in_modes, unsigned int in_forced_modes, const CanvasItem *in_self_canvas_item, const Array &in_other_nodes_exceptions) {
	_clear_snap_targets();

	// Ctrl or Cmd flips smart snapping while held.
	const bool smart = snapping.smart != Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL);
	const unsigned int wanted = (smart ? (snapping.mode & in_modes) : 0u) | in_forced_modes;
	const CanvasItem *self = in_self_canvas_item;
	const real_t rotation = self ? self->get_screen_transform().get_rotation() : 0.0;
	SnapSearch search = { in_target, in_target };

	if (self) {
		_snap_to_self(search, self, wanted);
	}

	if (wanted & SNAP_OTHER_NODES) {
		_snap_to_others(search, self, in_other_nodes_exceptions);
	}

	// Guides and grid are straight, so only upright items can follow them.
	const bool upright = Math::fmod(rotation, (real_t)360.0) == 0.0;
	if (upright && (wanted & SNAP_GUIDES)) {
		_snap_to_guides(search);
	}
	if (upright && ((grid.enabled && (in_modes & SNAP_GRID)) || (in_forced_modes & SNAP_GRID))) {
		_snap_to_grid(search);
	}
	if (rotation == 0.0 && ((snapping.mode & in_modes & SNAP_PIXEL) || (in_forced_modes & SNAP_PIXEL))) {
		search.best = search.best.snappedf(1);
	}

	snap_transform = Transform2D(rotation, search.best);
	return search.best;
}
#endif // DEBUG_ENABLED && TOOLS_ENABLED
