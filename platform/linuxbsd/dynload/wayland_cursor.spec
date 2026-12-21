# Run-time loader for libwayland-cursor.so.0.
name wayland_cursor
soname libwayland-cursor.so.0
output platform/linuxbsd/wayland/dynwrappers/wayland-cursor-so_wrap
include "./plugins/linuxbsd_headers/wayland/wayland-cursor.h"
fn	struct wl_cursor_theme*	wl_cursor_theme_load	const char*, int,struct wl_shm*
fn	void	wl_cursor_theme_destroy	struct wl_cursor_theme*
fn	struct wl_cursor*	wl_cursor_theme_get_cursor	struct wl_cursor_theme*,const char*
fn	struct wl_buffer*	wl_cursor_image_get_buffer	struct wl_cursor_image*
fn	int	wl_cursor_frame	struct wl_cursor*, uint32_t
fn	int	wl_cursor_frame_and_duration	struct wl_cursor*, uint32_t, uint32_t*
