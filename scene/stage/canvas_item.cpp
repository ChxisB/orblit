/**************************************************************************/
/*  canvas_item.cpp                                                       */

#include "canvas_item.h"

STATIC_ASSERT_INCOMPLETE_TYPE(class, RenderingSystem);

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#ifndef PLANAR_DISABLED
#include "scene/planar/canvas_group.h"
#endif // PLANAR_DISABLED
#include "scene/resources/atlas_texture.h"
#include "scene/resources/dpi_texture.h"
#include "scene/resources/font.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"
#include "scene/resources/multimesh.h"
#include "scene/resources/style_box.h"
#include "scene/resources/world_planar.h"
#include "scene/stage/canvas_layer.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "systems/display/accessibility_system.h"
#include "systems/rendering/rendering_system.h"

#define ERR_DRAW_GUARD \
	RETURN_IF_MSG(!drawing, "Drawing is only allowed inside this node's `_draw()`, functions connected to its `draw` signal, or when it receives NOTIFICATION_DRAW.")

#ifdef DEBUG_ENABLED
bool CanvasItem::_edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const {
	if (_edit_use_rect()) {
		return _edit_get_rect().has_point(in_point);
	} else {
		return in_point.length() < in_tolerance;
	}
}

Transform2D CanvasItem::_edit_get_transform() const {
	return Transform2D(_edit_get_rotation(), _edit_get_position() + _edit_get_pivot());
}
#endif // DEBUG_ENABLED

bool CanvasItem::is_visible_in_stage() const {
	ERR_READ_THREAD_GUARD_V(false);
	return visible && parent_visible_in_tree;
}

void CanvasItem::_propagate_visibility_changed(bool in_parent_visible_in_tree) {
	parent_visible_in_tree = in_parent_visible_in_tree;
	if (!visible) {
		return;
	}

	_handle_visibility_change(in_parent_visible_in_tree);
}

void CanvasItem::set_visible(bool in_visible) {
	ERR_MAIN_THREAD_GUARD;
	if (visible == in_visible) {
		return;
	}

	visible = in_visible;

	if (!parent_visible_in_tree) {
		notification(NOTIFICATION_VISIBILITY_CHANGED);
		return;
	}

	_handle_visibility_change(in_visible);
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

	_block();
	for (int i = 0; i < get_child_count(); i++) {
		CanvasItem *c = Object::cast_to<CanvasItem>(get_child(i));

		if (c) { // Should the top_levels stop propagation? I think so, but...
			c->_propagate_visibility_changed(in_visible);
		}
	}
	_unblock();
}

void CanvasItem::show() {
	ERR_MAIN_THREAD_GUARD;
	set_visible(true);
}

void CanvasItem::hide() {
	ERR_MAIN_THREAD_GUARD;
	set_visible(false);
}

bool CanvasItem::is_visible() const {
	ERR_READ_THREAD_GUARD_V(false);
	return visible;
}

CanvasItem *CanvasItem::current_item_drawn = nullptr;
CanvasItem *CanvasItem::get_current_item_drawn() {
	return current_item_drawn;
}

void CanvasItem::_redraw_callback() {
	if (!is_inside_stage()) {
		pending_update = false;
		return;
	}

	if (draw_commands_dirty) {
		RenderingSystem::get_singleton()->canvas_item_clear(get_canvas_item());
		draw_commands_dirty = false;
	}

	if (is_visible_in_stage()) {
		drawing = true;
		if (oversampling_override > 0 && _is_oversampling_with_scale()) {
			double oversampling = oversampling_override * get_viewport()->get_oversampling();
			if (oversampling_override_cache != oversampling) {
				TS->reference_oversampling_level(oversampling);
				DPITexture::reference_scaling_level(oversampling);
				if (oversampling_override_cache > 0) {
					TS->unreference_oversampling_level(oversampling_override_cache);
					DPITexture::unreference_scaling_level(oversampling_override_cache);
				}
				oversampling_override_cache = oversampling;
			}
			TextSystem::set_current_drawn_item_oversampling(oversampling_override_cache);
		} else {
			TextSystem::set_current_drawn_item_oversampling(get_viewport()->get_oversampling());
		}
		current_item_drawn = this;
		notification(NOTIFICATION_DRAW);
		emit_signal(SCENE_NAME(draw));
		ORBLIT_VIRTUAL_CALL(_draw);
		current_item_drawn = nullptr;
		TextSystem::set_current_drawn_item_oversampling(0.0);
		drawing = false;
		draw_commands_dirty = true;
	}
	pending_update = false; // Don't change to false until finished drawing (avoid recursive update).
}

Transform2D CanvasItem::get_global_transform_with_canvas() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	if (canvas_layer) {
		return canvas_layer->get_final_transform() * get_global_transform();
	} else if (is_inside_stage()) {
		return get_viewport()->get_canvas_transform() * get_global_transform();
	} else {
		return get_global_transform();
	}
}

Transform2D CanvasItem::get_screen_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	RETURN_VALUE_IF(!is_inside_stage(), Transform2D());
	return get_viewport()->get_popup_base_transform() * get_global_transform_with_canvas();
}

Transform2D CanvasItem::get_global_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());

	if (_is_global_invalid()) {
		// This code can enter multiple times from threads if dirty, this is expected.
		const CanvasItem *pi = get_parent_item();
		Transform2D new_global;
		if (pi) {
			new_global = pi->get_global_transform() * get_transform();
		} else {
			new_global = get_transform();
		}

		global_transform = new_global;
		_set_global_invalid(false);
	}

	return global_transform;
}

// Same as get_global_transform() but no reset for `global_invalid`.
Transform2D CanvasItem::get_global_transform_const() const {
	if (_is_global_invalid()) {
		const CanvasItem *pi = get_parent_item();
		if (pi) {
			global_transform = pi->get_global_transform_const() * get_transform();
		} else {
			global_transform = get_transform();
		}
	}

	return global_transform;
}

void CanvasItem::_set_global_invalid(bool in_invalid) const {
	if (is_group_processing()) {
		if (in_invalid) {
			global_invalid.mt.set();
		} else {
			global_invalid.mt.clear();
		}
	} else {
		global_invalid.st = in_invalid;
	}
}

void CanvasItem::_top_level_raise_self() {
	if (!is_inside_stage()) {
		return;
	}

	if (canvas_layer) {
		RenderingSystem::get_singleton()->canvas_item_set_draw_index(canvas_item, canvas_layer->get_sort_index());
	} else {
		RenderingSystem::get_singleton()->canvas_item_set_draw_index(canvas_item, get_viewport()->gui_get_canvas_sort_index());
	}
}

void CanvasItem::_enter_canvas() {
	// Resolves to nullptr if the node is top_level.
	CanvasItem *parent_item = get_parent_item();

	if (get_parent()) {
		get_viewport()->canvas_parent_mark_dirty(get_parent());
	}

	if (parent_item) {
		canvas_layer = parent_item->canvas_layer;
		RenderingSystem::get_singleton()->canvas_item_set_parent(canvas_item, parent_item->get_canvas_item());
		RenderingSystem::get_singleton()->canvas_item_set_visibility_layer(canvas_item, visibility_layer);
	} else {
		Entity *n = this;

		canvas_layer = nullptr;

		while (n) {
			canvas_layer = Object::cast_to<CanvasLayer>(n);
			if (canvas_layer) {
				break;
			}
			if (Object::cast_to<Viewport>(n)) {
				break;
			}
			n = n->get_parent();
		}

		RID canvas;
		if (canvas_layer) {
			canvas = canvas_layer->get_canvas();
		} else {
			canvas = get_viewport()->find_world_2d()->get_canvas();
		}

		RenderingSystem::get_singleton()->canvas_item_set_parent(canvas_item, canvas);
		RenderingSystem::get_singleton()->canvas_item_set_visibility_layer(canvas_item, visibility_layer);

		canvas_group = "_root_canvas" + itos(canvas.get_id());

		add_to_group(canvas_group);
		if (canvas_layer) {
			canvas_layer->reset_sort_index();
		} else {
			get_viewport()->gui_reset_canvas_sort_index();
		}
	}

	queue_redraw();

	notification(NOTIFICATION_ENTER_CANVAS);
}

void CanvasItem::_exit_canvas() {
	notification(NOTIFICATION_EXIT_CANVAS, true); //reverse the notification
	RenderingSystem::get_singleton()->canvas_item_set_parent(canvas_item, RID());
	canvas_layer = nullptr;
	if (canvas_group != StringName()) {
		remove_from_group(canvas_group);
		canvas_group = StringName();
	}
}

bool CanvasItem::_is_oversampling_with_scale() const {
	if (oversampling_with_scale == OVERSAMPLING_WITH_SCALE_PARENT_NODE) {
		CanvasItem *ci = get_parent_item();
		if (ci) {
			return ci->_is_oversampling_with_scale();
		}
	}
	return oversampling_with_scale == OVERSAMPLING_WITH_SCALE_ENABLED;
}

CanvasItem::OversamplingWithScale CanvasItem::get_oversampling_with_scale() const {
	return oversampling_with_scale;
}

void CanvasItem::_update_oversampling(bool in_propagate) {
	if (in_propagate) {
		for (uint32_t n = 0; n < data.canvas_item_children.size(); n++) {
			CanvasItem *ci = data.canvas_item_children[n];
			if (!ci->top_level && ci->get_oversampling_with_scale() == OVERSAMPLING_WITH_SCALE_PARENT_NODE) {
				ci->_update_oversampling(in_propagate);
			}
		}
	}

	if (parent_visible_in_tree) {
		bool new_oversampling_with_scale = _is_oversampling_with_scale();
		if (new_oversampling_with_scale) {
			double new_os = MAX(get_global_transform().get_scale().x, get_global_transform().get_scale().y);
			if (new_os != oversampling_override) {
				oversampling_override = new_os;
				queue_redraw();
			}
		} else {
			oversampling_override = -1.0;
		}
		if (is_oversampling_with_scale_cache != new_oversampling_with_scale) {
			is_oversampling_with_scale_cache = new_oversampling_with_scale;
			queue_redraw();
		}
	}
}

void CanvasItem::set_oversampling_with_scale(CanvasItem::OversamplingWithScale in_mode) {
	if (oversampling_with_scale == in_mode) {
		return;
	}
	oversampling_with_scale = in_mode;
	_update_oversampling(true);
}

void CanvasItem::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_flag(ae, AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN, !is_visible_in_stage());
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			ERR_MAIN_THREAD_GUARD;
			RETURN_IF(!is_inside_stage());

			Entity *parent = get_parent();
			if (parent) {
				CanvasItem *ci = Object::cast_to<CanvasItem>(parent);

				if (ci) {
					parent_visible_in_tree = ci->is_visible_in_stage();

					data.index_in_parent = ci->data.canvas_item_children.size();
					ci->data.canvas_item_children.push_back(this);
				} else {
					if (data.index_in_parent != UINT32_MAX) {
						data.index_in_parent = UINT32_MAX;
						PRINT_ERROR("CanvasItem ENTER_TREE detected without EXIT_TREE, recovering.");
					}

					CanvasLayer *cl = Object::cast_to<CanvasLayer>(parent);

					if (cl) {
						parent_visible_in_tree = cl->is_visible();
					} else {
						window = Object::cast_to<Window>(get_viewport());
						if (window) {
							window->connect(SCENE_NAME(visibility_changed), member_callable(this, &CanvasItem::_window_visibility_changed));
							parent_visible_in_tree = window->is_visible();
						} else {
							parent_visible_in_tree = true;
						}
					}
				}
			}

			_set_global_invalid(true);
			_enter_canvas();

			RenderingSystem::get_singleton()->canvas_item_set_visible(canvas_item, is_visible_in_stage()); // The visibility of the parent may change.
			if (is_visible_in_stage()) {
				notification(NOTIFICATION_VISIBILITY_CHANGED); // Considered invisible until entered.
			}

			_update_texture_filter_changed(false);
			_update_texture_repeat_changed(false);

			if (!block_transform_notify && !xform_change.in_list()) {
				get_stage()->xform_change_list.add(&xform_change);
			}

			if (get_viewport()) {
				get_parent()->connect(CACHED_NAME("child_order_changed"), member_callable(get_viewport(), &Viewport::canvas_parent_mark_dirty).bind(get_parent()), CONNECT_REFERENCE_COUNTED);
			}

			// If using physics interpolation, reset for this node only,
			// as a helper, as in most cases, users will want items reset when
			// adding to the tree.
			// In cases where they move immediately after adding,
			// there will be little cost in having two resets as these are cheap,
			// and it is worth it for convenience.
			// Do not propagate to children, as each child of an added branch
			// receives its own NOTIFICATION_ENTER_STAGE, and this would
			// cause unnecessary duplicate resets.
			if (is_physics_interpolated_and_enabled()) {
				notification(NOTIFICATION_RESET_PHYSICS_INTERPOLATION);
			}
			_update_oversampling(false);

		} break;
		case NOTIFICATION_EXIT_STAGE: {
			ERR_MAIN_THREAD_GUARD;

			if (xform_change.in_list()) {
				get_stage()->xform_change_list.remove(&xform_change);
			}
			_exit_canvas();

			CanvasItem *parent = Object::cast_to<CanvasItem>(get_parent());
			if (parent) {
				if (data.index_in_parent != UINT32_MAX) {
					// Aliases
					uint32_t c = data.index_in_parent;
					LocalVector<CanvasItem *> &parent_children = parent->data.canvas_item_children;

					parent_children.remove_at_unordered(c);

					// After unordered remove, we need to inform the moved child
					// what their new id is in the parent children list.
					if (parent_children.size() > c) {
						parent_children[c]->data.index_in_parent = c;
					}
				} else {
					PRINT_ERROR("CanvasItem index_in_parent unset at EXIT_TREE.");
				}
			}
			data.index_in_parent = UINT32_MAX;

			if (window) {
				window->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &CanvasItem::_window_visibility_changed));
				window = nullptr;
			}
			_set_global_invalid(true);
			parent_visible_in_tree = false;

			if (oversampling_override_cache > 0) {
				TS->unreference_oversampling_level(oversampling_override_cache);
				DPITexture::unreference_scaling_level(oversampling_override_cache);
				oversampling_override_cache = -1.0;
			}

			if (get_viewport()) {
				get_parent()->disconnect(CACHED_NAME("child_order_changed"), member_callable(get_viewport(), &Viewport::canvas_parent_mark_dirty).bind(get_parent()));
			}
		} break;

		case NOTIFICATION_RESET_PHYSICS_INTERPOLATION: {
			if (is_visible_in_stage() && is_physics_interpolated_and_enabled()) {
				RenderingSystem::get_singleton()->canvas_item_reset_physics_interpolation(canvas_item);
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			ERR_MAIN_THREAD_GUARD;

			emit_signal(SCENE_NAME(visibility_changed));
		} break;
		case NOTIFICATION_WORLD_2D_CHANGED: {
			ERR_MAIN_THREAD_GUARD;

			_exit_canvas();
			_enter_canvas();
		} break;
		case NOTIFICATION_PARENTED: {
			// The node is not inside the tree during this notification.
			ERR_MAIN_THREAD_GUARD;

			_notify_transform();
		} break;
	}
}

void CanvasItem::update_draw_order() {
	ERR_MAIN_THREAD_GUARD;

	if (!is_inside_stage()) {
		return;
	}

	if (canvas_group != StringName()) {
		get_stage()->call_group_flags(Stage::GROUP_CALL_UNIQUE | Stage::GROUP_CALL_DEFERRED, canvas_group, "_top_level_raise_self");
	} else {
		RETURN_IF_NULL_MSG(get_parent_item(), "Moved child is in incorrect state (no canvas group, no canvas item parent).");
		RenderingSystem::get_singleton()->canvas_item_set_draw_index(canvas_item, get_index());
	}
}

void CanvasItem::_window_visibility_changed() {
	_propagate_visibility_changed(window->is_visible());
}

void CanvasItem::queue_redraw() {
	RETURN_IF_WRONG_THREAD; // Calling from thread is safe.
	if (!is_inside_stage()) {
		return;
	}
	if (pending_update) {
		return;
	}

	pending_update = true;

	member_callable(this, &CanvasItem::_redraw_callback).call_deferred();
}

void CanvasItem::move_to_front() {
	ERR_MAIN_THREAD_GUARD;
	if (!get_parent()) {
		return;
	}
	get_parent()->move_child(this, -1);
}

void CanvasItem::set_modulate(const Color &in_modulate) {
	RETURN_IF_WRONG_THREAD;
	if (modulate == in_modulate) {
		return;
	}

	modulate = in_modulate;
	RenderingSystem::get_singleton()->canvas_item_set_modulate(canvas_item, modulate);
}

Color CanvasItem::get_modulate() const {
	ERR_READ_THREAD_GUARD_V(Color());
	return modulate;
}

Color CanvasItem::get_modulate_in_tree() const {
	ERR_READ_THREAD_GUARD_V(Color());
	Color final_modulate = modulate;
	CanvasItem *parent_item = get_parent_item();
	while (parent_item) {
		final_modulate *= parent_item->get_modulate();
		parent_item = parent_item->get_parent_item();
	}
	return final_modulate;
}

void CanvasItem::set_as_top_level(bool in_top_level) {
	ERR_MAIN_THREAD_GUARD;
	if (top_level == in_top_level) {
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

void CanvasItem::_top_level_changed() {
	// Inform children that top_level status has changed on a parent.
	int children = get_child_count();
	for (int i = 0; i < children; i++) {
		CanvasItem *child = Object::cast_to<CanvasItem>(get_child(i));
		if (child) {
			child->_top_level_changed_on_parent();
		}
	}
}

void CanvasItem::_top_level_changed_on_parent() {
	// Inform children that top_level status has changed on a parent.
	_top_level_changed();
}

bool CanvasItem::is_set_as_top_level() const {
	return top_level;
}

CanvasItem *CanvasItem::get_parent_item() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	if (top_level) {
		return nullptr;
	}

	return Object::cast_to<CanvasItem>(get_parent());
}

void CanvasItem::set_self_modulate(const Color &in_self_modulate) {
	RETURN_IF_WRONG_THREAD;
	if (self_modulate == in_self_modulate) {
		return;
	}

	self_modulate = in_self_modulate;
	RenderingSystem::get_singleton()->canvas_item_set_self_modulate(canvas_item, self_modulate);
}

Color CanvasItem::get_self_modulate() const {
	ERR_READ_THREAD_GUARD_V(Color());
	return self_modulate;
}

void CanvasItem::set_light_mask(int in_light_mask) {
	RETURN_IF_WRONG_THREAD;
	if (light_mask == in_light_mask) {
		return;
	}

	light_mask = in_light_mask;
	RS::get_singleton()->canvas_item_set_light_mask(canvas_item, in_light_mask);
}

int CanvasItem::get_light_mask() const {
	ERR_READ_THREAD_GUARD_V(0);
	return light_mask;
}

const StringName *CanvasItem::_instance_shader_parameter_get_remap(const StringName &in_name_arg) const {
	StringName *r = instance_shader_parameter_property_remap.getptr(in_name_arg);
	if (!r) {
		String s = in_name_arg;
		if (s.begins_with("instance_shader_parameters/")) {
			StringName name = s.trim_prefix("instance_shader_parameters/");
			instance_shader_parameter_property_remap[in_name_arg] = name;
			return instance_shader_parameter_property_remap.getptr(in_name_arg);
		}
		return nullptr;
	}
	return r;
}

bool CanvasItem::_set(const StringName &in_name_arg, const Variant &in_value) {
	const StringName *r = _instance_shader_parameter_get_remap(in_name_arg);
	if (r) {
		set_instance_shader_parameter(*r, in_value);
		return true;
	}
	return false;
}

bool CanvasItem::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const StringName *r = _instance_shader_parameter_get_remap(in_name_arg);
	if (r) {
		out_ret = get_instance_shader_parameter(*r);
		return true;
	}

	return false;
}

void CanvasItem::_get_property_list(List<PropertyInfo> *in_list_arg) const {
#ifdef TOOLS_ENABLED
	instance_parameter_cache.clear();
#endif

	List<PropertyInfo> pinfo;
	RS::get_singleton()->canvas_item_get_instance_shader_parameter_list(get_canvas_item(), &pinfo);

	for (PropertyInfo &pi : pinfo) {
		bool has_def_value = false;
		Variant def_value = RS::get_singleton()->canvas_item_get_instance_shader_parameter_default_value(get_canvas_item(), pi.name);
		if (def_value.get_type() != Variant::NIL) {
			has_def_value = true;
		}
		if (instance_shader_parameters.has(pi.name)) {
			pi.usage = PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_STORAGE | (has_def_value ? (PROPERTY_USAGE_CHECKABLE | PROPERTY_USAGE_CHECKED) : PROPERTY_USAGE_NONE);
		} else {
			pi.usage = PROPERTY_USAGE_EDITOR | (has_def_value ? PROPERTY_USAGE_CHECKABLE : PROPERTY_USAGE_NONE); // Do not save if not changed.
		}

#ifdef TOOLS_ENABLED
		instance_parameter_cache.insert("instance_shader_parameters/" + pi.name, pi.name);
#endif
		pi.name = "instance_shader_parameters/" + pi.name;
		in_list_arg->push_back(pi);
	}
}

#ifdef TOOLS_ENABLED
bool CanvasItem::_property_can_revert(const StringName &in_name_arg) const {
	return instance_parameter_cache.has(in_name_arg);
}

bool CanvasItem::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	const StringName *param_name = instance_parameter_cache.getptr(in_name_arg);
	if (param_name) {
		out_property = RS::get_singleton()->canvas_item_get_instance_shader_parameter_default_value(canvas_item, *param_name);
		return true;
	}
	return false;
}
#endif

void CanvasItem::item_rect_changed(bool in_size_changed) {
	ERR_MAIN_THREAD_GUARD;
	if (in_size_changed) {
		queue_redraw();
	}
	emit_signal(SCENE_NAME(item_rect_changed));
}

void CanvasItem::set_z_index(int in_z) {
	RETURN_IF_WRONG_THREAD;
	RETURN_IF_MSG(in_z < RenderingSystemEnums::CANVAS_ITEM_Z_MIN || in_z > RenderingSystemEnums::CANVAS_ITEM_Z_MAX, vformat("Tried to set Z index to an invalid value: %d. Z index must be between %d and %d.", in_z, RenderingSystemEnums::CANVAS_ITEM_Z_MIN, RenderingSystemEnums::CANVAS_ITEM_Z_MAX));
	z_index = in_z;
	RS::get_singleton()->canvas_item_set_z_index(canvas_item, z_index);
	update_configuration_warnings();
}

void CanvasItem::set_z_as_relative(bool in_enabled) {
	RETURN_IF_WRONG_THREAD;
	if (z_relative == in_enabled) {
		return;
	}
	z_relative = in_enabled;
	RS::get_singleton()->canvas_item_set_z_as_relative_to_parent(canvas_item, in_enabled);
}

bool CanvasItem::is_z_relative() const {
	ERR_READ_THREAD_GUARD_V(false);
	return z_relative;
}

int CanvasItem::get_z_index() const {
	ERR_READ_THREAD_GUARD_V(0);
	return z_index;
}

int CanvasItem::get_effective_z_index() const {
	ERR_READ_THREAD_GUARD_V(0);
	int effective_z_index = z_index;
	if (is_z_relative()) {
		CanvasItem *p = get_parent_item();
		if (p) {
			effective_z_index += p->get_effective_z_index();
		}
	}
	return effective_z_index;
}

void CanvasItem::set_y_sort_enabled(bool in_enabled) {
	RETURN_IF_WRONG_THREAD;
	y_sort_enabled = in_enabled;
	RS::get_singleton()->canvas_item_set_sort_children_by_y(canvas_item, y_sort_enabled);
}

bool CanvasItem::is_y_sort_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return y_sort_enabled;
}

void CanvasItem::draw_dashed_line(const Point2 &in_from, const Point2 &in_to, const Color &in_color, real_t in_width_arg, real_t in_dash, bool in_aligned, bool in_antialiased) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;
	RETURN_IF(in_dash <= 0.0);
	// The dash count below is cast to int, which is undefined for an infinite or NaN length.
	RETURN_IF_MSG(!in_from.is_finite() || !in_to.is_finite() || !Math::is_finite(in_dash), "Dashed line endpoints and dash length must be finite.");

	float length = (in_to - in_from).length();
	Vector2 step = in_dash * (in_to - in_from).normalized();

	if (length < in_dash || step == Vector2()) {
		RenderingSystem::get_singleton()->canvas_item_add_line(canvas_item, in_from, in_to, in_color, in_width_arg, in_antialiased);
		return;
	}

	int steps = (in_aligned) ? Math::ceil(length / in_dash) : Math::floor(length / in_dash);
	if (steps % 2 == 0) {
		steps--;
	}

	Point2 off = in_from;
	if (in_aligned) {
		off += (in_to - in_from).normalized() * (length - steps * in_dash) / 2.0;
	}

	Vector<Vector2> points;
	points.resize(steps + 1);
	for (int i = 0; i < steps; i += 2) {
		points.write[i] = (i == 0) ? in_from : off;
		points.write[i + 1] = (in_aligned && i == steps - 1) ? in_to : (off + step);
		off += step * 2;
	}

	Vector<Color> colors = { in_color };

	RenderingSystem::get_singleton()->canvas_item_add_multiline(canvas_item, points, colors, in_width_arg, in_antialiased);
}

void CanvasItem::draw_line(const Point2 &in_from, const Point2 &in_to, const Color &in_color, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	RenderingSystem::get_singleton()->canvas_item_add_line(canvas_item, in_from, in_to, in_color, in_width_arg, in_antialiased);
}

void CanvasItem::draw_polyline(const Vector<Point2> &in_points_arg, const Color &in_color, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	Vector<Color> colors = { in_color };
	RenderingSystem::get_singleton()->canvas_item_add_polyline(canvas_item, in_points_arg, colors, in_width_arg, in_antialiased);
}

void CanvasItem::draw_polyline_colors(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	RenderingSystem::get_singleton()->canvas_item_add_polyline(canvas_item, in_points_arg, in_colors, in_width_arg, in_antialiased);
}

void CanvasItem::draw_ellipse_arc(const Vector2 &in_center, real_t in_major, real_t in_minor, real_t in_start_angle, real_t in_end_angle, int in_point_count, const Color &in_color, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	Vector<Point2> points;
	points.resize(in_point_count);
	Point2 *points_ptr = points.ptrw();

	// Clamp angle difference to full circle so arc won't overlap itself.
	const real_t delta_angle = CLAMP(in_end_angle - in_start_angle, -Math::TAU, Math::TAU);
	for (int i = 0; i < in_point_count; i++) {
		real_t theta = (i / (in_point_count - 1.0f)) * delta_angle + in_start_angle;
		points_ptr[i] = in_center + Vector2(in_major * Math::cos(theta), in_minor * Math::sin(theta));
	}

	draw_polyline(points, in_color, in_width_arg, in_antialiased);
}

void CanvasItem::draw_arc(const Vector2 &in_center, real_t in_radius, real_t in_start_angle, real_t in_end_angle, int in_point_count, const Color &in_color, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	draw_ellipse_arc(in_center, in_radius, in_radius, in_start_angle, in_end_angle, in_point_count, in_color, in_width_arg, in_antialiased);
}

void CanvasItem::draw_multiline(const Vector<Point2> &in_points_arg, const Color &in_color, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	Vector<Color> colors = { in_color };
	RenderingSystem::get_singleton()->canvas_item_add_multiline(canvas_item, in_points_arg, colors, in_width_arg, in_antialiased);
}

void CanvasItem::draw_multiline_colors(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	RenderingSystem::get_singleton()->canvas_item_add_multiline(canvas_item, in_points_arg, in_colors, in_width_arg, in_antialiased);
}

void CanvasItem::draw_rect(const Rect2 &in_rect_arg, const Color &in_color, bool in_filled, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	Rect2 rect = in_rect_arg.abs();

	if (in_filled) {
		if (in_width_arg != -1.0) {
			PRINT_WARNING("The draw_rect() \"width\" argument has no effect when \"filled\" is \"true\".");
		}

		RenderingSystem::get_singleton()->canvas_item_add_rect(canvas_item, rect, in_color, in_antialiased);
	} else if (in_width_arg >= rect.size.width || in_width_arg >= rect.size.height) {
		RenderingSystem::get_singleton()->canvas_item_add_rect(canvas_item, rect.grow(0.5f * in_width_arg), in_color, in_antialiased);
	} else {
		Vector<Vector2> points;
		points.resize(5);
		points.write[0] = rect.position;
		points.write[1] = rect.position + Vector2(rect.size.x, 0);
		points.write[2] = rect.position + rect.size;
		points.write[3] = rect.position + Vector2(0, rect.size.y);
		points.write[4] = rect.position;

		Vector<Color> colors = { in_color };

		RenderingSystem::get_singleton()->canvas_item_add_polyline(canvas_item, points, colors, in_width_arg, in_antialiased);
	}
}

void CanvasItem::draw_ellipse(const Point2 &in_pos_arg, real_t in_major, real_t in_minor, const Color &in_color, bool in_filled, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	if (in_filled) {
		if (in_width_arg != -1.0) {
			PRINT_WARNING("The \"width\" argument has no effect when \"filled\" is \"true\".");
		}

		RenderingSystem::get_singleton()->canvas_item_add_ellipse(canvas_item, in_pos_arg, in_major, in_minor, in_color, in_antialiased);
	} else if (in_width_arg >= 2.0 * MAX(in_major, in_minor)) {
		RenderingSystem::get_singleton()->canvas_item_add_ellipse(canvas_item, in_pos_arg, in_major + 0.5 * in_width_arg, in_minor + 0.5 * in_width_arg, in_color, in_antialiased);
	} else {
		// Tessellation count is hardcoded. Keep in sync with the same variable in `RendererCanvasCull::canvas_item_add_circle()`.
		const int circle_segments = 64;

		Vector<Vector2> points;
		points.resize(circle_segments + 1);

		Vector2 *points_ptr = points.ptrw();
		const real_t circle_point_step = Math::TAU / circle_segments;

		for (int i = 0; i < circle_segments; i++) {
			float angle = i * circle_point_step;
			points_ptr[i].x = Math::cos(angle) * in_major;
			points_ptr[i].y = Math::sin(angle) * in_minor;
			points_ptr[i] += in_pos_arg;
		}
		points_ptr[circle_segments] = points_ptr[0];

		Vector<Color> colors = { in_color };

		RenderingSystem::get_singleton()->canvas_item_add_polyline(canvas_item, points, colors, in_width_arg, in_antialiased);
	}
}

void CanvasItem::draw_circle(const Point2 &in_pos_arg, real_t in_radius, const Color &in_color, bool in_filled, real_t in_width_arg, bool in_antialiased) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	draw_ellipse(in_pos_arg, in_radius, in_radius, in_color, in_filled, in_width_arg, in_antialiased);
}

void CanvasItem::draw_texture(RequiredParam<Texture2D> in_texture, const Point2 &in_pos_arg, const Color &in_modulate) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	EXTRACT_PARAM_OR_FAIL(texture, in_texture);

	texture->draw(canvas_item, in_pos_arg, in_modulate, false);
}

void CanvasItem::draw_texture_rect(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, bool in_tile, const Color &in_modulate, bool in_transpose) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	EXTRACT_PARAM_OR_FAIL(texture, in_texture);
	texture->draw_rect(canvas_item, in_rect_arg, in_tile, in_modulate, in_transpose);
}

void CanvasItem::draw_texture_rect_region(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, bool in_transpose, bool in_clip_uv) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;
	EXTRACT_PARAM_OR_FAIL(texture, in_texture);
	texture->draw_rect_region(canvas_item, in_rect_arg, in_src_rect, in_modulate, in_transpose, in_clip_uv);
}

void CanvasItem::draw_msdf_texture_rect_region(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate, double in_outline, double in_pixel_range, double in_scale) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;
	EXTRACT_PARAM_OR_FAIL(texture, in_texture);
	RenderingSystem::get_singleton()->canvas_item_add_msdf_texture_rect_region(canvas_item, in_rect_arg, texture->get_rid(), in_src_rect, in_modulate, in_outline, in_pixel_range, in_scale);
}

void CanvasItem::draw_lcd_texture_rect_region(RequiredParam<Texture2D> in_texture, const Rect2 &in_rect_arg, const Rect2 &in_src_rect, const Color &in_modulate) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;
	EXTRACT_PARAM_OR_FAIL(texture, in_texture);
	RenderingSystem::get_singleton()->canvas_item_add_lcd_texture_rect_region(canvas_item, in_rect_arg, texture->get_rid(), in_src_rect, in_modulate);
}

void CanvasItem::draw_style_box(RequiredParam<StyleBox> in_style_box, const Rect2 &in_rect_arg) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	EXTRACT_PARAM_OR_FAIL(style_box, in_style_box);

	style_box->draw(canvas_item, in_rect_arg);
}

void CanvasItem::draw_primitive(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs, Ref<Texture2D> in_texture) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	RID rid = in_texture.is_valid() ? in_texture->get_rid() : RID();
	RenderingSystem::get_singleton()->canvas_item_add_primitive(canvas_item, in_points_arg, in_colors, in_uvs, rid);
}

void CanvasItem::draw_set_transform(const Point2 &in_offset_arg, real_t in_rot, const Size2 &in_scale) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	Transform2D xform(in_rot, in_scale, 0.0, in_offset_arg);
	RenderingSystem::get_singleton()->canvas_item_add_set_transform(canvas_item, xform);
}

void CanvasItem::draw_set_transform_matrix(const Transform2D &in_matrix) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	RenderingSystem::get_singleton()->canvas_item_add_set_transform(canvas_item, in_matrix);
}
void CanvasItem::draw_animation_slice(double in_animation_length, double in_slice_begin, double in_slice_end, double in_offset_arg) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	RenderingSystem::get_singleton()->canvas_item_add_animation_slice(canvas_item, in_animation_length, in_slice_begin, in_slice_end, in_offset_arg);
}

void CanvasItem::draw_end_animation() {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	RenderingSystem::get_singleton()->canvas_item_add_animation_slice(canvas_item, 1, 0, 2, 0);
}

void CanvasItem::draw_polygon(const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs, Ref<Texture2D> in_texture) {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;

	const Ref<AtlasTexture> atlas = in_texture;
	if (atlas.is_valid() && atlas->get_atlas().is_valid()) {
		const Ref<Texture2D> &texture = atlas->get_atlas();
		const Vector2 atlas_size = texture->get_size();

		const Vector2 remap_min = atlas->get_region().position / atlas_size;
		const Vector2 remap_max = atlas->get_region().get_end() / atlas_size;

		PackedVector2Array uvs = in_uvs;
		for (Vector2 &p : uvs) {
			p.x = Math::remap(p.x, 0, 1, remap_min.x, remap_max.x);
			p.y = Math::remap(p.y, 0, 1, remap_min.y, remap_max.y);
		}
		RenderingSystem::get_singleton()->canvas_item_add_polygon(canvas_item, in_points_arg, in_colors, uvs, texture->get_rid());
	} else {
		RID texture_rid = in_texture.is_valid() ? in_texture->get_rid() : RID();
		RenderingSystem::get_singleton()->canvas_item_add_polygon(canvas_item, in_points_arg, in_colors, in_uvs, texture_rid);
	}
}

void CanvasItem::draw_colored_polygon(const Vector<Point2> &in_points_arg, const Color &in_color, const Vector<Point2> &in_uvs, Ref<Texture2D> in_texture) {
	draw_polygon(in_points_arg, { in_color }, in_uvs, in_texture);
}

void CanvasItem::draw_mesh(RequiredParam<Mesh> in_mesh, const Ref<Texture2D> &in_texture, const Transform2D &in_transform, const Color &in_modulate) {
	RETURN_IF_WRONG_THREAD;
	EXTRACT_PARAM_OR_FAIL(mesh, in_mesh);
	RID texture_rid = in_texture.is_valid() ? in_texture->get_rid() : RID();

	RenderingSystem::get_singleton()->canvas_item_add_mesh(canvas_item, mesh->get_rid(), in_transform, in_modulate, texture_rid);
}

void CanvasItem::draw_multimesh(RequiredParam<MultiMesh> in_multimesh, const Ref<Texture2D> &in_texture) {
	RETURN_IF_WRONG_THREAD;
	EXTRACT_PARAM_OR_FAIL(multimesh, in_multimesh);
	RID texture_rid = in_texture.is_valid() ? in_texture->get_rid() : RID();
	RenderingSystem::get_singleton()->canvas_item_add_multimesh(canvas_item, multimesh->get_rid(), texture_rid);
}

void CanvasItem::draw_string(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, const Color &in_modulate, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;
	EXTRACT_PARAM_OR_FAIL(font, in_font);

	font->draw_string(canvas_item, in_pos_arg, in_text, in_alignment, in_width_arg, in_font_size, in_modulate, in_jst_flags, in_direction, in_orientation, in_oversampling);
}

void CanvasItem::draw_multiline_string(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, int in_max_lines, const Color &in_modulate, BitField<TextSystem::LineBreakFlag> in_brk_flags, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;
	EXTRACT_PARAM_OR_FAIL(font, in_font);

	font->draw_multiline_string(canvas_item, in_pos_arg, in_text, in_alignment, in_width_arg, in_font_size, in_max_lines, in_modulate, in_brk_flags, in_jst_flags, in_direction, in_orientation, in_oversampling);
}

void CanvasItem::draw_string_outline(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, int in_size_arg, const Color &in_modulate, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;
	EXTRACT_PARAM_OR_FAIL(font, in_font);

	font->draw_string_outline(canvas_item, in_pos_arg, in_text, in_alignment, in_width_arg, in_font_size, in_size_arg, in_modulate, in_jst_flags, in_direction, in_orientation, in_oversampling);
}

void CanvasItem::draw_multiline_string_outline(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_text, HorizontalAlignment in_alignment, float in_width_arg, int in_font_size, int in_max_lines, int in_size_arg, const Color &in_modulate, BitField<TextSystem::LineBreakFlag> in_brk_flags, BitField<TextSystem::JustificationFlag> in_jst_flags, TextSystem::Direction in_direction, TextSystem::Orientation in_orientation, float in_oversampling) const {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;
	EXTRACT_PARAM_OR_FAIL(font, in_font);

	font->draw_multiline_string_outline(canvas_item, in_pos_arg, in_text, in_alignment, in_width_arg, in_font_size, in_max_lines, in_size_arg, in_modulate, in_brk_flags, in_jst_flags, in_direction, in_orientation, in_oversampling);
}

void CanvasItem::draw_char(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_char, int in_font_size, const Color &in_modulate, float in_oversampling) const {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;
	RETURN_IF(in_char.length() != 1);
	EXTRACT_PARAM_OR_FAIL(font, in_font);

	font->draw_char(canvas_item, in_pos_arg, in_char[0], in_font_size, in_modulate, in_oversampling);
}

void CanvasItem::draw_char_outline(RequiredParam<Font> in_font, const Point2 &in_pos_arg, const String &in_char, int in_font_size, int in_size_arg, const Color &in_modulate, float in_oversampling) const {
	RETURN_IF_WRONG_THREAD;
	ERR_DRAW_GUARD;
	RETURN_IF(in_char.length() != 1);
	EXTRACT_PARAM_OR_FAIL(font, in_font);

	font->draw_char_outline(canvas_item, in_pos_arg, in_char[0], in_font_size, in_size_arg, in_modulate, in_oversampling);
}

void CanvasItem::_notify_transform_deferred() {
	if (is_inside_stage() && notify_transform && !xform_change.in_list()) {
		get_stage()->xform_change_list.add(&xform_change);
	}
}

void CanvasItem::_notify_transform(CanvasItem *in_node_arg) {
	/* This check exists to avoid re-propagating the transform
	 * notification down the tree on dirty nodes. It provides
	 * optimization by avoiding redundancy (nodes are dirty, will get the
	 * notification anyway).
	 */

	// A dirty node is skipped only when its notification is already queued, or never wanted.
	// A node that blocked its notification is dirty and not queued, and must still hear about a parent move.
	if (in_node_arg->_is_global_invalid() && (in_node_arg->xform_change.in_list() || !in_node_arg->notify_transform)) {
		return; //nothing to do
	}

	in_node_arg->_set_global_invalid(true);

	// Oversampling reads the global scale, so it runs once the cached transform is stale.
	// A descendant is refreshed too, because a parent scale change reaches it.
	// Descendants that do not oversample skip the walk up their parents.
	if (in_node_arg == this || in_node_arg->is_oversampling_with_scale_cache) {
		in_node_arg->_update_oversampling(false);
	}

	if (in_node_arg->notify_transform && !in_node_arg->xform_change.in_list()) {
		if (!in_node_arg->block_transform_notify) {
			if (in_node_arg->is_inside_stage()) {
				if (is_accessible_from_caller_thread()) {
					get_stage()->xform_change_list.add(&in_node_arg->xform_change);
				} else {
					// Should be rare, but still needs to be handled.
					member_callable(in_node_arg, &CanvasItem::_notify_transform_deferred).call_deferred();
				}
			}
		}
	}

	for (uint32_t n = 0; n < in_node_arg->data.canvas_item_children.size(); n++) {
		CanvasItem *ci = in_node_arg->data.canvas_item_children[n];
		if (!ci->top_level) {
			_notify_transform(ci);
		}
	}
}

void CanvasItem::_physics_interpolated_changed() {
	RenderingSystem::get_singleton()->canvas_item_set_interpolated(canvas_item, is_physics_interpolated());
}

void CanvasItem::set_canvas_item_use_identity_transform(bool in_enable) {
	// Prevent sending item transforms to RenderingSystem when using global coords.
	_set_use_identity_transform(in_enable);

	// Let RenderingSystem know not to concatenate the parent transform during the render.
	RenderingSystem::get_singleton()->canvas_item_set_use_identity_transform(get_canvas_item(), in_enable);

	if (is_inside_stage()) {
		if (in_enable) {
			// Make sure item is using identity transform in server.
			RenderingSystem::get_singleton()->canvas_item_set_transform(get_canvas_item(), Transform2D());
		} else {
			// Make sure item transform is up to date in server if switching identity transform off.
			RenderingSystem::get_singleton()->canvas_item_set_transform(get_canvas_item(), get_transform());
		}
	}
}

Rect2 CanvasItem::get_viewport_rect() const {
	ERR_READ_THREAD_GUARD_V(Rect2());
	RETURN_VALUE_IF(!is_inside_stage(), Rect2());
	return get_viewport()->get_visible_rect();
}

RID CanvasItem::get_canvas() const {
	ERR_READ_THREAD_GUARD_V(RID());
	RETURN_VALUE_IF(!is_inside_stage(), RID());

	if (canvas_layer) {
		return canvas_layer->get_canvas();
	} else {
		return get_viewport()->find_world_2d()->get_canvas();
	}
}

ObjectID CanvasItem::get_canvas_layer_instance_id() const {
	ERR_READ_THREAD_GUARD_V(ObjectID());
	if (canvas_layer) {
		return canvas_layer->get_instance_id();
	} else {
		return ObjectID();
	}
}

CanvasItem *CanvasItem::get_top_level() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	CanvasItem *ci = const_cast<CanvasItem *>(this);
	while (!ci->top_level && Object::cast_to<CanvasItem>(ci->get_parent())) {
		ci = Object::cast_to<CanvasItem>(ci->get_parent());
	}

	return ci;
}

Ref<World2D> CanvasItem::get_world_2d() const {
	ERR_READ_THREAD_GUARD_V(Ref<World2D>());
	RETURN_VALUE_IF(!is_inside_stage(), Ref<World2D>());

	CanvasItem *tl = get_top_level();

	if (tl->get_viewport()) {
		return tl->get_viewport()->find_world_2d();
	} else {
		return Ref<World2D>();
	}
}

RID CanvasItem::get_viewport_rid() const {
	ERR_READ_THREAD_GUARD_V(RID());
	RETURN_VALUE_IF(!is_inside_stage(), RID());
	return get_viewport()->get_viewport_rid();
}

void CanvasItem::set_block_transform_notify(bool in_enable) {
	RETURN_IF_WRONG_THREAD;
	block_transform_notify = in_enable;
}

bool CanvasItem::is_block_transform_notify_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return block_transform_notify;
}

void CanvasItem::set_draw_behind_parent(bool in_enable) {
	RETURN_IF_WRONG_THREAD;
	if (behind == in_enable) {
		return;
	}
	behind = in_enable;
	RenderingSystem::get_singleton()->canvas_item_set_draw_behind_parent(canvas_item, behind);
}

bool CanvasItem::is_draw_behind_parent_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return behind;
}

void CanvasItem::set_material(const Ref<Material> &in_material) {
	RETURN_IF_WRONG_THREAD;
	material = in_material;
	RID rid;
	if (material.is_valid()) {
		rid = material->get_rid();
	}
	RS::get_singleton()->canvas_item_set_material(canvas_item, rid);
	notify_property_list_changed(); //properties for material exposed
}

void CanvasItem::set_use_parent_material(bool in_use_parent_material) {
	RETURN_IF_WRONG_THREAD;
	use_parent_material = in_use_parent_material;
	RS::get_singleton()->canvas_item_set_use_parent_material(canvas_item, in_use_parent_material);
}

void CanvasItem::set_instance_shader_parameter(const StringName &in_name_arg, const Variant &in_value) {
	if (in_value.get_type() == Variant::NIL) {
		Variant def_value = RS::get_singleton()->canvas_item_get_instance_shader_parameter_default_value(get_canvas_item(), in_name_arg);
		RS::get_singleton()->canvas_item_set_instance_shader_parameter(get_canvas_item(), in_name_arg, def_value);
		instance_shader_parameters.erase(in_name_arg);
	} else {
		instance_shader_parameters[in_name_arg] = in_value;
		if (in_value.get_type() == Variant::OBJECT) {
			RID tex_id = in_value;
			RS::get_singleton()->canvas_item_set_instance_shader_parameter(get_canvas_item(), in_name_arg, tex_id);
		} else {
			RS::get_singleton()->canvas_item_set_instance_shader_parameter(get_canvas_item(), in_name_arg, in_value);
		}
	}
}

Variant CanvasItem::get_instance_shader_parameter(const StringName &in_name_arg) const {
	return RS::get_singleton()->canvas_item_get_instance_shader_parameter(get_canvas_item(), in_name_arg);
}

bool CanvasItem::get_use_parent_material() const {
	ERR_READ_THREAD_GUARD_V(false);
	return use_parent_material;
}

Ref<Material> CanvasItem::get_material() const {
	ERR_READ_THREAD_GUARD_V(Ref<Material>());
	return material;
}

Vector2 CanvasItem::make_canvas_position_local(const Vector2 &screen_point) const {
	ERR_READ_THREAD_GUARD_V(Vector2());
	RETURN_VALUE_IF(!is_inside_stage(), screen_point);

	Transform2D local_matrix = (get_canvas_transform() * get_global_transform()).affine_inverse();

	return local_matrix.xform(screen_point);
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

void CanvasItem::force_update_transform() {
	RETURN_IF_WRONG_THREAD;
	RETURN_IF(!is_inside_stage());
	if (!xform_change.in_list()) {
		return;
	}

	get_stage()->xform_change_list.remove(&xform_change);

	notification(NOTIFICATION_TRANSFORM_CHANGED);
}

void CanvasItem::_validate_property(PropertyInfo &in_property) const {
	if (hide_clip_children && in_property.name == "clip_children") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

PackedStringArray CanvasItem::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();

	if (clip_children_mode != CLIP_CHILDREN_DISABLED && is_inside_stage()) {
		bool warned_about_ancestor_clipping = false;
		bool warned_about_canvasgroup_ancestor = false;
		Entity *n = get_parent();
		while (n) {
			CanvasItem *as_canvas_item = Object::cast_to<CanvasItem>(n);
			if (!warned_about_ancestor_clipping && as_canvas_item && as_canvas_item->clip_children_mode != CLIP_CHILDREN_DISABLED) {
				warnings.push_back(vformat(RTR("Ancestor \"%s\" clips its children, so this node will not be able to clip its children."), as_canvas_item->get_name()));
				warned_about_ancestor_clipping = true;
			}

#ifndef PLANAR_DISABLED
			CanvasGroup *as_canvas_group = Object::cast_to<CanvasGroup>(n);
			if (!warned_about_canvasgroup_ancestor && as_canvas_group) {
				warnings.push_back(vformat(RTR("Ancestor \"%s\" is a CanvasGroup, so this node will not be able to clip its children."), as_canvas_group->get_name()));
				warned_about_canvasgroup_ancestor = true;
			}
#endif // PLANAR_DISABLED

			// Only break out early once both warnings have been triggered, so
			// that the user is aware of both possible reasons for clipping not working.
			if (warned_about_ancestor_clipping && warned_about_canvasgroup_ancestor) {
				break;
			}
			n = n->get_parent();
		}
	}

	return warnings;
}

void CanvasItem::register_members() {
	// Constant redefined in CanvasItem to allow forward-declaring Font.
	static_assert(CanvasItem::DEFAULT_FONT_SIZE == Font::DEFAULT_FONT_SIZE);

	ClassRegistry::bind_method(D_METHOD("_top_level_raise_self"), &CanvasItem::_top_level_raise_self);

#ifdef TOOLS_ENABLED
	ClassRegistry::bind_method(D_METHOD("_edit_set_state", "state"), &CanvasItem::_edit_set_state);
	ClassRegistry::bind_method(D_METHOD("_edit_get_state"), &CanvasItem::_edit_get_state);
	ClassRegistry::bind_method(D_METHOD("_edit_set_position", "position"), &CanvasItem::_edit_set_position);
	ClassRegistry::bind_method(D_METHOD("_edit_get_position"), &CanvasItem::_edit_get_position);
	ClassRegistry::bind_method(D_METHOD("_edit_set_scale", "scale"), &CanvasItem::_edit_set_scale);
	ClassRegistry::bind_method(D_METHOD("_edit_get_scale"), &CanvasItem::_edit_get_scale);
	ClassRegistry::bind_method(D_METHOD("_edit_set_rect", "rect"), &CanvasItem::_edit_set_rect);
	ClassRegistry::bind_method(D_METHOD("_edit_get_rect"), &CanvasItem::_edit_get_rect);
	ClassRegistry::bind_method(D_METHOD("_edit_use_rect"), &CanvasItem::_edit_use_rect);
	ClassRegistry::bind_method(D_METHOD("_edit_set_rotation", "degrees"), &CanvasItem::_edit_set_rotation);
	ClassRegistry::bind_method(D_METHOD("_edit_get_rotation"), &CanvasItem::_edit_get_rotation);
	ClassRegistry::bind_method(D_METHOD("_edit_use_rotation"), &CanvasItem::_edit_use_rotation);
	ClassRegistry::bind_method(D_METHOD("_edit_set_pivot", "pivot"), &CanvasItem::_edit_set_pivot);
	ClassRegistry::bind_method(D_METHOD("_edit_get_pivot"), &CanvasItem::_edit_get_pivot);
	ClassRegistry::bind_method(D_METHOD("_edit_use_pivot"), &CanvasItem::_edit_use_pivot);
	ClassRegistry::bind_method(D_METHOD("_edit_get_transform"), &CanvasItem::_edit_get_transform);
#endif //TOOLS_ENABLED

	ClassRegistry::bind_method(D_METHOD("get_canvas_item"), &CanvasItem::get_canvas_item);

	ClassRegistry::bind_method(D_METHOD("set_visible", "visible"), &CanvasItem::set_visible);
	ClassRegistry::bind_method(D_METHOD("is_visible"), &CanvasItem::is_visible);
	ClassRegistry::bind_method(D_METHOD("is_visible_in_stage"), &CanvasItem::is_visible_in_stage);
	ClassRegistry::bind_method(D_METHOD("show"), &CanvasItem::show);
	ClassRegistry::bind_method(D_METHOD("hide"), &CanvasItem::hide);

	ClassRegistry::bind_method(D_METHOD("queue_redraw"), &CanvasItem::queue_redraw);
	ClassRegistry::bind_method(D_METHOD("move_to_front"), &CanvasItem::move_to_front);

	ClassRegistry::bind_method(D_METHOD("set_as_top_level", "enable"), &CanvasItem::set_as_top_level);
	ClassRegistry::bind_method(D_METHOD("is_set_as_top_level"), &CanvasItem::is_set_as_top_level);

	ClassRegistry::bind_method(D_METHOD("set_light_mask", "light_mask"), &CanvasItem::set_light_mask);
	ClassRegistry::bind_method(D_METHOD("get_light_mask"), &CanvasItem::get_light_mask);

	ClassRegistry::bind_method(D_METHOD("set_modulate", "modulate"), &CanvasItem::set_modulate);
	ClassRegistry::bind_method(D_METHOD("get_modulate"), &CanvasItem::get_modulate);

	ClassRegistry::bind_method(D_METHOD("set_self_modulate", "self_modulate"), &CanvasItem::set_self_modulate);
	ClassRegistry::bind_method(D_METHOD("get_self_modulate"), &CanvasItem::get_self_modulate);

	ClassRegistry::bind_method(D_METHOD("set_z_index", "z_index"), &CanvasItem::set_z_index);
	ClassRegistry::bind_method(D_METHOD("get_z_index"), &CanvasItem::get_z_index);

	ClassRegistry::bind_method(D_METHOD("set_z_as_relative", "enable"), &CanvasItem::set_z_as_relative);
	ClassRegistry::bind_method(D_METHOD("is_z_relative"), &CanvasItem::is_z_relative);

	ClassRegistry::bind_method(D_METHOD("set_y_sort_enabled", "enabled"), &CanvasItem::set_y_sort_enabled);
	ClassRegistry::bind_method(D_METHOD("is_y_sort_enabled"), &CanvasItem::is_y_sort_enabled);

	ClassRegistry::bind_method(D_METHOD("set_draw_behind_parent", "enable"), &CanvasItem::set_draw_behind_parent);
	ClassRegistry::bind_method(D_METHOD("is_draw_behind_parent_enabled"), &CanvasItem::is_draw_behind_parent_enabled);

	ClassRegistry::bind_method(D_METHOD("draw_line", "from", "to", "color", "width", "antialiased"), &CanvasItem::draw_line, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_dashed_line", "from", "to", "color", "width", "dash", "aligned", "antialiased"), &CanvasItem::draw_dashed_line, DEFVAL(-1.0), DEFVAL(2.0), DEFVAL(true), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_polyline", "points", "color", "width", "antialiased"), &CanvasItem::draw_polyline, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_polyline_colors", "points", "colors", "width", "antialiased"), &CanvasItem::draw_polyline_colors, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_ellipse_arc", "center", "major", "minor", "start_angle", "end_angle", "point_count", "color", "width", "antialiased"), &CanvasItem::draw_ellipse_arc, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_arc", "center", "radius", "start_angle", "end_angle", "point_count", "color", "width", "antialiased"), &CanvasItem::draw_arc, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_multiline", "points", "color", "width", "antialiased"), &CanvasItem::draw_multiline, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_multiline_colors", "points", "colors", "width", "antialiased"), &CanvasItem::draw_multiline_colors, DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_rect", "rect", "color", "filled", "width", "antialiased"), &CanvasItem::draw_rect, DEFVAL(true), DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_circle", "position", "radius", "color", "filled", "width", "antialiased"), &CanvasItem::draw_circle, DEFVAL(true), DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_ellipse", "position", "major", "minor", "color", "filled", "width", "antialiased"), &CanvasItem::draw_ellipse, DEFVAL(true), DEFVAL(-1.0), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_texture", "texture", "position", "modulate"), &CanvasItem::draw_texture, DEFVAL(Color(1, 1, 1, 1)));
	ClassRegistry::bind_method(D_METHOD("draw_texture_rect", "texture", "rect", "tile", "modulate", "transpose"), &CanvasItem::draw_texture_rect, DEFVAL(Color(1, 1, 1, 1)), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("draw_texture_rect_region", "texture", "rect", "src_rect", "modulate", "transpose", "clip_uv"), &CanvasItem::draw_texture_rect_region, DEFVAL(Color(1, 1, 1, 1)), DEFVAL(false), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("draw_msdf_texture_rect_region", "texture", "rect", "src_rect", "modulate", "outline", "pixel_range", "scale"), &CanvasItem::draw_msdf_texture_rect_region, DEFVAL(Color(1, 1, 1, 1)), DEFVAL(0.0), DEFVAL(4.0), DEFVAL(1.0));
	ClassRegistry::bind_method(D_METHOD("draw_lcd_texture_rect_region", "texture", "rect", "src_rect", "modulate"), &CanvasItem::draw_lcd_texture_rect_region, DEFVAL(Color(1, 1, 1, 1)));
	ClassRegistry::bind_method(D_METHOD("draw_style_box", "style_box", "rect"), &CanvasItem::draw_style_box);
	ClassRegistry::bind_method(D_METHOD("draw_primitive", "points", "colors", "uvs", "texture"), &CanvasItem::draw_primitive, DEFVAL(Ref<Texture2D>()));
	ClassRegistry::bind_method(D_METHOD("draw_polygon", "points", "colors", "uvs", "texture"), &CanvasItem::draw_polygon, DEFVAL(PackedVector2Array()), DEFVAL(Ref<Texture2D>()));
	ClassRegistry::bind_method(D_METHOD("draw_colored_polygon", "points", "color", "uvs", "texture"), &CanvasItem::draw_colored_polygon, DEFVAL(PackedVector2Array()), DEFVAL(Ref<Texture2D>()));
	ClassRegistry::bind_method(D_METHOD("draw_string", "font", "pos", "text", "alignment", "width", "font_size", "modulate", "justification_flags", "direction", "orientation", "oversampling"), &CanvasItem::draw_string, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_multiline_string", "font", "pos", "text", "alignment", "width", "font_size", "max_lines", "modulate", "brk_flags", "justification_flags", "direction", "orientation", "oversampling"), &CanvasItem::draw_multiline_string, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(-1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_string_outline", "font", "pos", "text", "alignment", "width", "font_size", "size", "modulate", "justification_flags", "direction", "orientation", "oversampling"), &CanvasItem::draw_string_outline, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_multiline_string_outline", "font", "pos", "text", "alignment", "width", "font_size", "max_lines", "size", "modulate", "brk_flags", "justification_flags", "direction", "orientation", "oversampling"), &CanvasItem::draw_multiline_string_outline, DEFVAL(HORIZONTAL_ALIGNMENT_LEFT), DEFVAL(-1), DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(-1), DEFVAL(1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(TextSystem::BREAK_MANDATORY | TextSystem::BREAK_WORD_BOUND), DEFVAL(TextSystem::JUSTIFICATION_KASHIDA | TextSystem::JUSTIFICATION_WORD_BOUND), DEFVAL(TextSystem::DIRECTION_AUTO), DEFVAL(TextSystem::ORIENTATION_HORIZONTAL), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_char", "font", "pos", "char", "font_size", "modulate", "oversampling"), &CanvasItem::draw_char, DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_char_outline", "font", "pos", "char", "font_size", "size", "modulate", "oversampling"), &CanvasItem::draw_char_outline, DEFVAL(DEFAULT_FONT_SIZE), DEFVAL(-1), DEFVAL(Color(1.0, 1.0, 1.0)), DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_mesh", "mesh", "texture", "transform", "modulate"), &CanvasItem::draw_mesh, DEFVAL(Transform2D()), DEFVAL(Color(1, 1, 1, 1)));
	ClassRegistry::bind_method(D_METHOD("draw_multimesh", "multimesh", "texture"), &CanvasItem::draw_multimesh);
	ClassRegistry::bind_method(D_METHOD("draw_set_transform", "position", "rotation", "scale"), &CanvasItem::draw_set_transform, DEFVAL(0.0), DEFVAL(Size2(1.0, 1.0)));
	ClassRegistry::bind_method(D_METHOD("draw_set_transform_matrix", "xform"), &CanvasItem::draw_set_transform_matrix);
	ClassRegistry::bind_method(D_METHOD("draw_animation_slice", "animation_length", "slice_begin", "slice_end", "offset"), &CanvasItem::draw_animation_slice, DEFVAL(0.0));
	ClassRegistry::bind_method(D_METHOD("draw_end_animation"), &CanvasItem::draw_end_animation);
	ClassRegistry::bind_method(D_METHOD("get_transform"), &CanvasItem::get_transform);
	ClassRegistry::bind_method(D_METHOD("get_global_transform"), &CanvasItem::get_global_transform);
	ClassRegistry::bind_method(D_METHOD("get_global_transform_with_canvas"), &CanvasItem::get_global_transform_with_canvas);
	ClassRegistry::bind_method(D_METHOD("get_viewport_transform"), &CanvasItem::get_viewport_transform);
	ClassRegistry::bind_method(D_METHOD("get_viewport_rect"), &CanvasItem::get_viewport_rect);
	ClassRegistry::bind_method(D_METHOD("get_canvas_transform"), &CanvasItem::get_canvas_transform);
	ClassRegistry::bind_method(D_METHOD("get_screen_transform"), &CanvasItem::get_screen_transform);
	ClassRegistry::bind_method(D_METHOD("get_local_mouse_position"), &CanvasItem::get_local_mouse_position);
	ClassRegistry::bind_method(D_METHOD("get_global_mouse_position"), &CanvasItem::get_global_mouse_position);
	ClassRegistry::bind_method(D_METHOD("get_canvas"), &CanvasItem::get_canvas);
	ClassRegistry::bind_method(D_METHOD("get_canvas_layer_entity"), &CanvasItem::get_canvas_layer_entity);
	ClassRegistry::bind_method(D_METHOD("get_world_2d"), &CanvasItem::get_world_2d);
	//ClassRegistry::bind_method(D_METHOD("get_viewport"),&CanvasItem::get_viewport);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CanvasItem::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CanvasItem::get_material);

	ClassRegistry::bind_method(D_METHOD("set_instance_shader_parameter", "name", "value"), &CanvasItem::set_instance_shader_parameter);
	ClassRegistry::bind_method(D_METHOD("get_instance_shader_parameter", "name"), &CanvasItem::get_instance_shader_parameter);

	ClassRegistry::bind_method(D_METHOD("set_use_parent_material", "enable"), &CanvasItem::set_use_parent_material);
	ClassRegistry::bind_method(D_METHOD("get_use_parent_material"), &CanvasItem::get_use_parent_material);

	ClassRegistry::bind_method(D_METHOD("set_notify_local_transform", "enable"), &CanvasItem::set_notify_local_transform);
	ClassRegistry::bind_method(D_METHOD("is_local_transform_notification_enabled"), &CanvasItem::is_local_transform_notification_enabled);

	ClassRegistry::bind_method(D_METHOD("set_notify_transform", "enable"), &CanvasItem::set_notify_transform);
	ClassRegistry::bind_method(D_METHOD("is_transform_notification_enabled"), &CanvasItem::is_transform_notification_enabled);

	ClassRegistry::bind_method(D_METHOD("force_update_transform"), &CanvasItem::force_update_transform);

	ClassRegistry::bind_method(D_METHOD("make_canvas_position_local", "viewport_point"), &CanvasItem::make_canvas_position_local);
	ClassRegistry::bind_method(D_METHOD("make_input_local", "event"), &CanvasItem::make_input_local);

	ClassRegistry::bind_method(D_METHOD("set_visibility_layer", "layer"), &CanvasItem::set_visibility_layer);
	ClassRegistry::bind_method(D_METHOD("get_visibility_layer"), &CanvasItem::get_visibility_layer);
	ClassRegistry::bind_method(D_METHOD("set_visibility_layer_bit", "layer", "enabled"), &CanvasItem::set_visibility_layer_bit);
	ClassRegistry::bind_method(D_METHOD("get_visibility_layer_bit", "layer"), &CanvasItem::get_visibility_layer_bit);

	ClassRegistry::bind_method(D_METHOD("set_texture_filter", "mode"), &CanvasItem::set_texture_filter);
	ClassRegistry::bind_method(D_METHOD("get_texture_filter"), &CanvasItem::get_texture_filter);

	ClassRegistry::bind_method(D_METHOD("set_texture_repeat", "mode"), &CanvasItem::set_texture_repeat);
	ClassRegistry::bind_method(D_METHOD("get_texture_repeat"), &CanvasItem::get_texture_repeat);

	ClassRegistry::bind_method(D_METHOD("set_clip_children_mode", "mode"), &CanvasItem::set_clip_children_mode);
	ClassRegistry::bind_method(D_METHOD("get_clip_children_mode"), &CanvasItem::get_clip_children_mode);

	ClassRegistry::bind_method(D_METHOD("set_oversampling_with_scale", "enabled"), &CanvasItem::set_oversampling_with_scale);
	ClassRegistry::bind_method(D_METHOD("get_oversampling_with_scale"), &CanvasItem::get_oversampling_with_scale);

	ORBLIT_VIRTUAL_BIND(_draw);

	ADD_GROUP("Visibility", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "visible"), "set_visible", "is_visible");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "modulate"), "set_modulate", "get_modulate");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "self_modulate"), "set_self_modulate", "get_self_modulate");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_behind_parent"), "set_draw_behind_parent", "is_draw_behind_parent_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "top_level"), "set_as_top_level", "is_set_as_top_level");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "clip_children", PROPERTY_HINT_ENUM, "Disabled,Clip Only,Clip + Draw"), "set_clip_children_mode", "get_clip_children_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "oversampling_with_scale", PROPERTY_HINT_ENUM, "Inherit,Disabled,Enabled"), "set_oversampling_with_scale", "get_oversampling_with_scale");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "light_mask", PROPERTY_HINT_LAYERS_2D_RENDER), "set_light_mask", "get_light_mask");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "visibility_layer", PROPERTY_HINT_LAYERS_2D_RENDER), "set_visibility_layer", "get_visibility_layer");

	ADD_GROUP("Ordering", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "z_index", PROPERTY_HINT_RANGE, itos(RenderingSystemEnums::CANVAS_ITEM_Z_MIN) + "," + itos(RenderingSystemEnums::CANVAS_ITEM_Z_MAX) + ",1"), "set_z_index", "get_z_index");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "z_as_relative"), "set_z_as_relative", "is_z_relative");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "y_sort_enabled"), "set_y_sort_enabled", "is_y_sort_enabled");

	ADD_GROUP("Texture", "texture_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_filter", PROPERTY_HINT_ENUM, "Inherit,Nearest,Linear,Nearest Mipmap,Linear Mipmap,Nearest Mipmap Anisotropic,Linear Mipmap Anisotropic"), "set_texture_filter", "get_texture_filter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_repeat", PROPERTY_HINT_ENUM, "Inherit,Disabled,Enabled,Mirror"), "set_texture_repeat", "get_texture_repeat");

	ADD_GROUP("Material", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "CanvasItemMaterial,ShaderMaterial"), "set_material", "get_material");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_parent_material"), "set_use_parent_material", "get_use_parent_material");
	// ADD_PROPERTY(PropertyInfo(Variant::BOOL,"transform/notify"),"set_transform_notify","is_transform_notify_enabled");

	// Supply property explicitly; workaround for GH-111431 docs issue.
	ADD_PROPERTY_DEFAULT("physics_interpolation_mode", PhysicsInterpolationMode::PHYSICS_INTERPOLATION_MODE_INHERIT);

	ADD_SIGNAL(MethodInfo("draw"));
	ADD_SIGNAL(MethodInfo("visibility_changed"));
	ADD_SIGNAL(MethodInfo("hidden"));
	ADD_SIGNAL(MethodInfo("item_rect_changed"));

	BIND_CONSTANT(NOTIFICATION_TRANSFORM_CHANGED);
	BIND_CONSTANT(NOTIFICATION_LOCAL_TRANSFORM_CHANGED);
	BIND_CONSTANT(NOTIFICATION_DRAW);
	BIND_CONSTANT(NOTIFICATION_VISIBILITY_CHANGED);
	BIND_CONSTANT(NOTIFICATION_ENTER_CANVAS);
	BIND_CONSTANT(NOTIFICATION_EXIT_CANVAS);
	BIND_CONSTANT(NOTIFICATION_WORLD_2D_CHANGED);

	BIND_ENUM_VALUE(TEXTURE_FILTER_PARENT_NODE);
	BIND_ENUM_VALUE(TEXTURE_FILTER_NEAREST);
	BIND_ENUM_VALUE(TEXTURE_FILTER_LINEAR);
	BIND_ENUM_VALUE(TEXTURE_FILTER_NEAREST_WITH_MIPMAPS);
	BIND_ENUM_VALUE(TEXTURE_FILTER_LINEAR_WITH_MIPMAPS);
	BIND_ENUM_VALUE(TEXTURE_FILTER_NEAREST_WITH_MIPMAPS_ANISOTROPIC);
	BIND_ENUM_VALUE(TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC);
	BIND_ENUM_VALUE(TEXTURE_FILTER_MAX);

	BIND_ENUM_VALUE(TEXTURE_REPEAT_PARENT_NODE);
	BIND_ENUM_VALUE(TEXTURE_REPEAT_DISABLED);
	BIND_ENUM_VALUE(TEXTURE_REPEAT_ENABLED);
	BIND_ENUM_VALUE(TEXTURE_REPEAT_MIRROR);
	BIND_ENUM_VALUE(TEXTURE_REPEAT_MAX);

	BIND_ENUM_VALUE(CLIP_CHILDREN_DISABLED);
	BIND_ENUM_VALUE(CLIP_CHILDREN_ONLY);
	BIND_ENUM_VALUE(CLIP_CHILDREN_AND_DRAW);
	BIND_ENUM_VALUE(CLIP_CHILDREN_MAX);

	BIND_ENUM_VALUE(OVERSAMPLING_WITH_SCALE_PARENT_NODE);
	BIND_ENUM_VALUE(OVERSAMPLING_WITH_SCALE_DISABLED);
	BIND_ENUM_VALUE(OVERSAMPLING_WITH_SCALE_ENABLED);
	BIND_ENUM_VALUE(OVERSAMPLING_WITH_SCALE_MAX);
}

Transform2D CanvasItem::get_canvas_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	RETURN_VALUE_IF(!is_inside_stage(), Transform2D());

	if (canvas_layer) {
		return canvas_layer->get_final_transform();
	} else if (Object::cast_to<CanvasItem>(get_parent())) {
		return Object::cast_to<CanvasItem>(get_parent())->get_canvas_transform();
	} else {
		return get_viewport()->get_canvas_transform();
	}
}

Transform2D CanvasItem::get_viewport_transform() const {
	ERR_READ_THREAD_GUARD_V(Transform2D());
	RETURN_VALUE_IF(!is_inside_stage(), Transform2D());

	if (canvas_layer) {
		return get_viewport()->get_final_transform() * canvas_layer->get_final_transform();
	} else {
		return get_viewport()->get_final_transform() * get_viewport()->get_canvas_transform();
	}
}

void CanvasItem::set_notify_local_transform(bool in_enable) {
	RETURN_IF_WRONG_THREAD;
	notify_local_transform = in_enable;
}

bool CanvasItem::is_local_transform_notification_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return notify_local_transform;
}

void CanvasItem::set_notify_transform(bool in_enable) {
	RETURN_IF_WRONG_THREAD;
	if (notify_transform == in_enable) {
		return;
	}

	notify_transform = in_enable;

	if (notify_transform && is_inside_stage()) {
		// This ensures that invalid globals get resolved, so notifications can be received.
		_ALLOW_DISCARD_ get_global_transform();
	}
}

bool CanvasItem::is_transform_notification_enabled() const {
	ERR_READ_THREAD_GUARD_V(false);
	return notify_transform;
}

int CanvasItem::get_canvas_layer() const {
	ERR_READ_THREAD_GUARD_V(0);
	if (canvas_layer) {
		return canvas_layer->get_layer();
	} else {
		return 0;
	}
}

CanvasLayer *CanvasItem::get_canvas_layer_entity() const {
	ERR_READ_THREAD_GUARD_V(nullptr);
	return canvas_layer;
}

void CanvasItem::set_visibility_layer(uint32_t in_visibility_layer) {
	RETURN_IF_WRONG_THREAD;
	visibility_layer = in_visibility_layer;
	RenderingSystem::get_singleton()->canvas_item_set_visibility_layer(canvas_item, in_visibility_layer);
}

uint32_t CanvasItem::get_visibility_layer() const {
	ERR_READ_THREAD_GUARD_V(0);
	return visibility_layer;
}

void CanvasItem::set_visibility_layer_bit(uint32_t in_visibility_layer, bool in_enable) {
	RETURN_IF_WRONG_THREAD;
	RETURN_IF_BAD_UNSIGNED_INDEX(in_visibility_layer, 32);
	if (in_enable) {
		set_visibility_layer(visibility_layer | (1 << in_visibility_layer));
	} else {
		set_visibility_layer(visibility_layer & (~(1 << in_visibility_layer)));
	}
}

bool CanvasItem::get_visibility_layer_bit(uint32_t in_visibility_layer) const {
	ERR_READ_THREAD_GUARD_V(false);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(in_visibility_layer, 32, false);
	return (visibility_layer & (1 << in_visibility_layer));
}

void CanvasItem::_refresh_texture_filter_cache() const {
	if (!is_inside_stage()) {
		return;
	}

	if (texture_filter == TEXTURE_FILTER_PARENT_NODE) {
		CanvasItem *parent_item = get_parent_item();
		if (parent_item) {
			texture_filter_cache = parent_item->texture_filter_cache;
		} else {
			texture_filter_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT;
		}
	} else {
		texture_filter_cache = RenderingSystemEnums::CanvasItemTextureFilter(texture_filter);
	}
}

void CanvasItem::_update_self_texture_filter(RenderingSystemEnums::CanvasItemTextureFilter in_texture_filter) {
	RS::get_singleton()->canvas_item_set_default_texture_filter(get_canvas_item(), in_texture_filter);
	queue_redraw();
}

void CanvasItem::_update_texture_filter_changed(bool in_propagate) {
	if (!is_inside_stage()) {
		return;
	}
	_refresh_texture_filter_cache();
	_update_self_texture_filter(texture_filter_cache);

	if (in_propagate) {
		for (Entity *c : iterate_children()) {
			CanvasItem *child_ci = Object::cast_to<CanvasItem>(c);
			if (child_ci) {
				if (child_ci->texture_filter == CanvasItem::TEXTURE_FILTER_PARENT_NODE) {
					child_ci->_update_texture_filter_changed(true);
				}
				continue;
			}
			Viewport *child_vp = Object::cast_to<Viewport>(c);
			if (child_vp && child_vp->get_default_canvas_item_texture_filter() == Viewport::DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_PARENT_NODE) {
				child_vp->_update_texture_filter_changed(true);
			}
		}
	}
}

void CanvasItem::set_texture_filter(TextureFilter in_texture_filter) {
	ERR_MAIN_THREAD_GUARD; // Goes down in the tree, so only main thread can set.
	RETURN_IF_BAD_INDEX(in_texture_filter, TEXTURE_FILTER_MAX);
	if (texture_filter == in_texture_filter) {
		return;
	}
	texture_filter = in_texture_filter;
	_update_texture_filter_changed(true);
	notify_property_list_changed();
}

CanvasItem::TextureFilter CanvasItem::get_texture_filter() const {
	ERR_READ_THREAD_GUARD_V(TEXTURE_FILTER_NEAREST);
	return texture_filter;
}

void CanvasItem::_refresh_texture_repeat_cache() const {
	if (!is_inside_stage()) {
		return;
	}

	if (texture_repeat == TEXTURE_REPEAT_PARENT_NODE) {
		CanvasItem *parent_item = get_parent_item();
		if (parent_item) {
			texture_repeat_cache = parent_item->texture_repeat_cache;
		} else {
			texture_repeat_cache = RenderingSystemEnums::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT;
		}
	} else {
		texture_repeat_cache = RenderingSystemEnums::CanvasItemTextureRepeat(texture_repeat);
	}
}

void CanvasItem::_update_self_texture_repeat(RenderingSystemEnums::CanvasItemTextureRepeat in_texture_repeat) {
	RS::get_singleton()->canvas_item_set_default_texture_repeat(get_canvas_item(), in_texture_repeat);
	queue_redraw();
}

void CanvasItem::_update_texture_repeat_changed(bool in_propagate) {
	if (!is_inside_stage()) {
		return;
	}
	_refresh_texture_repeat_cache();
	_update_self_texture_repeat(texture_repeat_cache);

	if (in_propagate) {
		for (Entity *c : iterate_children()) {
			CanvasItem *child_ci = Object::cast_to<CanvasItem>(c);
			if (child_ci) {
				if (child_ci->texture_repeat == CanvasItem::TEXTURE_REPEAT_PARENT_NODE) {
					child_ci->_update_texture_repeat_changed(true);
				}
				continue;
			}
			Viewport *child_vp = Object::cast_to<Viewport>(c);
			if (child_vp && child_vp->get_default_canvas_item_texture_repeat() == Viewport::DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_PARENT_NODE) {
				child_vp->_update_texture_repeat_changed(true);
			}
		}
	}
}

void CanvasItem::set_texture_repeat(TextureRepeat in_texture_repeat) {
	ERR_MAIN_THREAD_GUARD; // Goes down in the tree, so only main thread can set.
	RETURN_IF_BAD_INDEX(in_texture_repeat, TEXTURE_REPEAT_MAX);
	if (texture_repeat == in_texture_repeat) {
		return;
	}
	texture_repeat = in_texture_repeat;
	_update_texture_repeat_changed(true);
	notify_property_list_changed();
}

void CanvasItem::set_clip_children_mode(ClipChildrenMode in_clip_mode) {
	RETURN_IF_WRONG_THREAD;
	RETURN_IF(in_clip_mode >= CLIP_CHILDREN_MAX);

	if (clip_children_mode == in_clip_mode) {
		return;
	}
	clip_children_mode = in_clip_mode;

	update_configuration_warnings();

#ifndef PLANAR_DISABLED
	if (Object::cast_to<CanvasGroup>(this) != nullptr) {
		//avoid accidental bugs, make this not work on CanvasGroup
		return;
	}
#endif // PLANAR_DISABLED

	RS::get_singleton()->canvas_item_set_canvas_group_mode(get_canvas_item(), RenderingSystemEnums::CanvasGroupMode(clip_children_mode));
}

CanvasItem::ClipChildrenMode CanvasItem::get_clip_children_mode() const {
	ERR_READ_THREAD_GUARD_V(CLIP_CHILDREN_DISABLED);
	return clip_children_mode;
}

CanvasItem::TextureRepeat CanvasItem::get_texture_repeat() const {
	ERR_READ_THREAD_GUARD_V(TEXTURE_REPEAT_DISABLED);
	return texture_repeat;
}

CanvasItem::TextureFilter CanvasItem::get_texture_filter_in_tree() const {
	ERR_READ_THREAD_GUARD_V(TEXTURE_FILTER_NEAREST);
	_refresh_texture_filter_cache();
	return (TextureFilter)texture_filter_cache;
}

CanvasItem::TextureRepeat CanvasItem::get_texture_repeat_in_tree() const {
	ERR_READ_THREAD_GUARD_V(TEXTURE_REPEAT_DISABLED);
	_refresh_texture_repeat_cache();
	return (TextureRepeat)texture_repeat_cache;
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

///////////////////////////////////////////////////////////////////

void CanvasTexture::set_diffuse_texture(const Ref<Texture2D> &in_diffuse) {
	RETURN_IF_MSG(Object::cast_to<CanvasTexture>(in_diffuse.ptr()) != nullptr, "Can't self-assign a CanvasTexture");
	if (diffuse_texture == in_diffuse) {
		return;
	}
	diffuse_texture = in_diffuse;

	RID tex_rid = diffuse_texture.is_valid() ? diffuse_texture->get_rid() : RID();
	RS::get_singleton()->canvas_texture_set_channel(canvas_texture, RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_DIFFUSE, tex_rid);
	emit_changed();
}
Ref<Texture2D> CanvasTexture::get_diffuse_texture() const {
	return diffuse_texture;
}

void CanvasTexture::set_normal_texture(const Ref<Texture2D> &in_normal) {
	RETURN_IF_MSG(Object::cast_to<CanvasTexture>(in_normal.ptr()) != nullptr, "Can't self-assign a CanvasTexture");
	if (normal_texture == in_normal) {
		return;
	}
	normal_texture = in_normal;
	RID tex_rid = normal_texture.is_valid() ? normal_texture->get_rid() : RID();
	RS::get_singleton()->canvas_texture_set_channel(canvas_texture, RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_NORMAL, tex_rid);
	emit_changed();
}
Ref<Texture2D> CanvasTexture::get_normal_texture() const {
	return normal_texture;
}

void CanvasTexture::set_specular_texture(const Ref<Texture2D> &in_specular) {
	RETURN_IF_MSG(Object::cast_to<CanvasTexture>(in_specular.ptr()) != nullptr, "Can't self-assign a CanvasTexture");
	if (specular_texture == in_specular) {
		return;
	}
	specular_texture = in_specular;
	RID tex_rid = specular_texture.is_valid() ? specular_texture->get_rid() : RID();
	RS::get_singleton()->canvas_texture_set_channel(canvas_texture, RenderingSystemEnums::CANVAS_TEXTURE_CHANNEL_SPECULAR, tex_rid);
	emit_changed();
}

Ref<Texture2D> CanvasTexture::get_specular_texture() const {
	return specular_texture;
}

void CanvasTexture::set_specular_color(const Color &in_color) {
	if (specular == in_color) {
		return;
	}
	specular = in_color;
	RS::get_singleton()->canvas_texture_set_shading_parameters(canvas_texture, specular, shininess);
	emit_changed();
}

Color CanvasTexture::get_specular_color() const {
	return specular;
}

void CanvasTexture::set_specular_shininess(real_t in_shininess) {
	if (shininess == in_shininess) {
		return;
	}
	shininess = in_shininess;
	RS::get_singleton()->canvas_texture_set_shading_parameters(canvas_texture, specular, shininess);
	emit_changed();
}

real_t CanvasTexture::get_specular_shininess() const {
	return shininess;
}

void CanvasTexture::set_texture_filter(CanvasItem::TextureFilter in_filter) {
	if (texture_filter == in_filter) {
		return;
	}
	texture_filter = in_filter;
	RS::get_singleton()->canvas_texture_set_texture_filter(canvas_texture, RenderingSystemEnums::CanvasItemTextureFilter(in_filter));
	emit_changed();
}
CanvasItem::TextureFilter CanvasTexture::get_texture_filter() const {
	return texture_filter;
}

void CanvasTexture::set_texture_repeat(CanvasItem::TextureRepeat in_repeat) {
	if (texture_repeat == in_repeat) {
		return;
	}
	texture_repeat = in_repeat;
	RS::get_singleton()->canvas_texture_set_texture_repeat(canvas_texture, RenderingSystemEnums::CanvasItemTextureRepeat(in_repeat));
	emit_changed();
}
CanvasItem::TextureRepeat CanvasTexture::get_texture_repeat() const {
	return texture_repeat;
}

int CanvasTexture::get_width() const {
	if (diffuse_texture.is_valid()) {
		return diffuse_texture->get_width();
	} else {
		return 1;
	}
}
int CanvasTexture::get_height() const {
	if (diffuse_texture.is_valid()) {
		return diffuse_texture->get_height();
	} else {
		return 1;
	}
}

bool CanvasTexture::is_pixel_opaque(int in_x_arg, int in_y_arg) const {
	if (diffuse_texture.is_valid()) {
		return diffuse_texture->is_pixel_opaque(in_x_arg, in_y_arg);
	} else {
		return false;
	}
}

bool CanvasTexture::has_alpha() const {
	if (diffuse_texture.is_valid()) {
		return diffuse_texture->has_alpha();
	} else {
		return false;
	}
}

Ref<Image> CanvasTexture::get_image() const {
	if (diffuse_texture.is_valid()) {
		return diffuse_texture->get_image();
	} else {
		return Ref<Image>();
	}
}

RID CanvasTexture::get_rid() const {
	return canvas_texture;
}

void CanvasTexture::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_diffuse_texture", "texture"), &CanvasTexture::set_diffuse_texture);
	ClassRegistry::bind_method(D_METHOD("get_diffuse_texture"), &CanvasTexture::get_diffuse_texture);

	ClassRegistry::bind_method(D_METHOD("set_normal_texture", "texture"), &CanvasTexture::set_normal_texture);
	ClassRegistry::bind_method(D_METHOD("get_normal_texture"), &CanvasTexture::get_normal_texture);

	ClassRegistry::bind_method(D_METHOD("set_specular_texture", "texture"), &CanvasTexture::set_specular_texture);
	ClassRegistry::bind_method(D_METHOD("get_specular_texture"), &CanvasTexture::get_specular_texture);

	ClassRegistry::bind_method(D_METHOD("set_specular_color", "color"), &CanvasTexture::set_specular_color);
	ClassRegistry::bind_method(D_METHOD("get_specular_color"), &CanvasTexture::get_specular_color);

	ClassRegistry::bind_method(D_METHOD("set_specular_shininess", "shininess"), &CanvasTexture::set_specular_shininess);
	ClassRegistry::bind_method(D_METHOD("get_specular_shininess"), &CanvasTexture::get_specular_shininess);

	ClassRegistry::bind_method(D_METHOD("set_texture_filter", "filter"), &CanvasTexture::set_texture_filter);
	ClassRegistry::bind_method(D_METHOD("get_texture_filter"), &CanvasTexture::get_texture_filter);

	ClassRegistry::bind_method(D_METHOD("set_texture_repeat", "repeat"), &CanvasTexture::set_texture_repeat);
	ClassRegistry::bind_method(D_METHOD("get_texture_repeat"), &CanvasTexture::get_texture_repeat);

	ADD_GROUP("Diffuse", "diffuse_");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "diffuse_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_diffuse_texture", "get_diffuse_texture");
	ADD_GROUP("NormalMap", "normal_");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "normal_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_normal_texture", "get_normal_texture");
	ADD_GROUP("Specular", "specular_");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "specular_texture", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_specular_texture", "get_specular_texture");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "specular_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_specular_color", "get_specular_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "specular_shininess", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_specular_shininess", "get_specular_shininess");
	ADD_GROUP("Texture", "texture_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_filter", PROPERTY_HINT_ENUM, "Inherit,Nearest,Linear,Nearest Mipmap,Linear Mipmap,Nearest Mipmap Anisotropic,Linear Mipmap Anisotropic"), "set_texture_filter", "get_texture_filter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "texture_repeat", PROPERTY_HINT_ENUM, "Inherit,Disabled,Enabled,Mirror"), "set_texture_repeat", "get_texture_repeat");
}

CanvasTexture::CanvasTexture() {
	canvas_texture = RS::get_singleton()->canvas_texture_create();
}
CanvasTexture::~CanvasTexture() {
	RETURN_IF_NULL(RenderingSystem::get_singleton());
	RS::get_singleton()->free_rid(canvas_texture);
}
