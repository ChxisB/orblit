/**************************************************************************/
/*  js.h                                                                  */

#pragma once

#define WASM_EXPORT __attribute__((visibility("default")))

#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

// Emscripten
extern char *orblit_js_emscripten_get_version();

// Config
extern int orblit_js_config_pid_get();
extern void orblit_js_config_locale_get(char *in_ptr_arg, int in_ptr_max);
extern void orblit_js_config_canvas_id_get(char *in_ptr_arg, int in_ptr_max);

// Game
extern void orblit_js_game_frame(double in_delta_arg, int in_frame_arg);
// Kind 0 attaches a C# script to the entity, with its position. Kind 1 ends it.
extern void orblit_js_script_event(int in_kind, int in_handle_arg, const char *in_class_name, float in_x_arg, float in_y_arg, float in_z);

// OS
extern void orblit_js_os_finish_async(void (*in_callback)());
extern void orblit_js_os_request_quit_cb(void (*in_callback)());
extern int orblit_js_os_fs_is_persistent();
extern void orblit_js_os_fs_sync(void (*in_callback)());
extern int orblit_js_os_execute(const char *in_path, const char *in_json_args);
extern int orblit_js_os_kill(int in_pid);
extern void orblit_js_os_shell_open(const char *in_uri);
extern int orblit_js_os_hw_concurrency_get();
extern int orblit_js_os_thread_pool_size_get();
extern int orblit_js_os_has_feature(const char *in_ftr);
extern int orblit_js_pwa_cb(void (*in_callback)());
extern int orblit_js_pwa_update();

// Input
extern void orblit_js_input_mouse_button_cb(int (*in_callback)(int in_pressed, int in_button, double in_x_arg, double in_y_arg, int in_modifiers));
extern void orblit_js_input_mouse_move_cb(void (*in_callback)(double in_x_arg, double in_y_arg, double in_rel_x, double in_rel_y, int in_modifiers, double in_pressure));
extern void orblit_js_input_mouse_wheel_cb(int (*in_callback)(int in_delta_mode, double in_delta_x, double in_delta_y));
extern void orblit_js_input_touch_cb(void (*in_callback)(int in_type_arg, int in_count), uint32_t *out_identifiers, double *out_coords);
extern void orblit_js_input_key_cb(void (*in_callback)(int in_type_arg, int in_repeat, int in_modifiers), char out_code_arg[32], char out_key[32]);
extern void orblit_js_input_vibrate_handheld(int in_duration_ms);

extern void orblit_js_set_ime_active(int in_active);
extern void orblit_js_set_ime_position(int in_x_arg, int in_y_arg);
extern void orblit_js_set_ime_cb(void (*in_input)(int in_type_arg, const char *in_text), void (*in_callback)(int in_type_arg, int in_repeat, int in_modifiers), char out_code_arg[32], char out_key[32]);
extern int orblit_js_is_ime_focused();

// Input gamepad
extern void orblit_js_input_gamepad_cb(void (*in_on_change)(int in_index, int in_connected, const char *in_id_arg, const char *in_guid));
extern int orblit_js_input_gamepad_sample();
extern int orblit_js_input_gamepad_sample_count();
extern int orblit_js_input_gamepad_sample_get(int in_idx_arg, float out_btns[16], int32_t *out_btns_num, float out_axes[10], int32_t *out_axes_num, int32_t *out_standard);
extern void orblit_js_input_paste_cb(void (*in_callback)(const char *in_text));
extern void orblit_js_input_drop_files_cb(void (*in_callback)(const char **in_filev, int in_filec));

// TTS
extern int orblit_js_tts_is_speaking();
extern int orblit_js_tts_is_paused();
extern int orblit_js_tts_get_voices(void (*in_callback)(int in_size_arg, const char **in_voices));
extern void orblit_js_tts_speak(const char *in_text, const char *in_voice, int in_volume, float in_pitch, float in_rate, int64_t in_utterance_id, void (*in_callback)(int in_event, int64_t in_id_arg, int in_pos_arg));
extern void orblit_js_tts_pause();
extern void orblit_js_tts_resume();
extern void orblit_js_tts_stop();

// Display
extern int orblit_js_display_screen_dpi_get();
extern double orblit_js_display_pixel_ratio_get();
extern void orblit_js_display_alert(const char *in_text);
extern int orblit_js_display_touchscreen_is_available();
extern int orblit_js_display_is_swap_ok_cancel();
extern void orblit_js_display_setup_canvas(int in_width_arg, int in_height_arg, int in_fullscreen, int in_hidpi);

// Display canvas
extern void orblit_js_display_canvas_focus();
extern int orblit_js_display_canvas_is_focused();

// Display window
extern void orblit_js_display_desired_size_set(int in_width_arg, int in_height_arg);
extern int orblit_js_display_size_update();
extern void orblit_js_display_window_size_get(int32_t *in_x_arg, int32_t *in_y_arg);
extern void orblit_js_display_screen_size_get(int32_t *in_x_arg, int32_t *in_y_arg);
extern int orblit_js_display_fullscreen_request();
extern int orblit_js_display_fullscreen_exit();
extern void orblit_js_display_window_title_set(const char *in_text);
extern void orblit_js_display_window_icon_set(const uint8_t *in_ptr_arg, int in_len_arg);
extern int orblit_js_display_has_webgl(int in_version_arg);

// Display clipboard
extern int orblit_js_display_clipboard_set(const char *in_text);
extern int orblit_js_display_clipboard_get(void (*in_callback)(const char *in_text));

// Display cursor
extern void orblit_js_display_cursor_set_shape(const char *in_cursor);
extern int orblit_js_display_cursor_is_hidden();
extern void orblit_js_display_cursor_set_custom_shape(const char *in_shape, const uint8_t *in_ptr_arg, int in_len_arg, int in_hotspot_x, int in_hotspot_y);
extern void orblit_js_display_cursor_set_visible(int in_visible);
extern void orblit_js_display_cursor_lock_set(int in_lock);
extern int orblit_js_display_cursor_is_locked();

// Display listeners
extern void orblit_js_display_fullscreen_cb(void (*in_callback)(int in_fullscreen));
extern void orblit_js_display_window_blur_cb(void (*in_callback)());
extern void orblit_js_display_notification_cb(void (*in_callback)(int in_notification), int in_enter, int in_exit, int in_in, int in_out_arg);

// Display Virtual Keyboard
extern int orblit_js_display_vk_available();
extern int orblit_js_display_tts_available();
extern void orblit_js_display_vk_cb(void (*in_input)(const char *in_text, int in_cursor));
extern void orblit_js_display_vk_show(const char *in_text, int in_type_arg, int in_start, int in_end_arg);
extern void orblit_js_display_vk_hide();

#ifdef __cplusplus
}
#endif
