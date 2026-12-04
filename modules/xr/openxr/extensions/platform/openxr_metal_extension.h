/**************************************************************************/
/*  openxr_metal_extension.h                                              */

#pragma once

#include "../../util.h"
#include "../openxr_extension_wrapper.h"

#include "core/containers/vector.h"

// Always include this as late as possible.
#include "../../openxr_platform_inc.h" // IWYU pragma: keep.

class OpenXRMetalExtension : public OpenXRGraphicsExtensionWrapper {
public:
	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;

	virtual void on_instance_created(const XrInstance in_instance) override;
	virtual void *set_session_create_and_get_next_pointer(void *in_next_pointer) override;

	virtual void get_usable_swapchain_formats(Vector<int64_t> &in_usable_swap_chains) override;
	virtual void get_usable_depth_formats(Vector<int64_t> &in_usable_swap_chains) override;
	virtual String get_swapchain_format_name(int64_t in_swapchain_format) const override;
	virtual bool get_swapchain_image_data(XrSwapchain in_swapchain, int64_t in_swapchain_format, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_sample_count, uint32_t in_array_size, void **out_swapchain_graphics_data) override;
	virtual void cleanup_swapchain_graphics_data(void **in_swapchain_graphics_data) override;
	virtual bool create_projection_fov(const XrFovf in_fov, double in_z_near, double in_z_far, Projection &out_camera_matrix) override;
	virtual RID get_texture(void *in_swapchain_graphics_data, int in_image_index) override;
	virtual RID get_density_map(void *in_swapchain_graphics_data, int in_image_index) override { return RID(); }

private:
	static XrGraphicsBindingMetalKHR graphics_binding_metal;

	struct SwapchainGraphicsData {
		bool is_multiview;
		Vector<RID> texture_rids;
	};

	bool check_graphics_api_support();

	EXT_PROTO_XRRESULT_FUNC3(xrGetMetalGraphicsRequirementsKHR, (XrInstance), in_instance, (XrSystemId), in_system_id, (XrGraphicsRequirementsMetalKHR *), in_graphics_requirements)
	EXT_PROTO_XRRESULT_FUNC4(xrEnumerateSwapchainImages, (XrSwapchain), in_swapchain, (uint32_t), in_image_capacity_input, (uint32_t *), in_image_count_output, (XrSwapchainImageBaseHeader *), in_images)
};
