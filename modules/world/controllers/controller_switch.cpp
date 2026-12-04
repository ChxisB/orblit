/**************************************************************************/
/*  controller_switch.cpp                                                 */

#include "controller_switch.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

void ControllerSwitch3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			if (!Engine::get_singleton()->is_editor_hint()) {
				_pick_default();
			}
		} break;

		case NOTIFICATION_CHILD_ORDER_CHANGED: {
			update_configuration_warnings();
		} break;
	}
}

Vector<BodyController3D *> ControllerSwitch3D::_get_controllers() const {
	Vector<BodyController3D *> found;
	for (int i = 0; i < get_child_count(); i++) {
		if (BodyController3D *controller = Object::cast_to<BodyController3D>(get_child(i))) {
			found.push_back(controller);
		}
	}
	return found;
}

BodyController3D *ControllerSwitch3D::_find_controller(const StringName &in_name_arg) const {
	for (BodyController3D *controller : _get_controllers()) {
		if (controller->get_name() == in_name_arg) {
			return controller;
		}
	}
	return nullptr;
}

BodyController3D *ControllerSwitch3D::_find_active() const {
	for (BodyController3D *controller : _get_controllers()) {
		if (controller->is_active()) {
			return controller;
		}
	}
	return nullptr;
}

void ControllerSwitch3D::_activate_only(BodyController3D *in_controller) {
	for (BodyController3D *controller : _get_controllers()) {
		if (controller != in_controller) {
			controller->deactivate();
		}
	}
	in_controller->activate();
}

// Children are ready before their parent, so every controller is there by now.
void ControllerSwitch3D::_pick_default() {
	const Vector<BodyController3D *> controllers = _get_controllers();
	if (controllers.is_empty()) {
		return;
	}
	if (frozen) {
		set_frozen(true);
	}
	BodyController3D *named = _find_controller(default_controller);
	_activate_only(named != nullptr ? named : controllers[0]);
}

bool ControllerSwitch3D::select(const StringName &in_name_arg) {
	BodyController3D *incoming = _find_controller(in_name_arg);
	if (incoming == nullptr) {
		return false;
	}
	BodyController3D *outgoing = _find_active();
	if (incoming == outgoing) {
		return true;
	}

	const ControllerState state = (outgoing != nullptr ? outgoing : incoming)->capture_state();
	_activate_only(incoming);
	// Activation resets the motor, so the state goes in after it. Handing it over first would stop the player dead.
	incoming->adopt_state(state);
	emit_signal(CACHED_NAME("switched"), outgoing != nullptr ? outgoing->get_name() : StringName(), in_name_arg);
	return true;
}

StringName ControllerSwitch3D::get_active_name() const {
	const BodyController3D *active = _find_active();
	return active != nullptr ? active->get_name() : StringName();
}

void ControllerSwitch3D::set_default_controller(const StringName &in_name_arg) {
	default_controller = in_name_arg;
	update_configuration_warnings();
}

void ControllerSwitch3D::set_frozen(bool in_frozen) {
	frozen = in_frozen;
	for (BodyController3D *controller : _get_controllers()) {
		controller->set_frozen(in_frozen);
	}
}

PackedStringArray ControllerSwitch3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	if (_get_controllers().is_empty()) {
		warnings.push_back(RTR("Add a BodyController3D as a child. The switch chooses between its children."));
	} else if (_find_controller(default_controller) == nullptr) {
		warnings.push_back(RTR("Set default_controller to the name of a child controller. The first one is used until then."));
	}
	return warnings;
}

void ControllerSwitch3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("select", "name"), &ControllerSwitch3D::select);
	ClassRegistry::bind_method(D_METHOD("get_active_name"), &ControllerSwitch3D::get_active_name);
	ClassRegistry::bind_method(D_METHOD("set_default_controller", "name"), &ControllerSwitch3D::set_default_controller);
	ClassRegistry::bind_method(D_METHOD("get_default_controller"), &ControllerSwitch3D::get_default_controller);
	ClassRegistry::bind_method(D_METHOD("set_frozen", "frozen"), &ControllerSwitch3D::set_frozen);
	ClassRegistry::bind_method(D_METHOD("is_frozen"), &ControllerSwitch3D::is_frozen);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "default_controller"), "set_default_controller", "get_default_controller");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "frozen"), "set_frozen", "is_frozen");

	ADD_SIGNAL(MethodInfo("switched", PropertyInfo(Variant::STRING_NAME, "from"), PropertyInfo(Variant::STRING_NAME, "to")));
}
