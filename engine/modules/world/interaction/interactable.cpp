/**************************************************************************/
/*  interactable.cpp                                                      */

#include "interactable.h"

#include "interactor.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

Interactable3D::Interactable3D() {
	// The area is only ever found, so it has no use for overlap tracking.
	set_monitoring(false);
}

void Interactable3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_STEP: {
			advance_cooldown(float(get_step_delta()));
		} break;
	}
}

void Interactable3D::advance_cooldown(float p_delta) {
	cooldown_left = MAX(cooldown_left - p_delta, 0.0f);
	if (cooldown_left <= 0.0f) {
		set_step_enabled(false);
	}
}

void Interactable3D::reset() {
	used = false;
	cooldown_left = 0.0f;
	set_step_enabled(false);
}

void Interactable3D::notify_focused(Object *p_interactor) {
	emit_signal(SNAME("focused"), p_interactor);
}

void Interactable3D::notify_unfocused(Object *p_interactor) {
	emit_signal(SNAME("unfocused"), p_interactor);
}

void Interactable3D::notify_hold_progressed(Object *p_interactor, float p_fraction) {
	emit_signal(SNAME("hold_progressed"), p_interactor, p_fraction);
}

void Interactable3D::notify_hold_cancelled(Object *p_interactor) {
	emit_signal(SNAME("hold_cancelled"), p_interactor);
}

void Interactable3D::use(Object *p_interactor) {
	used = single_use;
	cooldown_left = cooldown;
	// The step runs only while a cooldown counts down. A resting interactable costs nothing per frame.
	set_step_enabled(cooldown_left > 0.0f && !Engine::get_singleton()->is_editor_hint());
	emit_signal(SNAME("interacted"), p_interactor);
}

void Interactable3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_prompt", "prompt"), &Interactable3D::set_prompt);
	ClassRegistry::bind_method(D_METHOD("get_prompt"), &Interactable3D::get_prompt);
	ClassRegistry::bind_method(D_METHOD("set_enabled", "enabled"), &Interactable3D::set_enabled);
	ClassRegistry::bind_method(D_METHOD("is_enabled"), &Interactable3D::is_enabled);
	ClassRegistry::bind_method(D_METHOD("set_hold_time", "seconds"), &Interactable3D::set_hold_time);
	ClassRegistry::bind_method(D_METHOD("get_hold_time"), &Interactable3D::get_hold_time);
	ClassRegistry::bind_method(D_METHOD("set_single_use", "single_use"), &Interactable3D::set_single_use);
	ClassRegistry::bind_method(D_METHOD("is_single_use"), &Interactable3D::is_single_use);
	ClassRegistry::bind_method(D_METHOD("set_cooldown", "seconds"), &Interactable3D::set_cooldown);
	ClassRegistry::bind_method(D_METHOD("get_cooldown"), &Interactable3D::get_cooldown);
	ClassRegistry::bind_method(D_METHOD("set_rank", "rank"), &Interactable3D::set_rank);
	ClassRegistry::bind_method(D_METHOD("get_rank"), &Interactable3D::get_rank);
	ClassRegistry::bind_method(D_METHOD("set_max_distance", "distance"), &Interactable3D::set_max_distance);
	ClassRegistry::bind_method(D_METHOD("get_max_distance"), &Interactable3D::get_max_distance);
	ClassRegistry::bind_method(D_METHOD("is_available"), &Interactable3D::is_available);
	ClassRegistry::bind_method(D_METHOD("reset"), &Interactable3D::reset);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "prompt"), "set_prompt", "get_prompt");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "hold_time", PROPERTY_HINT_RANGE, "0,10,0.05,or_greater,suffix:s"), "set_hold_time", "get_hold_time");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "single_use"), "set_single_use", "is_single_use");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cooldown", PROPERTY_HINT_RANGE, "0,60,0.1,or_greater,suffix:s"), "set_cooldown", "get_cooldown");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rank"), "set_rank", "get_rank");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_distance", PROPERTY_HINT_RANGE, "0,50,0.1,or_greater,suffix:m"), "set_max_distance", "get_max_distance");

	ADD_SIGNAL(MethodInfo("focused", PropertyInfo(Variant::OBJECT, "interactor", PROPERTY_HINT_RESOURCE_TYPE, Interactor3D::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("unfocused", PropertyInfo(Variant::OBJECT, "interactor", PROPERTY_HINT_RESOURCE_TYPE, Interactor3D::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("interacted", PropertyInfo(Variant::OBJECT, "interactor", PROPERTY_HINT_RESOURCE_TYPE, Interactor3D::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("hold_progressed", PropertyInfo(Variant::OBJECT, "interactor", PROPERTY_HINT_RESOURCE_TYPE, Interactor3D::get_static_class_name()), PropertyInfo(Variant::FLOAT, "fraction")));
	ADD_SIGNAL(MethodInfo("hold_cancelled", PropertyInfo(Variant::OBJECT, "interactor", PROPERTY_HINT_RESOURCE_TYPE, Interactor3D::get_static_class_name())));
}
