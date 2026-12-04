/**************************************************************************/
/*  openxr_dpad_binding_extension.cpp                                     */

#include "openxr_dpad_binding_extension.h"

#include "../openxr_api.h"

#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

// Implementation for:
// https://registry.khronos.org/OpenXR/specs/1.1/html/xrspec.html#XR_EXT_dpad_binding

///////////////////////////////////////////////////////////////////////////////////////////////////
// OpenXRDPadBindingExtension

OpenXRDPadBindingExtension *OpenXRDPadBindingExtension::singleton = nullptr;

OpenXRDPadBindingExtension *OpenXRDPadBindingExtension::get_singleton() {
	return singleton;
}

OpenXRDPadBindingExtension::OpenXRDPadBindingExtension() {
	singleton = this;
}

OpenXRDPadBindingExtension::~OpenXRDPadBindingExtension() {
	singleton = nullptr;
}

HashMap<String, bool *> OpenXRDPadBindingExtension::get_requested_extensions(XrVersion in_version_arg) {
	HashMap<String, bool *> request_extensions;

	// Note, we're dependent on the binding modifier extension, this may be requested by multiple extension wrappers.
	request_extensions[XR_KHR_BINDING_MODIFICATION_EXTENSION_NAME] = &binding_modifier_ext;
	request_extensions[XR_EXT_DPAD_BINDING_EXTENSION_NAME] = &dpad_binding_ext;

	return request_extensions;
}

bool OpenXRDPadBindingExtension::is_available() {
	return binding_modifier_ext && dpad_binding_ext;
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// OpenXRDpadBindingModifier

void OpenXRDpadBindingModifier::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_action_set", "action_set"), &OpenXRDpadBindingModifier::set_action_set);
	ClassRegistry::bind_method(D_METHOD("get_action_set"), &OpenXRDpadBindingModifier::get_action_set);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "action_set", PROPERTY_HINT_RESOURCE_TYPE, OpenXRActionSet::get_static_class_name()), "set_action_set", "get_action_set");

	ClassRegistry::bind_method(D_METHOD("set_input_path", "input_path"), &OpenXRDpadBindingModifier::set_input_path);
	ClassRegistry::bind_method(D_METHOD("get_input_path"), &OpenXRDpadBindingModifier::get_input_path);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "input_path", PROPERTY_HINT_TYPE_STRING, "binding_path"), "set_input_path", "get_input_path");

	ClassRegistry::bind_method(D_METHOD("set_threshold", "threshold"), &OpenXRDpadBindingModifier::set_threshold);
	ClassRegistry::bind_method(D_METHOD("get_threshold"), &OpenXRDpadBindingModifier::get_threshold);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "threshold", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), "set_threshold", "get_threshold");

	ClassRegistry::bind_method(D_METHOD("set_threshold_released", "threshold_released"), &OpenXRDpadBindingModifier::set_threshold_released);
	ClassRegistry::bind_method(D_METHOD("get_threshold_released"), &OpenXRDpadBindingModifier::get_threshold_released);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "threshold_released", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), "set_threshold_released", "get_threshold_released");

	ClassRegistry::bind_method(D_METHOD("set_center_region", "center_region"), &OpenXRDpadBindingModifier::set_center_region);
	ClassRegistry::bind_method(D_METHOD("get_center_region"), &OpenXRDpadBindingModifier::get_center_region);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "center_region", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), "set_center_region", "get_center_region");

	ClassRegistry::bind_method(D_METHOD("set_wedge_angle", "wedge_angle"), &OpenXRDpadBindingModifier::set_wedge_angle);
	ClassRegistry::bind_method(D_METHOD("get_wedge_angle"), &OpenXRDpadBindingModifier::get_wedge_angle);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wedge_angle", PROPERTY_HINT_RANGE, "1.0,180.0,0.1,radians_as_degrees"), "set_wedge_angle", "get_wedge_angle");

	ClassRegistry::bind_method(D_METHOD("set_is_sticky", "is_sticky"), &OpenXRDpadBindingModifier::set_is_sticky);
	ClassRegistry::bind_method(D_METHOD("get_is_sticky"), &OpenXRDpadBindingModifier::get_is_sticky);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "is_sticky"), "set_is_sticky", "get_is_sticky");

	ClassRegistry::bind_method(D_METHOD("set_on_haptic", "haptic"), &OpenXRDpadBindingModifier::set_on_haptic);
	ClassRegistry::bind_method(D_METHOD("get_on_haptic"), &OpenXRDpadBindingModifier::get_on_haptic);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "on_haptic", PROPERTY_HINT_RESOURCE_TYPE, OpenXRHapticBase::get_static_class_name()), "set_on_haptic", "get_on_haptic");

	ClassRegistry::bind_method(D_METHOD("set_off_haptic", "haptic"), &OpenXRDpadBindingModifier::set_off_haptic);
	ClassRegistry::bind_method(D_METHOD("get_off_haptic"), &OpenXRDpadBindingModifier::get_off_haptic);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "off_haptic", PROPERTY_HINT_RESOURCE_TYPE, OpenXRHapticBase::get_static_class_name()), "set_off_haptic", "get_off_haptic");
}

OpenXRDpadBindingModifier::OpenXRDpadBindingModifier() {
	RETURN_IF(dpad_bindings_data.resize_initialized(sizeof(XrInteractionProfileDpadBindingEXT)) != OK);
	dpad_bindings = (XrInteractionProfileDpadBindingEXT *)dpad_bindings_data.ptrw();

	dpad_bindings->type = XR_TYPE_INTERACTION_PROFILE_DPAD_BINDING_EXT;
	dpad_bindings->next = nullptr;

	dpad_bindings->forceThreshold = 0.6;
	dpad_bindings->forceThresholdReleased = 0.4;
	dpad_bindings->centerRegion = 0.1;
	dpad_bindings->wedgeAngle = Math::deg_to_rad(90.0);
	dpad_bindings->isSticky = false;
}

void OpenXRDpadBindingModifier::set_action_set(const Ref<OpenXRActionSet> &in_action_set) {
	action_set = in_action_set;
}

Ref<OpenXRActionSet> OpenXRDpadBindingModifier::get_action_set() const {
	return action_set;
}

void OpenXRDpadBindingModifier::set_input_path(const String &in_input_path) {
	input_path = in_input_path;
	emit_changed();
}

String OpenXRDpadBindingModifier::get_input_path() const {
	return input_path;
}

void OpenXRDpadBindingModifier::set_threshold(float in_threshold) {
	RETURN_IF_NULL(dpad_bindings);
	RETURN_IF(in_threshold < 0.0 || in_threshold > 1.0);

	dpad_bindings->forceThreshold = in_threshold;
	emit_changed();
}

float OpenXRDpadBindingModifier::get_threshold() const {
	RETURN_VALUE_IF_NULL(dpad_bindings, 0.0);
	return dpad_bindings->forceThreshold;
}

void OpenXRDpadBindingModifier::set_threshold_released(float in_threshold) {
	RETURN_IF_NULL(dpad_bindings);
	RETURN_IF(in_threshold < 0.0 || in_threshold > 1.0);

	dpad_bindings->forceThresholdReleased = in_threshold;
	emit_changed();
}

float OpenXRDpadBindingModifier::get_threshold_released() const {
	RETURN_VALUE_IF_NULL(dpad_bindings, 0.0);
	return dpad_bindings->forceThresholdReleased;
}

void OpenXRDpadBindingModifier::set_center_region(float in_center_region) {
	RETURN_IF_NULL(dpad_bindings);
	RETURN_IF(in_center_region < 0.0 || in_center_region > 1.0);

	dpad_bindings->centerRegion = in_center_region;
	emit_changed();
}

float OpenXRDpadBindingModifier::get_center_region() const {
	RETURN_VALUE_IF_NULL(dpad_bindings, 0.0);
	return dpad_bindings->centerRegion;
}

void OpenXRDpadBindingModifier::set_wedge_angle(float in_wedge_angle) {
	RETURN_IF_NULL(dpad_bindings);
	dpad_bindings->wedgeAngle = in_wedge_angle;
	emit_changed();
}

float OpenXRDpadBindingModifier::get_wedge_angle() const {
	RETURN_VALUE_IF_NULL(dpad_bindings, 0.0);
	return dpad_bindings->wedgeAngle;
}

void OpenXRDpadBindingModifier::set_wedge_angle_deg(float in_wedge_angle) {
	RETURN_IF_NULL(dpad_bindings);
	dpad_bindings->wedgeAngle = Math::deg_to_rad(in_wedge_angle);
	emit_changed();
}

float OpenXRDpadBindingModifier::get_wedge_angle_deg() const {
	RETURN_VALUE_IF_NULL(dpad_bindings, 0.0);
	return Math::rad_to_deg(dpad_bindings->wedgeAngle);
}

void OpenXRDpadBindingModifier::set_is_sticky(bool in_sticky) {
	RETURN_IF_NULL(dpad_bindings);
	dpad_bindings->isSticky = in_sticky;
	emit_changed();
}

bool OpenXRDpadBindingModifier::get_is_sticky() const {
	RETURN_VALUE_IF_NULL(dpad_bindings, false);
	return dpad_bindings->isSticky;
}

void OpenXRDpadBindingModifier::set_on_haptic(const Ref<OpenXRHapticBase> &in_haptic) {
	on_haptic = in_haptic;
	emit_changed();
}

Ref<OpenXRHapticBase> OpenXRDpadBindingModifier::get_on_haptic() const {
	return on_haptic;
}

void OpenXRDpadBindingModifier::set_off_haptic(const Ref<OpenXRHapticBase> &in_haptic) {
	off_haptic = in_haptic;
	emit_changed();
}

Ref<OpenXRHapticBase> OpenXRDpadBindingModifier::get_off_haptic() const {
	return off_haptic;
}

PackedByteArray OpenXRDpadBindingModifier::get_ip_modification() {
	RETURN_VALUE_IF_NULL(dpad_bindings, PackedByteArray());

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_VALUE_IF_NULL(openxr_api, PackedByteArray());

	OpenXRDPadBindingExtension *dpad_binding_ext = OpenXRDPadBindingExtension::get_singleton();
	if (!dpad_binding_ext || !dpad_binding_ext->is_available()) {
		// Extension not enabled!
		PRINT_WARNING("DPad binding extension is not enabled or available.");
		return PackedByteArray();
	}

	dpad_bindings->binding = openxr_api->get_xr_path(input_path);
	RETURN_VALUE_IF(dpad_bindings->binding == XR_NULL_PATH, PackedByteArray());

	// Get our action set
	RETURN_VALUE_IF(action_set.is_null(), PackedByteArray());
	RID action_set_rid = openxr_api->find_action_set(action_set->get_name());
	RETURN_VALUE_IF(!action_set_rid.is_valid(), PackedByteArray());
	dpad_bindings->actionSet = openxr_api->action_set_get_handle(action_set_rid);

	// These are set already:
	// - forceThreshold
	// - forceThresholdReleased
	// - centerRegion
	// - wedgeAngle
	// - isSticky

	if (on_haptic.is_valid()) {
		dpad_bindings->onHaptic = on_haptic->get_xr_structure();
	} else {
		dpad_bindings->onHaptic = nullptr;
	}

	if (off_haptic.is_valid()) {
		dpad_bindings->offHaptic = off_haptic->get_xr_structure();
	} else {
		dpad_bindings->offHaptic = nullptr;
	}

	return dpad_bindings_data;
}
