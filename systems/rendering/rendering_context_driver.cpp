/**************************************************************************/
/*  rendering_context_driver.cpp                                          */

#include "rendering_context_driver.h"

RenderingContextDriver::~RenderingContextDriver() {
}

RenderingContextDriver::SurfaceID RenderingContextDriver::surface_get_from_window(DisplaySystemEnums::WindowID in_window_arg) const {
	HashMap<DisplaySystemEnums::WindowID, SurfaceID>::ConstIterator it = window_surface_map.find(in_window_arg);
	if (it != window_surface_map.end()) {
		return it->value;
	} else {
		return SurfaceID();
	}
}

Error RenderingContextDriver::window_create(DisplaySystemEnums::WindowID in_window_arg, const void *in_platform_data) {
	SurfaceID surface = surface_create(in_platform_data);
	if (surface != 0) {
		window_surface_map[in_window_arg] = surface;
		return OK;
	} else {
		return ERR_CANT_CREATE;
	}
}

void RenderingContextDriver::window_set_size(DisplaySystemEnums::WindowID in_window_arg, uint32_t in_width_arg, uint32_t in_height_arg) {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		surface_set_size(surface, in_width_arg, in_height_arg);
	}
}

void RenderingContextDriver::window_set_vsync_mode(DisplaySystemEnums::WindowID in_window_arg, DisplaySystemEnums::VSyncMode in_vsync_mode) {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		surface_set_vsync_mode(surface, in_vsync_mode);
	}
}

DisplaySystemEnums::VSyncMode RenderingContextDriver::window_get_vsync_mode(DisplaySystemEnums::WindowID in_window_arg) const {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		return surface_get_vsync_mode(surface);
	} else {
		return DisplaySystemEnums::VSYNC_DISABLED;
	}
}

void RenderingContextDriver::window_set_hdr_output_enabled(DisplaySystemEnums::WindowID in_window_arg, bool in_enabled) {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		surface_set_hdr_output_enabled(surface, in_enabled);
	}
}

bool RenderingContextDriver::window_get_hdr_output_enabled(DisplaySystemEnums::WindowID in_window_arg) const {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		return surface_get_hdr_output_enabled(surface);
	} else {
		return false;
	}
}

void RenderingContextDriver::window_set_hdr_output_reference_luminance(DisplaySystemEnums::WindowID in_window_arg, float in_reference_luminance) {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		surface_set_hdr_output_reference_luminance(surface, in_reference_luminance);
	}
}

float RenderingContextDriver::window_get_hdr_output_reference_luminance(DisplaySystemEnums::WindowID in_window_arg) const {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		return surface_get_hdr_output_reference_luminance(surface);
	} else {
		return 0.0f;
	}
}

void RenderingContextDriver::window_set_hdr_output_max_luminance(DisplaySystemEnums::WindowID in_window_arg, float in_max_luminance) {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		surface_set_hdr_output_max_luminance(surface, in_max_luminance);
	}
}

float RenderingContextDriver::window_get_hdr_output_max_luminance(DisplaySystemEnums::WindowID in_window_arg) const {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		return surface_get_hdr_output_max_luminance(surface);
	} else {
		return 0.0f;
	}
}

void RenderingContextDriver::window_set_hdr_output_linear_luminance_scale(DisplaySystemEnums::WindowID in_window_arg, float in_linear_luminance_scale) {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		surface_set_hdr_output_linear_luminance_scale(surface, in_linear_luminance_scale);
	}
}

float RenderingContextDriver::window_get_hdr_output_linear_luminance_scale(DisplaySystemEnums::WindowID in_window_arg) const {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		return surface_get_hdr_output_linear_luminance_scale(surface);
	} else {
		return 0.0f;
	}
}

float RenderingContextDriver::window_get_output_max_linear_value(DisplaySystemEnums::WindowID in_window_arg) const {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		if (surface_get_hdr_output_enabled(surface)) {
			return surface_get_hdr_output_max_value(surface);
		}
	}
	return 1.0f; // SDR
}

void RenderingContextDriver::window_destroy(DisplaySystemEnums::WindowID in_window_arg) {
	SurfaceID surface = surface_get_from_window(in_window_arg);
	if (surface) {
		surface_destroy(surface);
	}

	window_surface_map.erase(in_window_arg);
}

String RenderingContextDriver::get_driver_and_device_memory_report() const {
	String report;

	const uint32_t num_tracked_obj_types = static_cast<uint32_t>(get_tracked_object_type_count());

	report += "=== Driver Memory Report ===";

	report += "\nLaunch with --extra-gpu-memory-tracking and build with "
			  "DEBUG_ENABLED for this functionality to work.";
	report += "\nDevice memory may be unavailable if the API does not support it"
			  "(e.g. VK_EXT_device_memory_report is unsupported).";
	report += "\n";

	report += "\nTotal Driver Memory:";
	report += String::num_real(double(get_driver_total_memory()) / (1024.0 * 1024.0));
	report += " MB";
	report += "\nTotal Driver Num Allocations: ";
	report += String::num_uint64(get_driver_allocation_count());

	report += "\nTotal Device Memory:";
	report += String::num_real(double(get_device_total_memory()) / (1024.0 * 1024.0));
	report += " MB";
	report += "\nTotal Device Num Allocations: ";
	report += String::num_uint64(get_device_allocation_count());

	report += "\n\nMemory use by object type (CSV format):";
	report += "\n\nCategory; Driver memory in MB; Driver Allocation Count; "
			  "Device memory in MB; Device Allocation Count";

	for (uint32_t i = 0u; i < num_tracked_obj_types; ++i) {
		report += "\n";
		report += get_tracked_object_name(i);
		report += ";";
		report += String::num_real(double(get_driver_memory_by_object_type(i)) / (1024.0 * 1024.0));
		report += ";";
		report += String::num_uint64(get_driver_allocs_by_object_type(i));
		report += ";";
		report += String::num_real(double(get_device_memory_by_object_type(i)) / (1024.0 * 1024.0));
		report += ";";
		report += String::num_uint64(get_device_allocs_by_object_type(i));
	}

	return report;
}

const char *RenderingContextDriver::get_tracked_object_name(uint32_t in_type_index) const {
	return "Tracking Unsupported by API";
}

uint64_t RenderingContextDriver::get_tracked_object_type_count() const {
	return 0;
}

uint64_t RenderingContextDriver::get_driver_total_memory() const {
	return 0;
}

uint64_t RenderingContextDriver::get_driver_allocation_count() const {
	return 0;
}

uint64_t RenderingContextDriver::get_driver_memory_by_object_type(uint32_t) const {
	return 0;
}

uint64_t RenderingContextDriver::get_driver_allocs_by_object_type(uint32_t) const {
	return 0;
}

uint64_t RenderingContextDriver::get_device_total_memory() const {
	return 0;
}

uint64_t RenderingContextDriver::get_device_allocation_count() const {
	return 0;
}

uint64_t RenderingContextDriver::get_device_memory_by_object_type(uint32_t) const {
	return 0;
}

uint64_t RenderingContextDriver::get_device_allocs_by_object_type(uint32_t) const {
	return 0;
}
