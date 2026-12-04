# Run-time loader for libXext.so.6.
name xext
soname libXext.so.6
output platform/linuxbsd/x11/dynwrappers/xext-so_wrap
setup <plugins/linuxbsd_headers/X11/Xlib.h>
include <plugins/linuxbsd_headers/X11/extensions/Xext.h>
include <plugins/linuxbsd_headers/X11/extensions/shape.h>
fn	int	XShapeQueryExtension	Display *, int *, int *
fn	int	XShapeQueryVersion	Display *, int *, int *
fn	void	XShapeCombineRegion	Display *, Window, int, int, int, Region, int
fn	void	XShapeCombineRectangles	Display *, Window, int, int, int, XRectangle *, int, int, int
fn	void	XShapeCombineMask	Display *, Window, int, int, int, Pixmap, int
fn	void	XShapeCombineShape	Display *, Window, int, int, int, Window, int, int
fn	void	XShapeOffsetShape	Display *, Window, int, int, int
fn	int	XShapeQueryExtents	Display *, Window, int *, int *, int *, unsigned int *, unsigned int *, int *, int *, int *, unsigned int *, unsigned int *
fn	void	XShapeSelectInput	Display *, Window, unsigned long
fn	unsigned long	XShapeInputSelected	Display *, Window
fn	XRectangle *	XShapeGetRectangles	Display *, Window, int, int *, int *
