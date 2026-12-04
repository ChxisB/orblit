# Run-time loader for libXi.so.6.
name xinput2
soname libXi.so.6
output platform/linuxbsd/x11/dynwrappers/xinput2-so_wrap
include <plugins/linuxbsd_headers/X11/extensions/XInput2.h>
fn	int	XIQueryPointer	Display *, int, Window, Window *, Window *, double *, double *, double *, double *, XIButtonState *, XIModifierState *, XIGroupState *
fn	int	XIWarpPointer	Display *, int, Window, Window, double, double, unsigned int, unsigned int, double, double
fn	int	XIDefineCursor	Display *, int, Window, Cursor
fn	int	XIUndefineCursor	Display *, int, Window
fn	int	XIChangeHierarchy	Display *, XIAnyHierarchyChangeInfo *, int
fn	int	XISetClientPointer	Display *, Window, int
fn	int	XIGetClientPointer	Display *, Window, int *
fn	int	XISelectEvents	Display *, Window, XIEventMask *, int
fn	XIEventMask *	XIGetSelectedEvents	Display *, Window, int *
fn	int	XIQueryVersion	Display *, int *, int *
fn	XIDeviceInfo *	XIQueryDevice	Display *, int, int *
fn	int	XISetFocus	Display *, int, Window, Time
fn	int	XIGetFocus	Display *, int, Window *
fn	int	XIGrabDevice	Display *, int, Window, Time, Cursor, int, int, int, XIEventMask *
fn	int	XIUngrabDevice	Display *, int, Time
fn	int	XIAllowEvents	Display *, int, int, Time
fn	int	XIAllowTouchEvents	Display *, int, unsigned int, Window, int
fn	int	XIGrabButton	Display *, int, int, Window, Cursor, int, int, int, XIEventMask *, int, XIGrabModifiers *
fn	int	XIGrabKeycode	Display *, int, int, Window, int, int, int, XIEventMask *, int, XIGrabModifiers *
fn	int	XIGrabEnter	Display *, int, Window, Cursor, int, int, int, XIEventMask *, int, XIGrabModifiers *
fn	int	XIGrabFocusIn	Display *, int, Window, int, int, int, XIEventMask *, int, XIGrabModifiers *
fn	int	XIGrabTouchBegin	Display *, int, Window, int, XIEventMask *, int, XIGrabModifiers *
fn	int	XIUngrabButton	Display *, int, int, Window, int, XIGrabModifiers *
fn	int	XIUngrabKeycode	Display *, int, int, Window, int, XIGrabModifiers *
fn	int	XIUngrabEnter	Display *, int, Window, int, XIGrabModifiers *
fn	int	XIUngrabFocusIn	Display *, int, Window, int, XIGrabModifiers *
fn	int	XIUngrabTouchBegin	Display *, int, Window, int, XIGrabModifiers *
fn	Atom *	XIListProperties	Display *, int, int *
fn	void	XIChangeProperty	Display *, int, Atom, Atom, int, int, unsigned char *, int
fn	void	XIDeleteProperty	Display *, int, Atom
fn	int	XIGetProperty	Display *, int, Atom, long, long, int, Atom, Atom *, int *, unsigned long *, unsigned long *, unsigned char **
fn	void	XIBarrierReleasePointers	Display *, XIBarrierReleasePointerInfo *, int
fn	void	XIBarrierReleasePointer	Display *, int, PointerBarrier, BarrierEventID
fn	void	XIFreeDeviceInfo	XIDeviceInfo *
