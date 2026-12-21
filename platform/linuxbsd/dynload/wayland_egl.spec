# Run-time loader for libwayland-egl.so.1.
name wayland_egl
soname libwayland-egl.so.1
output platform/linuxbsd/wayland/dynwrappers/wayland-egl-core-so_wrap
include "./plugins/linuxbsd_headers/wayland/wayland-egl-core.h"
fn	struct wl_egl_window*	wl_egl_window_create	struct wl_surface*, int, int
fn	void	wl_egl_window_destroy	struct wl_egl_window*
fn	void	wl_egl_window_resize	struct wl_egl_window*, int, int, int, int
fn	void	wl_egl_window_get_attached_size	struct wl_egl_window*, int*, int*
