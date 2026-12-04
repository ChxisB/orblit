/**************************************************************************/
/*  openxr_api_extension.h                                                */

#pragma once

#include "core/object/ref_counted.h"
#include "core/os/thread_safe.h"
#include "core/variant/native_ptr.h"

#include <openxr/openxr.h>

class OpenXRExtensionWrapper;

class OpenXRAPIExtension : public RefCounted {
	ORBLIT_CLASS(OpenXRAPIExtension, RefCounted);

protected:
	_THREAD_SAFE_CLASS_

	static void register_members();

public:
	uint64_t get_openxr_version();
	uint64_t get_instance();
	uint64_t get_system_id();
	uint64_t get_session();

	// Helper method to convert an XrPosef to a Transform3D.
	Transform3D transform_from_pose(NativeExtensionPtr<const void> in_pose);

	bool xr_result(uint64_t in_result, const String &in_format_arg, const Array &in_args = Array());

	static bool openxr_is_enabled(bool in_check_run_in_editor = true);

	//TODO workaround as NativeExtensionPtr<void> return type results in build error in orblit-cpp
	uint64_t get_instance_proc_addr(const String &in_name_arg);
	String get_error_string(uint64_t result);
	String get_swapchain_format_name(int64_t in_swapchain_format);
	void set_object_name(int64_t in_object_type, uint64_t in_object_handle, const String &in_object_name);
	void begin_debug_label_region(const String &in_label_name);
	void end_debug_label_region();
	void insert_debug_label(const String &in_label_name);

	uint32_t get_view_count() const;
	uint32_t get_primary_view_count() const;
	uint64_t get_view_configuration() const;

	bool is_initialized();
	bool is_running();

	void set_custom_play_space(NativeExtensionPtr<const void> in_custom_space);
	uint64_t get_play_space();
	int64_t get_predicted_display_time();
	int64_t get_next_frame_time();
	bool can_render();

	RID find_action(const String &in_name_arg, const RID &in_action_set = RID());
	uint64_t action_get_handle(RID in_action_arg);

	uint64_t get_hand_tracker(int in_hand_index);

	void register_composition_layer_provider(OpenXRExtensionWrapper *in_extension);
	void unregister_composition_layer_provider(OpenXRExtensionWrapper *in_extension);

	void register_projection_views_extension(OpenXRExtensionWrapper *in_extension);
	void unregister_projection_views_extension(OpenXRExtensionWrapper *in_extension);

	void register_frame_info_extension(OpenXRExtensionWrapper *in_extension);
	void unregister_frame_info_extension(OpenXRExtensionWrapper *in_extension);

	void register_projection_layer_extension(OpenXRExtensionWrapper *in_extension);
	void unregister_projection_layer_extension(OpenXRExtensionWrapper *in_extension);

	double get_render_state_z_near();
	double get_render_state_z_far();

	void set_velocity_texture(RID in_render_target);
	void set_velocity_depth_texture(RID in_render_target);
	void set_velocity_target_size(const Size2i &in_target_size);

	PackedInt64Array get_supported_swapchain_formats();

	uint64_t openxr_swapchain_create(XrSwapchainCreateFlags in_create_flags, XrSwapchainUsageFlags in_usage_flags, int64_t in_swapchain_format, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_sample_count, uint32_t in_array_size);
	void openxr_swapchain_free(uint64_t in_swapchain_info);
	uint64_t openxr_swapchain_get_swapchain(uint64_t in_swapchain_info);
	void openxr_swapchain_acquire(uint64_t in_swapchain_info);
	RID openxr_swapchain_get_image(uint64_t in_swapchain_info);
	void openxr_swapchain_release(uint64_t in_swapchain_info);

	uint64_t get_projection_layer();

	void set_render_region(const Rect2i &in_render_region);

	void update_main_swapchain_size();

	enum OpenXRAlphaBlendModeSupport {
		OPENXR_ALPHA_BLEND_MODE_SUPPORT_NONE = 0,
		OPENXR_ALPHA_BLEND_MODE_SUPPORT_REAL = 1,
		OPENXR_ALPHA_BLEND_MODE_SUPPORT_EMULATING = 2,
	};

	void set_emulate_environment_blend_mode_alpha_blend(bool in_enabled);
	OpenXRAlphaBlendModeSupport is_environment_blend_mode_alpha_blend_supported();

	OpenXRAPIExtension();
};

DECLARE_VARIANT_ENUM(OpenXRAPIExtension::OpenXRAlphaBlendModeSupport);
