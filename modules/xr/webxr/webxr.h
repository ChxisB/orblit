/**************************************************************************/
/*  webxr.h                                                               */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum WebXRInputEvent {
	WEBXR_INPUT_EVENT_SELECTSTART,
	WEBXR_INPUT_EVENT_SELECTEND,
	WEBXR_INPUT_EVENT_SQUEEZESTART,
	WEBXR_INPUT_EVENT_SQUEEZEEND,
};

typedef void (*OrblitWebXRSupportedCallback)(char *in_session_mode, int in_supported);
typedef void (*OrblitWebXRStartedCallback)(char *in_reference_space_type, char *in_enabled_features, char *in_environment_blend_mode);
typedef void (*OrblitWebXREndedCallback)();
typedef void (*OrblitWebXRFailedCallback)(char *in_message);
typedef void (*OrblitWebXRInputEventCallback)(int in_event_type, int in_input_source_id);
typedef void (*OrblitWebXRSimpleEventCallback)(char *in_signal_name);

extern int orblit_webxr_is_supported();
extern void orblit_webxr_is_session_supported(const char *in_session_mode, OrblitWebXRSupportedCallback in_callback);

extern void orblit_webxr_initialize(
		const char *in_session_mode,
		const char *in_required_features,
		const char *in_optional_features,
		const char *in_requested_reference_space_types,
		bool in_disable_webxr_layers,
		OrblitWebXRStartedCallback in_on_session_started,
		OrblitWebXREndedCallback in_on_session_ended,
		OrblitWebXRFailedCallback in_on_session_failed,
		OrblitWebXRInputEventCallback in_on_input_event,
		OrblitWebXRSimpleEventCallback in_on_simple_event);
extern void orblit_webxr_uninitialize();

extern int orblit_webxr_get_view_count();
extern bool orblit_webxr_get_render_target_size(int *out_size_arg);
extern bool orblit_webxr_get_transform_for_view(int in_view, float *out_transform);
extern bool orblit_webxr_get_projection_for_view(int in_view, float *out_transform);
extern unsigned int orblit_webxr_get_color_texture();
extern unsigned int orblit_webxr_get_depth_texture();
extern unsigned int orblit_webxr_get_velocity_texture();
extern void orblit_webxr_commit_render_target(unsigned int in_texture_id, int in_layer_count);

extern bool orblit_webxr_update_input_source(
		int in_input_source_id,
		float *out_target_pose,
		int *out_target_ray_mode,
		int *out_touch_index,
		int *out_has_grip_pose,
		float *out_grip_pose,
		int *out_has_standard_mapping,
		int *out_button_count,
		float *out_buttons,
		int *out_axes_count,
		float *out_axes,
		int *out_has_hand_data,
		float *out_hand_joints,
		float *out_hand_radii);

extern char *orblit_webxr_get_visibility_state();
extern int orblit_webxr_get_bounds_geometry(float **out_points_arg);

extern float orblit_webxr_get_frame_rate();
extern void orblit_webxr_update_target_frame_rate(float in_frame_rate);
extern int orblit_webxr_get_supported_frame_rates(float **out_frame_rates);

#ifdef __cplusplus
}
#endif
