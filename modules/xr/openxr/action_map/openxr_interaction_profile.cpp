/**************************************************************************/
/*  openxr_interaction_profile.cpp                                        */

#include "openxr_interaction_profile.h"

#include "openxr_interaction_profile_metadata.h"

#include "core/object/class_registry.h"

void OpenXRIPBinding::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_action", "action"), &OpenXRIPBinding::set_action);
	ClassRegistry::bind_method(D_METHOD("get_action"), &OpenXRIPBinding::get_action);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "action", PROPERTY_HINT_RESOURCE_TYPE, OpenXRAction::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT), "set_action", "get_action");

	ClassRegistry::bind_method(D_METHOD("set_binding_path", "binding_path"), &OpenXRIPBinding::set_binding_path);
	ClassRegistry::bind_method(D_METHOD("get_binding_path"), &OpenXRIPBinding::get_binding_path);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "binding_path"), "set_binding_path", "get_binding_path");

	ClassRegistry::bind_method(D_METHOD("get_binding_modifier_count"), &OpenXRIPBinding::get_binding_modifier_count);
	ClassRegistry::bind_method(D_METHOD("get_binding_modifier", "index"), &OpenXRIPBinding::get_binding_modifier);
	ClassRegistry::bind_method(D_METHOD("set_binding_modifiers", "binding_modifiers"), &OpenXRIPBinding::set_binding_modifiers);
	ClassRegistry::bind_method(D_METHOD("get_binding_modifiers"), &OpenXRIPBinding::get_binding_modifiers);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "binding_modifiers", PROPERTY_HINT_RESOURCE_TYPE, OpenXRActionBindingModifier::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR), "set_binding_modifiers", "get_binding_modifiers");
}

Ref<OpenXRIPBinding> OpenXRIPBinding::new_binding(const Ref<OpenXRAction> &in_action_arg, const String &in_binding_path) {
	// This is a helper function to help build our default action sets

	Ref<OpenXRIPBinding> binding;
	binding.instantiate();
	binding->set_action(in_action_arg);
	binding->set_binding_path(in_binding_path);

	return binding;
}

void OpenXRIPBinding::set_action(const Ref<OpenXRAction> &in_action_arg) {
	action = in_action_arg;
	emit_changed();
}

Ref<OpenXRAction> OpenXRIPBinding::get_action() const {
	return action;
}

void OpenXRIPBinding::set_binding_path(const String &in_path) {
	OpenXRInteractionProfileMetadata *pmd = OpenXRInteractionProfileMetadata::get_singleton();
	if (pmd) {
		binding_path = pmd->check_path_name(in_path);
	} else {
		// OpenXR not enabled, ignore checks.
		binding_path = in_path;
	}

	emit_changed();
}

String OpenXRIPBinding::get_binding_path() const {
	return binding_path;
}

int OpenXRIPBinding::get_binding_modifier_count() const {
	return binding_modifiers.size();
}

Ref<OpenXRActionBindingModifier> OpenXRIPBinding::get_binding_modifier(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, binding_modifiers.size(), nullptr);

	return binding_modifiers[in_index];
}

void OpenXRIPBinding::clear_binding_modifiers() {
	// Binding modifiers held within our interaction profile set should be released and destroyed but just in case they are still used some where else.
	if (binding_modifiers.is_empty()) {
		return;
	}

	for (int i = 0; i < binding_modifiers.size(); i++) {
		Ref<OpenXRActionBindingModifier> binding_modifier = binding_modifiers[i];
		binding_modifier->ip_binding = nullptr;
	}
	binding_modifiers.clear();
	emit_changed();
}

void OpenXRIPBinding::set_binding_modifiers(const Array &in_binding_modifiers) {
	clear_binding_modifiers();

	// Any binding modifier not retained in in_binding_modifiers should be freed automatically, those held within our Array will have be relinked to our interaction profile.
	for (int i = 0; i < in_binding_modifiers.size(); i++) {
		// Add them anew so we verify our binding modifier pointer.
		add_binding_modifier(in_binding_modifiers[i]);
	}
}

Array OpenXRIPBinding::get_binding_modifiers() const {
	Array ret;
	for (const Ref<OpenXRActionBindingModifier> &binding_modifier : binding_modifiers) {
		ret.push_back(binding_modifier);
	}
	return ret;
}

void OpenXRIPBinding::add_binding_modifier(const Ref<OpenXRActionBindingModifier> &in_binding_modifier) {
	RETURN_IF(in_binding_modifier.is_null());

	if (!binding_modifiers.has(in_binding_modifier)) {
		if (in_binding_modifier->ip_binding && in_binding_modifier->ip_binding != this) {
			// Binding modifier should only relate to our binding.
			in_binding_modifier->ip_binding->remove_binding_modifier(in_binding_modifier);
		}

		in_binding_modifier->ip_binding = this;
		binding_modifiers.push_back(in_binding_modifier);
		emit_changed();
	}
}

void OpenXRIPBinding::remove_binding_modifier(const Ref<OpenXRActionBindingModifier> &in_binding_modifier) {
	int idx = binding_modifiers.find(in_binding_modifier);
	if (idx != -1) {
		binding_modifiers.remove_at(idx);

		RETURN_IF_MSG(in_binding_modifier->ip_binding != this, "Removing binding modifier that belongs to this binding but had incorrect binding pointer."); // This should never happen!
		in_binding_modifier->ip_binding = nullptr;

		emit_changed();
	}
}

OpenXRIPBinding::~OpenXRIPBinding() {
	action.unref();
}

void OpenXRInteractionProfile::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_interaction_profile_path", "interaction_profile_path"), &OpenXRInteractionProfile::set_interaction_profile_path);
	ClassRegistry::bind_method(D_METHOD("get_interaction_profile_path"), &OpenXRInteractionProfile::get_interaction_profile_path);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "interaction_profile_path"), "set_interaction_profile_path", "get_interaction_profile_path");

	ClassRegistry::bind_method(D_METHOD("get_binding_count"), &OpenXRInteractionProfile::get_binding_count);
	ClassRegistry::bind_method(D_METHOD("get_binding", "index"), &OpenXRInteractionProfile::get_binding);
	ClassRegistry::bind_method(D_METHOD("set_bindings", "bindings"), &OpenXRInteractionProfile::set_bindings);
	ClassRegistry::bind_method(D_METHOD("get_bindings"), &OpenXRInteractionProfile::get_bindings);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "bindings", PROPERTY_HINT_RESOURCE_TYPE, OpenXRIPBinding::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR), "set_bindings", "get_bindings");

	ClassRegistry::bind_method(D_METHOD("get_binding_modifier_count"), &OpenXRInteractionProfile::get_binding_modifier_count);
	ClassRegistry::bind_method(D_METHOD("get_binding_modifier", "index"), &OpenXRInteractionProfile::get_binding_modifier);
	ClassRegistry::bind_method(D_METHOD("set_binding_modifiers", "binding_modifiers"), &OpenXRInteractionProfile::set_binding_modifiers);
	ClassRegistry::bind_method(D_METHOD("get_binding_modifiers"), &OpenXRInteractionProfile::get_binding_modifiers);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "binding_modifiers", PROPERTY_HINT_RESOURCE_TYPE, OpenXRIPBindingModifier::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR), "set_binding_modifiers", "get_binding_modifiers");
}

Ref<OpenXRInteractionProfile> OpenXRInteractionProfile::new_profile(const char *in_input_profile_path) {
	Ref<OpenXRInteractionProfile> profile;
	profile.instantiate();
	profile->set_interaction_profile_path(String(in_input_profile_path));

	return profile;
}

void OpenXRInteractionProfile::set_interaction_profile_path(const String &in_input_profile_path) {
	OpenXRInteractionProfileMetadata *pmd = OpenXRInteractionProfileMetadata::get_singleton();
	if (pmd) {
		interaction_profile_path = pmd->check_profile_name(in_input_profile_path);
	} else {
		// OpenXR not enabled, ignore checks.
		interaction_profile_path = in_input_profile_path;
	}
	emit_changed();
}

String OpenXRInteractionProfile::get_interaction_profile_path() const {
	return interaction_profile_path;
}

int OpenXRInteractionProfile::get_binding_count() const {
	return bindings.size();
}

Ref<OpenXRIPBinding> OpenXRInteractionProfile::get_binding(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, bindings.size(), Ref<OpenXRIPBinding>());

	return bindings[in_index];
}

void OpenXRInteractionProfile::set_bindings(const Array &in_bindings) {
	bindings.clear();

	for (Ref<OpenXRIPBinding> binding : in_bindings) {
		String binding_path = binding->get_binding_path();
		if (binding_path.find_char(',') >= 0) {
			// Convert old binding approach to new...
			add_new_binding(binding->get_action(), binding_path);
		} else {
			add_binding(binding);
		}
	}

	emit_changed();
}

Array OpenXRInteractionProfile::get_bindings() const {
	return bindings;
}

Ref<OpenXRIPBinding> OpenXRInteractionProfile::find_binding(const Ref<OpenXRAction> &in_action_arg, const String &in_binding_path) const {
	for (Ref<OpenXRIPBinding> binding : bindings) {
		if (binding->get_action() == in_action_arg && binding->get_binding_path() == in_binding_path) {
			return binding;
		}
	}

	return Ref<OpenXRIPBinding>();
}

Vector<Ref<OpenXRIPBinding>> OpenXRInteractionProfile::get_bindings_for_action(const Ref<OpenXRAction> &in_action_arg) const {
	Vector<Ref<OpenXRIPBinding>> ret_bindings;

	for (Ref<OpenXRIPBinding> binding : bindings) {
		if (binding->get_action() == in_action_arg) {
			ret_bindings.push_back(binding);
		}
	}

	return ret_bindings;
}

void OpenXRInteractionProfile::add_binding(const Ref<OpenXRIPBinding> &in_binding) {
	RETURN_IF(in_binding.is_null());

	if (!bindings.has(in_binding)) {
		RETURN_IF_MSG(find_binding(in_binding->get_action(), in_binding->get_binding_path()).is_valid(), "There is already a binding for this action and binding path in this interaction profile.");

		bindings.push_back(in_binding);
		emit_changed();
	}
}

void OpenXRInteractionProfile::remove_binding(const Ref<OpenXRIPBinding> &in_binding) {
	int idx = bindings.find(in_binding);
	if (idx != -1) {
		bindings.remove_at(idx);
		emit_changed();
	}
}

void OpenXRInteractionProfile::add_new_binding(const Ref<OpenXRAction> &in_action_arg, const String &in_paths) {
	// This is a helper function to help build our default action sets

	PackedStringArray paths = in_paths.split(",", false);

	for (const String &path : paths) {
		Ref<OpenXRIPBinding> binding = OpenXRIPBinding::new_binding(in_action_arg, path);
		add_binding(binding);
	}
}

void OpenXRInteractionProfile::remove_binding_for_action(const Ref<OpenXRAction> &in_action_arg) {
	for (int i = bindings.size() - 1; i >= 0; i--) {
		Ref<OpenXRIPBinding> binding = bindings[i];
		if (binding->get_action() == in_action_arg) {
			remove_binding(binding);
		}
	}
}

bool OpenXRInteractionProfile::has_binding_for_action(const Ref<OpenXRAction> &in_action_arg) {
	for (int i = bindings.size() - 1; i >= 0; i--) {
		Ref<OpenXRIPBinding> binding = bindings[i];
		if (binding->get_action() == in_action_arg) {
			return true;
		}
	}

	return false;
}

int OpenXRInteractionProfile::get_binding_modifier_count() const {
	return binding_modifiers.size();
}

Ref<OpenXRIPBindingModifier> OpenXRInteractionProfile::get_binding_modifier(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, binding_modifiers.size(), nullptr);

	return binding_modifiers[in_index];
}

void OpenXRInteractionProfile::clear_binding_modifiers() {
	// Binding modifiers held within our interaction profile set should be released and destroyed but just in case they are still used some where else.
	if (binding_modifiers.is_empty()) {
		return;
	}

	for (int i = 0; i < binding_modifiers.size(); i++) {
		Ref<OpenXRIPBindingModifier> binding_modifier = binding_modifiers[i];
		binding_modifier->interaction_profile = nullptr;
	}
	binding_modifiers.clear();
	emit_changed();
}

void OpenXRInteractionProfile::set_binding_modifiers(const Array &in_binding_modifiers) {
	clear_binding_modifiers();

	// Any binding modifier not retained in in_binding_modifiers should be freed automatically, those held within our Array will have be relinked to our interaction profile.
	for (int i = 0; i < in_binding_modifiers.size(); i++) {
		// Add them anew so we verify our binding modifier pointer.
		add_binding_modifier(in_binding_modifiers[i]);
	}
}

Array OpenXRInteractionProfile::get_binding_modifiers() const {
	Array ret;
	for (const Ref<OpenXRIPBindingModifier> &binding_modifier : binding_modifiers) {
		ret.push_back(binding_modifier);
	}
	return ret;
}

void OpenXRInteractionProfile::add_binding_modifier(const Ref<OpenXRIPBindingModifier> &in_binding_modifier) {
	RETURN_IF(in_binding_modifier.is_null());

	if (!binding_modifiers.has(in_binding_modifier)) {
		if (in_binding_modifier->interaction_profile && in_binding_modifier->interaction_profile != this) {
			// Binding modifier should only relate to our interaction profile.
			in_binding_modifier->interaction_profile->remove_binding_modifier(in_binding_modifier);
		}

		in_binding_modifier->interaction_profile = this;
		binding_modifiers.push_back(in_binding_modifier);
		emit_changed();
	}
}

void OpenXRInteractionProfile::remove_binding_modifier(const Ref<OpenXRIPBindingModifier> &in_binding_modifier) {
	int idx = binding_modifiers.find(in_binding_modifier);
	if (idx != -1) {
		binding_modifiers.remove_at(idx);

		RETURN_IF_MSG(in_binding_modifier->interaction_profile != this, "Removing binding modifier that belongs to this interaction profile but had incorrect interaction profile pointer."); // This should never happen!
		in_binding_modifier->interaction_profile = nullptr;

		emit_changed();
	}
}

OpenXRInteractionProfile::~OpenXRInteractionProfile() {
	bindings.clear();
	clear_binding_modifiers();
}
