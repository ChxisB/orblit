/**************************************************************************/
/*  graph_element.cpp                                                     */

#include "graph_element.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/graph_edit.h"

#ifdef TOOLS_ENABLED
void GraphElement::_edit_set_position(const Point2 &in_position) {
	GraphEdit *graph = Object::cast_to<GraphEdit>(get_parent());
	if (graph) {
		Point2 offset = (in_position + graph->get_scroll_offset()) * graph->get_zoom();
		set_position_offset(offset);
	}
	set_position(in_position);
}
#endif

Size2 GraphElement::get_minimum_size() const {
	return Container::_get_minimum_size();
}

void GraphElement::_resort() {
	Size2 size = get_size();

	for (int i = 0; i < get_child_count(); i++) {
		Control *child = as_sortable_control(get_child(i));
		if (!child) {
			continue;
		}
		fit_child_in_rect(child, Rect2(Point2(), size));
	}
}

void GraphElement::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_SORT_CHILDREN: {
			_resort();
		} break;

		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_THEME_CHANGED: {
			update_minimum_size();
			queue_redraw();
		} break;
	}
}

void GraphElement::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	GraphEdit *graph = Object::cast_to<GraphEdit>(get_parent());
	if (graph) {
		if (in_property.name == "position") {
			in_property.usage |= PROPERTY_USAGE_READ_ONLY;
		}
	}
}

void GraphElement::set_position_offset(const Vector2 &in_offset_arg) {
	if (position_offset == in_offset_arg) {
		return;
	}

	position_offset = in_offset_arg;
	emit_signal(CACHED_NAME("position_offset_changed"));
	queue_redraw();
}

Vector2 GraphElement::get_position_offset() const {
	return position_offset;
}

void GraphElement::set_selected(bool in_selected) {
	if (!is_selectable() || selected == in_selected) {
		return;
	}
	selected = in_selected;
	emit_signal(in_selected ? CACHED_NAME("node_selected") : CACHED_NAME("node_deselected"));
	queue_redraw();
}

bool GraphElement::is_selected() {
	return selected;
}

void GraphElement::set_drag(bool in_drag) {
	if (in_drag) {
		drag_from = get_position_offset();
	} else {
		emit_signal(CACHED_NAME("dragged"), drag_from, get_position_offset()); // Required for undo/redo.
	}
}

Vector2 GraphElement::get_drag_from() {
	return drag_from;
}

void GraphElement::gui_input(const Ref<InputEvent> &in_ev) {
	RETURN_IF(in_ev.is_null());

	Ref<InputEventMouseButton> mb = in_ev;
	if (mb.is_valid()) {
		RETURN_IF_NULL_MSG(get_parent_control(), "GraphElement must be the child of a GraphEdit node.");

		if (mb->is_pressed() && mb->get_button_index() == MouseButton::LEFT) {
			Vector2 mpos = mb->get_position();

			if (resizable && mpos.x > get_size().x - theme_cache.resizer->get_width() && mpos.y > get_size().y - theme_cache.resizer->get_height()) {
				resizing = true;
				resizing_from = mpos;
				resizing_from_size = get_size();
				accept_event();
				return;
			}

			emit_signal(CACHED_NAME("raise_request"));
		}

		if (!mb->is_pressed() && mb->get_button_index() == MouseButton::LEFT) {
			if (resizing) {
				resizing = false;
				emit_signal(CACHED_NAME("resize_end"), get_size());
				return;
			}
		}
	}

	Ref<InputEventMouseMotion> mm = in_ev;
	if (resizing && mm.is_valid()) {
		Vector2 mpos = mm->get_position();
		Vector2 diff = mpos - resizing_from;

		emit_signal(CACHED_NAME("resize_request"), resizing_from_size + diff);
	}

	GraphEdit *graph = Object::cast_to<GraphEdit>(get_parent());
	if (graph && has_focus()) {
		graph->key_input(in_ev);
	}
}

void GraphElement::set_resizable(bool in_enable) {
	if (resizable == in_enable) {
		return;
	}
	resizable = in_enable;
	queue_redraw();
}

bool GraphElement::is_resizable() const {
	return resizable;
}

void GraphElement::set_draggable(bool in_draggable) {
	draggable = in_draggable;
}

bool GraphElement::is_draggable() {
	return draggable;
}

void GraphElement::set_selectable(bool in_selectable) {
	if (!in_selectable) {
		set_selected(false);
	}
	selectable = in_selectable;
}

bool GraphElement::is_selectable() {
	return selectable;
}

void GraphElement::set_scaling_menus(bool in_scaling_menus) {
	scaling_menus = in_scaling_menus;
}

bool GraphElement::is_scaling_menus() const {
	return scaling_menus;
}

void GraphElement::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_resizable", "resizable"), &GraphElement::set_resizable);
	ClassRegistry::bind_method(D_METHOD("is_resizable"), &GraphElement::is_resizable);

	ClassRegistry::bind_method(D_METHOD("set_draggable", "draggable"), &GraphElement::set_draggable);
	ClassRegistry::bind_method(D_METHOD("is_draggable"), &GraphElement::is_draggable);

	ClassRegistry::bind_method(D_METHOD("set_selectable", "selectable"), &GraphElement::set_selectable);
	ClassRegistry::bind_method(D_METHOD("is_selectable"), &GraphElement::is_selectable);

	ClassRegistry::bind_method(D_METHOD("set_selected", "selected"), &GraphElement::set_selected);
	ClassRegistry::bind_method(D_METHOD("is_selected"), &GraphElement::is_selected);

	ClassRegistry::bind_method(D_METHOD("set_scaling_menus", "scaling_menus"), &GraphElement::set_scaling_menus);
	ClassRegistry::bind_method(D_METHOD("is_scaling_menus"), &GraphElement::is_scaling_menus);

	ClassRegistry::bind_method(D_METHOD("set_position_offset", "offset"), &GraphElement::set_position_offset);
	ClassRegistry::bind_method(D_METHOD("get_position_offset"), &GraphElement::get_position_offset);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "position_offset"), "set_position_offset", "get_position_offset");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "resizable"), "set_resizable", "is_resizable");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "draggable"), "set_draggable", "is_draggable");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "selectable"), "set_selectable", "is_selectable");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "selected"), "set_selected", "is_selected");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scaling_menus"), "set_scaling_menus", "is_scaling_menus");

	ADD_SIGNAL(MethodInfo("node_selected"));
	ADD_SIGNAL(MethodInfo("node_deselected"));

	ADD_SIGNAL(MethodInfo("raise_request"));
	ADD_SIGNAL(MethodInfo("delete_request"));
	ADD_SIGNAL(MethodInfo("resize_request", PropertyInfo(Variant::VECTOR2, "new_size")));
	ADD_SIGNAL(MethodInfo("resize_end", PropertyInfo(Variant::VECTOR2, "new_size")));

	ADD_SIGNAL(MethodInfo("dragged", PropertyInfo(Variant::VECTOR2, "from"), PropertyInfo(Variant::VECTOR2, "to")));
	ADD_SIGNAL(MethodInfo("position_offset_changed"));

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, GraphElement, resizer);
}
