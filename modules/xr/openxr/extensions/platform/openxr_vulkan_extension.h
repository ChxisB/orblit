/**************************************************************************/
/*  openxr_vulkan_extension.h                                             */

#pragma once

#include "../../util.h"
#include "../openxr_extension_wrapper.h"

#include "backends/vulkan/vulkan_hooks.h"
#include "core/containers/vector.h"

// Always include this as late as possible.
#include "../../openxr_platform_inc.h" // IWYU pragma: keep.

class OpenXRVulkanExtension : public OpenXRGraphicsExtensionWrapper, VulkanHooks {
public:
	OpenXRVulkanExtension() = default;
	virtual ~OpenXRVulkanExtension() override = default;

	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;

	virtual void on_instance_created(const XrInstance in_instance) override;
	virtual void *set_session_create_and_get_next_pointer(void *in_next_pointer) override;

	virtual bool create_vulkan_instance(const VkInstanceCreateInfo *in_vulkan_create_info, VkInstance *out_instance) override final;
	virtual bool get_physical_device(VkPhysicalDevice *out_device) override final;
	virtual bool create_vulkan_device(const VkDeviceCreateInfo *in_device_create_info, VkDevice *out_device) override final;
	virtual void set_direct_queue_family_and_index(uint32_t in_queue_family_index, uint32_t in_queue_index) override final;
	virtual bool use_subsampled_images() override final;
	virtual bool use_fragment_density_offsets() override final;
	virtual void get_fragment_density_offsets(LocalVector<VkOffset2D> &out_offets, const Vector2i &in_granularity) override final;

	virtual void get_usable_swapchain_formats(Vector<int64_t> &in_usable_swap_chains) override;
	virtual void get_usable_depth_formats(Vector<int64_t> &in_usable_swap_chains) override;
	virtual String get_swapchain_format_name(int64_t in_swapchain_format) const override;
	virtual bool get_swapchain_image_data(XrSwapchain in_swapchain, int64_t in_swapchain_format, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_sample_count, uint32_t in_array_size, void **out_swapchain_graphics_data) override;
	virtual void cleanup_swapchain_graphics_data(void **in_swapchain_graphics_data) override;
	virtual bool create_projection_fov(const XrFovf in_fov, double in_z_near, double in_z_far, Projection &out_camera_matrix) override;
	virtual RID get_texture(void *in_swapchain_graphics_data, int in_image_index) override;
	virtual RID get_density_map(void *in_swapchain_graphics_data, int in_image_index) override;

private:
	static OpenXRVulkanExtension *singleton;
	static XrGraphicsBindingVulkanKHR graphics_binding_vulkan; // declaring this as static so we don't need to know its size and we only need it once when creating our session

	struct SwapchainGraphicsData {
		bool is_multiview;
		Vector<RID> texture_rids;
		Vector<RID> density_map_rids;
	};

	bool check_graphics_api_support(XrVersion in_desired_version);

	VkInstance vulkan_instance = nullptr;
	VkPhysicalDevice vulkan_physical_device = nullptr;
	VkDevice vulkan_device = nullptr;
	uint32_t vulkan_queue_family_index = UINT32_MAX;
	uint32_t vulkan_queue_index = UINT32_MAX;

	EXT_PROTO_XRRESULT_FUNC3(xrGetVulkanGraphicsRequirements2KHR, (XrInstance), in_instance, (XrSystemId), in_system_id, (XrGraphicsRequirementsVulkanKHR *), in_graphics_requirements)
	EXT_PROTO_XRRESULT_FUNC4(xrCreateVulkanInstanceKHR, (XrInstance), in_instance, (const XrVulkanInstanceCreateInfoKHR *), in_create_info, (VkInstance *), out_vulkan_instance, (VkResult *), out_vulkan_result)
	EXT_PROTO_XRRESULT_FUNC3(xrGetVulkanGraphicsDevice2KHR, (XrInstance), in_instance, (const XrVulkanGraphicsDeviceGetInfoKHR *), in_get_info, (VkPhysicalDevice *), out_vulkan_physical_device)
	EXT_PROTO_XRRESULT_FUNC4(xrCreateVulkanDeviceKHR, (XrInstance), in_instance, (const XrVulkanDeviceCreateInfoKHR *), in_create_info, (VkDevice *), out_device, (VkResult *), out_result)
	EXT_PROTO_XRRESULT_FUNC4(xrEnumerateSwapchainImages, (XrSwapchain), in_swapchain, (uint32_t), in_image_capacity_input, (uint32_t *), in_image_count_output, (XrSwapchainImageBaseHeader *), in_images)
};
