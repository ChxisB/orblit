# Run-time loader for libwayland-client.so.0.
name wayland_client
soname libwayland-client.so.0
output platform/linuxbsd/wayland/dynwrappers/wayland-client-core-so_wrap
include "./plugins/linuxbsd_headers/wayland/wayland-client-core.h"
fn	void	wl_list_init	struct wl_list*
fn	void	wl_list_insert	struct wl_list*,struct wl_list*
fn	void	wl_list_remove	struct wl_list*
fn	int	wl_list_length	struct wl_list*
fn	int	wl_list_empty	struct wl_list*
fn	void	wl_list_insert_list	struct wl_list*,struct wl_list*
fn	void	wl_array_init	struct wl_array*
fn	void	wl_array_release	struct wl_array*
fn	void*	wl_array_add	struct wl_array*, size_t
fn	int	wl_array_copy	struct wl_array*,struct wl_array*
fn	void	wl_event_queue_destroy	struct wl_event_queue*
fn	struct wl_proxy*	wl_proxy_marshal_flags	struct wl_proxy*, uint32_t,const struct wl_interface*, uint32_t, uint32_t,...
fn	struct wl_proxy*	wl_proxy_marshal_array_flags	struct wl_proxy*, uint32_t,const struct wl_interface*, uint32_t, uint32_t,union wl_argument
fn	void	wl_proxy_marshal	struct wl_proxy*, uint32_t,...
fn	void	wl_proxy_marshal_array	struct wl_proxy*, uint32_t,union wl_argument
fn	struct wl_proxy*	wl_proxy_create	struct wl_proxy*,const struct wl_interface*
fn	void*	wl_proxy_create_wrapper	 void*
fn	void	wl_proxy_wrapper_destroy	 void*
fn	struct wl_proxy*	wl_proxy_marshal_constructor	struct wl_proxy*, uint32_t,const struct wl_interface*,...
fn	struct wl_proxy*	wl_proxy_marshal_constructor_versioned	struct wl_proxy*, uint32_t,const struct wl_interface*, uint32_t,...
fn	struct wl_proxy*	wl_proxy_marshal_array_constructor	struct wl_proxy*, uint32_t,union wl_argument,const struct wl_interface*
fn	struct wl_proxy*	wl_proxy_marshal_array_constructor_versioned	struct wl_proxy*, uint32_t,union wl_argument,const struct wl_interface*, uint32_t
fn	void	wl_proxy_destroy	struct wl_proxy*
fn	int	wl_proxy_add_listener	struct wl_proxy*, void(**)(void), void*
fn	const void*	wl_proxy_get_listener	struct wl_proxy*
fn	int	wl_proxy_add_dispatcher	struct wl_proxy*, wl_dispatcher_func_t,const void*, void*
fn	void	wl_proxy_set_user_data	struct wl_proxy*, void*
fn	void*	wl_proxy_get_user_data	struct wl_proxy*
fn	uint32_t	wl_proxy_get_version	struct wl_proxy*
fn	uint32_t	wl_proxy_get_id	struct wl_proxy*
fn	void	wl_proxy_set_tag	struct wl_proxy*,const char**
fn	const char**	wl_proxy_get_tag	struct wl_proxy*
fn	const char*	wl_proxy_get_class	struct wl_proxy*
fn	void	wl_proxy_set_queue	struct wl_proxy*,struct wl_event_queue*
fn	struct wl_display*	wl_display_connect	const char*
fn	struct wl_display*	wl_display_connect_to_fd	 int
fn	void	wl_display_disconnect	struct wl_display*
fn	int	wl_display_get_fd	struct wl_display*
fn	int	wl_display_dispatch	struct wl_display*
fn	int	wl_display_dispatch_queue	struct wl_display*,struct wl_event_queue*
fn	int	wl_display_dispatch_queue_pending	struct wl_display*,struct wl_event_queue*
fn	int	wl_display_dispatch_pending	struct wl_display*
fn	int	wl_display_get_error	struct wl_display*
fn	uint32_t	wl_display_get_protocol_error	struct wl_display*,const struct wl_interface**, uint32_t*
fn	int	wl_display_flush	struct wl_display*
fn	int	wl_display_roundtrip_queue	struct wl_display*,struct wl_event_queue*
fn	int	wl_display_roundtrip	struct wl_display*
fn	struct wl_event_queue*	wl_display_create_queue	struct wl_display*
fn	int	wl_display_prepare_read_queue	struct wl_display*,struct wl_event_queue*
fn	int	wl_display_prepare_read	struct wl_display*
fn	void	wl_display_cancel_read	struct wl_display*
fn	int	wl_display_read_events	struct wl_display*
fn	void	wl_log_set_handler_client	 wl_log_func_t
