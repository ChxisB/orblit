# Run-time loader for libdecor-0.so.0.
name libdecor
soname libdecor-0.so.0
output platform/linuxbsd/wayland/dynwrappers/libdecor-so_wrap
include "./plugins/linuxbsd_headers/libdecor-0/libdecor.h"
fn	void	libdecor_unref	struct libdecor *
fn	struct libdecor *	libdecor_new	struct wl_display *, struct libdecor_interface *
fn	int	libdecor_get_fd	struct libdecor *
fn	int	libdecor_dispatch	struct libdecor *, int
fn	struct libdecor_frame *	libdecor_decorate	struct libdecor *, struct wl_surface *, struct libdecor_frame_interface *, void *
fn	void	libdecor_frame_ref	struct libdecor_frame *
fn	void	libdecor_frame_unref	struct libdecor_frame *
fn	void	libdecor_frame_set_visibility	struct libdecor_frame *, bool
fn	bool	libdecor_frame_is_visible	struct libdecor_frame *
fn	void	libdecor_frame_set_parent	struct libdecor_frame *, struct libdecor_frame *
fn	void	libdecor_frame_set_title	struct libdecor_frame *, const char *
fn	const char *	libdecor_frame_get_title	struct libdecor_frame *
fn	void	libdecor_frame_set_app_id	struct libdecor_frame *, const char *
fn	void	libdecor_frame_set_capabilities	struct libdecor_frame *, enum libdecor_capabilities
fn	void	libdecor_frame_unset_capabilities	struct libdecor_frame *, enum libdecor_capabilities
fn	bool	libdecor_frame_has_capability	struct libdecor_frame *, enum libdecor_capabilities
fn	void	libdecor_frame_show_window_menu	struct libdecor_frame *, struct wl_seat *, uint32_t, int, int
fn	void	libdecor_frame_popup_grab	struct libdecor_frame *, const char *
fn	void	libdecor_frame_popup_ungrab	struct libdecor_frame *, const char *
fn	void	libdecor_frame_translate_coordinate	struct libdecor_frame *, int, int, int *, int *
fn	void	libdecor_frame_set_min_content_size	struct libdecor_frame *, int, int
fn	void	libdecor_frame_set_max_content_size	struct libdecor_frame *, int, int
fn	void	libdecor_frame_get_min_content_size	const struct libdecor_frame *, int *, int *
fn	void	libdecor_frame_get_max_content_size	const struct libdecor_frame *, int *, int *
fn	void	libdecor_frame_resize	struct libdecor_frame *, struct wl_seat *, uint32_t, enum libdecor_resize_edge
fn	void	libdecor_frame_move	struct libdecor_frame *, struct wl_seat *, uint32_t
fn	void	libdecor_frame_commit	struct libdecor_frame *, struct libdecor_state *, struct libdecor_configuration *
fn	void	libdecor_frame_set_minimized	struct libdecor_frame *
fn	void	libdecor_frame_set_maximized	struct libdecor_frame *
fn	void	libdecor_frame_unset_maximized	struct libdecor_frame *
fn	void	libdecor_frame_set_fullscreen	struct libdecor_frame *, struct wl_output *
fn	void	libdecor_frame_unset_fullscreen	struct libdecor_frame *
fn	bool	libdecor_frame_is_floating	struct libdecor_frame *
fn	void	libdecor_frame_close	struct libdecor_frame *
fn	void	libdecor_frame_map	struct libdecor_frame *
fn	struct xdg_surface *	libdecor_frame_get_xdg_surface	struct libdecor_frame *
fn	struct xdg_toplevel *	libdecor_frame_get_xdg_toplevel	struct libdecor_frame *
fn	struct libdecor_state *	libdecor_state_new	int, int
fn	void	libdecor_state_free	struct libdecor_state *
fn	bool	libdecor_configuration_get_content_size	struct libdecor_configuration *, struct libdecor_frame *, int *, int *
fn	bool	libdecor_configuration_get_window_state	struct libdecor_configuration *, enum libdecor_window_state *
