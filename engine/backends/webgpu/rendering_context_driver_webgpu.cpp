/**************************************************************************/
/*  rendering_context_driver_webgpu.cpp                                   */
/**************************************************************************/

#include "rendering_context_driver_webgpu.h"

#include "backends/webgpu/rendering_device_driver_webgpu.h"
#include "core/error/error_macros.h"
#include "core/os/memory.h"

Error RenderingContextDriverWebGPU::initialize() {
	ERR_FAIL_COND_V_MSG(WebGPU::device_limit("maxBindGroups") == 0, ERR_UNAVAILABLE, "The WebGPU device is not ready.");
	device.name = "WebGPU";
	return OK;
}

const RenderingContextDriver::Device &RenderingContextDriverWebGPU::device_get(uint32_t p_device_index) const {
	return device;
}

uint32_t RenderingContextDriverWebGPU::device_get_count() const {
	return 1;
}

RenderingDeviceDriver *RenderingContextDriverWebGPU::driver_create() {
	return memnew(RenderingDeviceDriverWebGPU);
}

void RenderingContextDriverWebGPU::driver_free(RenderingDeviceDriver *p_driver) {
	memdelete(p_driver);
}

RenderingContextDriver::SurfaceID RenderingContextDriverWebGPU::surface_create(const void *p_platform_data) {
	// The page has one canvas and the browser loader names it, so there is no platform data to read.
	Surface *surface = memnew(Surface);
	surface->canvas = WebGPU::canvas_create();
	if (!surface->canvas.is_valid()) {
		memdelete(surface);
		ERR_FAIL_V_MSG(SurfaceID(), "The page has no canvas that takes a WebGPU context.");
	}
	return SurfaceID(surface);
}

void RenderingContextDriverWebGPU::surface_set_size(SurfaceID p_surface, uint32_t p_width, uint32_t p_height) {
	Surface *surface = reinterpret_cast<Surface *>(p_surface);
	surface->width = p_width;
	surface->height = p_height;
	surface->needs_resize = true;
}

void RenderingContextDriverWebGPU::surface_set_vsync_mode(SurfaceID p_surface, DisplaySystemEnums::VSyncMode p_vsync_mode) {
	reinterpret_cast<Surface *>(p_surface)->vsync_mode = p_vsync_mode;
}

DisplaySystemEnums::VSyncMode RenderingContextDriverWebGPU::surface_get_vsync_mode(SurfaceID p_surface) const {
	return reinterpret_cast<const Surface *>(p_surface)->vsync_mode;
}

uint32_t RenderingContextDriverWebGPU::surface_get_width(SurfaceID p_surface) const {
	return reinterpret_cast<const Surface *>(p_surface)->width;
}

uint32_t RenderingContextDriverWebGPU::surface_get_height(SurfaceID p_surface) const {
	return reinterpret_cast<const Surface *>(p_surface)->height;
}

void RenderingContextDriverWebGPU::surface_set_needs_resize(SurfaceID p_surface, bool p_needs_resize) {
	reinterpret_cast<Surface *>(p_surface)->needs_resize = p_needs_resize;
}

bool RenderingContextDriverWebGPU::surface_get_needs_resize(SurfaceID p_surface) const {
	return reinterpret_cast<const Surface *>(p_surface)->needs_resize;
}

void RenderingContextDriverWebGPU::surface_destroy(SurfaceID p_surface) {
	memdelete(reinterpret_cast<Surface *>(p_surface));
}
