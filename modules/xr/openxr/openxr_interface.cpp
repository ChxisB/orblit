/**************************************************************************/
/*  openxr_interface.cpp                                                  */

#include "openxr_interface.h"

#include "action_map/openxr_action_map.h"
#include "extensions/openxr_eye_gaze_interaction.h"
#include "extensions/openxr_hand_interaction_extension.h"
#include "extensions/openxr_performance_settings_extension.h"
#include "extensions/openxr_user_presence_extension.h"

#include "core/config/engine.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system_types.h"

#include <openxr/openxr.h>

void OpenXRInterface::register_members() {
	// lifecycle signals
	ADD_SIGNAL(MethodInfo("session_begun"));
	ADD_SIGNAL(MethodInfo("session_stopping"));
	ADD_SIGNAL(MethodInfo("session_synchronized"));
	ADD_SIGNAL(MethodInfo("session_focussed"));
	ADD_SIGNAL(MethodInfo("session_visible"));
	ADD_SIGNAL(MethodInfo("session_loss_pending"));
	ADD_SIGNAL(MethodInfo("instance_exiting"));
	ADD_SIGNAL(MethodInfo("pose_recentered"));
	ADD_SIGNAL(MethodInfo("refresh_rate_changed", PropertyInfo(Variant::FLOAT, "refresh_rate")));

	ADD_SIGNAL(MethodInfo("cpu_level_changed", PropertyInfo(Variant::INT, "sub_domain"), PropertyInfo(Variant::INT, "from_level"), PropertyInfo(Variant::INT, "to_level")));
	ADD_SIGNAL(MethodInfo("gpu_level_changed", PropertyInfo(Variant::INT, "sub_domain"), PropertyInfo(Variant::INT, "from_level"), PropertyInfo(Variant::INT, "to_level")));

	// State
	ClassRegistry::bind_method(D_METHOD("get_session_state"), &OpenXRInterface::get_session_state);

	// User presence
	ADD_SIGNAL(MethodInfo("user_presence_changed", PropertyInfo(Variant::BOOL, "is_user_present")));

	ClassRegistry::bind_method(D_METHOD("is_user_presence_supported"), &OpenXRInterface::is_user_presence_supported);
	ClassRegistry::bind_method(D_METHOD("is_user_present"), &OpenXRInterface::is_user_present);

	// View configuration
	ClassRegistry::bind_method(D_METHOD("get_active_view_configuration"), &OpenXRInterface::get_active_view_configuration);

	// Display refresh rate
	ClassRegistry::bind_method(D_METHOD("get_display_refresh_rate"), &OpenXRInterface::get_display_refresh_rate);
	ClassRegistry::bind_method(D_METHOD("set_display_refresh_rate", "refresh_rate"), &OpenXRInterface::set_display_refresh_rate);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "display_refresh_rate"), "set_display_refresh_rate", "get_display_refresh_rate");

	ClassRegistry::bind_method(D_METHOD("get_recommended_target_size"), &OpenXRInterface::get_recommended_target_size);

	// Render Target size multiplier
	ClassRegistry::bind_method(D_METHOD("get_render_target_size_multiplier"), &OpenXRInterface::get_render_target_size_multiplier);
	ClassRegistry::bind_method(D_METHOD("set_render_target_size_multiplier", "multiplier"), &OpenXRInterface::set_render_target_size_multiplier);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "render_target_size_multiplier"), "set_render_target_size_multiplier", "get_render_target_size_multiplier");

	// Foveation level
	ClassRegistry::bind_method(D_METHOD("is_foveation_supported"), &OpenXRInterface::is_foveation_supported);

	ClassRegistry::bind_method(D_METHOD("get_foveation_level"), &OpenXRInterface::get_foveation_level);
	ClassRegistry::bind_method(D_METHOD("set_foveation_level", "foveation_level"), &OpenXRInterface::set_foveation_level);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "foveation_level"), "set_foveation_level", "get_foveation_level");

	ClassRegistry::bind_method(D_METHOD("get_foveation_dynamic"), &OpenXRInterface::get_foveation_dynamic);
	ClassRegistry::bind_method(D_METHOD("set_foveation_dynamic", "foveation_dynamic"), &OpenXRInterface::set_foveation_dynamic);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "foveation_dynamic"), "set_foveation_dynamic", "get_foveation_dynamic");

	ClassRegistry::bind_method(D_METHOD("get_foveation_with_subsampled_images"), &OpenXRInterface::get_foveation_with_subsampled_images);
	ClassRegistry::bind_method(D_METHOD("set_foveation_with_subsampled_images", "enabled"), &OpenXRInterface::set_foveation_with_subsampled_images);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "foveation_with_subsampled_images"), "set_foveation_with_subsampled_images", "get_foveation_with_subsampled_images");

	// Action sets
	ClassRegistry::bind_method(D_METHOD("is_action_set_active", "name"), &OpenXRInterface::is_action_set_active);
	ClassRegistry::bind_method(D_METHOD("set_action_set_active", "name", "active"), &OpenXRInterface::set_action_set_active);
	ClassRegistry::bind_method(D_METHOD("get_action_sets"), &OpenXRInterface::get_action_sets);

	// Refresh rates
	ClassRegistry::bind_method(D_METHOD("get_available_display_refresh_rates"), &OpenXRInterface::get_available_display_refresh_rates);

	// Hand tracking.
	ClassRegistry::bind_method(D_METHOD("set_motion_range", "hand", "motion_range"), &OpenXRInterface::set_motion_range);
	ClassRegistry::bind_method(D_METHOD("get_motion_range", "hand"), &OpenXRInterface::get_motion_range);

	ClassRegistry::bind_method(D_METHOD("is_hand_tracking_supported"), &OpenXRInterface::is_hand_tracking_supported);
	ClassRegistry::bind_method(D_METHOD("is_hand_interaction_supported"), &OpenXRInterface::is_hand_interaction_supported);
	ClassRegistry::bind_method(D_METHOD("is_eye_gaze_interaction_supported"), &OpenXRInterface::is_eye_gaze_interaction_supported);

	// VRS
	ClassRegistry::bind_method(D_METHOD("get_vrs_min_radius"), &OpenXRInterface::get_vrs_min_radius);
	ClassRegistry::bind_method(D_METHOD("set_vrs_min_radius", "radius"), &OpenXRInterface::set_vrs_min_radius);
	ClassRegistry::bind_method(D_METHOD("get_vrs_strength"), &OpenXRInterface::get_vrs_strength);
	ClassRegistry::bind_method(D_METHOD("set_vrs_strength", "strength"), &OpenXRInterface::set_vrs_strength);

	// Performance settings.
	ClassRegistry::bind_method(D_METHOD("set_cpu_level", "level"), &OpenXRInterface::set_cpu_level);
	ClassRegistry::bind_method(D_METHOD("set_gpu_level", "level"), &OpenXRInterface::set_gpu_level);

	ADD_GROUP("Vulkan VRS", "vrs_");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "vrs_min_radius", PROPERTY_HINT_RANGE, "1.0,100.0,1.0"), "set_vrs_min_radius", "get_vrs_min_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "vrs_strength", PROPERTY_HINT_RANGE, "0.1,10.0,0.1"), "set_vrs_strength", "get_vrs_strength");

	BIND_ENUM_VALUE(SESSION_STATE_UNKNOWN);
	BIND_ENUM_VALUE(SESSION_STATE_IDLE);
	BIND_ENUM_VALUE(SESSION_STATE_READY);
	BIND_ENUM_VALUE(SESSION_STATE_SYNCHRONIZED);
	BIND_ENUM_VALUE(SESSION_STATE_VISIBLE);
	BIND_ENUM_VALUE(SESSION_STATE_FOCUSED);
	BIND_ENUM_VALUE(SESSION_STATE_STOPPING);
	BIND_ENUM_VALUE(SESSION_STATE_LOSS_PENDING);
	BIND_ENUM_VALUE(SESSION_STATE_EXITING);

	BIND_ENUM_VALUE(VIEW_CONFIGURATION_MONO);
	BIND_ENUM_VALUE(VIEW_CONFIGURATION_STEREO);
	BIND_ENUM_VALUE(VIEW_CONFIGURATION_STEREO_WITH_INSET);
	BIND_ENUM_VALUE(VIEW_CONFIGURATION_UNSET);
	BIND_ENUM_VALUE(VIEW_CONFIGURATION_UNKNOWN);

	BIND_ENUM_VALUE(HAND_LEFT);
	BIND_ENUM_VALUE(HAND_RIGHT);
	BIND_ENUM_VALUE(HAND_MAX);

	BIND_ENUM_VALUE(HAND_MOTION_RANGE_UNOBSTRUCTED);
	BIND_ENUM_VALUE(HAND_MOTION_RANGE_CONFORM_TO_CONTROLLER);
	BIND_ENUM_VALUE(HAND_MOTION_RANGE_MAX);

	BIND_ENUM_VALUE(PERF_SETTINGS_LEVEL_POWER_SAVINGS);
	BIND_ENUM_VALUE(PERF_SETTINGS_LEVEL_SUSTAINED_LOW);
	BIND_ENUM_VALUE(PERF_SETTINGS_LEVEL_SUSTAINED_HIGH);
	BIND_ENUM_VALUE(PERF_SETTINGS_LEVEL_BOOST);

	BIND_ENUM_VALUE(PERF_SETTINGS_SUB_DOMAIN_COMPOSITING);
	BIND_ENUM_VALUE(PERF_SETTINGS_SUB_DOMAIN_RENDERING);
	BIND_ENUM_VALUE(PERF_SETTINGS_SUB_DOMAIN_THERMAL);

	BIND_ENUM_VALUE(PERF_SETTINGS_NOTIF_LEVEL_NORMAL);
	BIND_ENUM_VALUE(PERF_SETTINGS_NOTIF_LEVEL_WARNING);
	BIND_ENUM_VALUE(PERF_SETTINGS_NOTIF_LEVEL_IMPAIRED);
}

StringName OpenXRInterface::get_name() const {
	return StringName("OpenXR");
}

uint32_t OpenXRInterface::get_capabilities() const {
	return XRInterface::XR_VR + XRInterface::XR_STEREO;
}

PackedStringArray OpenXRInterface::get_suggested_tracker_names() const {
	// These are hardcoded in OpenXR, note that they will only be available if added to our action map

	PackedStringArray arr = {
		"head", // XRPositionalTracker for the users head (Mapped from OpenXR /user/head)
		"left_hand", // XRControllerTracker for the users left hand (Mapped from OpenXR /user/hand/left)
		"right_hand", // XRControllerTracker for the users right hand (Mapped from OpenXR /user/hand/right)
		"/user/hand_tracker/left", // XRHandTracker for the users left hand
		"/user/hand_tracker/right", // XRHandTracker for the users right hand
		"/user/body_tracker", // XRBodyTracker for the users body
		"/user/face_tracker", // XRFaceTracker for the users face
		"/user/treadmill"
	};

	for (OpenXRExtensionWrapper *wrapper : OpenXRAPI::get_singleton()->get_registered_extension_wrappers()) {
		arr.append_array(wrapper->get_suggested_tracker_names());
	}

	return arr;
}

XRInterface::TrackingStatus OpenXRInterface::get_tracking_status() const {
	return tracking_state;
}

void OpenXRInterface::_load_action_map() {
	RETURN_IF_NULL(openxr_api);

	// This may seem a bit duplicitous to a little bit of background info here.
	// OpenXRActionMap (with all its sub resource classes) is a class that allows us to configure and store an action map in.
	// This gives the user the ability to edit the action map in a UI and customize the actions.
	// OpenXR however requires us to submit an action map and it takes over from that point and we can no longer change it.
	// This system does that push and we store the info needed to then work with this action map going forward.

	// Within our openxr device we maintain a number of classes that wrap the relevant OpenXR objects for this.
	// Within OpenXRInterface we have a few internal classes that keep track of what we've created.
	// This allow us to process the relevant actions each frame.

	// just in case clean up
	free_trackers();
	free_interaction_profiles();
	free_action_sets();

	Ref<OpenXRActionMap> action_map;
	if (Engine::get_singleton()->is_editor_hint()) {
#ifdef TOOLS_ENABLED
		action_map.instantiate();
		action_map->create_editor_action_sets();
#endif
	} else {
		String default_tres_name = openxr_api->get_default_action_map_resource_name();

		// Check if we can load our default
		if (ResourceLoader::exists(default_tres_name)) {
			action_map = ResourceLoader::load(default_tres_name);
		}

		// Check if we need to create default action set
		if (action_map.is_null()) {
			action_map.instantiate();
			action_map->create_default_action_sets();
#ifdef TOOLS_ENABLED
			// Save our action sets so our user can
			action_map->set_path(default_tres_name, true);
			ResourceSaver::save(action_map, default_tres_name);
#endif
		}
	}

	// process our action map
	if (action_map.is_valid()) {
		HashMap<Ref<OpenXRAction>, Action *> xr_actions;

		Array action_set_array = action_map->get_action_sets();
		for (int i = 0; i < action_set_array.size(); i++) {
			// Create our action set
			Ref<OpenXRActionSet> xr_action_set = action_set_array[i];
			ActionSet *action_set = create_action_set(xr_action_set->get_name(), xr_action_set->get_localized_name(), xr_action_set->get_priority());
			if (!action_set) {
				continue;
			}

			// Now create our actions for these
			Array actions = xr_action_set->get_actions();
			for (int j = 0; j < actions.size(); j++) {
				Ref<OpenXRAction> xr_action = actions[j];

				PackedStringArray toplevel_paths = xr_action->get_toplevel_paths();
				Vector<Tracker *> trackers_for_action;

				for (int k = 0; k < toplevel_paths.size(); k++) {
					// Only check for our tracker if our path is supported.
					if (openxr_api->is_top_level_path_supported(toplevel_paths[k])) {
						Tracker *tracker = find_tracker(toplevel_paths[k], true);
						if (tracker) {
							trackers_for_action.push_back(tracker);
						}
					}
				}

				// Only add our action if we have at least one valid toplevel path
				if (trackers_for_action.size() > 0) {
					Action *action = create_action(action_set, xr_action->get_name(), xr_action->get_localized_name(), xr_action->get_action_type(), trackers_for_action);
					if (action) {
						// add this to our map for creating our interaction profiles
						xr_actions[xr_action] = action;
					}
				}
			}
		}

		// now do our suggestions
		Array interaction_profile_array = action_map->get_interaction_profiles();
		for (int i = 0; i < interaction_profile_array.size(); i++) {
			Ref<OpenXRInteractionProfile> xr_interaction_profile = interaction_profile_array[i];

			// Note, we can only have one entry per interaction profile so if it already exists we clear it out
			RID ip = openxr_api->interaction_profile_create(xr_interaction_profile->get_interaction_profile_path());
			if (ip.is_valid()) {
				openxr_api->interaction_profile_clear_bindings(ip);

				for (Ref<OpenXRBindingModifier> xr_binding_modifier : xr_interaction_profile->get_binding_modifiers()) {
					PackedByteArray bm = xr_binding_modifier->get_ip_modification();
					if (!bm.is_empty()) {
						openxr_api->interaction_profile_add_modifier(ip, bm);
					}
				}

				Array xr_bindings = xr_interaction_profile->get_bindings();
				for (int j = 0; j < xr_bindings.size(); j++) {
					Ref<OpenXRIPBinding> xr_binding = xr_bindings[j];
					Ref<OpenXRAction> xr_action = xr_binding->get_action();

					Action *action = nullptr;
					if (xr_actions.has(xr_action)) {
						action = xr_actions[xr_action];
					} else {
						print_line("Action ", xr_action->get_name(), " isn't part of an action set!");
						continue;
					}

					int binding_no = openxr_api->interaction_profile_add_binding(ip, action->action_rid, xr_binding->get_binding_path());
					if (binding_no >= 0) {
						for (Ref<OpenXRBindingModifier> xr_binding_modifier : xr_binding->get_binding_modifiers()) {
							// Binding modifiers on bindings can be added to the interaction profile.
							PackedByteArray bm = xr_binding_modifier->get_ip_modification();
							if (!bm.is_empty()) {
								openxr_api->interaction_profile_add_modifier(ip, bm);
							}

							// And possibly in the future on the binding itself, we're just preparing for that eventuality.
						}
					}
				}

				// Now submit our suggestions
				openxr_api->interaction_profile_suggest_bindings(ip);

				// And record it in our array so we can clean it up later on
				if (interaction_profile_array.has(ip)) {
					interaction_profile_array.push_back(ip);
				}
			}
		}
	}
}

OpenXRInterface::ActionSet *OpenXRInterface::create_action_set(const String &in_action_set_name, const String &in_localized_name, const int in_priority) {
	RETURN_VALUE_IF_NULL(openxr_api, nullptr);

	// find if it already exists
	for (int i = 0; i < action_sets.size(); i++) {
		if (action_sets[i]->action_set_name == in_action_set_name) {
			// already exists in this set
			return nullptr;
		}
	}

	ActionSet *action_set = heap_new(ActionSet);
	action_set->action_set_name = in_action_set_name;
	action_set->is_active = true;
	action_set->action_set_rid = openxr_api->action_set_create(in_action_set_name, in_localized_name, in_priority);
	action_sets.push_back(action_set);

	return action_set;
}

void OpenXRInterface::free_action_sets() {
	RETURN_IF_NULL(openxr_api);

	for (int i = 0; i < action_sets.size(); i++) {
		ActionSet *action_set = action_sets[i];

		free_actions(action_set);

		openxr_api->action_set_free(action_set->action_set_rid);

		heap_free(action_set);
	}
	action_sets.clear();
}

OpenXRInterface::Action *OpenXRInterface::create_action(ActionSet *in_action_set, const String &in_action_name, const String &in_localized_name, OpenXRAction::ActionType in_action_type, const Vector<Tracker *> in_trackers) {
	RETURN_VALUE_IF_NULL(openxr_api, nullptr);

	for (int i = 0; i < in_action_set->actions.size(); i++) {
		if (in_action_set->actions[i]->action_name == in_action_name) {
			// already exists in this set
			return nullptr;
		}
	}

	Vector<RID> tracker_rids;
	for (int i = 0; i < in_trackers.size(); i++) {
		tracker_rids.push_back(in_trackers[i]->tracker_rid);
	}

	Action *action = heap_new(Action);
	if (in_action_type == OpenXRAction::OPENXR_ACTION_POSE) {
		// We can't have dual action names in OpenXR hence we added _pose,
		// but default, aim and grip and default pose action names in Orblit so rename them on the tracker.
		// NOTE need to decide on whether we should keep the naming convention or rename it on Orblits side
		if (in_action_name == "default_pose") {
			action->action_name = "default";
		} else if (in_action_name == "aim_pose") {
			action->action_name = "aim";
		} else if (in_action_name == "grip_pose") {
			action->action_name = "grip";
		} else {
			action->action_name = in_action_name;
		}
	} else {
		action->action_name = in_action_name;
	}

	action->action_type = in_action_type;
	action->action_rid = openxr_api->action_create(in_action_set->action_set_rid, in_action_name, in_localized_name, in_action_type, tracker_rids);
	in_action_set->actions.push_back(action);

	// we link our actions back to our trackers so we know which actions to check when we're processing our trackers
	for (int i = 0; i < in_trackers.size(); i++) {
		if (!in_trackers[i]->actions.has(action)) {
			in_trackers[i]->actions.push_back(action);
		}
	}

	return action;
}

OpenXRInterface::Action *OpenXRInterface::find_action(const String &in_action_name) {
	// We just find the first action by this name

	for (int i = 0; i < action_sets.size(); i++) {
		for (int j = 0; j < action_sets[i]->actions.size(); j++) {
			if (action_sets[i]->actions[j]->action_name == in_action_name) {
				return action_sets[i]->actions[j];
			}
		}
	}

	// not found
	return nullptr;
}

void OpenXRInterface::free_actions(ActionSet *in_action_set) {
	RETURN_IF_NULL(openxr_api);

	for (int i = 0; i < in_action_set->actions.size(); i++) {
		Action *action = in_action_set->actions[i];

		openxr_api->action_free(action->action_rid);

		heap_delete(action);
	}
	in_action_set->actions.clear();
}

OpenXRInterface::Tracker *OpenXRInterface::find_tracker(const String &in_tracker_name, bool in_create) {
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, nullptr);
	RETURN_VALUE_IF_NULL(openxr_api, nullptr);

	Tracker *tracker = nullptr;
	for (int i = 0; i < trackers.size(); i++) {
		tracker = trackers[i];
		if (tracker->tracker_name == in_tracker_name) {
			return tracker;
		}
	}

	if (!in_create) {
		return nullptr;
	}

	RETURN_VALUE_IF(!openxr_api->is_top_level_path_supported(in_tracker_name), nullptr);

	// Create our RID
	RID tracker_rid = openxr_api->tracker_create(in_tracker_name);
	RETURN_VALUE_IF(tracker_rid.is_null(), nullptr);

	// Create our controller tracker.
	Ref<XRControllerTracker> controller_tracker;
	controller_tracker.instantiate();

	// We have standardized some names to make things nicer to the user so lets recognize the toplevel paths related to these.
	if (in_tracker_name == "/user/hand/left") {
		controller_tracker->set_tracker_name("left_hand");
		controller_tracker->set_tracker_desc("Left hand controller");
		controller_tracker->set_tracker_hand(XRPositionalTracker::TRACKER_HAND_LEFT);
	} else if (in_tracker_name == "/user/hand/right") {
		controller_tracker->set_tracker_name("right_hand");
		controller_tracker->set_tracker_desc("Right hand controller");
		controller_tracker->set_tracker_hand(XRPositionalTracker::TRACKER_HAND_RIGHT);
	} else {
		controller_tracker->set_tracker_name(in_tracker_name);
		controller_tracker->set_tracker_desc(in_tracker_name);
	}
	controller_tracker->set_tracker_profile(INTERACTION_PROFILE_NONE);
	xr_system->add_tracker(controller_tracker);

	// create a new entry
	tracker = heap_new(Tracker);
	tracker->tracker_name = in_tracker_name;
	tracker->tracker_rid = tracker_rid;
	tracker->controller_tracker = controller_tracker;
	tracker->interaction_profile = RID();
	trackers.push_back(tracker);

	return tracker;
}

void OpenXRInterface::tracker_profile_changed(RID in_tracker, RID in_interaction_profile) {
	Tracker *tracker = nullptr;
	for (int i = 0; i < trackers.size() && tracker == nullptr; i++) {
		if (trackers[i]->tracker_rid == in_tracker) {
			tracker = trackers[i];
		}
	}
	RETURN_IF_NULL(tracker);

	tracker->interaction_profile = in_interaction_profile;

	if (in_interaction_profile.is_null()) {
		print_verbose("OpenXR: Interaction profile for " + tracker->tracker_name + " changed to " + INTERACTION_PROFILE_NONE);
		tracker->controller_tracker->set_tracker_profile(INTERACTION_PROFILE_NONE);
	} else {
		String name = openxr_api->interaction_profile_get_name(in_interaction_profile);
		print_verbose("OpenXR: Interaction profile for " + tracker->tracker_name + " changed to " + name);
		tracker->controller_tracker->set_tracker_profile(name);
	}
}

void OpenXRInterface::handle_tracker(Tracker *in_tracker) {
	RETURN_IF_NULL(openxr_api);
	RETURN_IF(in_tracker->controller_tracker.is_null());

	// Note, which actions are actually bound to inputs are handled by our interaction profiles however interaction
	// profiles are suggested bindings for controller types we know about. OpenXR runtimes can stray away from these
	// and rebind them or even offer bindings to controllers that are not known to us.

	// We don't really have a consistent way to detect whether a controller is active however as long as it is
	// unbound it seems to be unavailable, so far unknown controller seem to mimic one of the profiles we've
	// supplied.
	if (in_tracker->interaction_profile.is_null()) {
		return;
	}

	// We check all actions that are related to our tracker.
	for (int i = 0; i < in_tracker->actions.size(); i++) {
		Action *action = in_tracker->actions[i];
		switch (action->action_type) {
			case OpenXRAction::OPENXR_ACTION_BOOL: {
				bool pressed = openxr_api->get_action_bool(action->action_rid, in_tracker->tracker_rid);
				in_tracker->controller_tracker->set_input(action->action_name, Variant(pressed));
			} break;
			case OpenXRAction::OPENXR_ACTION_FLOAT: {
				real_t value = openxr_api->get_action_float(action->action_rid, in_tracker->tracker_rid);
				in_tracker->controller_tracker->set_input(action->action_name, Variant(value));
			} break;
			case OpenXRAction::OPENXR_ACTION_VECTOR2: {
				Vector2 value = openxr_api->get_action_vector2(action->action_rid, in_tracker->tracker_rid);
				in_tracker->controller_tracker->set_input(action->action_name, Variant(value));
			} break;
			case OpenXRAction::OPENXR_ACTION_POSE: {
				Transform3D transform;
				Vector3 linear, angular;

				XRPose::TrackingConfidence confidence = openxr_api->get_action_pose(action->action_rid, in_tracker->tracker_rid, transform, linear, angular);

				if (confidence != XRPose::XR_TRACKING_CONFIDENCE_NONE) {
					in_tracker->controller_tracker->set_pose(action->action_name, transform, linear, angular, confidence);
				} else {
					in_tracker->controller_tracker->invalidate_pose(action->action_name);
				}
			} break;
			default: {
				// not yet supported
			} break;
		}
	}
}

void OpenXRInterface::trigger_haptic_pulse(const String &in_action_name, const StringName &in_tracker_name, double in_frequency, double in_amplitude, double in_duration_sec, double in_delay_sec) {
	RETURN_IF_NULL(openxr_api);

	Action *action = find_action(in_action_name);
	RETURN_IF_NULL(action);

	// We need to map our tracker name to our OpenXR name for our inbuild names.
	String tracker_name = in_tracker_name;
	if (tracker_name == "left_hand") {
		tracker_name = "/user/hand/left";
	} else if (tracker_name == "right_hand") {
		tracker_name = "/user/hand/right";
	}
	Tracker *tracker = find_tracker(tracker_name);
	RETURN_IF_NULL(tracker);

	// TODO OpenXR does not support delay, so we may need to add support for that somehow...

	XrDuration duration = XrDuration(in_duration_sec * 1000000000.0); // seconds -> nanoseconds

	openxr_api->trigger_haptic_pulse(action->action_rid, tracker->tracker_rid, in_frequency, in_amplitude, duration);
}

void OpenXRInterface::free_trackers() {
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);
	RETURN_IF_NULL(openxr_api);

	for (int i = 0; i < trackers.size(); i++) {
		Tracker *tracker = trackers[i];

		openxr_api->tracker_free(tracker->tracker_rid);
		xr_system->remove_tracker(tracker->controller_tracker);
		tracker->controller_tracker.unref();

		heap_delete(tracker);
	}
	trackers.clear();
}

void OpenXRInterface::free_interaction_profiles() {
	RETURN_IF_NULL(openxr_api);

	for (const RID &interaction_profile : interaction_profiles) {
		openxr_api->interaction_profile_free(interaction_profile);
	}
	interaction_profiles.clear();
}

bool OpenXRInterface::initialize_on_startup() const {
	if (openxr_api == nullptr) {
		return false;
	} else if (!openxr_api->is_initialized()) {
		return false;
	} else {
		return true;
	}
}

bool OpenXRInterface::is_initialized() const {
	return initialized;
}

bool OpenXRInterface::initialize() {
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, false);

	if (openxr_api == nullptr) {
		return false;
	} else if (!openxr_api->is_initialized()) {
		return false;
	} else if (initialized) {
		return true;
	}

	// load up our action sets before setting up our session, note that our profiles are suggestions, OpenXR takes ownership of (re)binding
	_load_action_map();

	if (!openxr_api->initialize_session()) {
		return false;
	}

	// we must create a tracker for our head
	head.instantiate();
	head->set_tracker_type(XRSystem::TRACKER_CAMERA);
	head->set_tracker_name(XR_TRACKER_HEAD);
	head->set_tracker_desc("Players head");
	xr_system->add_tracker(head);

	// attach action sets
	Vector<RID> loaded_action_sets;
	for (int i = 0; i < action_sets.size(); i++) {
		loaded_action_sets.append(action_sets[i]->action_set_rid);
	}
	openxr_api->attach_action_sets(loaded_action_sets);

	// make this our primary interface
	xr_system->set_primary_interface(this);

	// Register an additional output with the display server, so rendering won't
	// be skipped if no windows are visible.
	DisplaySystem::get_singleton()->register_additional_output(this);

	initialized = true;

	return initialized;
}

void OpenXRInterface::uninitialize() {
	// Our OpenXR driver will clean itself up properly when Orblit exits, so we just do some basic stuff here

	// end the session if we need to?

	// cleanup stuff
	free_trackers();
	free_interaction_profiles();
	free_action_sets();

	XRSystem *xr_system = XRSystem::get_singleton();
	if (xr_system) {
		if (head.is_valid()) {
			xr_system->remove_tracker(head);
			head.unref();
		}
	}

	DisplaySystem::get_singleton()->unregister_additional_output(this);

	initialized = false;
}

Dictionary OpenXRInterface::get_system_info() {
	Dictionary dict;

	if (openxr_api) {
		dict[CACHED_NAME("XRRuntimeName")] = openxr_api->get_runtime_name();
		dict[CACHED_NAME("XRRuntimeVersion")] = openxr_api->get_runtime_version();
		dict[CACHED_NAME("OpenXRSystemName")] = openxr_api->get_system_name();
		dict[CACHED_NAME("OpenXRVendorID")] = openxr_api->get_vendor_id();
	}

	return dict;
}

bool OpenXRInterface::supports_play_area_mode(XRInterface::PlayAreaMode in_mode) {
	if (in_mode == XRInterface::XR_PLAY_AREA_3DOF) {
		return false;
	}
	return true;
}

XRInterface::PlayAreaMode OpenXRInterface::get_play_area_mode() const {
	if (!openxr_api || !initialized) {
		return XRInterface::XR_PLAY_AREA_UNKNOWN;
	}

	XrReferenceSpaceType reference_space = openxr_api->get_reference_space();

	if (reference_space == XR_REFERENCE_SPACE_TYPE_LOCAL) {
		return XRInterface::XR_PLAY_AREA_SITTING;
	} else if (reference_space == XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT) {
		return XRInterface::XR_PLAY_AREA_ROOMSCALE;
	} else if (reference_space == XR_REFERENCE_SPACE_TYPE_STAGE) {
		return XRInterface::XR_PLAY_AREA_STAGE;
	} else if (reference_space == XR_REFERENCE_SPACE_TYPE_MAX_ENUM) {
		return XRInterface::XR_PLAY_AREA_CUSTOM;
	}

	return XRInterface::XR_PLAY_AREA_UNKNOWN;
}

bool OpenXRInterface::set_play_area_mode(XRInterface::PlayAreaMode in_mode) {
	RETURN_VALUE_IF_NULL(openxr_api, false);

	XrReferenceSpaceType reference_space;

	if (in_mode == XRInterface::XR_PLAY_AREA_SITTING) {
		reference_space = XR_REFERENCE_SPACE_TYPE_LOCAL;
	} else if (in_mode == XRInterface::XR_PLAY_AREA_ROOMSCALE) {
		reference_space = XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT;
	} else if (in_mode == XRInterface::XR_PLAY_AREA_STAGE) {
		reference_space = XR_REFERENCE_SPACE_TYPE_STAGE;
	} else {
		return false;
	}

	if (openxr_api->set_requested_reference_space(reference_space)) {
		XRSystem *xr_system = XRSystem::get_singleton();
		if (xr_system) {
			xr_system->clear_reference_frame();
		}
		return true;
	}

	return false;
}

PackedVector3Array OpenXRInterface::get_play_area() const {
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, PackedVector3Array());
	PackedVector3Array arr;

	Vector3 sides[4] = {
		Vector3(-0.5f, 0.0f, -0.5f),
		Vector3(0.5f, 0.0f, -0.5f),
		Vector3(0.5f, 0.0f, 0.5f),
		Vector3(-0.5f, 0.0f, 0.5f),
	};

	if (openxr_api != nullptr && openxr_api->is_initialized()) {
		Size2 extents = openxr_api->get_play_space_bounds();
		if (extents.width != 0.0 && extents.height != 0.0) {
			Transform3D reference_frame = xr_system->get_reference_frame();

			for (int i = 0; i < 4; i++) {
				Vector3 coord = sides[i];

				// Scale it up.
				coord.x *= extents.width;
				coord.z *= extents.height;

				// Now apply our reference.
				Vector3 out = reference_frame.xform(coord);
				arr.push_back(out);
			}
		} else {
			PRINT_WARNING_ONCE("OpenXR: No extents available.");
		}
	}

	return arr;
}

float OpenXRInterface::get_display_refresh_rate() const {
	if (openxr_api == nullptr) {
		return 0.0;
	} else if (!openxr_api->is_initialized()) {
		return 0.0;
	} else {
		return openxr_api->get_display_refresh_rate();
	}
}

void OpenXRInterface::set_display_refresh_rate(float in_refresh_rate) {
	if (openxr_api == nullptr) {
		return;
	} else if (!openxr_api->is_initialized()) {
		return;
	} else {
		openxr_api->set_display_refresh_rate(in_refresh_rate);
	}
}

Array OpenXRInterface::get_available_display_refresh_rates() const {
	if (openxr_api == nullptr) {
		return Array();
	} else if (!openxr_api->is_initialized()) {
		return Array();
	} else {
		return openxr_api->get_available_display_refresh_rates();
	}
}

bool OpenXRInterface::is_hand_tracking_supported() {
	if (openxr_api == nullptr) {
		return false;
	} else if (!openxr_api->is_initialized()) {
		return false;
	} else {
		OpenXRHandTrackingExtension *hand_tracking_ext = OpenXRHandTrackingExtension::get_singleton();
		if (hand_tracking_ext == nullptr) {
			return false;
		} else {
			return hand_tracking_ext->get_active();
		}
	}
}

bool OpenXRInterface::is_hand_interaction_supported() const {
	if (openxr_api == nullptr) {
		return false;
	} else if (!openxr_api->is_initialized()) {
		return false;
	} else {
		OpenXRHandInteractionExtension *hand_interaction_ext = OpenXRHandInteractionExtension::get_singleton();
		if (hand_interaction_ext == nullptr) {
			return false;
		} else {
			return hand_interaction_ext->is_available();
		}
	}
}

bool OpenXRInterface::is_eye_gaze_interaction_supported() {
	if (openxr_api == nullptr) {
		return false;
	} else if (!openxr_api->is_initialized()) {
		return false;
	} else {
		OpenXREyeGazeInteractionExtension *eye_gaze_ext = OpenXREyeGazeInteractionExtension::get_singleton();
		if (eye_gaze_ext == nullptr) {
			return false;
		} else {
			return eye_gaze_ext->supports_eye_gaze_interaction();
		}
	}
}

bool OpenXRInterface::is_action_set_active(const String &in_action_set) const {
	for (ActionSet *action_set : action_sets) {
		if (action_set->action_set_name == in_action_set) {
			return action_set->is_active;
		}
	}

	PRINT_WARNING("OpenXR: Unknown action set " + in_action_set);
	return false;
}

void OpenXRInterface::set_action_set_active(const String &in_action_set, bool in_active) {
	for (ActionSet *action_set : action_sets) {
		if (action_set->action_set_name == in_action_set) {
			action_set->is_active = in_active;
			return;
		}
	}

	PRINT_WARNING("OpenXR: Unknown action set " + in_action_set);
}

Array OpenXRInterface::get_action_sets() const {
	Array arr;

	for (ActionSet *action_set : action_sets) {
		arr.push_back(action_set->action_set_name);
	}

	return arr;
}

float OpenXRInterface::get_vrs_min_radius() const {
	return xr_vrs.get_vrs_min_radius();
}

void OpenXRInterface::set_vrs_min_radius(float in_vrs_min_radius) {
	xr_vrs.set_vrs_min_radius(in_vrs_min_radius);
}

float OpenXRInterface::get_vrs_strength() const {
	return xr_vrs.get_vrs_strength();
}

void OpenXRInterface::set_vrs_strength(float in_vrs_strength) {
	xr_vrs.set_vrs_strength(in_vrs_strength);
}

double OpenXRInterface::get_render_target_size_multiplier() const {
	if (openxr_api == nullptr) {
		return 1.0;
	} else {
		return openxr_api->get_render_target_size_multiplier();
	}
}

Size2 OpenXRInterface::get_recommended_target_size() const {
	if (openxr_api == nullptr) {
		return Size2();
	} else {
		return openxr_api->get_recommended_target_size();
	}
}

void OpenXRInterface::set_render_target_size_multiplier(double multiplier) {
	if (openxr_api == nullptr) {
		return;
	} else {
		openxr_api->set_render_target_size_multiplier(multiplier);
	}
}

bool OpenXRInterface::is_foveation_supported() const {
	if (openxr_api == nullptr) {
		return false;
	} else {
		return openxr_api->is_foveation_supported();
	}
}

int OpenXRInterface::get_foveation_level() const {
	if (openxr_api == nullptr) {
		return 0;
	} else {
		return openxr_api->get_foveation_level();
	}
}

void OpenXRInterface::set_foveation_level(int in_foveation_level) {
	if (openxr_api == nullptr) {
		return;
	} else {
		openxr_api->set_foveation_level(in_foveation_level);
	}
}

bool OpenXRInterface::get_foveation_dynamic() const {
	if (openxr_api == nullptr) {
		return false;
	} else {
		return openxr_api->get_foveation_dynamic();
	}
}

void OpenXRInterface::set_foveation_dynamic(bool in_foveation_dynamic) {
	if (openxr_api == nullptr) {
		return;
	} else {
		openxr_api->set_foveation_dynamic(in_foveation_dynamic);
	}
}

bool OpenXRInterface::get_foveation_with_subsampled_images() const {
	if (openxr_api == nullptr) {
		return false;
	} else {
		return openxr_api->get_foveation_with_subsampled_images();
	}
}

void OpenXRInterface::set_foveation_with_subsampled_images(bool in_enabled) {
	if (openxr_api == nullptr) {
		return;
	} else {
		openxr_api->set_foveation_with_subsampled_images(in_enabled);
	}
}

Size2 OpenXRInterface::get_render_target_size() {
	if (openxr_api == nullptr) {
		return Size2();
	} else {
		return openxr_api->get_render_target_size();
	}
}

uint32_t OpenXRInterface::get_view_count() {
	if (openxr_api == nullptr) {
		return 2;
	} else {
		// We return our primary view count here,
		// this controls our primary view!
		return openxr_api->get_primary_view_count();
	}
}

void OpenXRInterface::_set_default_pos(Transform3D &out_transform, double in_world_scale, uint64_t in_eye) {
	out_transform = Transform3D();

	// if we're not tracking, don't put our head on the floor...
	out_transform.origin.y = 1.5 * in_world_scale;

	// overkill but..
	if (in_eye == 1) {
		out_transform.origin.x = 0.03 * in_world_scale;
	} else if (in_eye == 2) {
		out_transform.origin.x = -0.03 * in_world_scale;
	}
}

Transform3D OpenXRInterface::get_camera_transform() {
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_VALUE_IF_NULL(xr_system, Transform3D());

	Transform3D hmd_transform;
	double world_scale = xr_system->get_world_scale();

	// head_transform should be updated in process

	hmd_transform.basis = head_transform.basis;
	hmd_transform.origin = head_transform.origin * world_scale;

	return xr_system->get_reference_frame() * hmd_transform;
}

TypedArray<Projection> OpenXRInterface::get_camera_projections(const StringName &in_tracker_name, double in_aspect, double in_z_near, double in_z_far) {
	RETURN_VALUE_IF_NULL(openxr_api, TypedArray<Projection>());

	return openxr_api->get_camera_projections(in_tracker_name, in_aspect, in_z_near, in_z_far);
}

TypedArray<Transform3D> OpenXRInterface::get_camera_offsets(const StringName &in_tracker_name) {
	RETURN_VALUE_IF_NULL(openxr_api, TypedArray<Transform3D>());

	return openxr_api->get_camera_offsets(in_tracker_name);
}

Rect2i OpenXRInterface::get_render_region() {
	if (openxr_api) {
		return openxr_api->get_combined_render_region();
	} else {
		return Rect2i();
	}
}

RID OpenXRInterface::get_color_texture() {
	if (openxr_api) {
		return openxr_api->get_color_texture();
	} else {
		return RID();
	}
}

RID OpenXRInterface::get_depth_texture() {
	if (openxr_api) {
		return openxr_api->get_depth_texture();
	} else {
		return RID();
	}
}

RID OpenXRInterface::get_velocity_texture() {
	if (openxr_api) {
		return openxr_api->get_velocity_texture();
	} else {
		return RID();
	}
}

RID OpenXRInterface::get_velocity_depth_texture() {
	if (openxr_api) {
		return openxr_api->get_velocity_depth_texture();
	} else {
		return RID();
	}
}

Size2i OpenXRInterface::get_velocity_target_size() {
	if (openxr_api) {
		return openxr_api->get_velocity_target_size();
	} else {
		return Size2i();
	}
}

void OpenXRInterface::handle_hand_tracking(const String &in_path, OpenXRHandTrackingExtension::HandTrackedHands in_hand) {
	OpenXRHandTrackingExtension *hand_tracking_ext = OpenXRHandTrackingExtension::get_singleton();
	if (hand_tracking_ext && hand_tracking_ext->get_active()) {
		OpenXRInterface::Tracker *tracker = find_tracker(in_path);
		if (tracker && tracker->controller_tracker.is_valid()) {
			XrSpaceLocationFlags location_flags = hand_tracking_ext->get_hand_joint_location_flags(in_hand, XR_HAND_JOINT_PALM_EXT);

			if (location_flags & (XR_SPACE_LOCATION_ORIENTATION_VALID_BIT + XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
				static const XrSpaceLocationFlags all_location_flags = XR_SPACE_LOCATION_ORIENTATION_VALID_BIT + XR_SPACE_LOCATION_POSITION_VALID_BIT + XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT + XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
				XRPose::TrackingConfidence confidence = XRPose::XR_TRACKING_CONFIDENCE_LOW;
				Transform3D transform;
				Vector3 linear_velocity;
				Vector3 angular_velocity;

				if ((location_flags & all_location_flags) == all_location_flags) {
					// All flags set? confidence is high!
					confidence = XRPose::XR_TRACKING_CONFIDENCE_HIGH;
				}

				if (location_flags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) {
					transform.basis = Basis(hand_tracking_ext->get_hand_joint_rotation(in_hand, XR_HAND_JOINT_PALM_EXT));
				}
				if (location_flags & XR_SPACE_LOCATION_POSITION_VALID_BIT) {
					transform.origin = hand_tracking_ext->get_hand_joint_position(in_hand, XR_HAND_JOINT_PALM_EXT);
				}

				XrSpaceVelocityFlags velocity_flags = hand_tracking_ext->get_hand_joint_location_flags(in_hand, XR_HAND_JOINT_PALM_EXT);
				if (velocity_flags & XR_SPACE_VELOCITY_LINEAR_VALID_BIT) {
					linear_velocity = hand_tracking_ext->get_hand_joint_linear_velocity(in_hand, XR_HAND_JOINT_PALM_EXT);
				}
				if (velocity_flags & XR_SPACE_VELOCITY_ANGULAR_VALID_BIT) {
					angular_velocity = hand_tracking_ext->get_hand_joint_angular_velocity(in_hand, XR_HAND_JOINT_PALM_EXT);
				}

				tracker->controller_tracker->set_pose("skeleton", transform, linear_velocity, angular_velocity, confidence);
			} else {
				tracker->controller_tracker->invalidate_pose("skeleton");
			}
		}
	}
}

void OpenXRInterface::process() {
	if (openxr_api) {
		// do our normal process
		if (openxr_api->process()) {
			Transform3D t;
			Vector3 linear_velocity;
			Vector3 angular_velocity;
			head_confidence = openxr_api->get_head_center(t, linear_velocity, angular_velocity);
			if (head_confidence != XRPose::XR_TRACKING_CONFIDENCE_NONE) {
				// Only update our transform if we have one to update it with
				// note that poses are stored without world scale and reference frame applied!
				head_transform = t;
				head_linear_velocity = linear_velocity;
				head_angular_velocity = angular_velocity;
			}
		}

		// handle our action sets....
		Vector<RID> active_sets;
		for (int i = 0; i < action_sets.size(); i++) {
			if (action_sets[i]->is_active) {
				active_sets.push_back(action_sets[i]->action_set_rid);
			}
		}

		if (openxr_api->sync_action_sets(active_sets)) {
			for (int i = 0; i < trackers.size(); i++) {
				handle_tracker(trackers[i]);
			}
		}

		// Handle hand tracking
		handle_hand_tracking("/user/hand/left", OpenXRHandTrackingExtension::OPENXR_TRACKED_LEFT_HAND);
		handle_hand_tracking("/user/hand/right", OpenXRHandTrackingExtension::OPENXR_TRACKED_RIGHT_HAND);
	}

	if (head.is_valid()) {
		head->set_pose("default", head_transform, head_linear_velocity, head_angular_velocity, head_confidence);
	}

	if (reference_stage_changing) {
		// Now that we have updated tracking information in our updated reference space, trigger our pose recentered signal.
		emit_signal(CACHED_NAME("pose_recentered"));
		reference_stage_changing = false;
	}
}

void OpenXRInterface::pre_render() {
	if (openxr_api) {
		openxr_api->pre_render();
	}
}

bool OpenXRInterface::pre_draw_viewport(RID in_render_target) {
	if (openxr_api) {
		return openxr_api->pre_draw_viewport(in_render_target);
	} else {
		// don't render
		return false;
	}
}

Vector<RenderingSystemTypes::BlitToScreen> OpenXRInterface::post_draw_viewport(RID in_render_target, const Rect2 &in_screen_rect) {
	Vector<RenderingSystemTypes::BlitToScreen> blit_to_screen;

#ifndef ANDROID_ENABLED
	// If separate HMD we should output one eye to screen
	if (in_screen_rect != Rect2()) {
		RenderingSystemTypes::BlitToScreen blit;

		blit.render_target = in_render_target;
		blit.multi_view.use_layer = true;
		blit.multi_view.layer = 0;
		blit.lens_distortion.apply = false;

		Size2 render_size = get_render_target_size();
		Rect2 dst_rect = in_screen_rect;
		float new_height = dst_rect.size.x * (render_size.y / render_size.x);
		if (new_height > dst_rect.size.y) {
			dst_rect.position.y = (0.5 * dst_rect.size.y) - (0.5 * new_height);
			dst_rect.size.y = new_height;
		} else {
			float new_width = dst_rect.size.y * (render_size.x / render_size.y);

			dst_rect.position.x = (0.5 * dst_rect.size.x) - (0.5 * new_width);
			dst_rect.size.x = new_width;
		}

		blit.dst_rect = dst_rect;
		blit_to_screen.push_back(blit);
	}
#endif

	if (openxr_api) {
		openxr_api->post_draw_viewport(in_render_target);
	}

	return blit_to_screen;
}

void OpenXRInterface::end_frame() {
	if (openxr_api) {
		openxr_api->end_frame();
	}
}

Array OpenXRInterface::get_supported_environment_blend_modes() {
	if (!openxr_api) {
		return Array();
	}
	Array modes;

	const Vector<XrEnvironmentBlendMode> env_blend_modes = openxr_api->get_supported_environment_blend_modes();

	for (const XrEnvironmentBlendMode &env_blend_mode : env_blend_modes) {
		switch (env_blend_mode) {
			case XR_ENVIRONMENT_BLEND_MODE_OPAQUE:
				modes.push_back(XR_ENV_BLEND_MODE_OPAQUE);
				break;
			case XR_ENVIRONMENT_BLEND_MODE_ADDITIVE:
				modes.push_back(XR_ENV_BLEND_MODE_ADDITIVE);
				break;
			case XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND:
				modes.push_back(XR_ENV_BLEND_MODE_ALPHA_BLEND);
				break;
			default:
				PRINT_WARNING(vformat("Unsupported blend mode found: %s.", String::num_int64(int64_t(env_blend_mode))));
		}
	}

	if (openxr_api->is_environment_blend_mode_alpha_blend_supported() == OpenXRAPI::OPENXR_ALPHA_BLEND_MODE_SUPPORT_EMULATING) {
		modes.push_back(XR_ENV_BLEND_MODE_ALPHA_BLEND);
	}

	return modes;
}

XRInterface::EnvironmentBlendMode OpenXRInterface::get_environment_blend_mode() const {
	if (openxr_api) {
		XrEnvironmentBlendMode oxr_blend_mode = openxr_api->get_environment_blend_mode();
		switch (oxr_blend_mode) {
			case XR_ENVIRONMENT_BLEND_MODE_OPAQUE: {
				return XR_ENV_BLEND_MODE_OPAQUE;
			} break;
			case XR_ENVIRONMENT_BLEND_MODE_ADDITIVE: {
				return XR_ENV_BLEND_MODE_ADDITIVE;
			} break;
			case XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND: {
				return XR_ENV_BLEND_MODE_ALPHA_BLEND;
			} break;
			default:
				break;
		}
	}

	return XR_ENV_BLEND_MODE_OPAQUE;
}

bool OpenXRInterface::set_environment_blend_mode(XRInterface::EnvironmentBlendMode mode) {
	if (openxr_api) {
		XrEnvironmentBlendMode oxr_blend_mode;
		switch (mode) {
			case XR_ENV_BLEND_MODE_OPAQUE:
				oxr_blend_mode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
				break;
			case XR_ENV_BLEND_MODE_ADDITIVE:
				oxr_blend_mode = XR_ENVIRONMENT_BLEND_MODE_ADDITIVE;
				break;
			case XR_ENV_BLEND_MODE_ALPHA_BLEND:
				oxr_blend_mode = XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND;
				break;
			default:
				PRINT_WARNING("Unknown blend mode requested: " + String::num_int64(int64_t(mode)));
				oxr_blend_mode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
		}
		return openxr_api->set_environment_blend_mode(oxr_blend_mode);
	}
	return false;
}

void OpenXRInterface::on_state_ready() {
	emit_signal(CACHED_NAME("session_begun"));
}

void OpenXRInterface::on_state_visible() {
	emit_signal(CACHED_NAME("session_visible"));
}

void OpenXRInterface::on_state_synchronized() {
	emit_signal(CACHED_NAME("session_synchronized"));
}

void OpenXRInterface::on_state_focused() {
	emit_signal(CACHED_NAME("session_focussed"));
}

void OpenXRInterface::on_state_stopping() {
	emit_signal(CACHED_NAME("session_stopping"));
}

void OpenXRInterface::on_state_loss_pending() {
	emit_signal(CACHED_NAME("session_loss_pending"));
}

void OpenXRInterface::on_state_exiting() {
	emit_signal(CACHED_NAME("instance_exiting"));
}

void OpenXRInterface::on_reference_space_change_pending(XrReferenceSpaceType in_type_arg) {
	reference_stage_changing = true;

	// Emit play area bounds changed signal when the reference space changes.
	PlayAreaMode mode = XR_PLAY_AREA_UNKNOWN;

	switch (in_type_arg) {
		case XR_REFERENCE_SPACE_TYPE_VIEW:
			mode = XR_PLAY_AREA_3DOF;
			break;
		case XR_REFERENCE_SPACE_TYPE_LOCAL:
			mode = XR_PLAY_AREA_SITTING;
			break;
		case XR_REFERENCE_SPACE_TYPE_STAGE:
			mode = XR_PLAY_AREA_STAGE;
			break;
		case XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR:
			mode = XR_PLAY_AREA_ROOMSCALE;
			break;
		default:
			mode = XR_PLAY_AREA_UNKNOWN;
			break;
	}

	print_verbose("OpenXR Interface: Play area changed, emitting signal.");
	emit_signal(CACHED_NAME("play_area_changed"), mode);
}

void OpenXRInterface::on_refresh_rate_changes(float in_new_rate) {
	emit_signal(CACHED_NAME("refresh_rate_changed"), in_new_rate);
}

OpenXRInterface::SessionState OpenXRInterface::get_session_state() {
	if (openxr_api) {
		return (SessionState)openxr_api->get_session_state();
	}

	return SESSION_STATE_UNKNOWN;
}

/** User Presence. */
bool OpenXRInterface::is_user_presence_supported() const {
	if (!openxr_api || !openxr_api->is_initialized()) {
		return false;
	} else {
		OpenXRUserPresenceExtension *user_presence_ext = OpenXRUserPresenceExtension::get_singleton();
		return user_presence_ext && user_presence_ext->is_active();
	}
}

bool OpenXRInterface::is_user_present() const {
	// If extension is unavailable or unsupported, we default to user is present.
	if (!is_user_presence_supported()) {
		return true;
	} else {
		OpenXRUserPresenceExtension *user_presence_ext = OpenXRUserPresenceExtension::get_singleton();
		return user_presence_ext->is_user_present();
	}
}

/** View configuration */
OpenXRInterface::ViewConfiguration OpenXRInterface::get_active_view_configuration() const {
	if (!openxr_api || !openxr_api->is_initialized()) {
		return VIEW_CONFIGURATION_UNSET;
	} else {
		switch (openxr_api->get_view_configuration()) {
			case XR_VIEW_CONFIGURATION_TYPE_PRIMARY_MONO:
				return VIEW_CONFIGURATION_MONO;
			case XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO:
				return VIEW_CONFIGURATION_STEREO;
			case XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO_WITH_FOVEATED_INSET:
				return VIEW_CONFIGURATION_STEREO_WITH_INSET;
			default:
				return VIEW_CONFIGURATION_UNKNOWN;
		}
	}
}

/** Hand tracking. */
void OpenXRInterface::set_motion_range(const Hand in_hand, const HandMotionRange in_motion_range) {
	RETURN_IF_BAD_INDEX(in_hand, HAND_MAX);
	RETURN_IF_BAD_INDEX(in_motion_range, HAND_MOTION_RANGE_MAX);

	OpenXRHandTrackingExtension *hand_tracking_ext = OpenXRHandTrackingExtension::get_singleton();
	if (hand_tracking_ext && hand_tracking_ext->get_active()) {
		XrHandJointsMotionRangeEXT xr_motion_range;
		switch (in_motion_range) {
			case HAND_MOTION_RANGE_UNOBSTRUCTED:
				xr_motion_range = XR_HAND_JOINTS_MOTION_RANGE_UNOBSTRUCTED_EXT;
				break;
			case HAND_MOTION_RANGE_CONFORM_TO_CONTROLLER:
				xr_motion_range = XR_HAND_JOINTS_MOTION_RANGE_CONFORMING_TO_CONTROLLER_EXT;
				break;
			default:
				// Shouldn't get here, RETURN_IF_BAD_INDEX should have caught this...
				xr_motion_range = XR_HAND_JOINTS_MOTION_RANGE_CONFORMING_TO_CONTROLLER_EXT;
				break;
		}

		hand_tracking_ext->set_motion_range(OpenXRHandTrackingExtension::HandTrackedHands(in_hand), xr_motion_range);
	}
}

OpenXRInterface::HandMotionRange OpenXRInterface::get_motion_range(const Hand in_hand) const {
	RETURN_VALUE_IF_BAD_INDEX(in_hand, HAND_MAX, HAND_MOTION_RANGE_MAX);

	OpenXRHandTrackingExtension *hand_tracking_ext = OpenXRHandTrackingExtension::get_singleton();
	if (hand_tracking_ext && hand_tracking_ext->get_active()) {
		XrHandJointsMotionRangeEXT xr_motion_range = hand_tracking_ext->get_motion_range(OpenXRHandTrackingExtension::HandTrackedHands(in_hand));

		switch (xr_motion_range) {
			case XR_HAND_JOINTS_MOTION_RANGE_UNOBSTRUCTED_EXT:
				return HAND_MOTION_RANGE_UNOBSTRUCTED;
			case XR_HAND_JOINTS_MOTION_RANGE_CONFORMING_TO_CONTROLLER_EXT:
				return HAND_MOTION_RANGE_CONFORM_TO_CONTROLLER;
			default:
				RETURN_VALUE_AFTER_ERROR_MSG(HAND_MOTION_RANGE_MAX, "Unknown motion range returned by OpenXR");
		}
	}

	return HAND_MOTION_RANGE_MAX;
}

RID OpenXRInterface::get_vrs_texture() {
	// Note, vrs_mode == VRS_XR should not be used with foveated inset.
	// Not sure where to best check for this (yet).

	if (!openxr_api) {
		return RID();
	}

	RID density_map = openxr_api->get_density_map_texture();
	if (density_map.is_valid()) {
		return density_map;
	}

	PackedVector2Array eye_foci;

	Size2 target_size = get_render_target_size();
	real_t aspect_ratio = target_size.x / target_size.y;
	uint32_t view_count = get_view_count();

	for (uint32_t v = 0; v < view_count; v++) {
		eye_foci.push_back(openxr_api->get_eye_focus(v, aspect_ratio));
	}

	xr_vrs.set_vrs_render_region(get_render_region());

	return xr_vrs.make_vrs_texture(target_size, eye_foci);
}

XRInterface::VRSTextureFormat OpenXRInterface::get_vrs_texture_format() {
	if (!openxr_api) {
		return XR_VRS_TEXTURE_FORMAT_UNIFIED;
	}

	RID density_map = openxr_api->get_density_map_texture();
	if (density_map.is_valid()) {
		return XR_VRS_TEXTURE_FORMAT_FRAGMENT_DENSITY_MAP;
	}

	return XR_VRS_TEXTURE_FORMAT_UNIFIED;
}

void OpenXRInterface::set_cpu_level(PerfSettingsLevel in_level) {
	OpenXRPerformanceSettingsExtension *performance_settings_ext = OpenXRPerformanceSettingsExtension::get_singleton();
	if (performance_settings_ext && performance_settings_ext->is_available()) {
		performance_settings_ext->set_cpu_level(in_level);
	}
}

void OpenXRInterface::set_gpu_level(PerfSettingsLevel in_level) {
	OpenXRPerformanceSettingsExtension *performance_settings_ext = OpenXRPerformanceSettingsExtension::get_singleton();
	if (performance_settings_ext && performance_settings_ext->is_available()) {
		performance_settings_ext->set_gpu_level(in_level);
	}
}

void OpenXRInterface::on_cpu_level_changed(PerfSettingsSubDomain in_sub_domain, PerfSettingsNotificationLevel in_from_level, PerfSettingsNotificationLevel in_to_level) {
	emit_signal(CACHED_NAME("cpu_level_changed"), in_sub_domain, in_from_level, in_to_level);
}

void OpenXRInterface::on_gpu_level_changed(PerfSettingsSubDomain in_sub_domain, PerfSettingsNotificationLevel in_from_level, PerfSettingsNotificationLevel in_to_level) {
	emit_signal(CACHED_NAME("gpu_level_changed"), in_sub_domain, in_from_level, in_to_level);
}

OpenXRInterface::OpenXRInterface() {
	openxr_api = OpenXRAPI::get_singleton();
	if (openxr_api) {
		openxr_api->set_xr_interface(this);
	}

	// while we don't have head tracking, don't put the headset on the floor...
	_set_default_pos(head_transform, 1.0, 0);
	_set_default_pos(transform_for_view[0], 1.0, 1);
	_set_default_pos(transform_for_view[1], 1.0, 2);
}

OpenXRInterface::~OpenXRInterface() {
	if (is_initialized()) {
		uninitialize();
	}

	if (openxr_api) {
		openxr_api->set_xr_interface(nullptr);
		openxr_api = nullptr;
	}
}
