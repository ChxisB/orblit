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
	const Device &device_get(uint32_t in_device_index) const override;
	uint32_t device_get_count() const override;
	bool device_supports_present(uint32_t in_device_index, SurfaceID in_surface) const override { return true; }
	RenderingDeviceDriver *driver_create() override;
	void driver_free(RenderingDeviceDriver *in_driver) override;
	SurfaceID surface_create(const void *in_platform_data) override;
	void surface_set_size(SurfaceID in_surface, uint32_t in_width_arg, uint32_t in_height_arg) override;
	void surface_set_vsync_mode(SurfaceID in_surface, DisplaySystemEnums::VSyncMode in_vsync_mode) override;
	DisplaySystemEnums::VSyncMode surface_get_vsync_mode(SurfaceID in_surface) const override;
	void surface_set_hdr_output_enabled(SurfaceID in_surface, bool in_enabled) override {}
	bool surface_get_hdr_output_enabled(SurfaceID in_surface) const override { return false; }
	void surface_set_hdr_output_reference_luminance(SurfaceID in_surface, float in_reference_luminance) override {}
	float surface_get_hdr_output_reference_luminance(SurfaceID in_surface) const override { return 0.0f; }
	void surface_set_hdr_output_max_luminance(SurfaceID in_surface, float in_max_luminance) override {}
	float surface_get_hdr_output_max_luminance(SurfaceID in_surface) const override { return 0.0f; }
	void surface_set_hdr_output_linear_luminance_scale(SurfaceID in_surface, float in_linear_luminance_scale) override {}
	float surface_get_hdr_output_linear_luminance_scale(SurfaceID in_surface) const override { return 0.0f; }
	float surface_get_hdr_output_max_value(SurfaceID in_surface) const override { return 1.0f; }
	uint32_t surface_get_width(SurfaceID in_surface) const override;
	uint32_t surface_get_height(SurfaceID in_surface) const override;
	void surface_set_needs_resize(SurfaceID in_surface, bool in_needs_resize) override;
	bool surface_get_needs_resize(SurfaceID in_surface) const override;
	void surface_destroy(SurfaceID in_surface) override;
	bool is_debug_utils_enabled() const override { return false; }
};
