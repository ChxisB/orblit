/**************************************************************************/
/*  openxr_d3d12_extension.h                                              */

#pragma once

#ifdef D3D12_ENABLED

#include "../../openxr_api.h"
#include "../../util.h"
#include "../openxr_extension_wrapper.h"

#include "backends/d3d12/d3d12_hooks.h"
#include "core/containers/vector.h"

// Always include this as late as possible.
#include "../../openxr_platform_inc.h"

class OpenXRD3D12Extension : public OpenXRGraphicsExtensionWrapper, D3D12Hooks {
public:
	virtual HashMap<String, bool *> get_requested_extensions(XrVersion in_version_arg) override;

	virtual void on_instance_created(const XrInstance in_instance) override;
	virtual void *set_session_create_and_get_next_pointer(void *in_next_pointer) override;

	virtual D3D_FEATURE_LEVEL get_feature_level() const override final;
	virtual LUID get_adapter_luid() const override final;
	virtual void set_device(ID3D12Device *in_device_arg) override final;
	virtual void set_command_queue(ID3D12CommandQueue *in_queue_arg) override final;
	virtual void cleanup_device() override final;

	virtual void get_usable_swapchain_formats(Vector<int64_t> &in_usable_swap_chains) override;
	virtual void get_usable_depth_formats(Vector<int64_t> &in_usable_swap_chains) override;
	virtual String get_swapchain_format_name(int64_t in_swapchain_format) const override;
	virtual bool get_swapchain_image_data(XrSwapchain in_swapchain, int64_t in_swapchain_format, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_sample_count, uint32_t in_array_size, void **out_swapchain_graphics_data) override;
	virtual void cleanup_swapchain_graphics_data(void **in_swapchain_graphics_data) override;
	virtual bool create_projection_fov(const XrFovf in_fov, double in_z_near, double in_z_far, Projection &out_camera_matrix) override;
	virtual RID get_texture(void *in_swapchain_graphics_data, int in_image_index) override;
	virtual RID get_density_map(void *in_swapchain_graphics_data, int in_image_index) override { return RID(); }

private:
	static OpenXRD3D12Extension *singleton;

	static XrGraphicsBindingD3D12KHR graphics_binding_d3d12;

	struct SwapchainGraphicsData {
		bool is_multiview;
		Vector<RID> texture_rids;
	};

	EXT_PROTO_XRRESULT_FUNC3(xrGetD3D12GraphicsRequirementsKHR, (XrInstance), in_instance, (XrSystemId), in_system_id, (XrGraphicsRequirementsD3D12KHR *), in_graphics_requirements)
	EXT_PROTO_XRRESULT_FUNC4(xrEnumerateSwapchainImages, (XrSwapchain), in_swapchain, (uint32_t), in_image_capacity_input, (uint32_t *), in_image_count_output, (XrSwapchainImageBaseHeader *), in_images)

	Microsoft::WRL::ComPtr<ID3D12Device> graphics_device;
	Microsoft::WRL::ComPtr<ID3D12CommandQueue> command_queue;
};

#endif // D3D12_ENABLED
