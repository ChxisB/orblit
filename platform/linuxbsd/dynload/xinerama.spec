# Run-time loader for libXinerama.so.1.
name xinerama
soname libXinerama.so.1
output platform/linuxbsd/x11/dynwrappers/xinerama-so_wrap
include <plugins/linuxbsd_headers/X11/extensions/Xinerama.h>
fn	int	XineramaQueryExtension	Display *, int *, int *
fn	int	XineramaQueryVersion	Display *, int *, int *
fn	int	XineramaIsActive	Display *
fn	XineramaScreenInfo *	XineramaQueryScreens	Display *, int *
