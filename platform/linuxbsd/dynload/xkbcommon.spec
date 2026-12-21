# Run-time loader for libxkbcommon.so.0.
name xkbcommon
soname libxkbcommon.so.0
output platform/linuxbsd/xkbcommon-so_wrap
include "./plugins/linuxbsd_headers/xkbcommon/xkbcommon.h"
include "./plugins/linuxbsd_headers/xkbcommon/xkbcommon-compose.h"
include "./plugins/linuxbsd_headers/xkbcommon/xkbcommon-keysyms.h"
fn	int	xkb_keysym_get_name	 xkb_keysym_t, char*, size_t
fn	xkb_keysym_t	xkb_keysym_from_name	const char*,enum xkb_keysym_flags
fn	int	xkb_keysym_to_utf8	 xkb_keysym_t, char*, size_t
fn	uint32_t	xkb_keysym_to_utf32	 xkb_keysym_t
fn	xkb_keysym_t	xkb_utf32_to_keysym	 uint32_t
fn	xkb_keysym_t	xkb_keysym_to_upper	 xkb_keysym_t
fn	xkb_keysym_t	xkb_keysym_to_lower	 xkb_keysym_t
fn	struct xkb_context*	xkb_context_new	enum xkb_context_flags
fn	struct xkb_context*	xkb_context_ref	struct xkb_context*
fn	void	xkb_context_unref	struct xkb_context*
fn	void	xkb_context_set_user_data	struct xkb_context*, void*
fn	void*	xkb_context_get_user_data	struct xkb_context*
fn	int	xkb_context_include_path_append	struct xkb_context*,const char*
fn	int	xkb_context_include_path_append_default	struct xkb_context*
fn	int	xkb_context_include_path_reset_defaults	struct xkb_context*
fn	void	xkb_context_include_path_clear	struct xkb_context*
fn	unsigned int	xkb_context_num_include_paths	struct xkb_context*
fn	const char*	xkb_context_include_path_get	struct xkb_context*, unsigned int
fn	void	xkb_context_set_log_level	struct xkb_context*,enum xkb_log_level
fn	enum xkb_log_level	xkb_context_get_log_level	struct xkb_context*
fn	void	xkb_context_set_log_verbosity	struct xkb_context*, int
fn	int	xkb_context_get_log_verbosity	struct xkb_context*
fn	void	xkb_context_set_log_fn	struct xkb_context*, void*
fn	struct xkb_keymap*	xkb_keymap_new_from_names	struct xkb_context*,struct xkb_rule_names*,enum xkb_keymap_compile_flags
fn	struct xkb_keymap*	xkb_keymap_new_from_file	struct xkb_context*, FILE*,enum xkb_keymap_format,enum xkb_keymap_compile_flags
fn	struct xkb_keymap*	xkb_keymap_new_from_string	struct xkb_context*,const char*,enum xkb_keymap_format,enum xkb_keymap_compile_flags
fn	struct xkb_keymap*	xkb_keymap_new_from_buffer	struct xkb_context*,const char*, size_t,enum xkb_keymap_format,enum xkb_keymap_compile_flags
fn	struct xkb_keymap*	xkb_keymap_ref	struct xkb_keymap*
fn	void	xkb_keymap_unref	struct xkb_keymap*
fn	char*	xkb_keymap_get_as_string	struct xkb_keymap*,enum xkb_keymap_format
fn	xkb_keycode_t	xkb_keymap_min_keycode	struct xkb_keymap*
fn	xkb_keycode_t	xkb_keymap_max_keycode	struct xkb_keymap*
fn	void	xkb_keymap_key_for_each	struct xkb_keymap*, xkb_keymap_key_iter_t, void*
fn	const char*	xkb_keymap_key_get_name	struct xkb_keymap*, xkb_keycode_t
fn	xkb_keycode_t	xkb_keymap_key_by_name	struct xkb_keymap*,const char*
fn	xkb_mod_index_t	xkb_keymap_num_mods	struct xkb_keymap*
fn	const char*	xkb_keymap_mod_get_name	struct xkb_keymap*, xkb_mod_index_t
fn	xkb_mod_index_t	xkb_keymap_mod_get_index	struct xkb_keymap*,const char*
fn	xkb_layout_index_t	xkb_keymap_num_layouts	struct xkb_keymap*
fn	const char*	xkb_keymap_layout_get_name	struct xkb_keymap*, xkb_layout_index_t
fn	xkb_layout_index_t	xkb_keymap_layout_get_index	struct xkb_keymap*,const char*
fn	xkb_led_index_t	xkb_keymap_num_leds	struct xkb_keymap*
fn	const char*	xkb_keymap_led_get_name	struct xkb_keymap*, xkb_led_index_t
fn	xkb_led_index_t	xkb_keymap_led_get_index	struct xkb_keymap*,const char*
fn	xkb_layout_index_t	xkb_keymap_num_layouts_for_key	struct xkb_keymap*, xkb_keycode_t
fn	xkb_level_index_t	xkb_keymap_num_levels_for_key	struct xkb_keymap*, xkb_keycode_t, xkb_layout_index_t
fn	size_t	xkb_keymap_key_get_mods_for_level	struct xkb_keymap*, xkb_keycode_t, xkb_layout_index_t, xkb_level_index_t, xkb_mod_mask_t*, size_t
fn	int	xkb_keymap_key_get_syms_by_level	struct xkb_keymap*, xkb_keycode_t, xkb_layout_index_t, xkb_level_index_t,const xkb_keysym_t**
fn	int	xkb_keymap_key_repeats	struct xkb_keymap*, xkb_keycode_t
fn	struct xkb_state*	xkb_state_new	struct xkb_keymap*
fn	struct xkb_state*	xkb_state_ref	struct xkb_state*
fn	void	xkb_state_unref	struct xkb_state*
fn	struct xkb_keymap*	xkb_state_get_keymap	struct xkb_state*
fn	enum xkb_state_component	xkb_state_update_key	struct xkb_state*, xkb_keycode_t,enum xkb_key_direction
fn	enum xkb_state_component	xkb_state_update_mask	struct xkb_state*, xkb_mod_mask_t, xkb_mod_mask_t, xkb_mod_mask_t, xkb_layout_index_t, xkb_layout_index_t, xkb_layout_index_t
fn	int	xkb_state_key_get_syms	struct xkb_state*, xkb_keycode_t,const xkb_keysym_t**
fn	int	xkb_state_key_get_utf8	struct xkb_state*, xkb_keycode_t, char*, size_t
fn	uint32_t	xkb_state_key_get_utf32	struct xkb_state*, xkb_keycode_t
fn	xkb_keysym_t	xkb_state_key_get_one_sym	struct xkb_state*, xkb_keycode_t
fn	xkb_layout_index_t	xkb_state_key_get_layout	struct xkb_state*, xkb_keycode_t
fn	xkb_level_index_t	xkb_state_key_get_level	struct xkb_state*, xkb_keycode_t, xkb_layout_index_t
fn	xkb_mod_mask_t	xkb_state_serialize_mods	struct xkb_state*,enum xkb_state_component
fn	xkb_layout_index_t	xkb_state_serialize_layout	struct xkb_state*,enum xkb_state_component
fn	int	xkb_state_mod_name_is_active	struct xkb_state*,const char*,enum xkb_state_component
fn	int	xkb_state_mod_names_are_active	struct xkb_state*,enum xkb_state_component,enum xkb_state_match,...
fn	int	xkb_state_mod_index_is_active	struct xkb_state*, xkb_mod_index_t,enum xkb_state_component
fn	int	xkb_state_mod_indices_are_active	struct xkb_state*,enum xkb_state_component,enum xkb_state_match,...
fn	xkb_mod_mask_t	xkb_state_key_get_consumed_mods2	struct xkb_state*, xkb_keycode_t,enum xkb_consumed_mode
fn	xkb_mod_mask_t	xkb_state_key_get_consumed_mods	struct xkb_state*, xkb_keycode_t
fn	int	xkb_state_mod_index_is_consumed2	struct xkb_state*, xkb_keycode_t, xkb_mod_index_t,enum xkb_consumed_mode
fn	int	xkb_state_mod_index_is_consumed	struct xkb_state*, xkb_keycode_t, xkb_mod_index_t
fn	xkb_mod_mask_t	xkb_state_mod_mask_remove_consumed	struct xkb_state*, xkb_keycode_t, xkb_mod_mask_t
fn	int	xkb_state_layout_name_is_active	struct xkb_state*,const char*,enum xkb_state_component
fn	int	xkb_state_layout_index_is_active	struct xkb_state*, xkb_layout_index_t,enum xkb_state_component
fn	int	xkb_state_led_name_is_active	struct xkb_state*,const char*
fn	int	xkb_state_led_index_is_active	struct xkb_state*, xkb_led_index_t
fn	struct xkb_compose_table*	xkb_compose_table_new_from_locale	struct xkb_context*,const char*,enum xkb_compose_compile_flags
fn	struct xkb_compose_table*	xkb_compose_table_new_from_file	struct xkb_context*, FILE*,const char*,enum xkb_compose_format,enum xkb_compose_compile_flags
fn	struct xkb_compose_table*	xkb_compose_table_new_from_buffer	struct xkb_context*,const char*, size_t,const char*,enum xkb_compose_format,enum xkb_compose_compile_flags
fn	struct xkb_compose_table*	xkb_compose_table_ref	struct xkb_compose_table*
fn	void	xkb_compose_table_unref	struct xkb_compose_table*
fn	struct xkb_compose_state*	xkb_compose_state_new	struct xkb_compose_table*,enum xkb_compose_state_flags
fn	struct xkb_compose_state*	xkb_compose_state_ref	struct xkb_compose_state*
fn	void	xkb_compose_state_unref	struct xkb_compose_state*
fn	struct xkb_compose_table*	xkb_compose_state_get_compose_table	struct xkb_compose_state*
fn	enum xkb_compose_feed_result	xkb_compose_state_feed	struct xkb_compose_state*, xkb_keysym_t
fn	void	xkb_compose_state_reset	struct xkb_compose_state*
fn	enum xkb_compose_status	xkb_compose_state_get_status	struct xkb_compose_state*
fn	int	xkb_compose_state_get_utf8	struct xkb_compose_state*, char*, size_t
fn	xkb_keysym_t	xkb_compose_state_get_one_sym	struct xkb_compose_state*
