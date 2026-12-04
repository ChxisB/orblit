/**************************************************************************/
/*  openxr_action.h                                                       */

#pragma once

#include "core/io/resource.h"

class OpenXRActionSet;

class OpenXRAction : public Resource {
	ORBLIT_CLASS(OpenXRAction, Resource);

public:
	enum ActionType {
		OPENXR_ACTION_BOOL,
		OPENXR_ACTION_FLOAT,
		OPENXR_ACTION_VECTOR2,
		OPENXR_ACTION_POSE,
		OPENXR_ACTION_HAPTIC,
		OPENXR_ACTION_MAX
	};

private:
	String localized_name;
	ActionType action_type = OPENXR_ACTION_FLOAT;

	PackedStringArray toplevel_paths;

protected:
	friend class OpenXRActionSet;

	OpenXRActionSet *action_set = nullptr; // action belongs to this action set.

	static void register_members();

public:
	static Ref<OpenXRAction> new_action(const char *in_name_arg, const char *in_localized_name, const ActionType in_action_type, const char *in_toplevel_paths); // Helper function to add and configure an action
	OpenXRActionSet *get_action_set() const { return action_set; } // Get the action set this action belongs to

	String get_name_with_set() const; // Retrieve the name of this action as <action_set>/<action>

	void set_localized_name(const String &in_localized_name); // Set the localized name of this action
	String get_localized_name() const; // Get the localized name of this action

	void set_action_type(const ActionType in_action_type); // Set the type of this action
	ActionType get_action_type() const; // Get the type of this action

	void set_toplevel_paths(const PackedStringArray in_toplevel_paths); // Set the toplevel paths of this action
	PackedStringArray get_toplevel_paths() const; // Get the toplevel paths of this action

	void add_toplevel_path(const String &in_toplevel_path); // Add a top level path to this action
	void rem_toplevel_path(const String &in_toplevel_path); // Remove a toplevel path from this action

	void parse_toplevel_paths(const String &in_toplevel_paths); // Parse and set the top level paths from a comma separated string
};

DECLARE_VARIANT_ENUM(OpenXRAction::ActionType);
