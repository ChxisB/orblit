/**************************************************************************/
/*  openxr_action_set.h                                                   */

#pragma once

#include "openxr_action.h"

#include "core/io/resource.h"

class OpenXRActionSet : public Resource {
	ORBLIT_CLASS(OpenXRActionSet, Resource);

private:
	String localized_name;
	int priority = 0;

	Array actions;
	void clear_actions();

protected:
	static void register_members();

public:
	static Ref<OpenXRActionSet> new_action_set(const char *in_name_arg, const char *in_localized_name, const int in_priority = 0); // Helper function for adding and setting up an action set

	void set_localized_name(const String &in_localized_name); // Set the localized name of this action set
	String get_localized_name() const; // Get the localized name of this action set

	void set_priority(const int in_priority); // Set the priority of this action set
	int get_priority() const; // Get the priority of this action set

	int get_action_count() const; // Retrieve the number of actions in our action set
	void set_actions(const Array &in_actions); // Set our actions using an array of actions (for loading a resource)
	Array get_actions() const; // Get our actions as an array (for saving a resource)

	Ref<OpenXRAction> get_action(const String &in_name_arg) const; // Retrieve an action by name
	void add_action(const Ref<OpenXRAction> &in_action_arg); // Add a new action to our action set
	void remove_action(const Ref<OpenXRAction> &in_action_arg); // remove a action from our action set

	Ref<OpenXRAction> add_new_action(const char *in_name_arg, const char *in_localized_name, const OpenXRAction::ActionType in_action_type, const char *in_toplevel_paths); // Helper function for adding and setting up an action

	// TODO add validation to display in the interface that checks if we have duplicate action names within our action set

	~OpenXRActionSet();
};
