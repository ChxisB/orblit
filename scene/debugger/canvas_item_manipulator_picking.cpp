/**************************************************************************/
/*  canvas_item_manipulator_picking.cpp                                   */

// Finds the items under the pointer or inside a box.

#ifdef DEBUG_ENABLED
#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/stage/canvas_layer.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/control.h"

namespace {

DebuggerHelpers::SelectResult make_result(CanvasItem *in_item) {
	DebuggerHelpers::SelectResult result;
	result.item = in_item;
	result.order = in_item->get_effective_z_index() + in_item->get_canvas_layer();
	return result;
}

// The transform a child of `in_node` inherits.
Transform2D get_child_parent_xform(const CanvasItem *in_node, const Transform2D &in_parent_xform) {
	if (!in_node) {
		return Transform2D();
	}
	return in_node->is_set_as_top_level() ? in_node->get_transform() : in_parent_xform * in_node->get_transform();
}

// Canvas layers hand their transform to their children.
Transform2D get_child_canvas_xform(const Entity *in_node, const Transform2D &in_canvas_xform) {
	const CanvasLayer *layer = Object::cast_to<CanvasLayer>(in_node);
	return layer ? layer->get_transform() : in_canvas_xform;
}

bool contains_corners(const Rect2 &in_area, const Rect2 &in_box) {
	return in_area.has_point(in_box.position) &&
			in_area.has_point(in_box.position + Vector2(in_box.size.x, 0)) &&
			in_area.has_point(in_box.position + Vector2(in_box.size.x, in_box.size.y)) &&
			in_area.has_point(in_box.position + Vector2(0, in_box.size.y));
}

} // namespace

bool CanvasItemManipulator::is_node_locked(const Entity *in_node_arg) {
	return in_node_arg->get_meta("_edit_lock_", false);
}

// Canvas layers and viewports replace the canvas transform for their branch.
// False when the branch cannot be picked at all.
bool CanvasItemManipulator::_try_enter_canvas(const Entity *in_node, Transform2D &r_canvas_xform) const {
	if (const CanvasLayer *layer = Object::cast_to<CanvasLayer>(in_node)) {
		if (editor_mode) {
			r_canvas_xform = layer->get_transform();
		}
		return true;
	}

	const Viewport *sub = Object::cast_to<Viewport>(in_node);
	if (!sub) {
		return true;
	}
	// FIXME: Subviewports cannot be picked while the game runs.
	const bool pickable = editor_mode ? sub->is_visible_subviewport() : sub == Stage::get_singleton()->get_root();
	if (pickable) {
		r_canvas_xform = sub->get_popup_base_transform();
	}
	return pickable;
}

// Cameras move the running game's canvas, but not fixed canvas layers. The
// editor has no active camera.
bool CanvasItemManipulator::_follows_camera(const CanvasItem *in_item) const {
	return !editor_mode && (!in_item->get_canvas_layer_entity() || in_item->get_canvas_layer_entity()->is_following_viewport());
}

void CanvasItemManipulator::find_canvas_items_at_pos(const Point2 &in_pos_arg, Entity *in_node_arg, Vector<DebuggerHelpers::SelectResult> &out_items, const Transform2D &in_parent_xform, const Transform2D &in_canvas_xform) {
	Transform2D canvas_xform = in_canvas_xform;
	if (!_try_enter_canvas(in_node_arg, canvas_xform)) {
		return;
	}
	const Viewport *sub = Object::cast_to<Viewport>(in_node_arg);
	if (sub && editor_mode && !sub->get_visible_rect().has_point(canvas_xform.affine_inverse().xform(in_pos_arg))) {
		return;
	}

	CanvasItem *item = Object::cast_to<CanvasItem>(in_node_arg);
	const Transform2D child_parent_xform = get_child_parent_xform(item, in_parent_xform);
	// Later children draw on top, so they are found first.
	for (int i = in_node_arg->get_child_count() - 1; i >= 0; i--) {
		find_canvas_items_at_pos(in_pos_arg, in_node_arg->get_child(i), out_items, child_parent_xform, canvas_xform);
	}

	if (!item || !item->is_visible_in_stage()) {
		return;
	}
	if (!item->is_set_as_top_level()) {
		canvas_xform *= in_parent_xform;
	}
	Point2 position = in_pos_arg;
	if (_follows_camera(item)) {
		position = Stage::get_singleton()->get_root()->get_canvas_transform().affine_inverse().xform(in_pos_arg);
	}

	const Transform2D to_item = (canvas_xform * item->get_transform()).affine_inverse();
	const real_t reach = to_item.basis_xform(Vector2(grab_distance, 0)).length() / zoom;
	if (item->_edit_is_selected_on_click(to_item.xform(position), reach)) {
		out_items.push_back(make_result(item));
	}
}

void CanvasItemManipulator::find_canvas_items_in_rect(const Rect2 &in_rect_arg, Entity *in_node_arg, Vector<DebuggerHelpers::SelectResult> &out_items, const Transform2D &in_parent_xform, const Transform2D &in_canvas_xform) {
	if (!in_node_arg) {
		return;
	}
	Transform2D canvas_xform = in_canvas_xform;
	if (!_try_enter_canvas(in_node_arg, canvas_xform)) {
		return;
	}
	const Viewport *sub = Object::cast_to<Viewport>(in_node_arg);
	if (sub && editor_mode && !sub->get_visible_rect().intersects(canvas_xform.affine_inverse().xform(in_rect_arg))) {
		return;
	}

	bool editable = true;
	if (editor_mode && !_try_check_editable(in_node_arg, editable)) {
		return;
	}

	CanvasItem *item = Object::cast_to<CanvasItem>(in_node_arg);
	const bool grouped = in_node_arg->get_meta("_edit_group_", false);
	if (!grouped || !editable) {
		const Transform2D child_canvas_xform = get_child_canvas_xform(in_node_arg, in_canvas_xform);
		const Transform2D child_parent_xform = get_child_parent_xform(item, in_parent_xform);
		for (int i = in_node_arg->get_child_count() - 1; i >= 0; i--) {
			find_canvas_items_in_rect(in_rect_arg, in_node_arg->get_child(i), out_items, child_parent_xform, child_canvas_xform);
		}
	}

	if (!item || !item->is_visible_in_stage() || is_node_locked(item) || !editable) {
		return;
	}
	if (!item->is_set_as_top_level()) {
		canvas_xform *= in_parent_xform;
	}
	canvas_xform *= item->get_transform();

	if (_is_inside_box(item, canvas_xform, in_rect_arg)) {
		out_items.push_back(make_result(item));
	}
}

bool CanvasItemManipulator::_is_inside_box(const CanvasItem *in_item, const Transform2D &in_to_canvas, const Rect2 &in_box) const {
	Rect2 area = in_box;
	if (_follows_camera(in_item)) {
		area = Stage::get_singleton()->get_root()->get_canvas_transform().affine_inverse().xform(in_box);
	}
	return in_item->_edit_use_rect()
			? contains_corners(area, in_to_canvas.xform(in_item->_edit_get_rect()))
			: area.has_point(in_to_canvas.xform(Point2()));
}

// In the editor, only the scene's own nodes and editable instances count.
// False when the branch holds nothing that could.
bool CanvasItemManipulator::_try_check_editable(const Entity *in_node, bool &r_editable) const {
	Entity *start = Object::cast_to<Entity>(find_items_start_callback.call());
	if (in_node != start && !in_node->get_owner()) {
		return false;
	}
	r_editable = in_node == start || in_node->get_owner() == start || in_node == start->get_deepest_editable_node(const_cast<Entity *>(in_node));
	return true;
}

// The item a click on `in_node` selects, or null when it selects nothing.
CanvasItem *CanvasItemManipulator::_resolve_pick(Entity *in_node, Entity *in_start, bool in_allow_locked) const {
	Entity *node = in_node;
	if (editor_mode && node && node != Stage::get_singleton()->get_edited_scene_root()) {
		node = in_start->get_deepest_editable_node(node);
	}
	CanvasItem *item = Object::cast_to<CanvasItem>(node);
	if (!item) {
		return nullptr;
	}

	// A click anywhere in a group selects its outermost grouped item.
	for (; !in_allow_locked && node && node != in_start->get_parent(); node = node->get_parent()) {
		CanvasItem *group = Object::cast_to<CanvasItem>(node);
		if (group && node->has_meta("_edit_group_")) {
			item = group;
		}
	}

	const bool foreign = editor_mode && item != in_start && item->get_owner() != in_start && !in_start->is_editable_instance(item->get_owner());
	const bool locked = !in_allow_locked && is_node_locked(item);
	return foreign || locked ? nullptr : item;
}

void CanvasItemManipulator::get_canvas_items_at_pos(const Point2 &in_pos_arg, Vector<DebuggerHelpers::SelectResult> &out_items, bool in_allow_locked) {
	Entity *start = Object::cast_to<Entity>(find_items_start_callback.call());
	if (!start) {
		return;
	}
	find_canvas_items_at_pos(in_pos_arg, start, out_items);

	const Vector<DebuggerHelpers::SelectResult> found = out_items;
	out_items.clear();
	for (DebuggerHelpers::SelectResult result : found) {
		result.item = _resolve_pick(result.item, start, in_allow_locked);
		bool listed = !result.item;
		for (const DebuggerHelpers::SelectResult &kept : out_items) {
			listed = listed || kept.item == result.item;
		}
		if (!listed) {
			out_items.push_back(result);
		}
	}
}

Rect2 CanvasItemManipulator::_get_bounds(const Array &in_items) const {
	RETURN_VALUE_IF(in_items.is_empty(), Rect2());

	const CanvasItem *first = Object::cast_to<CanvasItem>(in_items.front());
	Rect2 bounds(first->get_global_transform_with_canvas().xform(first->_edit_get_rect().get_center()), Size2());

	for (const Variant &entry : in_items) {
		const CanvasItem *item = Object::cast_to<CanvasItem>(entry);
		const Transform2D xform = item->get_global_transform_with_canvas();
		const Rect2 rect = item->_edit_get_rect();

		bounds.expand_to(xform.xform(rect.position));
		bounds.expand_to(xform.xform(rect.position + Vector2(rect.size.x, 0)));
		bounds.expand_to(xform.xform(rect.position + rect.size));
		bounds.expand_to(xform.xform(rect.position + Vector2(0, rect.size.y)));
	}
	return bounds;
}
#endif // DEBUG_ENABLED
