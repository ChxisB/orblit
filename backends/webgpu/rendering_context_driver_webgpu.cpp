/**************************************************************************/
/*  rendering_context_driver_webgpu.cpp                                   */
/**************************************************************************/

#include "rendering_context_driver_webgpu.h"

#include "backends/webgpu/rendering_device_driver_webgpu.h"
#include "core/error/error_macros.h"
#include "core/os/memory.h"

Error RenderingContextDriverWebGPU::initialize() {
	RETURN_VALUE_IF_MSG(WebGPU::device_limit("maxBindGroups") == 0, ERR_UNAVAILABLE, "The WebGPU device is not ready.");
	device.name = "WebGPU";
	return OK;
}

const RenderingContextDriver::Device &RenderingContextDriverWebGPU::device_get(uint32_t in_device_index) const {
	return device;
}

uint32_t RenderingContextDriverWebGPU::device_get_count() const {
	return 1;
}

RenderingDeviceDriver *RenderingContextDriverWebGPU::driver_create() {
	return heap_new(RenderingDeviceDriverWebGPU);
}

void RenderingContextDriverWebGPU::driver_free(RenderingDeviceDriver *in_driver) {
	heap_delete(in_driver);
}

RenderingContextDriver::SurfaceID RenderingContextDriverWebGPU::surface_create(const void *in_platform_data) {
	// The page has one canvas and the browser loader names it, so there is no platform data to read.
	Surface *surface = heap_new(Surface);
	surface->canvas = WebGPU::canvas_create();
	if (!surface->canvas.is_valid()) {
		heap_delete(surface);
		RETURN_VALUE_AFTER_ERROR_MSG(SurfaceID(), "The page has no canvas that takes a WebGPU context.");
	}
	return SurfaceID(surface);
}

void RenderingContextDriverWebGPU::surface_set_size(SurfaceID in_surface, uint32_t in_width_arg, uint32_t in_height_arg) {
	Surface *surface = reinterpret_cast<Surface *>(in_surface);
	surface->width = in_width_arg;
	surface->height = in_height_arg;
	surface->needs_resize = true;
}

void RenderingContextDriverWebGPU::surface_set_vsync_mode(SurfaceID in_surface, DisplaySystemEnums::VSyncMode in_vsync_mode) {
	reinterpret_cast<Surface *>(in_surface)->vsync_mode = in_vsync_mode;
}

DisplaySystemEnums::VSyncMode RenderingContextDriverWebGPU::surface_get_vsync_mode(SurfaceID in_surface) const {
	return reinterpret_cast<const Surface *>(in_surface)->vsync_mode;
}

uint32_t RenderingContextDriverWebGPU::surface_get_width(SurfaceID in_surface) const {
	return reinterpret_cast<const Surface *>(in_surface)->width;
}

uint32_t RenderingContextDriverWebGPU::surface_get_height(SurfaceID in_surface) const {
	return reinterpret_cast<const Surface *>(in_surface)->height;
}

void RenderingContextDriverWebGPU::surface_set_needs_resize(SurfaceID in_surface, bool in_needs_resize) {
	reinterpret_cast<Surface *>(in_surface)->needs_resize = in_needs_resize;
}

bool RenderingContextDriverWebGPU::surface_get_needs_resize(SurfaceID in_surface) const {
	return reinterpret_cast<const Surface *>(in_surface)->needs_resize;
}

void RenderingContextDriverWebGPU::surface_destroy(SurfaceID in_surface) {
	heap_delete(reinterpret_cast<Surface *>(in_surface));
}
