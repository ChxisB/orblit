/**************************************************************************/
/*  rendering_context_driver_webgpu.h                                     */
/**************************************************************************/

#pragma once

#include "backends/webgpu/webgpu_binding.h"
#include "systems/rendering/rendering_context_driver.h"

// One browser device and the page canvas. The device is asked for before this is made,
// because the browser answers late and the engine starts up in one step.
class RenderingContextDriverWebGPU final : public RenderingContextDriver {
public:
	// The canvas has no HDR output, and the browser paces frames itself, so a surface keeps only its size.
	struct Surface {
		WebGPU::Canvas canvas;
		uint32_t width = 0;
		uint32_t height = 0;
		DisplaySystemEnums::VSyncMode vsync_mode = DisplaySystemEnums::VSYNC_ENABLED;
		bool needs_resize = false;
	};

private:
	Device device;

public:
	Error initialize() override;
	const Device &device_get(uint32_t p_device_index) const override;
	uint32_t device_get_count() const override;
	bool device_supports_present(uint32_t p_device_index, SurfaceID p_surface) const override { return true; }
	RenderingDeviceDriver *driver_create() override;
	void driver_free(RenderingDeviceDriver *p_driver) override;
	SurfaceID surface_create(const void *p_platform_data) override;
	void surface_set_size(SurfaceID p_surface, uint32_t p_width, uint32_t p_height) override;
	void surface_set_vsync_mode(SurfaceID p_surface, DisplaySystemEnums::VSyncMode p_vsync_mode) override;
	DisplaySystemEnums::VSyncMode surface_get_vsync_mode(SurfaceID p_surface) const override;
	void surface_set_hdr_output_enabled(SurfaceID p_surface, bool p_enabled) override {}
	bool surface_get_hdr_output_enabled(SurfaceID p_surface) const override { return false; }
	void surface_set_hdr_output_reference_luminance(SurfaceID p_surface, float p_reference_luminance) override {}
	float surface_get_hdr_output_reference_luminance(SurfaceID p_surface) const override { return 0.0f; }
	void surface_set_hdr_output_max_luminance(SurfaceID p_surface, float p_max_luminance) override {}
	float surface_get_hdr_output_max_luminance(SurfaceID p_surface) const override { return 0.0f; }
	void surface_set_hdr_output_linear_luminance_scale(SurfaceID p_surface, float p_linear_luminance_scale) override {}
	float surface_get_hdr_output_linear_luminance_scale(SurfaceID p_surface) const override { return 0.0f; }
	float surface_get_hdr_output_max_value(SurfaceID p_surface) const override { return 1.0f; }
	uint32_t surface_get_width(SurfaceID p_surface) const override;
	uint32_t surface_get_height(SurfaceID p_surface) const override;
	void surface_set_needs_resize(SurfaceID p_surface, bool p_needs_resize) override;
	bool surface_get_needs_resize(SurfaceID p_surface) const override;
	void surface_destroy(SurfaceID p_surface) override;
	bool is_debug_utils_enabled() const override { return false; }
};
