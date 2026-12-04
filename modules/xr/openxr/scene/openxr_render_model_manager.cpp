/**************************************************************************/
/*  openxr_render_model_manager.cpp                                       */

#include "openxr_render_model_manager.h"

#ifdef MODULE_GLTF_ENABLED

#include "../extensions/openxr_render_model_extension.h"
#include "../openxr_api.h"
#include "openxr_render_model.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/spatial/xr/xr_nodes.h"
#include "systems/xr/xr_system.h"

void OpenXRRenderModelManager::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_tracker"), &OpenXRRenderModelManager::get_tracker);
	ClassRegistry::bind_method(D_METHOD("set_tracker", "tracker"), &OpenXRRenderModelManager::set_tracker);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tracker", PROPERTY_HINT_ENUM, "Any,None set,Left Hand,Right Hand"), "set_tracker", "get_tracker");

	ClassRegistry::bind_method(D_METHOD("get_make_local_to_pose"), &OpenXRRenderModelManager::get_make_local_to_pose);
	ClassRegistry::bind_method(D_METHOD("set_make_local_to_pose", "make_local_to_pose"), &OpenXRRenderModelManager::set_make_local_to_pose);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "make_local_to_pose", PROPERTY_HINT_ENUM_SUGGESTION, "aim,grip"), "set_make_local_to_pose", "get_make_local_to_pose");

	ADD_SIGNAL(MethodInfo("render_model_added", PropertyInfo(Variant::OBJECT, "render_model", PROPERTY_HINT_RESOURCE_TYPE, OpenXRRenderModel::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("render_model_removed", PropertyInfo(Variant::OBJECT, "render_model", PROPERTY_HINT_RESOURCE_TYPE, OpenXRRenderModel::get_static_class_name())));

	BIND_ENUM_VALUE(RENDER_MODEL_TRACKER_ANY);
	BIND_ENUM_VALUE(RENDER_MODEL_TRACKER_NONE_SET);
	BIND_ENUM_VALUE(RENDER_MODEL_TRACKER_LEFT_HAND);
	BIND_ENUM_VALUE(RENDER_MODEL_TRACKER_RIGHT_HAND);
}

bool OpenXRRenderModelManager::_has_filters() {
	return tracker != 0;
}

void OpenXRRenderModelManager::_update_models() {
	OpenXRRenderModelExtension *render_model_extension = OpenXRRenderModelExtension::get_singleton();
	RETURN_IF_NULL(render_model_extension);

	// Make a copy of our current models.
	HashMap<RID, Entity3D *> org_render_models = HashMap<RID, Entity3D *>(render_models);

	// Loop through our interaction data so we add new entries.
	TypedArray<RID> render_model_rids = render_model_extension->render_model_get_all();
	for (const RID rid : render_model_rids) {
		bool filter = false;

		if (tracker != 0) {
			XrPath model_path = render_model_extension->render_model_get_top_level_path(rid);
			if (model_path != xr_path) {
				// ignore this.
				filter = true;
			}
		}

		if (!filter) {
			if (render_models.has(rid)) {
				org_render_models.erase(rid);
			} else {
				// Create our container node before adding our first render model.
				if (container == nullptr) {
					container = heap_new(Entity3D);
					add_child(container);
				}

				OpenXRRenderModel *render_model = heap_new(OpenXRRenderModel);
				render_model->set_render_model(rid);
				container->add_child(render_model);
				render_models[rid] = render_model;

				emit_signal(CACHED_NAME("render_model_added"), render_model);
			}
		}
	}

	// Remove models we no longer need.
	for (const KeyValue<RID, Entity3D *> &e : org_render_models) {
		// We sent this just before removing.
		emit_signal(CACHED_NAME("render_model_removed"), e.value);

		if (container) {
			container->remove_child(e.value);
		}
		e.value->queue_destroy();
		render_models.erase(e.key);
	}

	is_dirty = false;
}

void OpenXRRenderModelManager::_on_render_model_added(RID in_render_model) {
	if (_has_filters()) {
		// We'll update this in internal process.
		is_dirty = true;
	} else {
		// No filters? Do this right away.
		_update_models();
	}
}

void OpenXRRenderModelManager::_on_render_model_removed(RID in_render_model) {
	if (_has_filters()) {
		// We'll update this in internal process.
		is_dirty = true;
	} else {
		// No filters? Do this right away.
		_update_models();
	}
}

void OpenXRRenderModelManager::_on_render_model_top_level_path_changed(RID in_path) {
	if (_has_filters()) {
		// We'll update this in internal process.
		is_dirty = true;
	}
}

void OpenXRRenderModelManager::_notification(int in_what) {
	// Do not run in editor!
	if (Engine::get_singleton()->is_editor_hint() || Engine::get_singleton()->is_project_manager_hint()) {
		return;
	}

	OpenXRRenderModelExtension *render_model_extension = OpenXRRenderModelExtension::get_singleton();
	RETURN_IF_NULL(render_model_extension);
	if (!render_model_extension->is_active()) {
		return;
	}

	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_update_models();

			render_model_extension->connect(CACHED_NAME("render_model_added"), member_callable(this, &OpenXRRenderModelManager::_on_render_model_added));
			render_model_extension->connect(CACHED_NAME("render_model_removed"), member_callable(this, &OpenXRRenderModelManager::_on_render_model_removed));
			render_model_extension->connect(CACHED_NAME("render_model_top_level_path_changed"), member_callable(this, &OpenXRRenderModelManager::_on_render_model_top_level_path_changed));

			if (_has_filters()) {
				set_internal_frame_enabled(true);
			}
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			render_model_extension->disconnect(CACHED_NAME("render_model_added"), member_callable(this, &OpenXRRenderModelManager::_on_render_model_added));
			render_model_extension->disconnect(CACHED_NAME("render_model_removed"), member_callable(this, &OpenXRRenderModelManager::_on_render_model_removed));
			render_model_extension->disconnect(CACHED_NAME("render_model_top_level_path_changed"), member_callable(this, &OpenXRRenderModelManager::_on_render_model_top_level_path_changed));

			set_internal_frame_enabled(false);
			is_dirty = false;
		} break;
		case NOTIFICATION_INTERNAL_FRAME: {
			if (is_dirty) {
				_update_models();
			}

			if (positional_tracker.is_valid() && !make_local_to_pose.is_empty() && container) {
				Ref<XRPose> pose = positional_tracker->get_pose(make_local_to_pose);
				if (pose.is_valid()) {
					container->set_transform(pose->get_adjusted_transform().affine_inverse());
				} else {
					container->set_transform(Transform3D());
				}
			}

			if (!_has_filters()) {
				// No need to keep calling this.
				set_internal_frame_enabled(false);
			}
		}
	}
}

PackedStringArray OpenXRRenderModelManager::get_configuration_warnings() const {
	PackedStringArray warnings;

	XROrigin3D *parent = nullptr;
	if (tracker == 0 || tracker == 1) {
		if (!make_local_to_pose.is_empty()) {
			warnings.push_back("Must specify a tracker to make node local to pose.");
		}

		parent = Object::cast_to<XROrigin3D>(get_parent());
	} else {
		Entity *node = get_parent();
		while (!parent && node) {
			parent = Object::cast_to<XROrigin3D>(node);

			node = node->get_parent();
		}
	}
	if (!parent) {
		warnings.push_back("This node must be a child of an XROrigin3D node!");
	}

	if (!GET_PROJECT_SETTING("xr/openxr/extensions/render_model")) {
		warnings.push_back("The render model extension is not enabled in project settings!");
	}

	return warnings;
}

void OpenXRRenderModelManager::set_tracker(RenderModelTracker in_tracker) {
	if (tracker != in_tracker) {
		tracker = in_tracker;
		is_dirty = true;

		if (tracker == RENDER_MODEL_TRACKER_ANY || tracker == RENDER_MODEL_TRACKER_NONE_SET) {
			xr_path = XR_NULL_PATH;
		} else if (!Engine::get_singleton()->is_editor_hint()) {
			XRSystem *xr_system = XRSystem::get_singleton();
			OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
			if (openxr_api && xr_system) {
				String toplevel_path;
				String tracker_name;
				if (tracker == RENDER_MODEL_TRACKER_LEFT_HAND) {
					tracker_name = "left_hand";
					toplevel_path = "/user/hand/left";
				} else if (tracker == RENDER_MODEL_TRACKER_RIGHT_HAND) {
					tracker_name = "right_hand";
					toplevel_path = "/user/hand/right";
				} else {
					RETURN_AFTER_ERROR_MSG("Unsupported tracker value set.");
				}

				positional_tracker = xr_system->get_tracker(tracker_name);
				if (positional_tracker.is_null()) {
					PRINT_WARNING("OpenXR: Can't find tracker " + tracker_name);
				}

				xr_path = openxr_api->get_xr_path(toplevel_path);
				if (xr_path == XR_NULL_PATH) {
					PRINT_WARNING("OpenXR: Can't find path for " + toplevel_path);
				}
			}
		}

		// Even if we now no longer have filters, we must update at least once.
		set_internal_frame_enabled(true);
	}
}

OpenXRRenderModelManager::RenderModelTracker OpenXRRenderModelManager::get_tracker() const {
	return tracker;
}

void OpenXRRenderModelManager::set_make_local_to_pose(const String &in_action_arg) {
	if (make_local_to_pose != in_action_arg) {
		make_local_to_pose = in_action_arg;

		if (container) {
			// Reset just in case. It'll be set to the correct transform
			// in our process if required.
			container->set_transform(Transform3D());
		}
	}
}

String OpenXRRenderModelManager::get_make_local_to_pose() const {
	return make_local_to_pose;
}
#endif // MODULE_GLTF_ENABLED
