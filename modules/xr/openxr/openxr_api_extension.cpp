/**************************************************************************/
/*  openxr_api_extension.cpp                                              */

#include "openxr_api_extension.h"

#include "extensions/openxr_extension_wrapper.h"
#include "openxr_api.h"

#include "core/object/class_registry.h"
#include "systems/rendering/rendering_system.h" // ERR_NOT_ON_RENDER_THREAD_V

void OpenXRAPIExtension::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_openxr_version"), &OpenXRAPIExtension::get_openxr_version);
	ClassRegistry::bind_method(D_METHOD("get_instance"), &OpenXRAPIExtension::get_instance);
	ClassRegistry::bind_method(D_METHOD("get_system_id"), &OpenXRAPIExtension::get_system_id);
	ClassRegistry::bind_method(D_METHOD("get_session"), &OpenXRAPIExtension::get_session);

	ClassRegistry::bind_method(D_METHOD("transform_from_pose", "pose"), &OpenXRAPIExtension::transform_from_pose);
	ClassRegistry::bind_method(D_METHOD("xr_result", "result", "format", "args"), &OpenXRAPIExtension::xr_result);
	ClassRegistry::bind_static_method("OpenXRAPIExtension", D_METHOD("openxr_is_enabled", "check_run_in_editor"), &OpenXRAPIExtension::openxr_is_enabled);
	ClassRegistry::bind_method(D_METHOD("get_instance_proc_addr", "name"), &OpenXRAPIExtension::get_instance_proc_addr);
	ClassRegistry::bind_method(D_METHOD("get_error_string", "result"), &OpenXRAPIExtension::get_error_string);
	ClassRegistry::bind_method(D_METHOD("get_swapchain_format_name", "swapchain_format"), &OpenXRAPIExtension::get_swapchain_format_name);
	ClassRegistry::bind_method(D_METHOD("set_object_name", "object_type", "object_handle", "object_name"), &OpenXRAPIExtension::set_object_name);
	ClassRegistry::bind_method(D_METHOD("begin_debug_label_region", "label_name"), &OpenXRAPIExtension::begin_debug_label_region);
	ClassRegistry::bind_method(D_METHOD("end_debug_label_region"), &OpenXRAPIExtension::end_debug_label_region);
	ClassRegistry::bind_method(D_METHOD("insert_debug_label", "label_name"), &OpenXRAPIExtension::insert_debug_label);

	ClassRegistry::bind_method(D_METHOD("get_view_count"), &OpenXRAPIExtension::get_view_count);
	ClassRegistry::bind_method(D_METHOD("get_primary_view_count"), &OpenXRAPIExtension::get_primary_view_count);
	ClassRegistry::bind_method(D_METHOD("get_view_configuration"), &OpenXRAPIExtension::get_view_configuration);

	ClassRegistry::bind_method(D_METHOD("is_initialized"), &OpenXRAPIExtension::is_initialized);
	ClassRegistry::bind_method(D_METHOD("is_running"), &OpenXRAPIExtension::is_running);

	ClassRegistry::bind_method(D_METHOD("set_custom_play_space", "space"), &OpenXRAPIExtension::set_custom_play_space);
	ClassRegistry::bind_method(D_METHOD("get_play_space"), &OpenXRAPIExtension::get_play_space);
	ClassRegistry::bind_method(D_METHOD("get_predicted_display_time"), &OpenXRAPIExtension::get_predicted_display_time);
	ClassRegistry::bind_method(D_METHOD("get_next_frame_time"), &OpenXRAPIExtension::get_next_frame_time);
	ClassRegistry::bind_method(D_METHOD("can_render"), &OpenXRAPIExtension::can_render);

	ClassRegistry::bind_method(D_METHOD("find_action", "name", "action_set"), &OpenXRAPIExtension::find_action);
	ClassRegistry::bind_method(D_METHOD("action_get_handle", "action"), &OpenXRAPIExtension::action_get_handle);

	ClassRegistry::bind_method(D_METHOD("get_hand_tracker", "hand_index"), &OpenXRAPIExtension::get_hand_tracker);

	ClassRegistry::bind_method(D_METHOD("register_composition_layer_provider", "extension"), &OpenXRAPIExtension::register_composition_layer_provider);
	ClassRegistry::bind_method(D_METHOD("unregister_composition_layer_provider", "extension"), &OpenXRAPIExtension::unregister_composition_layer_provider);

	ClassRegistry::bind_method(D_METHOD("register_projection_views_extension", "extension"), &OpenXRAPIExtension::register_projection_views_extension);
	ClassRegistry::bind_method(D_METHOD("unregister_projection_views_extension", "extension"), &OpenXRAPIExtension::unregister_projection_views_extension);

	ClassRegistry::bind_method(D_METHOD("register_frame_info_extension", "extension"), &OpenXRAPIExtension::register_frame_info_extension);
	ClassRegistry::bind_method(D_METHOD("unregister_frame_info_extension", "extension"), &OpenXRAPIExtension::unregister_frame_info_extension);

	ClassRegistry::bind_method(D_METHOD("register_projection_layer_extension", "extension"), &OpenXRAPIExtension::register_projection_layer_extension);
	ClassRegistry::bind_method(D_METHOD("unregister_projection_layer_extension", "extension"), &OpenXRAPIExtension::unregister_projection_layer_extension);

	ClassRegistry::bind_method(D_METHOD("get_render_state_z_near"), &OpenXRAPIExtension::get_render_state_z_near);
	ClassRegistry::bind_method(D_METHOD("get_render_state_z_far"), &OpenXRAPIExtension::get_render_state_z_far);

	ClassRegistry::bind_method(D_METHOD("set_velocity_texture", "render_target"), &OpenXRAPIExtension::set_velocity_texture);
	ClassRegistry::bind_method(D_METHOD("set_velocity_depth_texture", "render_target"), &OpenXRAPIExtension::set_velocity_depth_texture);
	ClassRegistry::bind_method(D_METHOD("set_velocity_target_size", "target_size"), &OpenXRAPIExtension::set_velocity_target_size);

	ClassRegistry::bind_method(D_METHOD("get_supported_swapchain_formats"), &OpenXRAPIExtension::get_supported_swapchain_formats);

	ClassRegistry::bind_method(D_METHOD("openxr_swapchain_create", "create_flags", "usage_flags", "swapchain_format", "width", "height", "sample_count", "array_size"), &OpenXRAPIExtension::openxr_swapchain_create);
	ClassRegistry::bind_method(D_METHOD("openxr_swapchain_free", "swapchain"), &OpenXRAPIExtension::openxr_swapchain_free);
	ClassRegistry::bind_method(D_METHOD("openxr_swapchain_get_swapchain", "swapchain"), &OpenXRAPIExtension::openxr_swapchain_get_swapchain);
	ClassRegistry::bind_method(D_METHOD("openxr_swapchain_acquire", "swapchain"), &OpenXRAPIExtension::openxr_swapchain_acquire);
	ClassRegistry::bind_method(D_METHOD("openxr_swapchain_get_image", "swapchain"), &OpenXRAPIExtension::openxr_swapchain_get_image);
	ClassRegistry::bind_method(D_METHOD("openxr_swapchain_release", "swapchain"), &OpenXRAPIExtension::openxr_swapchain_release);

	ClassRegistry::bind_method(D_METHOD("get_projection_layer"), &OpenXRAPIExtension::get_projection_layer);

	ClassRegistry::bind_method(D_METHOD("set_render_region", "render_region"), &OpenXRAPIExtension::set_render_region);

	ClassRegistry::bind_method(D_METHOD("set_emulate_environment_blend_mode_alpha_blend", "enabled"), &OpenXRAPIExtension::set_emulate_environment_blend_mode_alpha_blend);
	ClassRegistry::bind_method(D_METHOD("is_environment_blend_mode_alpha_supported"), &OpenXRAPIExtension::is_environment_blend_mode_alpha_blend_supported);

	ClassRegistry::bind_method(D_METHOD("update_main_swapchain_size"), &OpenXRAPIExtension::update_main_swapchain_size);

	BIND_ENUM_VALUE(OPENXR_ALPHA_BLEND_MODE_SUPPORT_NONE);
	BIND_ENUM_VALUE(OPENXR_ALPHA_BLEND_MODE_SUPPORT_REAL);
	BIND_ENUM_VALUE(OPENXR_ALPHA_BLEND_MODE_SUPPORT_EMULATING);
}

uint64_t OpenXRAPIExtension::get_openxr_version() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	return (uint64_t)OpenXRAPI::get_singleton()->get_openxr_version();
}

uint64_t OpenXRAPIExtension::get_instance() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	return (uint64_t)OpenXRAPI::get_singleton()->get_instance();
}

uint64_t OpenXRAPIExtension::get_system_id() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	return (uint64_t)OpenXRAPI::get_singleton()->get_system_id();
}

uint64_t OpenXRAPIExtension::get_session() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	return (uint64_t)OpenXRAPI::get_singleton()->get_session();
}

Transform3D OpenXRAPIExtension::transform_from_pose(NativeExtensionPtr<const void> in_pose) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), Transform3D());
	return OpenXRAPI::get_singleton()->transform_from_pose(*(XrPosef *)in_pose.data);
}

bool OpenXRAPIExtension::xr_result(uint64_t in_result, const String &in_format_arg, const Array &in_args) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), false);
	return OpenXRAPI::get_singleton()->xr_result((XrResult)in_result, in_format_arg.utf8().get_data(), in_args);
}

bool OpenXRAPIExtension::openxr_is_enabled(bool in_check_run_in_editor) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), false);
	return OpenXRAPI::openxr_is_enabled(in_check_run_in_editor);
}

uint64_t OpenXRAPIExtension::get_instance_proc_addr(const String &in_name_arg) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	CharString str = in_name_arg.utf8();
	PFN_xrVoidFunction addr = nullptr;
	XrResult result = OpenXRAPI::get_singleton()->get_instance_proc_addr(str.get_data(), &addr);
	if (result != XR_SUCCESS) {
		return 0;
	}
	return reinterpret_cast<uint64_t>(addr);
}

String OpenXRAPIExtension::get_error_string(uint64_t result) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), String());
	return OpenXRAPI::get_singleton()->get_error_string((XrResult)result);
}

String OpenXRAPIExtension::get_swapchain_format_name(int64_t in_swapchain_format) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), String());
	return OpenXRAPI::get_singleton()->get_swapchain_format_name(in_swapchain_format);
}

void OpenXRAPIExtension::set_object_name(int64_t in_object_type, uint64_t in_object_handle, const String &in_object_name) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());

	OpenXRAPI::get_singleton()->set_object_name(XrObjectType(in_object_type), in_object_handle, in_object_name);
}

void OpenXRAPIExtension::begin_debug_label_region(const String &in_label_name) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());

	OpenXRAPI::get_singleton()->begin_debug_label_region(in_label_name);
}

void OpenXRAPIExtension::end_debug_label_region() {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());

	OpenXRAPI::get_singleton()->end_debug_label_region();
}

void OpenXRAPIExtension::insert_debug_label(const String &in_label_name) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());

	OpenXRAPI::get_singleton()->insert_debug_label(in_label_name);
}

uint32_t OpenXRAPIExtension::get_view_count() const {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	return (uint32_t)OpenXRAPI::get_singleton()->get_view_count();
}

uint32_t OpenXRAPIExtension::get_primary_view_count() const {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	return (uint32_t)OpenXRAPI::get_singleton()->get_primary_view_count();
}

uint64_t OpenXRAPIExtension::get_view_configuration() const {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	return (uint64_t)OpenXRAPI::get_singleton()->get_view_configuration();
}

bool OpenXRAPIExtension::is_initialized() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), false);
	return OpenXRAPI::get_singleton()->is_initialized();
}

bool OpenXRAPIExtension::is_running() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), false);
	return OpenXRAPI::get_singleton()->is_running();
}

void OpenXRAPIExtension::set_custom_play_space(NativeExtensionPtr<const void> in_custom_space) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->set_custom_play_space(*(XrSpace *)in_custom_space.data);
}

uint64_t OpenXRAPIExtension::get_play_space() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	return (uint64_t)OpenXRAPI::get_singleton()->get_play_space();
}

int64_t OpenXRAPIExtension::get_predicted_display_time() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	return (XrTime)OpenXRAPI::get_singleton()->get_predicted_display_time();
}

int64_t OpenXRAPIExtension::get_next_frame_time() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);

	// In the past we needed to look a frame ahead, may be calling this unintentionally so lets warn the dev.
	PRINT_WARNING_ONCE("OpenXR: Next frame timing called, verify this is intended.");

	return (XrTime)OpenXRAPI::get_singleton()->get_next_frame_time();
}

bool OpenXRAPIExtension::can_render() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), false);
	return OpenXRAPI::get_singleton()->can_render();
}

RID OpenXRAPIExtension::find_action(const String &in_name_arg, const RID &in_action_set) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), RID());
	return OpenXRAPI::get_singleton()->find_action(in_name_arg, in_action_set);
}

uint64_t OpenXRAPIExtension::action_get_handle(RID in_action_arg) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	XrAction action_handle = OpenXRAPI::get_singleton()->action_get_handle(in_action_arg);
	return (uint64_t)action_handle;
}

uint64_t OpenXRAPIExtension::get_hand_tracker(int in_hand_index) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	return (uint64_t)OpenXRAPI::get_singleton()->get_hand_tracker(in_hand_index);
}

void OpenXRAPIExtension::register_composition_layer_provider(OpenXRExtensionWrapper *in_extension) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->register_composition_layer_provider(in_extension);
}

void OpenXRAPIExtension::unregister_composition_layer_provider(OpenXRExtensionWrapper *in_extension) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->unregister_composition_layer_provider(in_extension);
}

void OpenXRAPIExtension::register_projection_views_extension(OpenXRExtensionWrapper *in_extension) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->register_projection_views_extension(in_extension);
}

void OpenXRAPIExtension::unregister_projection_views_extension(OpenXRExtensionWrapper *in_extension) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->unregister_projection_views_extension(in_extension);
}

void OpenXRAPIExtension::register_frame_info_extension(OpenXRExtensionWrapper *in_extension) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->register_frame_info_extension(in_extension);
}

void OpenXRAPIExtension::unregister_frame_info_extension(OpenXRExtensionWrapper *in_extension) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->unregister_frame_info_extension(in_extension);
}

void OpenXRAPIExtension::register_projection_layer_extension(OpenXRExtensionWrapper *in_extension) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->register_projection_layer_extension(in_extension);
}

void OpenXRAPIExtension::unregister_projection_layer_extension(OpenXRExtensionWrapper *in_extension) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->unregister_projection_layer_extension(in_extension);
}

double OpenXRAPIExtension::get_render_state_z_near() {
	ERR_NOT_ON_RENDER_THREAD_V(0.0);
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0.0);
	return OpenXRAPI::get_singleton()->get_render_state_z_near();
}

double OpenXRAPIExtension::get_render_state_z_far() {
	ERR_NOT_ON_RENDER_THREAD_V(0.0);
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0.0);
	return OpenXRAPI::get_singleton()->get_render_state_z_far();
}

void OpenXRAPIExtension::set_velocity_texture(RID in_render_target) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->set_velocity_texture(in_render_target);
}

void OpenXRAPIExtension::set_velocity_depth_texture(RID in_render_target) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->set_velocity_depth_texture(in_render_target);
}

void OpenXRAPIExtension::set_velocity_target_size(const Size2i &in_target_size) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->set_velocity_target_size(in_target_size);
}

PackedInt64Array OpenXRAPIExtension::get_supported_swapchain_formats() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), PackedInt64Array());
	return OpenXRAPI::get_singleton()->get_supported_swapchain_formats();
}

uint64_t OpenXRAPIExtension::openxr_swapchain_create(XrSwapchainCreateFlags in_create_flags, XrSwapchainUsageFlags in_usage_flags, int64_t in_swapchain_format, uint32_t in_width_arg, uint32_t in_height_arg, uint32_t in_sample_count, uint32_t in_array_size) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);

	OpenXRAPI::OpenXRSwapChainInfo *new_swapchain_info = heap_new(OpenXRAPI::OpenXRSwapChainInfo);
	new_swapchain_info->create(in_create_flags, in_usage_flags, in_swapchain_format, in_width_arg, in_height_arg, in_sample_count, in_array_size);
	return reinterpret_cast<uint64_t>(new_swapchain_info);
}

void OpenXRAPIExtension::openxr_swapchain_free(uint64_t in_swapchain_info) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());

	OpenXRAPI::OpenXRSwapChainInfo *swapchain_info = reinterpret_cast<OpenXRAPI::OpenXRSwapChainInfo *>(in_swapchain_info);
	swapchain_info->free();
	heap_free(swapchain_info);
}

uint64_t OpenXRAPIExtension::openxr_swapchain_get_swapchain(uint64_t in_swapchain_info) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);

	OpenXRAPI::OpenXRSwapChainInfo *swapchain_info = reinterpret_cast<OpenXRAPI::OpenXRSwapChainInfo *>(in_swapchain_info);
	XrSwapchain swapchain = swapchain_info->get_swapchain();
	return (uint64_t)swapchain;
}

void OpenXRAPIExtension::openxr_swapchain_acquire(uint64_t in_swapchain_info) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());

	OpenXRAPI::OpenXRSwapChainInfo *swapchain_info = reinterpret_cast<OpenXRAPI::OpenXRSwapChainInfo *>(in_swapchain_info);
	bool should_render = true; // Can ignore should_render.
	swapchain_info->acquire(should_render);
}

RID OpenXRAPIExtension::openxr_swapchain_get_image(uint64_t in_swapchain_info) {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), RID());

	OpenXRAPI::OpenXRSwapChainInfo *swapchain_info = reinterpret_cast<OpenXRAPI::OpenXRSwapChainInfo *>(in_swapchain_info);
	return swapchain_info->get_image();
}

void OpenXRAPIExtension::openxr_swapchain_release(uint64_t in_swapchain_info) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());

	OpenXRAPI::OpenXRSwapChainInfo *swapchain_info = reinterpret_cast<OpenXRAPI::OpenXRSwapChainInfo *>(in_swapchain_info);
	swapchain_info->release();
}

uint64_t OpenXRAPIExtension::get_projection_layer() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), 0);
	return (uint64_t)OpenXRAPI::get_singleton()->get_projection_layer();
}

void OpenXRAPIExtension::set_render_region(const Rect2i &in_render_region) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->set_render_region(in_render_region);
}

void OpenXRAPIExtension::update_main_swapchain_size() {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->update_main_swapchain_size();
}

void OpenXRAPIExtension::set_emulate_environment_blend_mode_alpha_blend(bool in_enabled) {
	RETURN_IF_NULL(OpenXRAPI::get_singleton());
	OpenXRAPI::get_singleton()->set_emulate_environment_blend_mode_alpha_blend(in_enabled);
}

OpenXRAPIExtension::OpenXRAlphaBlendModeSupport OpenXRAPIExtension::is_environment_blend_mode_alpha_blend_supported() {
	RETURN_VALUE_IF_NULL(OpenXRAPI::get_singleton(), OPENXR_ALPHA_BLEND_MODE_SUPPORT_NONE);
	return (OpenXRAPIExtension::OpenXRAlphaBlendModeSupport)OpenXRAPI::get_singleton()->is_environment_blend_mode_alpha_blend_supported();
}

OpenXRAPIExtension::OpenXRAPIExtension() {
}
