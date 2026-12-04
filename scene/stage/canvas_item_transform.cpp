/**************************************************************************/
/*  canvas_item_transform.cpp                                             */

// Where an item is: the cached global transform, the spaces built on it, the
// notifications a move sends and the render target the item ends up on.

#include "core/object/callable_mp.h"
#include "scene/resources/world_planar.h"
#include "scene/stage/canvas_item.h"
#include "scene/stage/canvas_layer.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"
#include "systems/rendering/rendering_system.h"

/* GLOBAL TRANSFORM */

void CanvasItem::_set_global_invalid(bool in_invalid) const {
	// A processing group runs on threads, so the flag has to be atomic there.
	if (!is_group_processing()) {
		global_cache.stale.st = in_invalid;
	} else if (in_invalid) {
		global_cache.stale.mt.set();
	} else {
		global_cache.stale.mt.clear();
	}
}

Transform2D CanvasItem::get_global_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());

	if (_is_global_invalid()) {
		// Several threads may compute this at once. They all reach the same value.
		const CanvasItem *parent_item = get_parent_item();
		global_cache.value = parent_item ? parent_item->get_global_transform() * get_transform() : get_transform();
		_set_global_invalid(false);
	}
	return global_cache.value;
}

// The same value, but the cache stays marked as stale.
Transform2D CanvasItem::get_global_transform_const() const {
	if (_is_global_invalid()) {
		const CanvasItem *parent_item = get_parent_item();
		global_cache.value = parent_item ? parent_item->get_global_transform_const() * get_transform() : get_transform();
	}
	return global_cache.value;
}

/* OTHER SPACES */

Transform2D CanvasItem::get_global_transform_with_canvas() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());

	if (canvas_layer) {
		return canvas_layer->get_final_transform() * get_global_transform();
	}
	if (!is_inside_stage()) {
		return get_global_transform();
	}
	return get_viewport()->get_canvas_transform() * get_global_transform();
}

Transform2D CanvasItem::get_screen_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	RETURN_VALUE_IF(!is_inside_stage(), Transform2D());
	return get_viewport()->get_popup_base_transform() * get_global_transform_with_canvas();
}

Transform2D CanvasItem::get_canvas_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	RETURN_VALUE_IF(!is_inside_stage(), Transform2D());

	if (canvas_layer) {
		return canvas_layer->get_final_transform();
	}
	// The direct parent counts here even for a top level item.
	const CanvasItem *parent_item = Object::cast_to<CanvasItem>(get_parent());
	return parent_item ? parent_item->get_canvas_transform() : get_viewport()->get_canvas_transform();
}

Transform2D CanvasItem::get_viewport_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	RETURN_VALUE_IF(!is_inside_stage(), Transform2D());

	const Transform2D canvas = canvas_layer ? canvas_layer->get_final_transform() : get_viewport()->get_canvas_transform();
	return get_viewport()->get_final_transform() * canvas;
}

/* MOVE NOTIFICATIONS */

void CanvasItem::_notify_transform(CanvasItem *in_node_arg) {
	// Stopping at a stale node keeps a repeated move from walking the whole subtree again.
	// A node that blocked its notification is stale but not queued, and must still hear of a later move.
	if (in_node_arg->_is_global_invalid() && (in_node_arg->xform_change.in_list() || !in_node_arg->notify.global)) {
		return;
	}
	in_node_arg->_set_global_invalid(true);

	// Oversampling follows the global scale. Descendants that do not oversample
	// skip it, which saves the walk up their parents.
	if (in_node_arg == this || in_node_arg->oversampling.applies) {
		in_node_arg->_update_oversampling(false);
	}
	_queue_transform_notification(in_node_arg);

	for (CanvasItem *child : in_node_arg->item_children) {
		if (!child->top_level) {
			_notify_transform(child);
		}
	}
}

void CanvasItem::_queue_transform_notification(CanvasItem *in_item) {
	if (!in_item->notify.global || in_item->xform_change.in_list() || in_item->notify.blocked || !in_item->is_inside_stage()) {
		return;
	}
	if (is_accessible_from_caller_thread()) {
		get_stage()->xform_change_list.add(&in_item->xform_change);
	} else {
		// Rare. The stage list is only safe to change from the owning thread.
		member_callable(in_item, &CanvasItem::_notify_transform_deferred).call_deferred();
	}
}

void CanvasItem::_notify_transform_deferred() {
	if (is_inside_stage() && notify.global && !xform_change.in_list()) {
		get_stage()->xform_change_list.add(&xform_change);
	}
}

void CanvasItem::force_update_transform() {
	RETURN_IF_WRONG_THREAD;
	RETURN_IF(!is_inside_stage());

	if (xform_change.in_list()) {
		get_stage()->xform_change_list.remove(&xform_change);
		notification(NOTIFICATION_TRANSFORM_CHANGED);
	}
}

void CanvasItem::set_block_transform_notify(bool in_enable) {
	RETURN_IF_WRONG_THREAD;
	notify.blocked = in_enable;
}

void CanvasItem::set_notify_local_transform(bool in_enable) {
	RETURN_IF_WRONG_THREAD;
	notify.local = in_enable;
}

void CanvasItem::set_notify_transform(bool in_enable) {
	RETURN_IF_WRONG_THREAD;
	if (notify.global == in_enable) {
		return;
	}
	notify.global = in_enable;

	if (in_enable && is_inside_stage()) {
		// A stale node is skipped by _notify_transform(), so resolve it to hear the next move.
		_ALLOW_DISCARD_ get_global_transform();
	}
}

/* SERVER STATE */

void CanvasItem::_physics_interpolated_changed() {
	RenderingSystem::get_singleton()->canvas_item_set_interpolated(canvas_item, is_physics_interpolated());
}

// For items that hand the server global coordinates, so no transform may be applied twice.
void CanvasItem::set_canvas_item_use_identity_transform(bool in_enable) {
	_set_use_identity_transform(in_enable);

	RenderingSystem *renderer = RenderingSystem::get_singleton();
	renderer->canvas_item_set_use_identity_transform(get_canvas_item(), in_enable);
	if (is_inside_stage()) {
		renderer->canvas_item_set_transform(get_canvas_item(), in_enable ? Transform2D() : get_transform());
	}
}

/* POINTS AND EVENTS */

Vector2 CanvasItem::make_canvas_position_local(const Vector2 &screen_point) const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	RETURN_VALUE_IF(!is_inside_stage(), screen_point);
	return (get_canvas_transform() * get_global_transform()).affine_inverse().xform(screen_point);
}

RequiredResult<InputEvent> CanvasItem::make_input_local(RequiredParam<InputEvent> in_event) const {
	ERR_READ_THREAD_GUARD_V(Ref<InputEvent>());
	EXTRACT_PARAM_OR_FAIL_V(event, in_event, Ref<InputEvent>());
	RETURN_VALUE_IF(!is_inside_stage(), event);
	return event->xformed_by((get_canvas_transform() * get_global_transform()).affine_inverse());
}

Vector2 CanvasItem::get_global_mouse_position() const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	RETURN_VALUE_IF_NULL(get_viewport(), Vector2());
	return get_canvas_transform().affine_inverse().xform(get_viewport()->get_mouse_position());
}

Vector2 CanvasItem::get_local_mouse_position() const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	RETURN_VALUE_IF_NULL(get_viewport(), Vector2());
	return get_global_transform().affine_inverse().xform(get_global_mouse_position());
}

/* RENDER TARGETS */

Rect2 CanvasItem::get_viewport_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2());
	RETURN_VALUE_IF(!is_inside_stage(), Rect2());
	return get_viewport()->get_visible_rect();
}

RID CanvasItem::get_viewport_rid() const {
	ERR_READ_THREAD_GUARD_V(RID());
	RETURN_VALUE_IF(!is_inside_stage(), RID());
	return get_viewport()->get_viewport_rid();
}

RID CanvasItem::get_canvas() const {
	ERR_READ_THREAD_GUARD_V(RID());
	RETURN_VALUE_IF(!is_inside_stage(), RID());
	return canvas_layer ? canvas_layer->get_canvas() : get_viewport()->find_world_2d()->get_canvas();
}

int CanvasItem::get_canvas_layer() const {
	ERR_READ_THREAD_GUARD_V(0);
	return canvas_layer ? canvas_layer->get_layer() : 0;
}

ObjectID CanvasItem::get_canvas_layer_instance_id() const {
	ERR_READ_THREAD_GUARD_V(ObjectID());
	return canvas_layer ? canvas_layer->get_instance_id() : ObjectID();
}

Ref<World2D> CanvasItem::get_world_2d() const {
	ERR_READ_THREAD_GUARD_V(Ref<World2D>());
	RETURN_VALUE_IF(!is_inside_stage(), Ref<World2D>());

	Viewport *viewport = get_top_level()->get_viewport();
	return viewport ? viewport->find_world_2d() : Ref<World2D>();
}
