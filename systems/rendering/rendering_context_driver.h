/**************************************************************************/
/*  rendering_context_driver.h                                            */

#pragma once

#include "core/containers/hash_map.h"
#include "core/string/ustring.h"
#include "systems/display/display_system_enums.h"

#include <cstdint>

class RenderingDeviceDriver;

class RenderingContextDriver {
public:
	typedef uint64_t SurfaceID;

private:
	HashMap<DisplaySystemEnums::WindowID, SurfaceID> window_surface_map;

public:
	SurfaceID surface_get_from_window(DisplaySystemEnums::WindowID in_window_arg) const;
	Error window_create(DisplaySystemEnums::WindowID in_window_arg, const void *in_platform_data);
	void window_set_size(DisplaySystemEnums::WindowID in_window_arg, uint32_t in_width_arg, uint32_t in_height_arg);
	void window_set_vsync_mode(DisplaySystemEnums::WindowID in_window_arg, DisplaySystemEnums::VSyncMode in_vsync_mode);
	DisplaySystemEnums::VSyncMode window_get_vsync_mode(DisplaySystemEnums::WindowID in_window_arg) const;
	void window_set_hdr_output_enabled(DisplaySystemEnums::WindowID in_window_arg, bool in_enabled);
	bool window_get_hdr_output_enabled(DisplaySystemEnums::WindowID in_window_arg) const;
	void window_set_hdr_output_reference_luminance(DisplaySystemEnums::WindowID in_window_arg, float in_reference_luminance);
	float window_get_hdr_output_reference_luminance(DisplaySystemEnums::WindowID in_window_arg) const;
	void window_set_hdr_output_max_luminance(DisplaySystemEnums::WindowID in_window_arg, float in_max_luminance);
	float window_get_hdr_output_max_luminance(DisplaySystemEnums::WindowID in_window_arg) const;
	void window_set_hdr_output_linear_luminance_scale(DisplaySystemEnums::WindowID in_window_arg, float in_linear_luminance_scale);
	float window_get_hdr_output_linear_luminance_scale(DisplaySystemEnums::WindowID in_window_arg) const;
	float window_get_output_max_linear_value(DisplaySystemEnums::WindowID in_window_arg) const;
	void window_destroy(DisplaySystemEnums::WindowID in_window_arg);

public:
	// Not an enum as these values are matched against values returned by
	// the various drivers, which report them in uint32_t. Casting to an
	// enum value is dangerous in this case as we don't actually know what
	// range the driver is reporting a value in.
	struct Vendor {
		constexpr static uint32_t VENDOR_UNKNOWN = 0x0;
		constexpr static uint32_t VENDOR_AMD = 0x1002;
		constexpr static uint32_t VENDOR_IMGTEC = 0x1010;
		constexpr static uint32_t VENDOR_APPLE = 0x106B;
		constexpr static uint32_t VENDOR_NVIDIA = 0x10DE;
		constexpr static uint32_t VENDOR_ARM = 0x13B5;
		constexpr static uint32_t VENDOR_MICROSOFT = 0x1414;
		constexpr static uint32_t VENDOR_QUALCOMM = 0x5143;
		constexpr static uint32_t VENDOR_INTEL = 0x8086;
	};

	enum DeviceType {
		DEVICE_TYPE_OTHER = 0x0,
		DEVICE_TYPE_INTEGRATED_GPU = 0x1,
		DEVICE_TYPE_DISCRETE_GPU = 0x2,
		DEVICE_TYPE_VIRTUAL_GPU = 0x3,
		DEVICE_TYPE_CPU = 0x4,
		DEVICE_TYPE_MAX = 0x5
	};

	struct Device {
		String name = "Unknown";
		uint32_t vendor = Vendor::VENDOR_UNKNOWN;
		DeviceType type = DEVICE_TYPE_OTHER;
	};

	virtual ~RenderingContextDriver();
	virtual Error initialize() = 0;
	virtual const Device &device_get(uint32_t in_device_index) const = 0;
	virtual uint32_t device_get_count() const = 0;
	virtual bool device_supports_present(uint32_t in_device_index, SurfaceID in_surface) const = 0;
	virtual RenderingDeviceDriver *driver_create() = 0;
	virtual void driver_free(RenderingDeviceDriver *in_driver) = 0;
	virtual SurfaceID surface_create(const void *in_platform_data) = 0;
	virtual void surface_set_size(SurfaceID in_surface, uint32_t in_width_arg, uint32_t in_height_arg) = 0;
	virtual void surface_set_vsync_mode(SurfaceID in_surface, DisplaySystemEnums::VSyncMode in_vsync_mode) = 0;
	virtual DisplaySystemEnums::VSyncMode surface_get_vsync_mode(SurfaceID in_surface) const = 0;
	virtual void surface_set_hdr_output_enabled(SurfaceID in_surface, bool in_enabled) = 0;
	virtual bool surface_get_hdr_output_enabled(SurfaceID in_surface) const = 0;
	virtual void surface_set_hdr_output_reference_luminance(SurfaceID in_surface, float in_reference_luminance) = 0;
	virtual float surface_get_hdr_output_reference_luminance(SurfaceID in_surface) const = 0;
	virtual void surface_set_hdr_output_max_luminance(SurfaceID in_surface, float in_max_luminance) = 0;
	virtual float surface_get_hdr_output_max_luminance(SurfaceID in_surface) const = 0;
	virtual void surface_set_hdr_output_linear_luminance_scale(SurfaceID in_surface, float in_linear_luminance_scale) = 0;
	virtual float surface_get_hdr_output_linear_luminance_scale(SurfaceID in_surface) const = 0;
	virtual float surface_get_hdr_output_max_value(SurfaceID in_surface) const = 0;
	virtual uint32_t surface_get_width(SurfaceID in_surface) const = 0;
	virtual uint32_t surface_get_height(SurfaceID in_surface) const = 0;
	virtual void surface_set_needs_resize(SurfaceID in_surface, bool in_needs_resize) = 0;
	virtual bool surface_get_needs_resize(SurfaceID in_surface) const = 0;
	virtual void surface_destroy(SurfaceID in_surface) = 0;
	virtual bool is_debug_utils_enabled() const = 0;

	String get_driver_and_device_memory_report() const;

	virtual const char *get_tracked_object_name(uint32_t in_type_index) const;
	virtual uint64_t get_tracked_object_type_count() const;

	virtual uint64_t get_driver_total_memory() const;
	virtual uint64_t get_driver_allocation_count() const;
	virtual uint64_t get_driver_memory_by_object_type(uint32_t in_type_arg) const;
	virtual uint64_t get_driver_allocs_by_object_type(uint32_t in_type_arg) const;

	virtual uint64_t get_device_total_memory() const;
	virtual uint64_t get_device_allocation_count() const;
	virtual uint64_t get_device_memory_by_object_type(uint32_t in_type_arg) const;
	virtual uint64_t get_device_allocs_by_object_type(uint32_t in_type_arg) const;
};
