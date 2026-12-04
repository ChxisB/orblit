/**************************************************************************/
/*  audio.h                                                               */

#pragma once

#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

extern int orblit_audio_is_available();
extern int orblit_audio_has_worklet();
extern int orblit_audio_has_script_processor();
extern int orblit_audio_init(int *in_mix_rate, int in_latency, void (*_state_cb)(int), void (*_latency_cb)(float));
extern void orblit_audio_resume();

extern int orblit_audio_input_start();
extern void orblit_audio_input_stop();

// Samples
extern int orblit_audio_sample_stream_is_registered(const char *in_stream_object_id);
extern void orblit_audio_sample_register_stream(const char *in_stream_object_id, float *in_frames_buf, int in_frames_total, const char *in_loop_mode, int in_loop_begin, int in_loop_end);
extern void orblit_audio_sample_unregister_stream(const char *in_stream_object_id);
extern void orblit_audio_sample_start(const char *in_playback_object_id, const char *in_stream_object_id, int in_bus_index, float in_offset_arg, float in_pitch_scale, float *in_volume_ptr);
extern void orblit_audio_sample_stop(const char *in_playback_object_id);
extern void orblit_audio_sample_set_pause(const char *in_playback_object_id, bool in_pause);
extern int orblit_audio_sample_is_active(const char *in_playback_object_id);
extern double orblit_audio_get_sample_playback_position(const char *in_playback_object_id);
extern void orblit_audio_sample_update_pitch_scale(const char *in_playback_object_id, float in_pitch_scale);
extern void orblit_audio_sample_set_volumes_linear(const char *in_playback_object_id, int *in_buses_buf, int in_buses_size, float *in_volumes_buf, int in_volumes_size);
extern void orblit_audio_sample_set_finished_callback(void (*in_callback)(const char *));

extern void orblit_audio_sample_bus_set_count(int in_count);
extern void orblit_audio_sample_bus_remove(int in_index);
extern void orblit_audio_sample_bus_add(int in_at_pos = -1);
extern void orblit_audio_sample_bus_move(int in_bus, int in_to_pos);
extern void orblit_audio_sample_bus_set_send(int in_bus, int in_send_index);
extern void orblit_audio_sample_bus_set_volume_db(int in_bus, float in_volume_db);
extern void orblit_audio_sample_bus_set_solo(int in_bus, bool in_enable);
extern void orblit_audio_sample_bus_set_mute(int in_bus, bool in_enable);

// Worklet
typedef int32_t OrblitAudioState[4];
extern int orblit_audio_worklet_create(int in_channels_arg);
extern void orblit_audio_worklet_start(float *in_in_buf, int in_in_size, float *in_out_buf, int in_out_size, OrblitAudioState in_state_arg);
extern void orblit_audio_worklet_start_no_threads(float *in_out_buf, int in_out_size, void (*in_out_cb)(int in_pos_arg, int in_frames), float *in_in_buf, int in_in_size, void (*in_in_cb)(int in_pos_arg, int in_frames));
extern int orblit_audio_worklet_state_add(OrblitAudioState in_state_arg, int in_idx_arg, int in_value);
extern int orblit_audio_worklet_state_get(OrblitAudioState in_state_arg, int in_idx_arg);
extern int orblit_audio_worklet_state_wait(int32_t *in_state_arg, int in_idx_arg, int32_t in_expected, int in_timeout);

// Script
extern int orblit_audio_script_create(int *in_buffer_size, int in_channels_arg);
extern void orblit_audio_script_start(float *in_in_buf, int in_in_size, float *in_out_buf, int in_out_size, void (*in_cb)());

#ifdef __cplusplus
}
#endif
