# Run-time loader for libpulse.so.0.
name pulse
soname libpulse.so.0
output backends/pulseaudio/pulse-so_wrap
include <plugins/linuxbsd_headers/pulse/pulseaudio.h>
fn	const char*	pa_get_library_version	 void
fn	size_t	pa_bytes_per_second	const pa_sample_spec*
fn	size_t	pa_frame_size	const pa_sample_spec*
fn	size_t	pa_sample_size	const pa_sample_spec*
fn	size_t	pa_sample_size_of_format	 pa_sample_format_t
fn	pa_usec_t	pa_bytes_to_usec	 uint64_t,const pa_sample_spec*
fn	size_t	pa_usec_to_bytes	 pa_usec_t,const pa_sample_spec*
fn	pa_sample_spec*	pa_sample_spec_init	 pa_sample_spec*
fn	int	pa_sample_format_valid	 unsigned
fn	int	pa_sample_rate_valid	 uint32_t
fn	int	pa_channels_valid	 uint8_t
fn	int	pa_sample_spec_valid	const pa_sample_spec*
fn	int	pa_sample_spec_equal	const pa_sample_spec*,const pa_sample_spec*
fn	const char*	pa_sample_format_to_string	 pa_sample_format_t
fn	pa_sample_format_t	pa_parse_sample_format	const char*
fn	char*	pa_sample_spec_snprint	 char*, size_t,const pa_sample_spec*
fn	char*	pa_bytes_snprint	 char*, size_t, unsigned
fn	int	pa_sample_format_is_le	 pa_sample_format_t
fn	int	pa_sample_format_is_be	 pa_sample_format_t
fn	int	pa_direction_valid	 pa_direction_t
fn	const char*	pa_direction_to_string	 pa_direction_t
fn	void	pa_mainloop_api_once	 pa_mainloop_api*, void*, void*
fn	pa_proplist*	pa_proplist_new	 void
fn	void	pa_proplist_free	 pa_proplist*
fn	int	pa_proplist_key_valid	const char*
fn	int	pa_proplist_sets	 pa_proplist*,const char*,const char*
fn	int	pa_proplist_setp	 pa_proplist*,const char*
fn	int	pa_proplist_setf	 pa_proplist*,const char*,const char*,...
fn	int	pa_proplist_set	 pa_proplist*,const char*,const void*, size_t
fn	const char*	pa_proplist_gets	 pa_proplist*,const char*
fn	int	pa_proplist_get	 pa_proplist*,const char*,const void**, size_t*
fn	void	pa_proplist_update	 pa_proplist*, pa_update_mode_t,const pa_proplist*
fn	int	pa_proplist_unset	 pa_proplist*,const char*
fn	int	pa_proplist_unset_many	 pa_proplist*,const char* []
fn	const char*	pa_proplist_iterate	 pa_proplist*, void**
fn	char*	pa_proplist_to_string	 pa_proplist*
fn	char*	pa_proplist_to_string_sep	 pa_proplist*,const char*
fn	pa_proplist*	pa_proplist_from_string	const char*
fn	int	pa_proplist_contains	 pa_proplist*,const char*
fn	void	pa_proplist_clear	 pa_proplist*
fn	pa_proplist*	pa_proplist_copy	const pa_proplist*
fn	unsigned	pa_proplist_size	 pa_proplist*
fn	int	pa_proplist_isempty	 pa_proplist*
fn	int	pa_proplist_equal	 pa_proplist*, pa_proplist*
fn	pa_channel_map*	pa_channel_map_init	 pa_channel_map*
fn	pa_channel_map*	pa_channel_map_init_mono	 pa_channel_map*
fn	pa_channel_map*	pa_channel_map_init_stereo	 pa_channel_map*
fn	pa_channel_map*	pa_channel_map_init_auto	 pa_channel_map*, unsigned, pa_channel_map_def_t
fn	pa_channel_map*	pa_channel_map_init_extend	 pa_channel_map*, unsigned, pa_channel_map_def_t
fn	const char*	pa_channel_position_to_string	 pa_channel_position_t
fn	pa_channel_position_t	pa_channel_position_from_string	const char*
fn	const char*	pa_channel_position_to_pretty_string	 pa_channel_position_t
fn	char*	pa_channel_map_snprint	 char*, size_t,const pa_channel_map*
fn	pa_channel_map*	pa_channel_map_parse	 pa_channel_map*,const char*
fn	int	pa_channel_map_equal	const pa_channel_map*,const pa_channel_map*
fn	int	pa_channel_map_valid	const pa_channel_map*
fn	int	pa_channel_map_compatible	const pa_channel_map*,const pa_sample_spec*
fn	int	pa_channel_map_superset	const pa_channel_map*,const pa_channel_map*
fn	int	pa_channel_map_can_balance	const pa_channel_map*
fn	int	pa_channel_map_can_fade	const pa_channel_map*
fn	int	pa_channel_map_can_lfe_balance	const pa_channel_map*
fn	const char*	pa_channel_map_to_name	const pa_channel_map*
fn	const char*	pa_channel_map_to_pretty_name	const pa_channel_map*
fn	int	pa_channel_map_has_position	const pa_channel_map*, pa_channel_position_t
fn	pa_channel_position_mask_t	pa_channel_map_mask	const pa_channel_map*
fn	const char*	pa_encoding_to_string	 pa_encoding_t
fn	pa_encoding_t	pa_encoding_from_string	const char*
fn	pa_format_info*	pa_format_info_new	 void
fn	pa_format_info*	pa_format_info_copy	const pa_format_info*
fn	void	pa_format_info_free	 pa_format_info*
fn	int	pa_format_info_valid	const pa_format_info*
fn	int	pa_format_info_is_pcm	const pa_format_info*
fn	int	pa_format_info_is_compatible	const pa_format_info*,const pa_format_info*
fn	char*	pa_format_info_snprint	 char*, size_t,const pa_format_info*
fn	pa_format_info*	pa_format_info_from_string	const char*
fn	pa_format_info*	pa_format_info_from_sample_spec	const pa_sample_spec*,const pa_channel_map*
fn	int	pa_format_info_to_sample_spec	const pa_format_info*, pa_sample_spec*, pa_channel_map*
fn	pa_prop_type_t	pa_format_info_get_prop_type	const pa_format_info*,const char*
fn	int	pa_format_info_get_prop_int	const pa_format_info*,const char*, int*
fn	int	pa_format_info_get_prop_int_range	const pa_format_info*,const char*, int*, int*
fn	int	pa_format_info_get_prop_int_array	const pa_format_info*,const char*, int**, int*
fn	int	pa_format_info_get_prop_string	const pa_format_info*,const char*, char**
fn	int	pa_format_info_get_prop_string_array	const pa_format_info*,const char*, char***, int*
fn	void	pa_format_info_free_string_array	 char**, int
fn	void	pa_format_info_set_prop_int	 pa_format_info*,const char*, int
fn	void	pa_format_info_set_prop_int_array	 pa_format_info*,const char*,const int*, int
fn	void	pa_format_info_set_prop_int_range	 pa_format_info*,const char*, int, int
fn	void	pa_format_info_set_prop_string	 pa_format_info*,const char*,const char*
fn	void	pa_format_info_set_prop_string_array	 pa_format_info*,const char*,const char**, int
fn	void	pa_format_info_set_sample_format	 pa_format_info*, pa_sample_format_t
fn	void	pa_format_info_set_rate	 pa_format_info*, int
fn	void	pa_format_info_set_channels	 pa_format_info*, int
fn	void	pa_format_info_set_channel_map	 pa_format_info*,const pa_channel_map*
fn	pa_operation*	pa_operation_ref	 pa_operation*
fn	void	pa_operation_unref	 pa_operation*
fn	void	pa_operation_cancel	 pa_operation*
fn	pa_operation_state_t	pa_operation_get_state	 pa_operation*
fn	void	pa_operation_set_state_callback	 pa_operation*, pa_operation_notify_cb_t, void*
fn	pa_context*	pa_context_new	 pa_mainloop_api*,const char*
fn	pa_context*	pa_context_new_with_proplist	 pa_mainloop_api*,const char*, pa_proplist*
fn	void	pa_context_unref	 pa_context*
fn	pa_context*	pa_context_ref	 pa_context*
fn	void	pa_context_set_state_callback	 pa_context*, pa_context_notify_cb_t, void*
fn	void	pa_context_set_event_callback	 pa_context*, pa_context_event_cb_t, void*
fn	int	pa_context_errno	 pa_context*
fn	int	pa_context_is_pending	 pa_context*
fn	pa_context_state_t	pa_context_get_state	 pa_context*
fn	int	pa_context_connect	 pa_context*,const char*, pa_context_flags_t,const pa_spawn_api*
fn	void	pa_context_disconnect	 pa_context*
fn	pa_operation*	pa_context_drain	 pa_context*, pa_context_notify_cb_t, void*
fn	pa_operation*	pa_context_exit_daemon	 pa_context*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_default_sink	 pa_context*,const char*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_default_source	 pa_context*,const char*, pa_context_success_cb_t, void*
fn	int	pa_context_is_local	 pa_context*
fn	pa_operation*	pa_context_set_name	 pa_context*,const char*, pa_context_success_cb_t, void*
fn	const char*	pa_context_get_server	 pa_context*
fn	uint32_t	pa_context_get_protocol_version	 pa_context*
fn	uint32_t	pa_context_get_server_protocol_version	 pa_context*
fn	pa_operation*	pa_context_proplist_update	 pa_context*, pa_update_mode_t, pa_proplist*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_proplist_remove	 pa_context*,const char* [], pa_context_success_cb_t, void*
fn	uint32_t	pa_context_get_index	 pa_context*
fn	pa_time_event*	pa_context_rttime_new	 pa_context*, pa_usec_t, pa_time_event_cb_t, void*
fn	void	pa_context_rttime_restart	 pa_context*, pa_time_event*, pa_usec_t
fn	size_t	pa_context_get_tile_size	 pa_context*,const pa_sample_spec*
fn	int	pa_context_load_cookie_from_file	 pa_context*,const char*
fn	int	pa_cvolume_equal	const pa_cvolume*,const pa_cvolume*
fn	pa_cvolume*	pa_cvolume_init	 pa_cvolume*
fn	pa_cvolume*	pa_cvolume_set	 pa_cvolume*, unsigned, pa_volume_t
fn	char*	pa_cvolume_snprint	 char*, size_t,const pa_cvolume*
fn	char*	pa_sw_cvolume_snprint_dB	 char*, size_t,const pa_cvolume*
fn	char*	pa_cvolume_snprint_verbose	 char*, size_t,const pa_cvolume*,const pa_channel_map*, int
fn	char*	pa_volume_snprint	 char*, size_t, pa_volume_t
fn	char*	pa_sw_volume_snprint_dB	 char*, size_t, pa_volume_t
fn	char*	pa_volume_snprint_verbose	 char*, size_t, pa_volume_t, int
fn	pa_volume_t	pa_cvolume_avg	const pa_cvolume*
fn	pa_volume_t	pa_cvolume_avg_mask	const pa_cvolume*,const pa_channel_map*, pa_channel_position_mask_t
fn	pa_volume_t	pa_cvolume_max	const pa_cvolume*
fn	pa_volume_t	pa_cvolume_max_mask	const pa_cvolume*,const pa_channel_map*, pa_channel_position_mask_t
fn	pa_volume_t	pa_cvolume_min	const pa_cvolume*
fn	pa_volume_t	pa_cvolume_min_mask	const pa_cvolume*,const pa_channel_map*, pa_channel_position_mask_t
fn	int	pa_cvolume_valid	const pa_cvolume*
fn	int	pa_cvolume_channels_equal_to	const pa_cvolume*, pa_volume_t
fn	pa_volume_t	pa_sw_volume_multiply	 pa_volume_t, pa_volume_t
fn	pa_cvolume*	pa_sw_cvolume_multiply	 pa_cvolume*,const pa_cvolume*,const pa_cvolume*
fn	pa_cvolume*	pa_sw_cvolume_multiply_scalar	 pa_cvolume*,const pa_cvolume*, pa_volume_t
fn	pa_volume_t	pa_sw_volume_divide	 pa_volume_t, pa_volume_t
fn	pa_cvolume*	pa_sw_cvolume_divide	 pa_cvolume*,const pa_cvolume*,const pa_cvolume*
fn	pa_cvolume*	pa_sw_cvolume_divide_scalar	 pa_cvolume*,const pa_cvolume*, pa_volume_t
fn	pa_volume_t	pa_sw_volume_from_dB	 double
fn	double	pa_sw_volume_to_dB	 pa_volume_t
fn	pa_volume_t	pa_sw_volume_from_linear	 double
fn	double	pa_sw_volume_to_linear	 pa_volume_t
fn	pa_cvolume*	pa_cvolume_remap	 pa_cvolume*,const pa_channel_map*,const pa_channel_map*
fn	int	pa_cvolume_compatible	const pa_cvolume*,const pa_sample_spec*
fn	int	pa_cvolume_compatible_with_channel_map	const pa_cvolume*,const pa_channel_map*
fn	float	pa_cvolume_get_balance	const pa_cvolume*,const pa_channel_map*
fn	pa_cvolume*	pa_cvolume_set_balance	 pa_cvolume*,const pa_channel_map*, float
fn	float	pa_cvolume_get_fade	const pa_cvolume*,const pa_channel_map*
fn	pa_cvolume*	pa_cvolume_set_fade	 pa_cvolume*,const pa_channel_map*, float
fn	float	pa_cvolume_get_lfe_balance	const pa_cvolume*,const pa_channel_map*
fn	pa_cvolume*	pa_cvolume_set_lfe_balance	 pa_cvolume*,const pa_channel_map*, float
fn	pa_cvolume*	pa_cvolume_scale	 pa_cvolume*, pa_volume_t
fn	pa_cvolume*	pa_cvolume_scale_mask	 pa_cvolume*, pa_volume_t, pa_channel_map*, pa_channel_position_mask_t
fn	pa_cvolume*	pa_cvolume_set_position	 pa_cvolume*,const pa_channel_map*, pa_channel_position_t, pa_volume_t
fn	pa_volume_t	pa_cvolume_get_position	 pa_cvolume*,const pa_channel_map*, pa_channel_position_t
fn	pa_cvolume*	pa_cvolume_merge	 pa_cvolume*,const pa_cvolume*,const pa_cvolume*
fn	pa_cvolume*	pa_cvolume_inc_clamp	 pa_cvolume*, pa_volume_t, pa_volume_t
fn	pa_cvolume*	pa_cvolume_inc	 pa_cvolume*, pa_volume_t
fn	pa_cvolume*	pa_cvolume_dec	 pa_cvolume*, pa_volume_t
fn	pa_stream*	pa_stream_new	 pa_context*,const char*,const pa_sample_spec*,const pa_channel_map*
fn	pa_stream*	pa_stream_new_with_proplist	 pa_context*,const char*,const pa_sample_spec*,const pa_channel_map*, pa_proplist*
fn	pa_stream*	pa_stream_new_extended	 pa_context*,const char*, pa_format_info**, unsigned int, pa_proplist*
fn	void	pa_stream_unref	 pa_stream*
fn	pa_stream*	pa_stream_ref	 pa_stream*
fn	pa_stream_state_t	pa_stream_get_state	 pa_stream*
fn	pa_context*	pa_stream_get_context	 pa_stream*
fn	uint32_t	pa_stream_get_index	 pa_stream*
fn	uint32_t	pa_stream_get_device_index	 pa_stream*
fn	const char*	pa_stream_get_device_name	 pa_stream*
fn	int	pa_stream_is_suspended	 pa_stream*
fn	int	pa_stream_is_corked	 pa_stream*
fn	int	pa_stream_connect_playback	 pa_stream*,const char*,const pa_buffer_attr*, pa_stream_flags_t,const pa_cvolume*, pa_stream*
fn	int	pa_stream_connect_record	 pa_stream*,const char*,const pa_buffer_attr*, pa_stream_flags_t
fn	int	pa_stream_disconnect	 pa_stream*
fn	int	pa_stream_begin_write	 pa_stream*, void**, size_t*
fn	int	pa_stream_cancel_write	 pa_stream*
fn	int	pa_stream_write	 pa_stream*,const void*, size_t, pa_free_cb_t, int64_t, pa_seek_mode_t
fn	int	pa_stream_write_ext_free	 pa_stream*,const void*, size_t, pa_free_cb_t, void*, int64_t, pa_seek_mode_t
fn	int	pa_stream_peek	 pa_stream*,const void**, size_t*
fn	int	pa_stream_drop	 pa_stream*
fn	size_t	pa_stream_writable_size	 pa_stream*
fn	size_t	pa_stream_readable_size	 pa_stream*
fn	pa_operation*	pa_stream_drain	 pa_stream*, pa_stream_success_cb_t, void*
fn	pa_operation*	pa_stream_update_timing_info	 pa_stream*, pa_stream_success_cb_t, void*
fn	void	pa_stream_set_state_callback	 pa_stream*, pa_stream_notify_cb_t, void*
fn	void	pa_stream_set_write_callback	 pa_stream*, pa_stream_request_cb_t, void*
fn	void	pa_stream_set_read_callback	 pa_stream*, pa_stream_request_cb_t, void*
fn	void	pa_stream_set_overflow_callback	 pa_stream*, pa_stream_notify_cb_t, void*
fn	int64_t	pa_stream_get_underflow_index	 pa_stream*
fn	void	pa_stream_set_underflow_callback	 pa_stream*, pa_stream_notify_cb_t, void*
fn	void	pa_stream_set_started_callback	 pa_stream*, pa_stream_notify_cb_t, void*
fn	void	pa_stream_set_latency_update_callback	 pa_stream*, pa_stream_notify_cb_t, void*
fn	void	pa_stream_set_moved_callback	 pa_stream*, pa_stream_notify_cb_t, void*
fn	void	pa_stream_set_suspended_callback	 pa_stream*, pa_stream_notify_cb_t, void*
fn	void	pa_stream_set_event_callback	 pa_stream*, pa_stream_event_cb_t, void*
fn	void	pa_stream_set_buffer_attr_callback	 pa_stream*, pa_stream_notify_cb_t, void*
fn	pa_operation*	pa_stream_cork	 pa_stream*, int, pa_stream_success_cb_t, void*
fn	pa_operation*	pa_stream_flush	 pa_stream*, pa_stream_success_cb_t, void*
fn	pa_operation*	pa_stream_prebuf	 pa_stream*, pa_stream_success_cb_t, void*
fn	pa_operation*	pa_stream_trigger	 pa_stream*, pa_stream_success_cb_t, void*
fn	pa_operation*	pa_stream_set_name	 pa_stream*,const char*, pa_stream_success_cb_t, void*
fn	int	pa_stream_get_time	 pa_stream*, pa_usec_t*
fn	int	pa_stream_get_latency	 pa_stream*, pa_usec_t*, int*
fn	const pa_timing_info*	pa_stream_get_timing_info	 pa_stream*
fn	const pa_sample_spec*	pa_stream_get_sample_spec	 pa_stream*
fn	const pa_channel_map*	pa_stream_get_channel_map	 pa_stream*
fn	const pa_format_info*	pa_stream_get_format_info	 pa_stream*
fn	const pa_buffer_attr*	pa_stream_get_buffer_attr	 pa_stream*
fn	pa_operation*	pa_stream_set_buffer_attr	 pa_stream*,const pa_buffer_attr*, pa_stream_success_cb_t, void*
fn	pa_operation*	pa_stream_update_sample_rate	 pa_stream*, uint32_t, pa_stream_success_cb_t, void*
fn	pa_operation*	pa_stream_proplist_update	 pa_stream*, pa_update_mode_t, pa_proplist*, pa_stream_success_cb_t, void*
fn	pa_operation*	pa_stream_proplist_remove	 pa_stream*,const char* [], pa_stream_success_cb_t, void*
fn	int	pa_stream_set_monitor_stream	 pa_stream*, uint32_t
fn	uint32_t	pa_stream_get_monitor_stream	 pa_stream*
fn	pa_operation*	pa_context_get_sink_info_by_name	 pa_context*,const char*, pa_sink_info_cb_t, void*
fn	pa_operation*	pa_context_get_sink_info_by_index	 pa_context*, uint32_t, pa_sink_info_cb_t, void*
fn	pa_operation*	pa_context_get_sink_info_list	 pa_context*, pa_sink_info_cb_t, void*
fn	pa_operation*	pa_context_set_sink_volume_by_index	 pa_context*, uint32_t,const pa_cvolume*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_sink_volume_by_name	 pa_context*,const char*,const pa_cvolume*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_sink_mute_by_index	 pa_context*, uint32_t, int, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_sink_mute_by_name	 pa_context*,const char*, int, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_suspend_sink_by_name	 pa_context*,const char*, int, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_suspend_sink_by_index	 pa_context*, uint32_t, int, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_sink_port_by_index	 pa_context*, uint32_t,const char*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_sink_port_by_name	 pa_context*,const char*,const char*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_get_source_info_by_name	 pa_context*,const char*, pa_source_info_cb_t, void*
fn	pa_operation*	pa_context_get_source_info_by_index	 pa_context*, uint32_t, pa_source_info_cb_t, void*
fn	pa_operation*	pa_context_get_source_info_list	 pa_context*, pa_source_info_cb_t, void*
fn	pa_operation*	pa_context_set_source_volume_by_index	 pa_context*, uint32_t,const pa_cvolume*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_source_volume_by_name	 pa_context*,const char*,const pa_cvolume*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_source_mute_by_index	 pa_context*, uint32_t, int, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_source_mute_by_name	 pa_context*,const char*, int, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_suspend_source_by_name	 pa_context*,const char*, int, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_suspend_source_by_index	 pa_context*, uint32_t, int, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_source_port_by_index	 pa_context*, uint32_t,const char*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_source_port_by_name	 pa_context*,const char*,const char*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_get_server_info	 pa_context*, pa_server_info_cb_t, void*
fn	pa_operation*	pa_context_get_module_info	 pa_context*, uint32_t, pa_module_info_cb_t, void*
fn	pa_operation*	pa_context_get_module_info_list	 pa_context*, pa_module_info_cb_t, void*
fn	pa_operation*	pa_context_load_module	 pa_context*,const char*,const char*, pa_context_index_cb_t, void*
fn	pa_operation*	pa_context_unload_module	 pa_context*, uint32_t, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_get_client_info	 pa_context*, uint32_t, pa_client_info_cb_t, void*
fn	pa_operation*	pa_context_get_client_info_list	 pa_context*, pa_client_info_cb_t, void*
fn	pa_operation*	pa_context_kill_client	 pa_context*, uint32_t, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_get_card_info_by_index	 pa_context*, uint32_t, pa_card_info_cb_t, void*
fn	pa_operation*	pa_context_get_card_info_by_name	 pa_context*,const char*, pa_card_info_cb_t, void*
fn	pa_operation*	pa_context_get_card_info_list	 pa_context*, pa_card_info_cb_t, void*
fn	pa_operation*	pa_context_set_card_profile_by_index	 pa_context*, uint32_t,const char*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_card_profile_by_name	 pa_context*,const char*,const char*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_port_latency_offset	 pa_context*,const char*,const char*, int64_t, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_get_sink_input_info	 pa_context*, uint32_t, pa_sink_input_info_cb_t, void*
fn	pa_operation*	pa_context_get_sink_input_info_list	 pa_context*, pa_sink_input_info_cb_t, void*
fn	pa_operation*	pa_context_move_sink_input_by_name	 pa_context*, uint32_t,const char*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_move_sink_input_by_index	 pa_context*, uint32_t, uint32_t, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_sink_input_volume	 pa_context*, uint32_t,const pa_cvolume*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_sink_input_mute	 pa_context*, uint32_t, int, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_kill_sink_input	 pa_context*, uint32_t, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_get_source_output_info	 pa_context*, uint32_t, pa_source_output_info_cb_t, void*
fn	pa_operation*	pa_context_get_source_output_info_list	 pa_context*, pa_source_output_info_cb_t, void*
fn	pa_operation*	pa_context_move_source_output_by_name	 pa_context*, uint32_t,const char*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_move_source_output_by_index	 pa_context*, uint32_t, uint32_t, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_source_output_volume	 pa_context*, uint32_t,const pa_cvolume*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_set_source_output_mute	 pa_context*, uint32_t, int, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_kill_source_output	 pa_context*, uint32_t, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_stat	 pa_context*, pa_stat_info_cb_t, void*
fn	pa_operation*	pa_context_get_sample_info_by_name	 pa_context*,const char*, pa_sample_info_cb_t, void*
fn	pa_operation*	pa_context_get_sample_info_by_index	 pa_context*, uint32_t, pa_sample_info_cb_t, void*
fn	pa_operation*	pa_context_get_sample_info_list	 pa_context*, pa_sample_info_cb_t, void*
fn	pa_operation*	pa_context_get_autoload_info_by_name	 pa_context*,const char*, pa_autoload_type_t, pa_autoload_info_cb_t, void*
fn	pa_operation*	pa_context_get_autoload_info_by_index	 pa_context*, uint32_t, pa_autoload_info_cb_t, void*
fn	pa_operation*	pa_context_get_autoload_info_list	 pa_context*, pa_autoload_info_cb_t, void*
fn	pa_operation*	pa_context_add_autoload	 pa_context*,const char*, pa_autoload_type_t,const char*,const char*, pa_context_index_cb_t, void*
fn	pa_operation*	pa_context_remove_autoload_by_name	 pa_context*,const char*, pa_autoload_type_t, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_remove_autoload_by_index	 pa_context*, uint32_t, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_subscribe	 pa_context*, pa_subscription_mask_t, pa_context_success_cb_t, void*
fn	void	pa_context_set_subscribe_callback	 pa_context*, pa_context_subscribe_cb_t, void*
fn	int	pa_stream_connect_upload	 pa_stream*, size_t
fn	int	pa_stream_finish_upload	 pa_stream*
fn	pa_operation*	pa_context_remove_sample	 pa_context*,const char*, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_play_sample	 pa_context*,const char*,const char*, pa_volume_t, pa_context_success_cb_t, void*
fn	pa_operation*	pa_context_play_sample_with_proplist	 pa_context*,const char*,const char*, pa_volume_t, pa_proplist*, pa_context_play_sample_cb_t, void*
fn	const char*	pa_strerror	 int
fn	void*	pa_xmalloc	 size_t
fn	void*	pa_xmalloc0	 size_t
fn	void*	pa_xrealloc	 void*, size_t
fn	void	pa_xfree	 void*
fn	char*	pa_xstrdup	const char*
fn	char*	pa_xstrndup	const char*, size_t
fn	void*	pa_xmemdup	const void*, size_t
fn	char*	pa_utf8_valid	const char*
fn	char*	pa_ascii_valid	const char*
fn	char*	pa_utf8_filter	const char*
fn	char*	pa_ascii_filter	const char*
fn	char*	pa_utf8_to_locale	const char*
fn	char*	pa_locale_to_utf8	const char*
fn	pa_threaded_mainloop*	pa_threaded_mainloop_new	 void
fn	void	pa_threaded_mainloop_free	 pa_threaded_mainloop*
fn	int	pa_threaded_mainloop_start	 pa_threaded_mainloop*
fn	void	pa_threaded_mainloop_stop	 pa_threaded_mainloop*
fn	void	pa_threaded_mainloop_lock	 pa_threaded_mainloop*
fn	void	pa_threaded_mainloop_unlock	 pa_threaded_mainloop*
fn	void	pa_threaded_mainloop_wait	 pa_threaded_mainloop*
fn	void	pa_threaded_mainloop_signal	 pa_threaded_mainloop*, int
fn	void	pa_threaded_mainloop_accept	 pa_threaded_mainloop*
fn	int	pa_threaded_mainloop_get_retval	 pa_threaded_mainloop*
fn	pa_mainloop_api*	pa_threaded_mainloop_get_api	 pa_threaded_mainloop*
fn	int	pa_threaded_mainloop_in_thread	 pa_threaded_mainloop*
fn	void	pa_threaded_mainloop_set_name	 pa_threaded_mainloop*,const char*
fn	pa_mainloop*	pa_mainloop_new	 void
fn	void	pa_mainloop_free	 pa_mainloop*
fn	int	pa_mainloop_prepare	 pa_mainloop*, int
fn	int	pa_mainloop_poll	 pa_mainloop*
fn	int	pa_mainloop_dispatch	 pa_mainloop*
fn	int	pa_mainloop_get_retval	 pa_mainloop*
fn	int	pa_mainloop_iterate	 pa_mainloop*, int, int*
fn	int	pa_mainloop_run	 pa_mainloop*, int*
fn	pa_mainloop_api*	pa_mainloop_get_api	 pa_mainloop*
fn	void	pa_mainloop_quit	 pa_mainloop*, int
fn	void	pa_mainloop_wakeup	 pa_mainloop*
fn	void	pa_mainloop_set_poll_func	 pa_mainloop*, pa_poll_func, void*
fn	int	pa_signal_init	 pa_mainloop_api*
fn	void	pa_signal_done	 void
fn	pa_signal_event*	pa_signal_new	 int, pa_signal_cb_t, void*
fn	void	pa_signal_free	 pa_signal_event*
fn	void	pa_signal_set_destroy	 pa_signal_event*, pa_signal_destroy_cb_t
fn	char*	pa_get_user_name	 char*, size_t
fn	char*	pa_get_host_name	 char*, size_t
fn	char*	pa_get_fqdn	 char*, size_t
fn	char*	pa_get_home_dir	 char*, size_t
fn	char*	pa_get_binary_name	 char*, size_t
fn	char*	pa_path_get_filename	const char*
fn	int	pa_msleep	 unsigned long
fn	struct timeval*	pa_gettimeofday	struct timeval*
fn	pa_usec_t	pa_timeval_diff	struct timeval*,struct timeval*
fn	int	pa_timeval_cmp	struct timeval*,struct timeval*
fn	pa_usec_t	pa_timeval_age	struct timeval*
fn	struct timeval*	pa_timeval_add	struct timeval*, pa_usec_t
fn	struct timeval*	pa_timeval_sub	struct timeval*, pa_usec_t
fn	struct timeval*	pa_timeval_store	struct timeval*, pa_usec_t
fn	pa_usec_t	pa_timeval_load	struct timeval*
fn	pa_usec_t	pa_rtclock_now	 void
