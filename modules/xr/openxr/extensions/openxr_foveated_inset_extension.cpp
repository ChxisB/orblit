/**************************************************************************/
/*  openxr_foveated_inset_extension.cpp                                   */

#include "openxr_foveated_inset_extension.h"

#include "../scene/openxr_foveated_inset_viewport.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h" // IWYU pragma: keep. Used via `Entity::get_window()`.
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/rendering_system_globals.h"
#include "systems/xr/xr_system.h"

OpenXRFoveatedInsetExtension *OpenXRFoveatedInsetExtension::singleton = nullptr;

OpenXRFoveatedInsetExtension *OpenXRFoveatedInsetExtension::get_singleton() {
	return singleton;
}

OpenXRFoveatedInsetExtension::OpenXRFoveatedInsetExtension() {
	singleton = this;
}

OpenXRFoveatedInsetExtension::~OpenXRFoveatedInsetExtension() {
	singleton = nullptr;
}

HashMap<String, bool *> OpenXRFoveatedInsetExtension::get_requested_extensions(XrVersion in_version_arg) {
	HashMap<String, bool *> request_extensions;

	// Only request our extensions if we're attempting to use foveated inset.
	int view_configuration_setting = GET_PROJECT_SETTING("xr/openxr/view_configuration");
	if (in_version_arg < XR_API_VERSION_1_1_0 && view_configuration_setting == 2) {
		// Extension was replaced in OpenXR 1.1, use `XR_VARJO_quad_views` in OpenXR 1.0.
		// Note: we currently always include this as there is a dependency with `XR_VARJO_foveated_rendering`.
		request_extensions[XR_VARJO_QUAD_VIEWS_EXTENSION_NAME] = &varjo_ext_available;

		// This enables eye tracked foveated inset support.
		request_extensions[XR_VARJO_FOVEATED_RENDERING_EXTENSION_NAME] = &varjo_foveated_rendering_ext_available;
	}

	return request_extensions;
}

void OpenXRFoveatedInsetExtension::on_session_created(const XrSession in_session_arg) {
	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_IF_NULL(openxr_api);

	// We must create a tracker for our foveated inset if we use the foveated inset rendering.
	if (openxr_api->get_view_configuration() == XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO_WITH_FOVEATED_INSET) {
		XRSystem *xr_system = XRSystem::get_singleton();
		RETURN_IF_NULL(xr_system);

		foveated_inset.instantiate();
		foveated_inset->set_tracker_type(XRSystem::TRACKER_CAMERA);
		foveated_inset->set_tracker_name(XR_TRACKER_INSET);
		foveated_inset->set_tracker_desc("Foveated Inset View");
		xr_system->add_tracker(foveated_inset);
	}
}

void OpenXRFoveatedInsetExtension::on_state_ready() {
	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_IF_NULL(openxr_api);

	// It's too early in `on_session_created` to create our viewport.
	// It would be nicer if we could do this earlier...
	bool create_inset_viewport = GET_PROJECT_SETTING("xr/openxr/create_default_foveated_inset_viewport");
	if (openxr_api->get_view_configuration() == XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO_WITH_FOVEATED_INSET && create_inset_viewport) {
		OS *os = OS::get_singleton();
		RETURN_IF_NULL(os);

		MainLoop *main_loop = os->get_main_loop();
		RETURN_IF_NULL(main_loop);

		Stage *scene_tree = Object::cast_to<Stage>(main_loop);
		RETURN_IF_NULL(scene_tree);

		Entity *root = scene_tree->get_root();
		RETURN_IF_NULL(root);

		inset_viewport = heap_new(OpenXRFoveatedInsetViewport);
		inset_viewport->set_name("OpenXRFoveatedInsetViewport");
		root->add_child(inset_viewport);
	}
}

void OpenXRFoveatedInsetExtension::on_session_destroyed() {
	XRSystem *xr_system = XRSystem::get_singleton();
	RETURN_IF_NULL(xr_system);

	if (inset_viewport) {
		Entity *parent = inset_viewport->get_parent();
		if (parent) {
			parent->remove_child(inset_viewport);
		}
		inset_viewport->queue_destroy();
		inset_viewport = nullptr;
	}

	_free_swapchains();

	if (foveated_inset.is_valid()) {
		xr_system->remove_tracker(foveated_inset);
		foveated_inset.unref();
	}
}

void OpenXRFoveatedInsetExtension::on_process() {
	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_IF_NULL(openxr_api);

	if (foveated_inset.is_valid()) {
		// We use the same center transform here as for our head tracker.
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

		foveated_inset->set_pose("default", head_transform, head_linear_velocity, head_angular_velocity, head_confidence);
	}
}

TypedArray<Projection> OpenXRFoveatedInsetExtension::get_camera_projections(const StringName &in_tracker_name, double in_aspect, double in_z_near, double in_z_far) {
	TypedArray<Projection> camera_projections;

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_VALUE_IF_NULL(openxr_api, camera_projections);

	if (in_tracker_name == XR_TRACKER_INSET) {
		if (openxr_api->get_view_configuration() != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO_WITH_FOVEATED_INSET) {
			// It's possible our application was configured to support foveated inset,
			// but the current hardware used does not support it.
			return camera_projections;
		}

		RETURN_VALUE_IF(openxr_api->get_view_count() != 4, camera_projections);

		for (uint32_t v = 2; v < 4; v++) {
			Projection cm;
			openxr_api->get_view_projection(v, in_z_near, in_z_far, cm);
			camera_projections.push_back(cm);
		}
	}

	return camera_projections;
}

TypedArray<Transform3D> OpenXRFoveatedInsetExtension::get_camera_offsets(const StringName &in_tracker_name) {
	TypedArray<Transform3D> camera_offsets;

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_VALUE_IF_NULL(openxr_api, camera_offsets);

	if (in_tracker_name == XR_TRACKER_INSET) {
		if (openxr_api->get_view_configuration() != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO_WITH_FOVEATED_INSET) {
			// It's possible our application was configured to support foveated inset,
			// but the current hardware used does not support it.
			return camera_offsets;
		}

		RETURN_VALUE_IF(openxr_api->get_view_count() != 4, camera_offsets);

		XRSystem *xr_system = XRSystem::get_singleton();
		RETURN_VALUE_IF_NULL(xr_system, camera_offsets);

		double world_scale = xr_system->get_world_scale();

		for (uint32_t v = 2; v < 4; v++) {
			Transform3D t;
			openxr_api->get_view_offset(v, t);

			// Apply our world scale
			t.origin *= world_scale;

			camera_offsets.push_back(t);
		}
	}

	return camera_offsets;
}

Size2i OpenXRFoveatedInsetExtension::get_render_size() {
	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_VALUE_IF_NULL(openxr_api, Size2i());

#ifdef DEBUG_ENABLED
	// Views 2 and 3 should have the same size!
	RETURN_VALUE_IF(openxr_api->get_recommended_view_size(2) != openxr_api->get_recommended_view_size(3), Size2i());
#endif

	return openxr_api->get_recommended_view_size(2);
}

void OpenXRFoveatedInsetExtension::register_viewport(RID in_viewport) {
	RenderingSystem *rendering_system = RenderingSystem::get_singleton();
	RETURN_IF_NULL(rendering_system);

	rendering_system->call_on_render_thread(member_callable(this, &OpenXRFoveatedInsetExtension::_register_viewport_rt).bind(in_viewport));
}

void OpenXRFoveatedInsetExtension::unregister_viewport(RID in_viewport) {
	RenderingSystem *rendering_system = RenderingSystem::get_singleton();
	RETURN_IF_NULL(rendering_system);

	rendering_system->call_on_render_thread(member_callable(this, &OpenXRFoveatedInsetExtension::_unregister_viewport_rt).bind(in_viewport));
}

void OpenXRFoveatedInsetExtension::_register_viewport_rt(RID in_viewport) {
	render_state.viewports.push_back(in_viewport);
}

void OpenXRFoveatedInsetExtension::_unregister_viewport_rt(RID in_viewport) {
	render_state.viewports.erase(in_viewport);
}

void OpenXRFoveatedInsetExtension::on_pre_render() {
	if (render_state.viewports.size() == 0) {
		return;
	} else if (render_state.viewports.size() > 1) {
		PRINT_WARNING("Multiple OpenXRFoveatedInsetViewport nodes are active, using the first.");
	}

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_IF_NULL(openxr_api);

	if (openxr_api->get_view_configuration() != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO_WITH_FOVEATED_INSET) {
		return;
	}

	RenderingSystem *rendering_system = RenderingSystem::get_singleton();
	RETURN_IF_NULL(rendering_system);

	RID render_target = rendering_system->viewport_get_render_target(render_state.viewports[0]);
	if (!render_target.is_valid()) {
		return;
	}

	// Check if we need to update our swap chains.
	Size2i new_size = openxr_api->get_recommended_view_size(2);
	if (render_state.size != new_size) {
		_free_swapchains();

		int64_t color_swapchain_format = openxr_api->get_color_swapchain_format();
		if (color_swapchain_format != 0) {
			if (!render_state.swapchains[SWAPCHAIN_COLOR].create(0, XR_SWAPCHAIN_USAGE_SAMPLED_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_MUTABLE_FORMAT_BIT, color_swapchain_format, new_size.width, new_size.height, 1, 2, true)) {
				return;
			}

			openxr_api->set_object_name(XR_OBJECT_TYPE_SWAPCHAIN, uint64_t(render_state.swapchains[SWAPCHAIN_COLOR].get_swapchain()), "Inset color swapchain");
		}

		// TODO check depth swapchain.

		// Our new size is now applicable.
		render_state.size = new_size;

		// Set projections for views 2 and 3.
		for (uint32_t i = 2; i < 4; i++) {
			openxr_api->set_projection_view_swapchain_rt(i, render_state.swapchains[SWAPCHAIN_COLOR].get_swapchain(), i - 2, new_size);
		}

		// TODO Set depth for views 2 and 3.
	}

	// Check if we need to acquire our swap chains.
	for (int i = 0; i < SWAPCHAIN_MAX; i++) {
		if (!render_state.swapchains[i].is_image_acquired() && render_state.swapchains[i].get_swapchain() != XR_NULL_HANDLE) {
			bool should_render = true;
			if (!render_state.swapchains[i].acquire(should_render)) {
				return;
			}
		}
	}

	// Set our swapchains on our render target.
	RID color_texture = render_state.swapchains[SWAPCHAIN_COLOR].get_image();
	RID depth_texture = render_state.swapchains[SWAPCHAIN_DEPTH].get_image();
	RSG::texture_storage->render_target_set_override(render_target, color_texture, depth_texture, RID(), RID());
}

void OpenXRFoveatedInsetExtension::on_post_render() {
	if (render_state.viewports.size() == 0) {
		return;
	}

	OpenXRAPI *openxr_api = OpenXRAPI::get_singleton();
	RETURN_IF_NULL(openxr_api);

	if (openxr_api->get_view_configuration() != XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO_WITH_FOVEATED_INSET) {
		return;
	}

	// Release our swapchain image if we acquired it.
	for (int i = 0; i < SWAPCHAIN_MAX; i++) {
		if (render_state.swapchains[i].is_image_acquired()) {
			render_state.swapchains[i].release();
		}
	}
}

void OpenXRFoveatedInsetExtension::_free_swapchains() {
	for (int i = 0; i < SWAPCHAIN_MAX; i++) {
		render_state.swapchains[i].queue_free();
	}
}
