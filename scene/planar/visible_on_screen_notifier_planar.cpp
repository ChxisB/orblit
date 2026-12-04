/**************************************************************************/
/*  visible_on_screen_notifier_planar.cpp                                     */

#include "visible_on_screen_notifier_planar.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h"

#ifdef DEBUG_ENABLED
Dictionary VisibleOnScreenNotifier2D::_edit_get_state() const {
	Dictionary state = Entity2D::_edit_get_state();
	state["rect"] = rect;
	return state;
}

void VisibleOnScreenNotifier2D::_edit_set_state(const Dictionary &in_state_arg) {
	RETURN_IF(in_state_arg.is_empty() || !in_state_arg.has("rect"));
	set_rect(in_state_arg["rect"]);
	Entity2D::_edit_set_state(in_state_arg);
}

void VisibleOnScreenNotifier2D::_edit_set_rect(const Rect2 &in_edit_rect) {
	set_rect(in_edit_rect);
}

Rect2 VisibleOnScreenNotifier2D::_edit_get_rect() const {
	return rect;
}

bool VisibleOnScreenNotifier2D::_edit_use_rect() const {
	return show_rect;
}
#endif // DEBUG_ENABLED

void VisibleOnScreenNotifier2D::_visibility_enter() {
	if (!is_inside_stage() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	on_screen = true;
	emit_signal(SCENE_NAME(screen_entered));
	_screen_enter();
}
void VisibleOnScreenNotifier2D::_visibility_exit() {
	if (!is_inside_stage() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	on_screen = false;
	emit_signal(SCENE_NAME(screen_exited));
	_screen_exit();
}

void VisibleOnScreenNotifier2D::set_rect(const Rect2 &in_rect_arg) {
	rect = in_rect_arg;
	if (is_inside_stage()) {
		RS::get_singleton()->canvas_item_set_visibility_notifier(get_canvas_item(), true, rect, member_callable(this, &VisibleOnScreenNotifier2D::_visibility_enter), member_callable(this, &VisibleOnScreenNotifier2D::_visibility_exit));
	}
	queue_redraw();
}

Rect2 VisibleOnScreenNotifier2D::get_rect() const {
	return rect;
}

void VisibleOnScreenNotifier2D::set_show_rect(bool in_show_rect) {
	if (show_rect == in_show_rect) {
		return;
	}
	show_rect = in_show_rect;
	queue_redraw();
}

bool VisibleOnScreenNotifier2D::is_showing_rect() const {
	return show_rect;
}

void VisibleOnScreenNotifier2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			on_screen = false;
			RS::get_singleton()->canvas_item_set_visibility_notifier(get_canvas_item(), true, rect, member_callable(this, &VisibleOnScreenNotifier2D::_visibility_enter), member_callable(this, &VisibleOnScreenNotifier2D::_visibility_exit));
		} break;

		case NOTIFICATION_DRAW: {
			if (show_rect && Engine::get_singleton()->is_editor_hint()) {
				draw_rect(rect, Color(1, 0.5, 1, 0.2));
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			on_screen = false;
			RS::get_singleton()->canvas_item_set_visibility_notifier(get_canvas_item(), false, Rect2(), Callable(), Callable());
		} break;
	}
}

bool VisibleOnScreenNotifier2D::is_on_screen() const {
	return on_screen;
}

void VisibleOnScreenNotifier2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_rect", "rect"), &VisibleOnScreenNotifier2D::set_rect);
	ClassRegistry::bind_method(D_METHOD("get_rect"), &VisibleOnScreenNotifier2D::get_rect);
	ClassRegistry::bind_method(D_METHOD("set_show_rect", "show_rect"), &VisibleOnScreenNotifier2D::set_show_rect);
	ClassRegistry::bind_method(D_METHOD("is_showing_rect"), &VisibleOnScreenNotifier2D::is_showing_rect);
	ClassRegistry::bind_method(D_METHOD("is_on_screen"), &VisibleOnScreenNotifier2D::is_on_screen);

	ADD_PROPERTY(PropertyInfo(Variant::RECT2, "rect", PROPERTY_HINT_NONE, "suffix:px"), "set_rect", "get_rect");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "show_rect"), "set_show_rect", "is_showing_rect");

	ADD_SIGNAL(MethodInfo("screen_entered"));
	ADD_SIGNAL(MethodInfo("screen_exited"));
}

VisibleOnScreenNotifier2D::VisibleOnScreenNotifier2D() {
	rect = Rect2(-10, -10, 20, 20);
	set_hide_clip_children(true);
}

//////////////////////////////////////

void VisibleOnScreenEnabler2D::_screen_enter() {
	_update_enable_mode(true);
}

void VisibleOnScreenEnabler2D::_screen_exit() {
	_update_enable_mode(false);
}

void VisibleOnScreenEnabler2D::set_enable_mode(EnableMode in_mode) {
	enable_mode = in_mode;
	if (is_inside_stage()) {
		_update_enable_mode(is_on_screen());
	}
}
VisibleOnScreenEnabler2D::EnableMode VisibleOnScreenEnabler2D::get_enable_mode() {
	return enable_mode;
}

void VisibleOnScreenEnabler2D::set_enable_node_path(EntityPath in_path) {
	if (enable_node_path == in_path) {
		return;
	}
	enable_node_path = in_path;
	if (enable_node_path.is_empty()) {
		node_id = ObjectID();
		return;
	}
	if (is_inside_stage() && !Engine::get_singleton()->is_editor_hint()) {
		node_id = ObjectID();
		Entity *node = get_entity(enable_node_path);
		if (node) {
			node_id = node->get_instance_id();
			_update_enable_mode(is_on_screen());
		}
	}
}
EntityPath VisibleOnScreenEnabler2D::get_enable_node_path() {
	return enable_node_path;
}

void VisibleOnScreenEnabler2D::_update_enable_mode(bool in_enable) {
	Entity *node = ObjectRegistry::get_instance<Entity>(node_id);
	if (node) {
		if (in_enable) {
			switch (enable_mode) {
				case ENABLE_MODE_INHERIT: {
					node->set_run_mode(RUN_MODE_INHERIT);
				} break;
				case ENABLE_MODE_ALWAYS: {
					node->set_run_mode(RUN_MODE_ALWAYS);
				} break;
				case ENABLE_MODE_WHEN_PAUSED: {
					node->set_run_mode(RUN_MODE_WHEN_PAUSED);
				} break;
			}
		} else {
			node->set_run_mode(RUN_MODE_DISABLED);
		}
	}
}
void VisibleOnScreenEnabler2D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			node_id = ObjectID();
			if (enable_node_path.is_empty()) {
				return;
			}

			Entity *node = get_entity(enable_node_path);
			if (node) {
				node_id = node->get_instance_id();
				node->set_run_mode(RUN_MODE_DISABLED);
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			node_id = ObjectID();
		} break;
	}
}

void VisibleOnScreenEnabler2D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_enable_mode", "mode"), &VisibleOnScreenEnabler2D::set_enable_mode);
	ClassRegistry::bind_method(D_METHOD("get_enable_mode"), &VisibleOnScreenEnabler2D::get_enable_mode);

	ClassRegistry::bind_method(D_METHOD("set_enable_node_path", "path"), &VisibleOnScreenEnabler2D::set_enable_node_path);
	ClassRegistry::bind_method(D_METHOD("get_enable_node_path"), &VisibleOnScreenEnabler2D::get_enable_node_path);

	ADD_GROUP("Enabling", "enable_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "enable_mode", PROPERTY_HINT_ENUM, "Inherit,Always,When Paused"), "set_enable_mode", "get_enable_mode");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "enable_node_path"), "set_enable_node_path", "get_enable_node_path");

	BIND_ENUM_VALUE(ENABLE_MODE_INHERIT);
	BIND_ENUM_VALUE(ENABLE_MODE_ALWAYS);
	BIND_ENUM_VALUE(ENABLE_MODE_WHEN_PAUSED);
}

VisibleOnScreenEnabler2D::VisibleOnScreenEnabler2D() {
}
