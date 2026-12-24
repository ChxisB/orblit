/**************************************************************************/
/*  canvas_item.cpp                                                       */

#include "canvas_item.h"

STATIC_ASSERT_INCOMPLETE_TYPE(class, RenderingSystem);

#include "core/object/callable_mp.h"
#ifndef PLANAR_DISABLED
#include "scene/planar/canvas_group.h"
#endif // PLANAR_DISABLED
#include "scene/resources/material.h"
#include "scene/resources/world_planar.h"
#include "scene/stage/canvas_layer.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/display/accessibility_system.h"
#include "systems/rendering/rendering_system.h"

#ifdef DEBUG_ENABLED
Transform2D CanvasItem::_edit_get_transform() const {
	const Point2 origin = _edit_get_position() + _edit_get_pivot();
	return Transform2D(_edit_get_rotation(), origin);
}

bool CanvasItem::_edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const {
	// Without a rect there is no area, so a click close to the origin picks.
	return _edit_use_rect() ? _edit_get_rect().has_point(in_point) : in_point.length() < in_tolerance;
}
#endif // DEBUG_ENABLED

/* VISIBILITY */

void CanvasItem::set_visible(bool in_visible) {
	ERR_MAIN_THREAD_GUARD;
	if (in_visible == visible) {
		return;
	}
	visible = in_visible;
	if (parent_visible_in_tree) {
		_handle_visibility_change(in_visible);
	} else {
		// Nothing on screen changes, so only report it.
		notification(NOTIFICATION_VISIBILITY_CHANGED);
	}
}

void CanvasItem::show() {
	ERR_MAIN_THREAD_GUARD;
	set_visible(true);
}

void CanvasItem::hide() {
	ERR_MAIN_THREAD_GUARD;
	set_visible(false);
}

void CanvasItem::_propagate_visibility_changed(bool in_parent_visible_in_tree) {
	parent_visible_in_tree = in_parent_visible_in_tree;
	// A hidden item stays hidden whatever its parent does.
	if (visible) {
		_handle_visibility_change(in_parent_visible_in_tree);
	}
}

void CanvasItem::_window_visibility_changed() {
	_propagate_visibility_changed(window->is_visible());
}

void CanvasItem::_handle_visibility_change(bool in_visible) {
	RenderingSystem::get_singleton()->canvas_item_set_visible(canvas_item, in_visible);
	notification(NOTIFICATION_VISIBILITY_CHANGED);
	if (in_visible) {
		queue_redraw();
	} else {
		emit_signal(SCENE_NAME(hidden));
	}
	queue_accessibility_update();

	// Signals run user code, so the children are locked while they are walked.
	// Top level children follow too.
	_block();
	for (int child_index = 0; child_index < get_child_count(); child_index++) {
		if (CanvasItem *child = Object::cast_to<CanvasItem>(get_child(child_index))) {
			child->_propagate_visibility_changed(in_visible);
		}
	}
	_unblock();
}

/* STAGE AND CANVAS MEMBERSHIP */

void CanvasItem::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_PARENTED: {
			ERR_MAIN_THREAD_GUARD;
			// Not in the stage yet, but the global transform is already out of date.
			_notify_transform();
		} break;
		case NOTIFICATION_ENTER_STAGE: {
			ERR_MAIN_THREAD_GUARD;
			RETURN_IF(!is_inside_stage());
			_enter_stage();
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			ERR_MAIN_THREAD_GUARD;
			_exit_stage();
		} break;
		case NOTIFICATION_WORLD_2D_CHANGED: {
			ERR_MAIN_THREAD_GUARD;
			_exit_canvas();
			_enter_canvas();
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			ERR_MAIN_THREAD_GUARD;
			emit_signal(SCENE_NAME(visibility_changed));
		} break;
		case NOTIFICATION_RESET_PHYSICS_INTERPOLATION: {
			if (is_visible_in_stage() && is_physics_interpolated_and_enabled()) {
				RenderingSystem::get_singleton()->canvas_item_reset_physics_interpolation(canvas_item);
			}
		} break;
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID element = get_accessibility_element();
			RETURN_IF(element.is_null());

			const bool hidden_from_tree = !is_visible_in_stage();
			AccessibilitySystem::get_singleton()->update_set_flag(element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN, hidden_from_tree);
		} break;
	}
}

void CanvasItem::_enter_stage() {
	_join_parent();
	_set_global_invalid(true);
	_enter_canvas();

	// The parent may have changed, so the server is told even when nothing shows.
	const bool shown = is_visible_in_stage();
	RenderingSystem::get_singleton()->canvas_item_set_visible(canvas_item, shown);
	if (shown) {
		// An item counts as hidden until it is in the stage.
		notification(NOTIFICATION_VISIBILITY_CHANGED);
	}

	_update_texture_filter_changed(false);
	_update_texture_repeat_changed(false);

	if (!notify.blocked && !xform_change.in_list()) {
		get_stage()->xform_change_list.add(&xform_change);
	}
	if (get_viewport()) {
		// The viewport renumbers the draw order when the parent reorders.
		const Callable mark_dirty = member_callable(get_viewport(), &Viewport::canvas_parent_mark_dirty).bind(get_parent());
		get_parent()->connect(CACHED_NAME("child_order_changed"), mark_dirty, CONNECT_REFERENCE_COUNTED);
	}

	// Items are often moved right after they are added, and a second reset is
	// cheap. Each child gets its own notification, so only this item resets.
	if (is_physics_interpolated_and_enabled()) {
		notification(NOTIFICATION_RESET_PHYSICS_INTERPOLATION);
	}
	_update_oversampling(false);
}

void CanvasItem::_exit_stage() {
	if (xform_change.in_list()) {
		get_stage()->xform_change_list.remove(&xform_change);
	}
	_exit_canvas();
	_leave_parent();

	if (window) {
		window->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &CanvasItem::_window_visibility_changed));
		window = nullptr;
	}
	_set_global_invalid(true);
	parent_visible_in_tree = false;
	_release_oversampling_level();

	if (get_viewport()) {
		const Callable mark_dirty = member_callable(get_viewport(), &Viewport::canvas_parent_mark_dirty).bind(get_parent());
		get_parent()->disconnect(CACHED_NAME("child_order_changed"), mark_dirty);
	}
}

void CanvasItem::_join_parent() {
	Entity *parent = get_parent();
	if (!parent) {
		return;
	}

	if (CanvasItem *parent_item = Object::cast_to<CanvasItem>(parent)) {
		parent_visible_in_tree = parent_item->is_visible_in_stage();
		index_in_parent = parent_item->item_children.size();
		parent_item->item_children.push_back(this);
		return;
	}

	if (index_in_parent != UINT32_MAX) {
		index_in_parent = UINT32_MAX;
		PRINT_ERROR("CanvasItem ENTER_TREE detected without EXIT_TREE, recovering.");
	}
	_watch_host_visibility(parent);
}

// An item that is not under another item follows its layer or its window.
void CanvasItem::_watch_host_visibility(Entity *in_parent) {
	if (const CanvasLayer *layer = Object::cast_to<CanvasLayer>(in_parent)) {
		parent_visible_in_tree = layer->is_visible();
		return;
	}

	window = Object::cast_to<Window>(get_viewport());
	if (!window) {
		parent_visible_in_tree = true;
		return;
	}
	window->connect(SCENE_NAME(visibility_changed), member_callable(this, &CanvasItem::_window_visibility_changed));
	parent_visible_in_tree = window->is_visible();
}

void CanvasItem::_leave_parent() {
	CanvasItem *parent_item = Object::cast_to<CanvasItem>(get_parent());
	if (parent_item && index_in_parent == UINT32_MAX) {
		PRINT_ERROR("CanvasItem index_in_parent unset at EXIT_TREE.");
	} else if (parent_item) {
		// The last sibling moves into the freed slot, so it learns its new index.
		LocalVector<CanvasItem *> &siblings = parent_item->item_children;
		siblings.remove_at_unordered(index_in_parent);
		if (siblings.size() > index_in_parent) {
			siblings[index_in_parent]->index_in_parent = index_in_parent;
		}
	}
	index_in_parent = UINT32_MAX;
}

void CanvasItem::_enter_canvas() {
	CanvasItem *parent_item = get_parent_item(); // Null for a top level item.
	if (get_parent()) {
		get_viewport()->canvas_parent_mark_dirty(get_parent());
	}

	if (parent_item) {
		canvas_layer = parent_item->canvas_layer;
		_attach_to(parent_item->get_canvas_item());
	} else {
		_enter_root_canvas();
	}

	queue_redraw();
	notification(NOTIFICATION_ENTER_CANVAS);
}

void CanvasItem::_attach_to(RID in_parent) {
	RenderingSystem *renderer = RenderingSystem::get_singleton();
	renderer->canvas_item_set_parent(canvas_item, in_parent);
	renderer->canvas_item_set_visibility_layer(canvas_item, visibility_layer);
}

// There is no layer past the nearest viewport.
CanvasLayer *CanvasItem::_find_canvas_layer() {
	for (Entity *node = this; node; node = node->get_parent()) {
		if (CanvasLayer *layer = Object::cast_to<CanvasLayer>(node)) {
			return layer;
		}
		if (Object::cast_to<Viewport>(node)) {
			break;
		}
	}
	return nullptr;
}

void CanvasItem::_enter_root_canvas() {
	canvas_layer = _find_canvas_layer();
	const RID canvas = canvas_layer ? canvas_layer->get_canvas() : get_viewport()->find_world_2d()->get_canvas();
	_attach_to(canvas);

	// The root items of one canvas share a group, so one call renumbers them all.
	canvas_group = "_root_canvas" + itos(canvas.get_id());
	add_to_group(canvas_group);

	if (canvas_layer) {
		canvas_layer->reset_sort_index();
	} else {
		get_viewport()->gui_reset_canvas_sort_index();
	}
}

void CanvasItem::_exit_canvas() {
	notification(NOTIFICATION_EXIT_CANVAS, true); // Subclasses leave before the base does.
	RenderingSystem::get_singleton()->canvas_item_set_parent(canvas_item, RID());
	canvas_layer = nullptr;
	if (canvas_group != StringName()) {
		remove_from_group(canvas_group);
		canvas_group = StringName();
	}
}

/* HIERARCHY */

CanvasItem *CanvasItem::get_parent_item() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return top_level ? nullptr : Object::cast_to<CanvasItem>(get_parent());
}

CanvasItem *CanvasItem::get_top_level() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	CanvasItem *item = const_cast<CanvasItem *>(this);
	while (!item->top_level) {
		CanvasItem *parent_item = Object::cast_to<CanvasItem>(item->get_parent());
		if (!parent_item) {
			break;
		}
		item = parent_item;
	}
	return item;
}

void CanvasItem::set_as_top_level(bool in_top_level) {
	ERR_MAIN_THREAD_GUARD;
	if (in_top_level == top_level) {
		return;
	}
	if (!is_inside_stage()) {
		top_level = in_top_level;
		_notify_transform();
		return;
	}

	_exit_canvas();
	top_level = in_top_level;
	_top_level_changed();
	_enter_canvas();
	_notify_transform();

	if (get_viewport()) {
		get_viewport()->canvas_item_top_level_changed();
	}
	reset_physics_interpolation();
}

// Subclasses override these two to refresh what depends on the chain of parent items.
void CanvasItem::_top_level_changed() {
	const int child_count = get_child_count();
	for (int child_index = 0; child_index < child_count; child_index++) {
		CanvasItem *child = Object::cast_to<CanvasItem>(get_child(child_index));
		if (child) {
			child->_top_level_changed_on_parent();
		}
	}
}

void CanvasItem::_top_level_changed_on_parent() {
	_top_level_changed();
}

/* DRAW ORDER */

void CanvasItem::update_draw_order() {
	ERR_MAIN_THREAD_GUARD;
	if (!is_inside_stage()) {
		return;
	}
	// Root items are numbered across the whole canvas, others among their siblings.
	if (canvas_group != StringName()) {
		get_stage()->call_group_flags(Stage::GROUP_CALL_UNIQUE | Stage::GROUP_CALL_DEFERRED, canvas_group, "_top_level_raise_self");
		return;
	}
	RETURN_IF_NULL_MSG(get_parent_item(), "Moved child is in incorrect state (no canvas group, no canvas item parent).");
	RenderingSystem::get_singleton()->canvas_item_set_draw_index(canvas_item, get_index());
}

void CanvasItem::_top_level_raise_self() {
	if (!is_inside_stage()) {
		return;
	}
	const int draw_index = canvas_layer ? canvas_layer->get_sort_index() : get_viewport()->gui_get_canvas_sort_index();
	RenderingSystem::get_singleton()->canvas_item_set_draw_index(canvas_item, draw_index);
}

void CanvasItem::move_to_front() {
	ERR_MAIN_THREAD_GUARD;
	if (get_parent()) {
		get_parent()->move_child(this, -1);
	}
}

void CanvasItem::set_z_index(int in_z) {
	RETURN_IF_WRONG_THREAD;
	RETURN_IF_MSG(in_z < RenderingSystemEnums::CANVAS_ITEM_Z_MIN || in_z > RenderingSystemEnums::CANVAS_ITEM_Z_MAX,
			vformat("Tried to set Z index to an invalid value: %d. Z index must be between %d and %d.", in_z, RenderingSystemEnums::CANVAS_ITEM_Z_MIN, RenderingSystemEnums::CANVAS_ITEM_Z_MAX));
	ordering.z_index = in_z;
	RenderingSystem::get_singleton()->canvas_item_set_z_index(canvas_item, in_z);
	update_configuration_warnings();
}

int CanvasItem::get_effective_z_index() const {
	ERR_READ_THREAD_GUARD_V(0);
	const CanvasItem *base = is_z_relative() ? get_parent_item() : nullptr;
	const int inherited = base ? base->get_effective_z_index() : 0;
	return ordering.z_index + inherited;
}

void CanvasItem::set_z_as_relative(bool in_enabled) {
	ERR_MAIN_THREAD_GUARD;
	if (in_enabled != ordering.z_relative) {
		ordering.z_relative = in_enabled;
		RenderingSystem::get_singleton()->canvas_item_set_z_as_relative_to_parent(canvas_item, in_enabled);
	}
}

void CanvasItem::set_y_sort_enabled(bool in_enabled) {
	ERR_MAIN_THREAD_GUARD;
	ordering.y_sort = in_enabled;
	RenderingSystem::get_singleton()->canvas_item_set_sort_children_by_y(canvas_item, in_enabled);
}

void CanvasItem::set_draw_behind_parent(bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	if (in_enable != ordering.behind_parent) {
		ordering.behind_parent = in_enable;
		RenderingSystem::get_singleton()->canvas_item_set_draw_behind_parent(canvas_item, in_enable);
	}
}

/* VISIBILITY LAYERS */

void CanvasItem::set_visibility_layer(uint32_t in_visibility_layer) {
	RETURN_IF_WRONG_THREAD;
	visibility_layer = in_visibility_layer;
	RenderingSystem::get_singleton()->canvas_item_set_visibility_layer(canvas_item, in_visibility_layer);
}

void CanvasItem::set_visibility_layer_bit(uint32_t in_visibility_layer, bool in_enable) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_UNSIGNED_INDEX(in_visibility_layer, 32);
	const uint32_t bit = 1u << in_visibility_layer;
	set_visibility_layer(in_enable ? visibility_layer | bit : visibility_layer & ~bit);
}

bool CanvasItem::get_visibility_layer_bit(uint32_t in_visibility_layer) const {
	ERR_READ_THREAD_GUARD_V(false);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_visibility_layer, 32, false);
	return visibility_layer & (1 << in_visibility_layer);
}

/* APPEARANCE */

void CanvasItem::set_modulate(const Color &in_modulate) {
	RETURN_IF_WRONG_THREAD;
	if (in_modulate != modulate) {
		modulate = in_modulate;
		RenderingSystem::get_singleton()->canvas_item_set_modulate(canvas_item, in_modulate);
	}
}

void CanvasItem::set_self_modulate(const Color &in_self_modulate) {
	RETURN_IF_WRONG_THREAD;
	if (in_self_modulate != self_modulate) {
		self_modulate = in_self_modulate;
		RenderingSystem::get_singleton()->canvas_item_set_self_modulate(canvas_item, in_self_modulate);
	}
}

Color CanvasItem::get_modulate_in_tree() const {
	ERR_READ_THREAD_GUARD_V(Color());
	Color result = modulate;
	for (const CanvasItem *item = get_parent_item(); item; item = item->get_parent_item()) {
		result *= item->get_modulate();
	}
	return result;
}

void CanvasItem::set_light_mask(int in_light_mask) {
	RETURN_IF_WRONG_THREAD;
	if (in_light_mask != light_mask) {
		light_mask = in_light_mask;
		RenderingSystem::get_singleton()->canvas_item_set_light_mask(canvas_item, in_light_mask);
	}
}

void CanvasItem::set_material(const Ref<Material> &in_material) {
	ERR_MAIN_THREAD_GUARD;
	material = in_material;
	const RID material_rid = material.is_valid() ? material->get_rid() : RID();
	RenderingSystem::get_singleton()->canvas_item_set_material(canvas_item, material_rid);
	notify_property_list_changed();
}

Ref<Material> CanvasItem::get_material() const {
	ERR_READ_THREAD_GUARD_V(Ref<Material>());
	return material;
}

void CanvasItem::set_use_parent_material(bool in_use_parent_material) {
	ERR_MAIN_THREAD_GUARD;
	use_parent_material = in_use_parent_material;
	RenderingSystem::get_singleton()->canvas_item_set_use_parent_material(canvas_item, in_use_parent_material);
}

void CanvasItem::set_clip_children_mode(ClipChildrenMode in_clip_mode) {
	RETURN_IF_WRONG_THREAD;
	RETURN_IF(in_clip_mode >= CLIP_CHILDREN_MAX);
	if (in_clip_mode == clip_children_mode) {
		return;
	}
	clip_children_mode = in_clip_mode;
	update_configuration_warnings();

#ifndef PLANAR_DISABLED
	// A CanvasGroup drives the group mode itself, so it is left alone.
	if (Object::cast_to<CanvasGroup>(this) != nullptr) {
		return;
	}
#endif // PLANAR_DISABLED
	RenderingSystem::get_singleton()->canvas_item_set_canvas_group_mode(get_canvas_item(), RenderingSystemEnums::CanvasGroupMode(clip_children_mode));
}

void CanvasItem::item_rect_changed(bool in_size_changed) {
	ERR_MAIN_THREAD_GUARD;
	if (in_size_changed) {
		queue_redraw();
	}
	emit_signal(SCENE_NAME(item_rect_changed));
}

/* INSPECTOR */

void CanvasItem::_validate_property(PropertyInfo &in_property) const {
	if (hide_clip_children && in_property.name == "clip_children") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

PackedStringArray CanvasItem::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	if (clip_children_mode == CLIP_CHILDREN_DISABLED || !is_inside_stage()) {
		return warnings;
	}

	// Each cause is named once. Both are looked for, so the user sees both.
	bool clipper_reported = false;
	bool group_reported = false;
	for (Entity *node = get_parent(); node && !(clipper_reported && group_reported); node = node->get_parent()) {
		const CanvasItem *item = Object::cast_to<CanvasItem>(node);
		if (!clipper_reported && item && item->clip_children_mode != CLIP_CHILDREN_DISABLED) {
			warnings.push_back(vformat(RTR("Ancestor \"%s\" clips its children, so this node will not be able to clip its children."), item->get_name()));
			clipper_reported = true;
		}
#ifndef PLANAR_DISABLED
		const CanvasGroup *group = Object::cast_to<CanvasGroup>(node);
		if (!group_reported && group) {
			warnings.push_back(vformat(RTR("Ancestor \"%s\" is a CanvasGroup, so this node will not be able to clip its children."), group->get_name()));
			group_reported = true;
		}
#endif // PLANAR_DISABLED
	}
	return warnings;
}

CanvasItem::CanvasItem() :
		xform_change(this) {
	_define_ancestry(AncestralClass::CANVAS_ITEM);
	canvas_item = RenderingSystem::get_singleton()->canvas_item_create();
}

CanvasItem::~CanvasItem() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RenderingSystem::get_singleton()->free_rid(canvas_item);
}
