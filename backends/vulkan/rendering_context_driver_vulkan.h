/**************************************************************************/
/*  rendering_context_driver_vulkan.h                                     */

#pragma once

#ifdef VULKAN_ENABLED

#include "core/containers/hash_set.h"
#include "core/containers/local_vector.h"
#include "systems/rendering/rendering_context_driver.h"

#if defined(DEBUG_ENABLED)
#define VK_TRACK_DRIVER_MEMORY
#define VK_TRACK_DEVICE_MEMORY
#endif

#include <backends/vulkan/vulkan.h>

class RenderingContextDriverVulkan : public RenderingContextDriver {
public:
	struct Functions {
		// Physical device.
		PFN_vkGetPhysicalDeviceFeatures2 GetPhysicalDeviceFeatures2 = nullptr;
		PFN_vkGetPhysicalDeviceProperties2 GetPhysicalDeviceProperties2 = nullptr;

		// Device.
		PFN_vkGetDeviceProcAddr GetDeviceProcAddr = nullptr;

		// Surfaces.
		PFN_vkGetPhysicalDeviceSurfaceSupportKHR GetPhysicalDeviceSurfaceSupportKHR = nullptr;
		PFN_vkGetPhysicalDeviceSurfaceFormatsKHR GetPhysicalDeviceSurfaceFormatsKHR = nullptr;
		PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR GetPhysicalDeviceSurfaceCapabilitiesKHR = nullptr;
		PFN_vkGetPhysicalDeviceSurfacePresentModesKHR GetPhysicalDeviceSurfacePresentModesKHR = nullptr;

		// Debug utils.
		PFN_vkCreateDebugUtilsMessengerEXT CreateDebugUtilsMessengerEXT = nullptr;
		PFN_vkDestroyDebugUtilsMessengerEXT DestroyDebugUtilsMessengerEXT = nullptr;
		PFN_vkCmdBeginDebugUtilsLabelEXT CmdBeginDebugUtilsLabelEXT = nullptr;
		PFN_vkCmdEndDebugUtilsLabelEXT CmdEndDebugUtilsLabelEXT = nullptr;
		PFN_vkSetDebugUtilsObjectNameEXT SetDebugUtilsObjectNameEXT = nullptr;

		bool debug_util_functions_available() const {
			return CreateDebugUtilsMessengerEXT != nullptr &&
					DestroyDebugUtilsMessengerEXT != nullptr &&
					CmdBeginDebugUtilsLabelEXT != nullptr &&
					CmdEndDebugUtilsLabelEXT != nullptr &&
					SetDebugUtilsObjectNameEXT != nullptr;
		}

		// Debug report.
		PFN_vkCreateDebugReportCallbackEXT CreateDebugReportCallbackEXT = nullptr;
		PFN_vkDebugReportMessageEXT DebugReportMessageEXT = nullptr;
		PFN_vkDestroyDebugReportCallbackEXT DestroyDebugReportCallbackEXT = nullptr;

		// Debug marker extensions.
		PFN_vkCmdDebugMarkerBeginEXT CmdDebugMarkerBeginEXT = nullptr;
		PFN_vkCmdDebugMarkerEndEXT CmdDebugMarkerEndEXT = nullptr;
		PFN_vkCmdDebugMarkerInsertEXT CmdDebugMarkerInsertEXT = nullptr;
		PFN_vkDebugMarkerSetObjectNameEXT DebugMarkerSetObjectNameEXT = nullptr;

		bool debug_report_functions_available() const {
			return CreateDebugReportCallbackEXT != nullptr &&
					DebugReportMessageEXT != nullptr &&
					DestroyDebugReportCallbackEXT != nullptr;
		}
	};

private:
	struct DeviceQueueFamilies {
		TightLocalVector<VkQueueFamilyProperties> properties;
	};

	VkInstance instance = VK_NULL_HANDLE;
	uint32_t instance_api_version = VK_API_VERSION_1_0;
	HashMap<CharString, bool> requested_instance_extensions;
	HashSet<CharString> enabled_instance_extension_names;
	TightLocalVector<Device> driver_devices;
	TightLocalVector<VkPhysicalDevice> physical_devices;
	TightLocalVector<DeviceQueueFamilies> device_queue_families;
	VkDebugUtilsMessengerEXT debug_messenger = VK_NULL_HANDLE;
	VkDebugReportCallbackEXT debug_report = VK_NULL_HANDLE;
	Functions functions;

	Error _initialize_vulkan_version();
	void _register_requested_instance_extension(const CharString &in_extension_name, bool in_required);
	Error _initialize_instance_extensions();
	Error _initialize_instance();
	Error _initialize_devices();

	// Static callbacks.
	static VKAPI_ATTR VkBool32 VKAPI_CALL _debug_messenger_callback(VkDebugUtilsMessageSeverityFlagBitsEXT in_message_severity, VkDebugUtilsMessageTypeFlagsEXT in_message_type, const VkDebugUtilsMessengerCallbackDataEXT *in_callback_data, void *in_user_data);
	static VKAPI_ATTR VkBool32 VKAPI_CALL _debug_report_callback(VkDebugReportFlagsEXT in_flags_arg, VkDebugReportObjectTypeEXT in_object_type, uint64_t in_object, size_t in_location, int32_t in_message_code, const char *in_layer_prefix, const char *in_message, void *in_user_data);
	// Debug marker extensions.
	VkDebugReportObjectTypeEXT _convert_to_debug_report_objectType(VkObjectType in_object_type);

protected:
	Error _find_validation_layers(TightLocalVector<const char *> &out_layer_names) const;

	// Can be overridden by platform-specific drivers.
	virtual const char *_get_platform_surface_extension() const { return nullptr; }
	virtual bool _use_validation_layers() const;
	virtual Error _create_vulkan_instance(const VkInstanceCreateInfo *in_create_info, VkInstance *out_instance);

public:
	virtual Error initialize() override;
	virtual const Device &device_get(uint32_t in_device_index) const override;
	virtual uint32_t device_get_count() const override;
	virtual bool device_supports_present(uint32_t in_device_index, SurfaceID in_surface) const override;
	virtual RenderingDeviceDriver *driver_create() override;
	virtual void driver_free(RenderingDeviceDriver *in_driver) override;
	virtual SurfaceID surface_create(const void *in_platform_data) override;
	virtual void surface_set_size(SurfaceID in_surface, uint32_t in_width_arg, uint32_t in_height_arg) override;
	virtual void surface_set_vsync_mode(SurfaceID in_surface, DisplaySystemEnums::VSyncMode in_vsync_mode) override;
	virtual DisplaySystemEnums::VSyncMode surface_get_vsync_mode(SurfaceID in_surface) const override;
	virtual void surface_set_hdr_output_enabled(SurfaceID in_surface, bool in_enabled) override;
	virtual bool surface_get_hdr_output_enabled(SurfaceID in_surface) const override;
	virtual void surface_set_hdr_output_reference_luminance(SurfaceID in_surface, float in_reference_luminance) override;
	virtual float surface_get_hdr_output_reference_luminance(SurfaceID in_surface) const override;
	virtual void surface_set_hdr_output_max_luminance(SurfaceID in_surface, float in_max_luminance) override;
	virtual float surface_get_hdr_output_max_luminance(SurfaceID in_surface) const override;
	virtual void surface_set_hdr_output_linear_luminance_scale(SurfaceID in_surface, float in_linear_luminance_scale) override;
	virtual float surface_get_hdr_output_linear_luminance_scale(SurfaceID in_surface) const override;
	virtual float surface_get_hdr_output_max_value(SurfaceID in_surface) const override;
	virtual uint32_t surface_get_width(SurfaceID in_surface) const override;
	virtual uint32_t surface_get_height(SurfaceID in_surface) const override;
	virtual void surface_set_needs_resize(SurfaceID in_surface, bool in_needs_resize) override;
	virtual bool surface_get_needs_resize(SurfaceID in_surface) const override;
	virtual void surface_destroy(SurfaceID in_surface) override;
	virtual bool is_debug_utils_enabled() const override;
	virtual bool is_colorspace_externally_managed() const { return false; }
	bool is_colorspace_supported() const;

	// Vulkan-only methods.
	struct Surface {
		VkSurfaceKHR vk_surface = VK_NULL_HANDLE;
		uint32_t width = 0;
		uint32_t height = 0;
		DisplaySystemEnums::VSyncMode vsync_mode = DisplaySystemEnums::VSYNC_ENABLED;
		bool needs_resize = false;

		bool hdr_output = false;
		// BT.2408 recommendation of 203 nits for HDR Reference White, rounded to 200
		// to be a more pleasant player-facing value.
		float hdr_reference_luminance = 200.0f;
		float hdr_max_luminance = 1000.0f;
		float hdr_linear_luminance_scale = 100.0f;
	};

	VkInstance instance_get() const;
	VkPhysicalDevice physical_device_get(uint32_t in_device_index) const;
	uint32_t queue_family_get_count(uint32_t in_device_index) const;
	VkQueueFamilyProperties queue_family_get(uint32_t in_device_index, uint32_t in_queue_family_index) const;
	bool queue_family_supports_present(VkPhysicalDevice in_physical_device, uint32_t in_queue_family_index, SurfaceID in_surface) const;
	const Functions &functions_get() const;

	static VkAllocationCallbacks *get_allocation_callbacks(VkObjectType in_type_arg);

#if defined(VK_TRACK_DRIVER_MEMORY) || defined(VK_TRACK_DEVICE_MEMORY)
	enum VkTrackedObjectType {
		VK_TRACKED_OBJECT_DESCRIPTOR_UPDATE_TEMPLATE_KHR = VK_OBJECT_TYPE_COMMAND_POOL + 1,
		VK_TRACKED_OBJECT_TYPE_SURFACE,
		VK_TRACKED_OBJECT_TYPE_SWAPCHAIN,
		VK_TRACKED_OBJECT_TYPE_DEBUG_UTILS_MESSENGER_EXT,
		VK_TRACKED_OBJECT_TYPE_DEBUG_REPORT_CALLBACK_EXT,
		VK_TRACKED_OBJECT_TYPE_ACCELERATION_STRUCTURE,
		VK_TRACKED_OBJECT_TYPE_VMA,
		VK_TRACKED_OBJECT_TYPE_COUNT
	};

	enum VkTrackedSystemAllocationScope {
		VK_TRACKED_SYSTEM_ALLOCATION_SCOPE_COUNT = VK_SYSTEM_ALLOCATION_SCOPE_INSTANCE + 1
	};
#endif

	const char *get_tracked_object_name(uint32_t in_type_index) const override;
#if defined(VK_TRACK_DRIVER_MEMORY) || defined(VK_TRACK_DEVICE_MEMORY)
	uint64_t get_tracked_object_type_count() const override;
#endif

#if defined(VK_TRACK_DRIVER_MEMORY)
	uint64_t get_driver_total_memory() const override;
	uint64_t get_driver_allocation_count() const override;
	uint64_t get_driver_memory_by_object_type(uint32_t in_type_arg) const override;
	uint64_t get_driver_allocs_by_object_type(uint32_t in_type_arg) const override;
#endif

#if defined(VK_TRACK_DEVICE_MEMORY)
	uint64_t get_device_total_memory() const override;
	uint64_t get_device_allocation_count() const override;
	uint64_t get_device_memory_by_object_type(uint32_t in_type_arg) const override;
	uint64_t get_device_allocs_by_object_type(uint32_t in_type_arg) const override;
	static VKAPI_ATTR void VKAPI_CALL memory_report_callback(const VkDeviceMemoryReportCallbackDataEXT *in_callback_data, void *in_user_data);
#endif

	RenderingContextDriverVulkan();
	virtual ~RenderingContextDriverVulkan() override;
};

#endif // VULKAN_ENABLED
