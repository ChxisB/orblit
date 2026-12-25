/**************************************************************************/
/*  floating_view.cpp                                                     */
/**************************************************************************/

#include "floating_view.h"

#include "core/object/callable_mp.h"
#include "editor/widgets/tool_dock.h"
#include "scene/stage/viewport.h"

FloatingView::FloatingView(ToolDock *in_view) {
	view = in_view->get_instance_id();
	set_mouse_filter(MOUSE_FILTER_IGNORE);
	set_notify_transform(true);
	add_child(in_view);
	in_view->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	in_view->connect("minimum_size_changed", member_callable(static_cast<Control *>(this), &Control::update_minimum_size));
}

ToolDock *FloatingView::get_view() const {
	return ObjectRegistry::get_instance<ToolDock>(view);
}

Size2 FloatingView::get_minimum_size() const {
	const ToolDock *dock = get_view();
	return dock ? dock->get_combined_minimum_size() : Size2();
}

void FloatingView::float_over(Control *in_layer) {
	layer = in_layer->get_instance_id();
	_queue_update();
}

void FloatingView::hide_while_floating(Control *in_ornament) {
	ornament = in_ornament->get_instance_id();
	_queue_update();
}

void FloatingView::set_fill(bool in_fill) {
	if (fill == in_fill) {
		return;
	}
	fill = in_fill;
	_queue_update();
}

// A dock popped out into its own window leaves the layer behind, so its view cannot float there.
bool FloatingView::_can_float() const {
	const Control *back = ObjectRegistry::get_instance<Control>(layer);
	return fill && back && back->is_inside_stage() && is_inside_stage() && back->get_window() == get_window();
}

// Reparenting is not safe while the stage is sending the notification that asked for it.
void FloatingView::_queue_update() {
	if (queued) {
		return;
	}
	queued = true;
	member_callable(this, &FloatingView::_update).call_deferred();
}

void FloatingView::_move_view(Control *in_parent) {
	ToolDock *dock = get_view();
	if (dock->get_parent() == in_parent) {
		return;
	}
	// Leaving the stage drops the focus, and the view's keys work only while it holds it.
	Control *focus = dock->is_inside_stage() ? dock->get_viewport()->gui_get_focus_owner() : nullptr;
	const bool held = focus && dock->is_ancestor_of(focus);
	const bool hidden = held && !focus->has_focus(true);
	dock->reparent(in_parent, false);
	dock->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	if (held) {
		focus->grab_focus(hidden);
	}
}

void FloatingView::_update() {
	queued = false;
	ToolDock *dock = get_view();
	if (!dock) {
		return;
	}
	_restore_chrome();
	if (!_can_float()) {
		_move_view(this);
		dock->set_clear_rect(Rect2());
		dock->show();
		return;
	}
	Control *back = ObjectRegistry::get_instance<Control>(layer);
	_move_view(back);
	dock->set_visible(is_visible_in_stage());
	if (is_visible_in_stage()) {
		dock->set_clear_rect(Rect2(get_global_position() - back->get_global_position(), get_size()));
		_clear_chrome();
	}
}

void FloatingView::_clear_chrome() {
	const Entity *top = ObjectRegistry::get_instance<Control>(layer)->get_parent();
	for (Entity *above = get_parent(); above && above != top; above = above->get_parent()) {
		Control *control = Object::cast_to<Control>(above);
		if (!control) {
			continue;
		}
		Color modulate = control->get_self_modulate();
		cleared.push_back({ control->get_instance_id(), control->get_mouse_filter(), modulate.a });
		control->set_mouse_filter(MOUSE_FILTER_IGNORE);
		modulate.a = 0;
		control->set_self_modulate(modulate);
	}
	Control *edge = ObjectRegistry::get_instance<Control>(ornament);
	if (edge) {
		edge->hide();
	}
}

void FloatingView::_restore_chrome() {
	for (const Cleared &was : cleared) {
		Control *control = ObjectRegistry::get_instance<Control>(was.control);
		if (!control) {
			continue;
		}
		Color modulate = control->get_self_modulate();
		modulate.a = was.alpha;
		control->set_self_modulate(modulate);
		control->set_mouse_filter(was.mouse_filter);
	}
	cleared.clear();
	Control *edge = ObjectRegistry::get_instance<Control>(ornament);
	if (edge) {
		edge->show();
	}
}

void FloatingView::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE:
		case NOTIFICATION_EXIT_STAGE:
		case NOTIFICATION_VISIBILITY_CHANGED:
		case NOTIFICATION_TRANSFORM_CHANGED:
		case NOTIFICATION_RESIZED: {
			_queue_update();
		} break;
	}
}
