/**************************************************************************/
/*  openxr_action.cpp                                                     */

#include "openxr_action.h"

#include "openxr_action_set.h"

#include "core/object/class_registry.h"

void OpenXRAction::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_localized_name", "localized_name"), &OpenXRAction::set_localized_name);
	ClassRegistry::bind_method(D_METHOD("get_localized_name"), &OpenXRAction::get_localized_name);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "localized_name"), "set_localized_name", "get_localized_name");

	ClassRegistry::bind_method(D_METHOD("set_action_type", "action_type"), &OpenXRAction::set_action_type);
	ClassRegistry::bind_method(D_METHOD("get_action_type"), &OpenXRAction::get_action_type);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "action_type", PROPERTY_HINT_ENUM, "bool,float,vector2,pose"), "set_action_type", "get_action_type");

	ClassRegistry::bind_method(D_METHOD("set_toplevel_paths", "toplevel_paths"), &OpenXRAction::set_toplevel_paths);
	ClassRegistry::bind_method(D_METHOD("get_toplevel_paths"), &OpenXRAction::get_toplevel_paths);
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "toplevel_paths"), "set_toplevel_paths", "get_toplevel_paths");

	BIND_ENUM_VALUE(OPENXR_ACTION_BOOL);
	BIND_ENUM_VALUE(OPENXR_ACTION_FLOAT);
	BIND_ENUM_VALUE(OPENXR_ACTION_VECTOR2);
	BIND_ENUM_VALUE(OPENXR_ACTION_POSE);
}

Ref<OpenXRAction> OpenXRAction::new_action(const char *in_name_arg, const char *in_localized_name, const ActionType in_action_type, const char *in_toplevel_paths) {
	// This is a helper function to help build our default action sets

	Ref<OpenXRAction> action;
	action.instantiate();
	action->set_name(String(in_name_arg));
	action->set_localized_name(String(in_localized_name));
	action->set_action_type(in_action_type);
	action->parse_toplevel_paths(String(in_toplevel_paths));

	return action;
}

String OpenXRAction::get_name_with_set() const {
	String action_name = get_name();

	if (action_set != nullptr) {
		action_name = action_set->get_name() + "/" + action_name;
	}

	return action_name;
}

void OpenXRAction::set_localized_name(const String &in_localized_name) {
	localized_name = in_localized_name;
	emit_changed();
}

String OpenXRAction::get_localized_name() const {
	return localized_name;
}

void OpenXRAction::set_action_type(const OpenXRAction::ActionType in_action_type) {
	action_type = in_action_type;
	emit_changed();
}

OpenXRAction::ActionType OpenXRAction::get_action_type() const {
	return action_type;
}

void OpenXRAction::set_toplevel_paths(const PackedStringArray in_toplevel_paths) {
	toplevel_paths = in_toplevel_paths;
	emit_changed();
}

PackedStringArray OpenXRAction::get_toplevel_paths() const {
	return toplevel_paths;
}

void OpenXRAction::add_toplevel_path(const String &in_toplevel_path) {
	if (!toplevel_paths.has(in_toplevel_path)) {
		toplevel_paths.push_back(in_toplevel_path);
		emit_changed();
	}
}

void OpenXRAction::rem_toplevel_path(const String &in_toplevel_path) {
	if (toplevel_paths.has(in_toplevel_path)) {
		toplevel_paths.erase(in_toplevel_path);
		emit_changed();
	}
}

void OpenXRAction::parse_toplevel_paths(const String &in_toplevel_paths) {
	toplevel_paths = in_toplevel_paths.split(",", false);
	emit_changed();
}
