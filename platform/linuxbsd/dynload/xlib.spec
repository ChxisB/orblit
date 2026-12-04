# Run-time loader for libX11.so.6.
name xlib
soname libX11.so.6
output platform/linuxbsd/x11/dynwrappers/xlib-so_wrap
include <plugins/linuxbsd_headers/X11/Xlib.h>
include <plugins/linuxbsd_headers/X11/Xutil.h>
include <plugins/linuxbsd_headers/X11/XKBlib.h>
fn	int	_Xmblen	char *, int
fn	XFontStruct *	XLoadQueryFont	Display *, const char *
fn	XFontStruct *	XQueryFont	Display *, XID
fn	XTimeCoord *	XGetMotionEvents	Display *, Window, Time, Time, int *
fn	XModifierKeymap *	XDeleteModifiermapEntry	XModifierKeymap *, KeyCode, int
fn	XModifierKeymap *	XGetModifierMapping	Display *
fn	XModifierKeymap *	XInsertModifiermapEntry	XModifierKeymap *, KeyCode, int
fn	XModifierKeymap *	XNewModifiermap	int
fn	XImage *	XCreateImage	Display *, Visual *, unsigned int, int, int, char *, unsigned int, unsigned int, int, int
fn	int	XInitImage	XImage *
fn	XImage *	XGetImage	Display *, Drawable, int, int, unsigned int, unsigned int, unsigned long, int
fn	XImage *	XGetSubImage	Display *, Drawable, int, int, unsigned int, unsigned int, unsigned long, int, XImage *, int, int
fn	Display *	XOpenDisplay	const char *
fn	void	XrmInitialize	void
fn	char *	XFetchBytes	Display *, int *
fn	char *	XFetchBuffer	Display *, int *, int
fn	char *	XGetAtomName	Display *, Atom
fn	int	XGetAtomNames	Display *, Atom *, int, char **
fn	char *	XGetDefault	Display *, const char *, const char *
fn	char *	XDisplayName	const char *
fn	char *	XKeysymToString	KeySym
fn	int (*	XSynchronize	Display *, int))(Display *
fn	int (*	XSetAfterFunction	Display *, int (*)(Display *)))(Display *
fn	Atom	XInternAtom	Display *, const char *, int
fn	int	XInternAtoms	Display *, char **, int, int, Atom *
fn	Colormap	XCopyColormapAndFree	Display *, Colormap
fn	Colormap	XCreateColormap	Display *, Window, Visual *, int
fn	Cursor	XCreatePixmapCursor	Display *, Pixmap, Pixmap, XColor *, XColor *, unsigned int, unsigned int
fn	Cursor	XCreateGlyphCursor	Display *, Font, Font, unsigned int, unsigned int, const XColor *, const XColor *
fn	Cursor	XCreateFontCursor	Display *, unsigned int
fn	Font	XLoadFont	Display *, const char *
fn	GC	XCreateGC	Display *, Drawable, unsigned long, XGCValues *
fn	GContext	XGContextFromGC	GC
fn	void	XFlushGC	Display *, GC
fn	Pixmap	XCreatePixmap	Display *, Drawable, unsigned int, unsigned int, unsigned int
fn	Pixmap	XCreateBitmapFromData	Display *, Drawable, const char *, unsigned int, unsigned int
fn	Pixmap	XCreatePixmapFromBitmapData	Display *, Drawable, char *, unsigned int, unsigned int, unsigned long, unsigned long, unsigned int
fn	Window	XCreateSimpleWindow	Display *, Window, int, int, unsigned int, unsigned int, unsigned int, unsigned long, unsigned long
fn	Window	XGetSelectionOwner	Display *, Atom
fn	Window	XCreateWindow	Display *, Window, int, int, unsigned int, unsigned int, unsigned int, int, unsigned int, Visual *, unsigned long, XSetWindowAttributes *
fn	Colormap *	XListInstalledColormaps	Display *, Window, int *
fn	char **	XListFonts	Display *, const char *, int, int *
fn	char **	XListFontsWithInfo	Display *, const char *, int, int *, XFontStruct **
fn	char **	XGetFontPath	Display *, int *
fn	char **	XListExtensions	Display *, int *
fn	Atom *	XListProperties	Display *, Window, int *
fn	XHostAddress *	XListHosts	Display *, int *, int *
fn	KeySym	XKeycodeToKeysym	Display *, KeyCode, int
fn	KeySym	XLookupKeysym	XKeyEvent *, int
fn	KeySym *	XGetKeyboardMapping	Display *, KeyCode, int, int *
fn	KeySym	XStringToKeysym	const char *
fn	long	XMaxRequestSize	Display *
fn	long	XExtendedMaxRequestSize	Display *
fn	char *	XResourceManagerString	Display *
fn	char *	XScreenResourceString	Screen *
fn	unsigned long	XDisplayMotionBufferSize	Display *
fn	VisualID	XVisualIDFromVisual	Visual *
fn	int	XInitThreads	void
fn	void	XLockDisplay	Display *
fn	void	XUnlockDisplay	Display *
fn	XExtCodes *	XInitExtension	Display *, const char *
fn	XExtCodes *	XAddExtension	Display *
fn	XExtData *	XFindOnExtensionList	XExtData **, int
fn	XExtData **	XEHeadOfExtensionList	XEDataObject
fn	Window	XRootWindow	Display *, int
fn	Window	XDefaultRootWindow	Display *
fn	Window	XRootWindowOfScreen	Screen *
fn	Visual *	XDefaultVisual	Display *, int
fn	Visual *	XDefaultVisualOfScreen	Screen *
fn	GC	XDefaultGC	Display *, int
fn	GC	XDefaultGCOfScreen	Screen *
fn	unsigned long	XBlackPixel	Display *, int
fn	unsigned long	XWhitePixel	Display *, int
fn	unsigned long	XAllPlanes	void
fn	unsigned long	XBlackPixelOfScreen	Screen *
fn	unsigned long	XWhitePixelOfScreen	Screen *
fn	unsigned long	XNextRequest	Display *
fn	unsigned long	XLastKnownRequestProcessed	Display *
fn	char *	XServerVendor	Display *
fn	char *	XDisplayString	Display *
fn	Colormap	XDefaultColormap	Display *, int
fn	Colormap	XDefaultColormapOfScreen	Screen *
fn	Display *	XDisplayOfScreen	Screen *
fn	Screen *	XScreenOfDisplay	Display *, int
fn	Screen *	XDefaultScreenOfDisplay	Display *
fn	long	XEventMaskOfScreen	Screen *
fn	int	XScreenNumberOfScreen	Screen *
fn	XErrorHandler	XSetErrorHandler	XErrorHandler
fn	XIOErrorHandler	XSetIOErrorHandler	XIOErrorHandler
fn	void	XSetIOErrorExitHandler	Display *, XIOErrorExitHandler, void *
fn	XPixmapFormatValues *	XListPixmapFormats	Display *, int *
fn	int *	XListDepths	Display *, int, int *
fn	int	XReconfigureWMWindow	Display *, Window, int, unsigned int, XWindowChanges *
fn	int	XGetWMProtocols	Display *, Window, Atom **, int *
fn	int	XSetWMProtocols	Display *, Window, Atom *, int
fn	int	XIconifyWindow	Display *, Window, int
fn	int	XWithdrawWindow	Display *, Window, int
fn	int	XGetCommand	Display *, Window, char ***, int *
fn	int	XGetWMColormapWindows	Display *, Window, Window **, int *
fn	int	XSetWMColormapWindows	Display *, Window, Window *, int
fn	void	XFreeStringList	char **
fn	int	XSetTransientForHint	Display *, Window, Window
fn	int	XActivateScreenSaver	Display *
fn	int	XAddHost	Display *, XHostAddress *
fn	int	XAddHosts	Display *, XHostAddress *, int
fn	int	XAddToExtensionList	struct _XExtData **, XExtData *
fn	int	XAddToSaveSet	Display *, Window
fn	int	XAllocColor	Display *, Colormap, XColor *
fn	int	XAllocColorCells	Display *, Colormap, int, unsigned long *, unsigned int, unsigned long *, unsigned int
fn	int	XAllocColorPlanes	Display *, Colormap, int, unsigned long *, int, int, int, int, unsigned long *, unsigned long *, unsigned long *
fn	int	XAllocNamedColor	Display *, Colormap, const char *, XColor *, XColor *
fn	int	XAllowEvents	Display *, int, Time
fn	int	XAutoRepeatOff	Display *
fn	int	XAutoRepeatOn	Display *
fn	int	XBell	Display *, int
fn	int	XBitmapBitOrder	Display *
fn	int	XBitmapPad	Display *
fn	int	XBitmapUnit	Display *
fn	int	XCellsOfScreen	Screen *
fn	int	XChangeActivePointerGrab	Display *, unsigned int, Cursor, Time
fn	int	XChangeGC	Display *, GC, unsigned long, XGCValues *
fn	int	XChangeKeyboardControl	Display *, unsigned long, XKeyboardControl *
fn	int	XChangeKeyboardMapping	Display *, int, int, KeySym *, int
fn	int	XChangePointerControl	Display *, int, int, int, int, int
fn	int	XChangeProperty	Display *, Window, Atom, Atom, int, int, const unsigned char *, int
fn	int	XChangeSaveSet	Display *, Window, int
fn	int	XChangeWindowAttributes	Display *, Window, unsigned long, XSetWindowAttributes *
fn	int	XCheckIfEvent	Display *, XEvent *, int (*)(Display *, XEvent *, XPointer), XPointer
fn	int	XCheckMaskEvent	Display *, long, XEvent *
fn	int	XCheckTypedEvent	Display *, int, XEvent *
fn	int	XCheckTypedWindowEvent	Display *, Window, int, XEvent *
fn	int	XCheckWindowEvent	Display *, Window, long, XEvent *
fn	int	XCirculateSubwindows	Display *, Window, int
fn	int	XCirculateSubwindowsDown	Display *, Window
fn	int	XCirculateSubwindowsUp	Display *, Window
fn	int	XClearArea	Display *, Window, int, int, unsigned int, unsigned int, int
fn	int	XClearWindow	Display *, Window
fn	int	XCloseDisplay	Display *
fn	int	XConfigureWindow	Display *, Window, unsigned int, XWindowChanges *
fn	int	XConnectionNumber	Display *
fn	int	XConvertSelection	Display *, Atom, Atom, Atom, Window, Time
fn	int	XCopyArea	Display *, Drawable, Drawable, GC, int, int, unsigned int, unsigned int, int, int
fn	int	XCopyGC	Display *, GC, unsigned long, GC
fn	int	XCopyPlane	Display *, Drawable, Drawable, GC, int, int, unsigned int, unsigned int, int, int, unsigned long
fn	int	XDefaultDepth	Display *, int
fn	int	XDefaultDepthOfScreen	Screen *
fn	int	XDefaultScreen	Display *
fn	int	XDefineCursor	Display *, Window, Cursor
fn	int	XDeleteProperty	Display *, Window, Atom
fn	int	XDestroyWindow	Display *, Window
fn	int	XDestroySubwindows	Display *, Window
fn	int	XDoesBackingStore	Screen *
fn	int	XDoesSaveUnders	Screen *
fn	int	XDisableAccessControl	Display *
fn	int	XDisplayCells	Display *, int
fn	int	XDisplayHeight	Display *, int
fn	int	XDisplayHeightMM	Display *, int
fn	int	XDisplayKeycodes	Display *, int *, int *
fn	int	XDisplayPlanes	Display *, int
fn	int	XDisplayWidth	Display *, int
fn	int	XDisplayWidthMM	Display *, int
fn	int	XDrawArc	Display *, Drawable, GC, int, int, unsigned int, unsigned int, int, int
fn	int	XDrawArcs	Display *, Drawable, GC, XArc *, int
fn	int	XDrawImageString	Display *, Drawable, GC, int, int, const char *, int
fn	int	XDrawImageString16	Display *, Drawable, GC, int, int, const XChar2b *, int
fn	int	XDrawLine	Display *, Drawable, GC, int, int, int, int
fn	int	XDrawLines	Display *, Drawable, GC, XPoint *, int, int
fn	int	XDrawPoint	Display *, Drawable, GC, int, int
fn	int	XDrawPoints	Display *, Drawable, GC, XPoint *, int, int
fn	int	XDrawRectangle	Display *, Drawable, GC, int, int, unsigned int, unsigned int
fn	int	XDrawRectangles	Display *, Drawable, GC, XRectangle *, int
fn	int	XDrawSegments	Display *, Drawable, GC, XSegment *, int
fn	int	XDrawString	Display *, Drawable, GC, int, int, const char *, int
fn	int	XDrawString16	Display *, Drawable, GC, int, int, const XChar2b *, int
fn	int	XDrawText	Display *, Drawable, GC, int, int, XTextItem *, int
fn	int	XDrawText16	Display *, Drawable, GC, int, int, XTextItem16 *, int
fn	int	XEnableAccessControl	Display *
fn	int	XEventsQueued	Display *, int
fn	int	XFetchName	Display *, Window, char **
fn	int	XFillArc	Display *, Drawable, GC, int, int, unsigned int, unsigned int, int, int
fn	int	XFillArcs	Display *, Drawable, GC, XArc *, int
fn	int	XFillPolygon	Display *, Drawable, GC, XPoint *, int, int, int
fn	int	XFillRectangle	Display *, Drawable, GC, int, int, unsigned int, unsigned int
fn	int	XFillRectangles	Display *, Drawable, GC, XRectangle *, int
fn	int	XFlush	Display *
fn	int	XForceScreenSaver	Display *, int
fn	int	XFree	void *
fn	int	XFreeColormap	Display *, Colormap
fn	int	XFreeColors	Display *, Colormap, unsigned long *, int, unsigned long
fn	int	XFreeCursor	Display *, Cursor
fn	int	XFreeExtensionList	char **
fn	int	XFreeFont	Display *, XFontStruct *
fn	int	XFreeFontInfo	char **, XFontStruct *, int
fn	int	XFreeFontNames	char **
fn	int	XFreeFontPath	char **
fn	int	XFreeGC	Display *, GC
fn	int	XFreeModifiermap	XModifierKeymap *
fn	int	XFreePixmap	Display *, Pixmap
fn	int	XGeometry	Display *, int, const char *, const char *, unsigned int, unsigned int, unsigned int, int, int, int *, int *, int *, int *
fn	int	XGetErrorDatabaseText	Display *, const char *, const char *, const char *, char *, int
fn	int	XGetErrorText	Display *, int, char *, int
fn	int	XGetFontProperty	XFontStruct *, Atom, unsigned long *
fn	int	XGetGCValues	Display *, GC, unsigned long, XGCValues *
fn	int	XGetGeometry	Display *, Drawable, Window *, int *, int *, unsigned int *, unsigned int *, unsigned int *, unsigned int *
fn	int	XGetIconName	Display *, Window, char **
fn	int	XGetInputFocus	Display *, Window *, int *
fn	int	XGetKeyboardControl	Display *, XKeyboardState *
fn	int	XGetPointerControl	Display *, int *, int *, int *
fn	int	XGetPointerMapping	Display *, unsigned char *, int
fn	int	XGetScreenSaver	Display *, int *, int *, int *, int *
fn	int	XGetTransientForHint	Display *, Window, Window *
fn	int	XGetWindowProperty	Display *, Window, Atom, long, long, int, Atom, Atom *, int *, unsigned long *, unsigned long *, unsigned char **
fn	int	XGetWindowAttributes	Display *, Window, XWindowAttributes *
fn	int	XGrabButton	Display *, unsigned int, unsigned int, Window, int, unsigned int, int, int, Window, Cursor
fn	int	XGrabKey	Display *, int, unsigned int, Window, int, int, int
fn	int	XGrabKeyboard	Display *, Window, int, int, int, Time
fn	int	XGrabPointer	Display *, Window, int, unsigned int, int, int, Window, Cursor, Time
fn	int	XGrabServer	Display *
fn	int	XHeightMMOfScreen	Screen *
fn	int	XHeightOfScreen	Screen *
fn	int	XIfEvent	Display *, XEvent *, int (*)(Display *, XEvent *, XPointer), XPointer
fn	int	XImageByteOrder	Display *
fn	int	XInstallColormap	Display *, Colormap
fn	KeyCode	XKeysymToKeycode	Display *, KeySym
fn	int	XKillClient	Display *, XID
fn	int	XLookupColor	Display *, Colormap, const char *, XColor *, XColor *
fn	int	XLowerWindow	Display *, Window
fn	int	XMapRaised	Display *, Window
fn	int	XMapSubwindows	Display *, Window
fn	int	XMapWindow	Display *, Window
fn	int	XMaskEvent	Display *, long, XEvent *
fn	int	XMaxCmapsOfScreen	Screen *
fn	int	XMinCmapsOfScreen	Screen *
fn	int	XMoveResizeWindow	Display *, Window, int, int, unsigned int, unsigned int
fn	int	XMoveWindow	Display *, Window, int, int
fn	int	XNextEvent	Display *, XEvent *
fn	int	XNoOp	Display *
fn	int	XParseColor	Display *, Colormap, const char *, XColor *
fn	int	XParseGeometry	const char *, int *, int *, unsigned int *, unsigned int *
fn	int	XPeekEvent	Display *, XEvent *
fn	int	XPeekIfEvent	Display *, XEvent *, int (*)(Display *, XEvent *, XPointer), XPointer
fn	int	XPending	Display *
fn	int	XPlanesOfScreen	Screen *
fn	int	XProtocolRevision	Display *
fn	int	XProtocolVersion	Display *
fn	int	XPutBackEvent	Display *, XEvent *
fn	int	XPutImage	Display *, Drawable, GC, XImage *, int, int, int, int, unsigned int, unsigned int
fn	int	XQLength	Display *
fn	int	XQueryBestCursor	Display *, Drawable, unsigned int, unsigned int, unsigned int *, unsigned int *
fn	int	XQueryBestSize	Display *, int, Drawable, unsigned int, unsigned int, unsigned int *, unsigned int *
fn	int	XQueryBestStipple	Display *, Drawable, unsigned int, unsigned int, unsigned int *, unsigned int *
fn	int	XQueryBestTile	Display *, Drawable, unsigned int, unsigned int, unsigned int *, unsigned int *
fn	int	XQueryColor	Display *, Colormap, XColor *
fn	int	XQueryColors	Display *, Colormap, XColor *, int
fn	int	XQueryExtension	Display *, const char *, int *, int *, int *
fn	int	XQueryKeymap	Display *, char [32]
fn	int	XQueryPointer	Display *, Window, Window *, Window *, int *, int *, int *, int *, unsigned int *
fn	int	XQueryTextExtents	Display *, XID, const char *, int, int *, int *, int *, XCharStruct *
fn	int	XQueryTextExtents16	Display *, XID, const XChar2b *, int, int *, int *, int *, XCharStruct *
fn	int	XQueryTree	Display *, Window, Window *, Window *, Window **, unsigned int *
fn	int	XRaiseWindow	Display *, Window
fn	int	XReadBitmapFile	Display *, Drawable, const char *, unsigned int *, unsigned int *, Pixmap *, int *, int *
fn	int	XReadBitmapFileData	const char *, unsigned int *, unsigned int *, unsigned char **, int *, int *
fn	int	XRebindKeysym	Display *, KeySym, KeySym *, int, const unsigned char *, int
fn	int	XRecolorCursor	Display *, Cursor, XColor *, XColor *
fn	int	XRefreshKeyboardMapping	XMappingEvent *
fn	int	XRemoveFromSaveSet	Display *, Window
fn	int	XRemoveHost	Display *, XHostAddress *
fn	int	XRemoveHosts	Display *, XHostAddress *, int
fn	int	XReparentWindow	Display *, Window, Window, int, int
fn	int	XResetScreenSaver	Display *
fn	int	XResizeWindow	Display *, Window, unsigned int, unsigned int
fn	int	XRestackWindows	Display *, Window *, int
fn	int	XRotateBuffers	Display *, int
fn	int	XRotateWindowProperties	Display *, Window, Atom *, int, int
fn	int	XScreenCount	Display *
fn	int	XSelectInput	Display *, Window, long
fn	int	XSendEvent	Display *, Window, int, long, XEvent *
fn	int	XSetAccessControl	Display *, int
fn	int	XSetArcMode	Display *, GC, int
fn	int	XSetBackground	Display *, GC, unsigned long
fn	int	XSetClipMask	Display *, GC, Pixmap
fn	int	XSetClipOrigin	Display *, GC, int, int
fn	int	XSetClipRectangles	Display *, GC, int, int, XRectangle *, int, int
fn	int	XSetCloseDownMode	Display *, int
fn	int	XSetCommand	Display *, Window, char **, int
fn	int	XSetDashes	Display *, GC, int, const char *, int
fn	int	XSetFillRule	Display *, GC, int
fn	int	XSetFillStyle	Display *, GC, int
fn	int	XSetFont	Display *, GC, Font
fn	int	XSetFontPath	Display *, char **, int
fn	int	XSetForeground	Display *, GC, unsigned long
fn	int	XSetFunction	Display *, GC, int
fn	int	XSetGraphicsExposures	Display *, GC, int
fn	int	XSetIconName	Display *, Window, const char *
fn	int	XSetInputFocus	Display *, Window, int, Time
fn	int	XSetLineAttributes	Display *, GC, unsigned int, int, int, int
fn	int	XSetModifierMapping	Display *, XModifierKeymap *
fn	int	XSetPlaneMask	Display *, GC, unsigned long
fn	int	XSetPointerMapping	Display *, const unsigned char *, int
fn	int	XSetScreenSaver	Display *, int, int, int, int
fn	int	XSetSelectionOwner	Display *, Atom, Window, Time
fn	int	XSetState	Display *, GC, unsigned long, unsigned long, int, unsigned long
fn	int	XSetStipple	Display *, GC, Pixmap
fn	int	XSetSubwindowMode	Display *, GC, int
fn	int	XSetTSOrigin	Display *, GC, int, int
fn	int	XSetTile	Display *, GC, Pixmap
fn	int	XSetWindowBackground	Display *, Window, unsigned long
fn	int	XSetWindowBackgroundPixmap	Display *, Window, Pixmap
fn	int	XSetWindowBorder	Display *, Window, unsigned long
fn	int	XSetWindowBorderPixmap	Display *, Window, Pixmap
fn	int	XSetWindowBorderWidth	Display *, Window, unsigned int
fn	int	XSetWindowColormap	Display *, Window, Colormap
fn	int	XStoreBuffer	Display *, const char *, int, int
fn	int	XStoreBytes	Display *, const char *, int
fn	int	XStoreColor	Display *, Colormap, XColor *
fn	int	XStoreColors	Display *, Colormap, XColor *, int
fn	int	XStoreName	Display *, Window, const char *
fn	int	XStoreNamedColor	Display *, Colormap, const char *, unsigned long, int
fn	int	XSync	Display *, int
fn	int	XTextExtents	XFontStruct *, const char *, int, int *, int *, int *, XCharStruct *
fn	int	XTextExtents16	XFontStruct *, const XChar2b *, int, int *, int *, int *, XCharStruct *
fn	int	XTextWidth	XFontStruct *, const char *, int
fn	int	XTextWidth16	XFontStruct *, const XChar2b *, int
fn	int	XTranslateCoordinates	Display *, Window, Window, int, int, int *, int *, Window *
fn	int	XUndefineCursor	Display *, Window
fn	int	XUngrabButton	Display *, unsigned int, unsigned int, Window
fn	int	XUngrabKey	Display *, int, unsigned int, Window
fn	int	XUngrabKeyboard	Display *, Time
fn	int	XUngrabPointer	Display *, Time
fn	int	XUngrabServer	Display *
fn	int	XUninstallColormap	Display *, Colormap
fn	int	XUnloadFont	Display *, Font
fn	int	XUnmapSubwindows	Display *, Window
fn	int	XUnmapWindow	Display *, Window
fn	int	XVendorRelease	Display *
fn	int	XWarpPointer	Display *, Window, Window, int, int, unsigned int, unsigned int, int, int
fn	int	XWidthMMOfScreen	Screen *
fn	int	XWidthOfScreen	Screen *
fn	int	XWindowEvent	Display *, Window, long, XEvent *
fn	int	XWriteBitmapFile	Display *, const char *, Pixmap, unsigned int, unsigned int, int, int
fn	int	XSupportsLocale	void
fn	char *	XSetLocaleModifiers	const char *
fn	XOM	XOpenOM	Display *, struct _XrmHashBucketRec *, const char *, const char *
fn	int	XCloseOM	XOM
fn	char *	XSetOMValues	XOM, ...
fn	char *	XGetOMValues	XOM, ...
fn	Display *	XDisplayOfOM	XOM
fn	char *	XLocaleOfOM	XOM
fn	XOC	XCreateOC	XOM, ...
fn	void	XDestroyOC	XOC
fn	XOM	XOMOfOC	XOC
fn	char *	XSetOCValues	XOC, ...
fn	char *	XGetOCValues	XOC, ...
fn	XFontSet	XCreateFontSet	Display *, const char *, char ***, int *, char **
fn	void	XFreeFontSet	Display *, XFontSet
fn	int	XFontsOfFontSet	XFontSet, XFontStruct ***, char ***
fn	char *	XBaseFontNameListOfFontSet	XFontSet
fn	char *	XLocaleOfFontSet	XFontSet
fn	int	XContextDependentDrawing	XFontSet
fn	int	XDirectionalDependentDrawing	XFontSet
fn	int	XContextualDrawing	XFontSet
fn	XFontSetExtents *	XExtentsOfFontSet	XFontSet
fn	int	XmbTextEscapement	XFontSet, const char *, int
fn	int	XwcTextEscapement	XFontSet, const wchar_t *, int
fn	int	Xutf8TextEscapement	XFontSet, const char *, int
fn	int	XmbTextExtents	XFontSet, const char *, int, XRectangle *, XRectangle *
fn	int	XwcTextExtents	XFontSet, const wchar_t *, int, XRectangle *, XRectangle *
fn	int	Xutf8TextExtents	XFontSet, const char *, int, XRectangle *, XRectangle *
fn	int	XmbTextPerCharExtents	XFontSet, const char *, int, XRectangle *, XRectangle *, int, int *, XRectangle *, XRectangle *
fn	int	XwcTextPerCharExtents	XFontSet, const wchar_t *, int, XRectangle *, XRectangle *, int, int *, XRectangle *, XRectangle *
fn	int	Xutf8TextPerCharExtents	XFontSet, const char *, int, XRectangle *, XRectangle *, int, int *, XRectangle *, XRectangle *
fn	void	XmbDrawText	Display *, Drawable, GC, int, int, XmbTextItem *, int
fn	void	XwcDrawText	Display *, Drawable, GC, int, int, XwcTextItem *, int
fn	void	Xutf8DrawText	Display *, Drawable, GC, int, int, XmbTextItem *, int
fn	void	XmbDrawString	Display *, Drawable, XFontSet, GC, int, int, const char *, int
fn	void	XwcDrawString	Display *, Drawable, XFontSet, GC, int, int, const wchar_t *, int
fn	void	Xutf8DrawString	Display *, Drawable, XFontSet, GC, int, int, const char *, int
fn	void	XmbDrawImageString	Display *, Drawable, XFontSet, GC, int, int, const char *, int
fn	void	XwcDrawImageString	Display *, Drawable, XFontSet, GC, int, int, const wchar_t *, int
fn	void	Xutf8DrawImageString	Display *, Drawable, XFontSet, GC, int, int, const char *, int
fn	XIM	XOpenIM	Display *, struct _XrmHashBucketRec *, char *, char *
fn	int	XCloseIM	XIM
fn	char *	XGetIMValues	XIM, ...
fn	char *	XSetIMValues	XIM, ...
fn	Display *	XDisplayOfIM	XIM
fn	char *	XLocaleOfIM	XIM
fn	XIC	XCreateIC	XIM, ...
fn	void	XDestroyIC	XIC
fn	void	XSetICFocus	XIC
fn	void	XUnsetICFocus	XIC
fn	wchar_t *	XwcResetIC	XIC
fn	char *	XmbResetIC	XIC
fn	char *	Xutf8ResetIC	XIC
fn	char *	XSetICValues	XIC, ...
fn	char *	XGetICValues	XIC, ...
fn	XIM	XIMOfIC	XIC
fn	int	XFilterEvent	XEvent *, Window
fn	int	XmbLookupString	XIC, XKeyPressedEvent *, char *, int, KeySym *, int *
fn	int	XwcLookupString	XIC, XKeyPressedEvent *, wchar_t *, int, KeySym *, int *
fn	int	Xutf8LookupString	XIC, XKeyPressedEvent *, char *, int, KeySym *, int *
fn	XVaNestedList	XVaCreateNestedList	int, ...
fn	int	XRegisterIMInstantiateCallback	Display *, struct _XrmHashBucketRec *, char *, char *, XIDProc, XPointer
fn	int	XUnregisterIMInstantiateCallback	Display *, struct _XrmHashBucketRec *, char *, char *, XIDProc, XPointer
fn	int	XInternalConnectionNumbers	Display *, int **, int *
fn	void	XProcessInternalConnection	Display *, int
fn	int	XAddConnectionWatch	Display *, XConnectionWatchProc, XPointer
fn	void	XRemoveConnectionWatch	Display *, XConnectionWatchProc, XPointer
fn	void	XSetAuthorization	char *, int, char *, int
fn	int	_Xmbtowc	wchar_t *, char *, int
fn	int	_Xwctomb	char *, wchar_t
fn	int	XGetEventData	Display *, XGenericEventCookie *
fn	void	XFreeEventData	Display *, XGenericEventCookie *
fn	XClassHint *	XAllocClassHint	void
fn	XIconSize *	XAllocIconSize	void
fn	XSizeHints *	XAllocSizeHints	void
fn	XStandardColormap *	XAllocStandardColormap	void
fn	XWMHints *	XAllocWMHints	void
fn	int	XClipBox	Region, XRectangle *
fn	Region	XCreateRegion	void
fn	const char *	XDefaultString	void
fn	int	XDeleteContext	Display *, XID, XContext
fn	int	XDestroyRegion	Region
fn	int	XEmptyRegion	Region
fn	int	XEqualRegion	Region, Region
fn	int	XFindContext	Display *, XID, XContext, XPointer *
fn	int	XGetClassHint	Display *, Window, XClassHint *
fn	int	XGetIconSizes	Display *, Window, XIconSize **, int *
fn	int	XGetNormalHints	Display *, Window, XSizeHints *
fn	int	XGetRGBColormaps	Display *, Window, XStandardColormap **, int *, Atom
fn	int	XGetSizeHints	Display *, Window, XSizeHints *, Atom
fn	int	XGetStandardColormap	Display *, Window, XStandardColormap *, Atom
fn	int	XGetTextProperty	Display *, Window, XTextProperty *, Atom
fn	XVisualInfo *	XGetVisualInfo	Display *, long, XVisualInfo *, int *
fn	int	XGetWMClientMachine	Display *, Window, XTextProperty *
fn	XWMHints *	XGetWMHints	Display *, Window
fn	int	XGetWMIconName	Display *, Window, XTextProperty *
fn	int	XGetWMName	Display *, Window, XTextProperty *
fn	int	XGetWMNormalHints	Display *, Window, XSizeHints *, long *
fn	int	XGetWMSizeHints	Display *, Window, XSizeHints *, long *, Atom
fn	int	XGetZoomHints	Display *, Window, XSizeHints *
fn	int	XIntersectRegion	Region, Region, Region
fn	void	XConvertCase	KeySym, KeySym *, KeySym *
fn	int	XLookupString	XKeyEvent *, char *, int, KeySym *, XComposeStatus *
fn	int	XMatchVisualInfo	Display *, int, int, int, XVisualInfo *
fn	int	XOffsetRegion	Region, int, int
fn	int	XPointInRegion	Region, int, int
fn	Region	XPolygonRegion	XPoint *, int, int
fn	int	XRectInRegion	Region, int, int, unsigned int, unsigned int
fn	int	XSaveContext	Display *, XID, XContext, const char *
fn	int	XSetClassHint	Display *, Window, XClassHint *
fn	int	XSetIconSizes	Display *, Window, XIconSize *, int
fn	int	XSetNormalHints	Display *, Window, XSizeHints *
fn	void	XSetRGBColormaps	Display *, Window, XStandardColormap *, int, Atom
fn	int	XSetSizeHints	Display *, Window, XSizeHints *, Atom
fn	int	XSetStandardProperties	Display *, Window, const char *, const char *, Pixmap, char **, int, XSizeHints *
fn	void	XSetTextProperty	Display *, Window, XTextProperty *, Atom
fn	void	XSetWMClientMachine	Display *, Window, XTextProperty *
fn	int	XSetWMHints	Display *, Window, XWMHints *
fn	void	XSetWMIconName	Display *, Window, XTextProperty *
fn	void	XSetWMName	Display *, Window, XTextProperty *
fn	void	XSetWMNormalHints	Display *, Window, XSizeHints *
fn	void	XSetWMProperties	Display *, Window, XTextProperty *, XTextProperty *, char **, int, XSizeHints *, XWMHints *, XClassHint *
fn	void	XmbSetWMProperties	Display *, Window, const char *, const char *, char **, int, XSizeHints *, XWMHints *, XClassHint *
fn	void	Xutf8SetWMProperties	Display *, Window, const char *, const char *, char **, int, XSizeHints *, XWMHints *, XClassHint *
fn	void	XSetWMSizeHints	Display *, Window, XSizeHints *, Atom
fn	int	XSetRegion	Display *, GC, Region
fn	void	XSetStandardColormap	Display *, Window, XStandardColormap *, Atom
fn	int	XSetZoomHints	Display *, Window, XSizeHints *
fn	int	XShrinkRegion	Region, int, int
fn	int	XStringListToTextProperty	char **, int, XTextProperty *
fn	int	XSubtractRegion	Region, Region, Region
fn	int	XmbTextListToTextProperty	Display *, char **, int, XICCEncodingStyle, XTextProperty *
fn	int	XwcTextListToTextProperty	Display *, wchar_t **, int, XICCEncodingStyle, XTextProperty *
fn	int	Xutf8TextListToTextProperty	Display *, char **, int, XICCEncodingStyle, XTextProperty *
fn	void	XwcFreeStringList	wchar_t **
fn	int	XTextPropertyToStringList	XTextProperty *, char ***, int *
fn	int	XmbTextPropertyToTextList	Display *, const XTextProperty *, char ***, int *
fn	int	XwcTextPropertyToTextList	Display *, const XTextProperty *, wchar_t ***, int *
fn	int	Xutf8TextPropertyToTextList	Display *, const XTextProperty *, char ***, int *
fn	int	XUnionRectWithRegion	XRectangle *, Region, Region
fn	int	XUnionRegion	Region, Region, Region
fn	int	XWMGeometry	Display *, int, const char *, const char *, unsigned int, XSizeHints *, int *, int *, int *, int *, int *
fn	int	XXorRegion	Region, Region, Region
fn	int	XkbIgnoreExtension	int
fn	Display *	XkbOpenDisplay	char *, int *, int *, int *, int *, int *
fn	int	XkbQueryExtension	Display *, int *, int *, int *, int *, int *
fn	int	XkbUseExtension	Display *, int *, int *
fn	int	XkbLibraryVersion	int *, int *
fn	unsigned int	XkbSetXlibControls	Display *, unsigned int, unsigned int
fn	unsigned int	XkbGetXlibControls	Display *
fn	unsigned int	XkbXlibControlsImplemented	void
fn	void	XkbSetAtomFuncs	XkbInternAtomFunc, XkbGetAtomNameFunc
fn	KeySym	XkbKeycodeToKeysym	Display *, KeyCode, int, int
fn	unsigned int	XkbKeysymToModifiers	Display *, KeySym
fn	int	XkbLookupKeySym	Display *, KeyCode, unsigned int, unsigned int *, KeySym *
fn	int	XkbLookupKeyBinding	Display *, KeySym, unsigned int, char *, int, int *
fn	int	XkbTranslateKeyCode	XkbDescPtr, KeyCode, unsigned int, unsigned int *, KeySym *
fn	int	XkbTranslateKeySym	Display *, KeySym *, unsigned int, char *, int, int *
fn	int	XkbSetAutoRepeatRate	Display *, unsigned int, unsigned int, unsigned int
fn	int	XkbGetAutoRepeatRate	Display *, unsigned int, unsigned int *, unsigned int *
fn	int	XkbChangeEnabledControls	Display *, unsigned int, unsigned int, unsigned int
fn	int	XkbDeviceBell	Display *, Window, int, int, int, int, Atom
fn	int	XkbForceDeviceBell	Display *, int, int, int, int
fn	int	XkbDeviceBellEvent	Display *, Window, int, int, int, int, Atom
fn	int	XkbBell	Display *, Window, int, Atom
fn	int	XkbForceBell	Display *, int
fn	int	XkbBellEvent	Display *, Window, int, Atom
fn	int	XkbSelectEvents	Display *, unsigned int, unsigned int, unsigned int
fn	int	XkbSelectEventDetails	Display *, unsigned int, unsigned int, unsigned long, unsigned long
fn	void	XkbNoteMapChanges	XkbMapChangesPtr, XkbMapNotifyEvent *, unsigned int
fn	void	XkbNoteNameChanges	XkbNameChangesPtr, XkbNamesNotifyEvent *, unsigned int
fn	int	XkbGetIndicatorState	Display *, unsigned int, unsigned int *
fn	int	XkbGetIndicatorMap	Display *, unsigned long, XkbDescPtr
fn	int	XkbSetIndicatorMap	Display *, unsigned long, XkbDescPtr
fn	int	XkbGetNamedIndicator	Display *, Atom, int *, int *, XkbIndicatorMapPtr, int *
fn	int	XkbGetNamedDeviceIndicator	Display *, unsigned int, unsigned int, unsigned int, Atom, int *, int *, XkbIndicatorMapPtr, int *
fn	int	XkbSetNamedIndicator	Display *, Atom, int, int, int, XkbIndicatorMapPtr
fn	int	XkbSetNamedDeviceIndicator	Display *, unsigned int, unsigned int, unsigned int, Atom, int, int, int, XkbIndicatorMapPtr
fn	int	XkbLockModifiers	Display *, unsigned int, unsigned int, unsigned int
fn	int	XkbLatchModifiers	Display *, unsigned int, unsigned int, unsigned int
fn	int	XkbLockGroup	Display *, unsigned int, unsigned int
fn	int	XkbLatchGroup	Display *, unsigned int, unsigned int
fn	int	XkbSetServerInternalMods	Display *, unsigned int, unsigned int, unsigned int, unsigned int, unsigned int
fn	int	XkbSetIgnoreLockMods	Display *, unsigned int, unsigned int, unsigned int, unsigned int, unsigned int
fn	int	XkbVirtualModsToReal	XkbDescPtr, unsigned int, unsigned int *
fn	int	XkbComputeEffectiveMap	XkbDescPtr, XkbKeyTypePtr, unsigned char *
fn	int	XkbInitCanonicalKeyTypes	XkbDescPtr, unsigned int, int
fn	XkbDescPtr	XkbAllocKeyboard	void
fn	void	XkbFreeKeyboard	XkbDescPtr, unsigned int, int
fn	int	XkbAllocClientMap	XkbDescPtr, unsigned int, unsigned int
fn	int	XkbAllocServerMap	XkbDescPtr, unsigned int, unsigned int
fn	void	XkbFreeClientMap	XkbDescPtr, unsigned int, int
fn	void	XkbFreeServerMap	XkbDescPtr, unsigned int, int
fn	XkbKeyTypePtr	XkbAddKeyType	XkbDescPtr, Atom, int, int, int
fn	int	XkbAllocIndicatorMaps	XkbDescPtr
fn	void	XkbFreeIndicatorMaps	XkbDescPtr
fn	XkbDescPtr	XkbGetMap	Display *, unsigned int, unsigned int
fn	int	XkbGetUpdatedMap	Display *, unsigned int, XkbDescPtr
fn	int	XkbGetMapChanges	Display *, XkbDescPtr, XkbMapChangesPtr
fn	int	XkbRefreshKeyboardMapping	XkbMapNotifyEvent *
fn	int	XkbGetKeyTypes	Display *, unsigned int, unsigned int, XkbDescPtr
fn	int	XkbGetKeySyms	Display *, unsigned int, unsigned int, XkbDescPtr
fn	int	XkbGetKeyActions	Display *, unsigned int, unsigned int, XkbDescPtr
fn	int	XkbGetKeyBehaviors	Display *, unsigned int, unsigned int, XkbDescPtr
fn	int	XkbGetVirtualMods	Display *, unsigned int, XkbDescPtr
fn	int	XkbGetKeyExplicitComponents	Display *, unsigned int, unsigned int, XkbDescPtr
fn	int	XkbGetKeyModifierMap	Display *, unsigned int, unsigned int, XkbDescPtr
fn	int	XkbGetKeyVirtualModMap	Display *, unsigned int, unsigned int, XkbDescPtr
fn	int	XkbAllocControls	XkbDescPtr, unsigned int
fn	void	XkbFreeControls	XkbDescPtr, unsigned int, int
fn	int	XkbGetControls	Display *, unsigned long, XkbDescPtr
fn	int	XkbSetControls	Display *, unsigned long, XkbDescPtr
fn	void	XkbNoteControlsChanges	XkbControlsChangesPtr, XkbControlsNotifyEvent *, unsigned int
fn	int	XkbAllocCompatMap	XkbDescPtr, unsigned int, unsigned int
fn	void	XkbFreeCompatMap	XkbDescPtr, unsigned int, int
fn	int	XkbGetCompatMap	Display *, unsigned int, XkbDescPtr
fn	int	XkbSetCompatMap	Display *, unsigned int, XkbDescPtr, int
fn	int	XkbAllocNames	XkbDescPtr, unsigned int, int, int
fn	int	XkbGetNames	Display *, unsigned int, XkbDescPtr
fn	int	XkbSetNames	Display *, unsigned int, unsigned int, unsigned int, XkbDescPtr
fn	int	XkbChangeNames	Display *, XkbDescPtr, XkbNameChangesPtr
fn	void	XkbFreeNames	XkbDescPtr, unsigned int, int
fn	int	XkbGetState	Display *, unsigned int, XkbStatePtr
fn	int	XkbSetMap	Display *, unsigned int, XkbDescPtr
fn	int	XkbChangeMap	Display *, XkbDescPtr, XkbMapChangesPtr
fn	int	XkbSetDetectableAutoRepeat	Display *, int, int *
fn	int	XkbGetDetectableAutoRepeat	Display *, int *
fn	int	XkbSetAutoResetControls	Display *, unsigned int, unsigned int *, unsigned int *
fn	int	XkbGetAutoResetControls	Display *, unsigned int *, unsigned int *
fn	int	XkbSetPerClientControls	Display *, unsigned int, unsigned int *
fn	int	XkbGetPerClientControls	Display *, unsigned int *
fn	int	XkbCopyKeyType	XkbKeyTypePtr, XkbKeyTypePtr
fn	int	XkbCopyKeyTypes	XkbKeyTypePtr, XkbKeyTypePtr, int
fn	int	XkbResizeKeyType	XkbDescPtr, int, int, int, int
fn	KeySym *	XkbResizeKeySyms	XkbDescPtr, int, int
fn	XkbAction *	XkbResizeKeyActions	XkbDescPtr, int, int
fn	int	XkbChangeTypesOfKey	XkbDescPtr, int, int, unsigned int, int *, XkbMapChangesPtr
fn	int	XkbChangeKeycodeRange	XkbDescPtr, int, int, XkbChangesPtr
fn	XkbComponentListPtr	XkbListComponents	Display *, unsigned int, XkbComponentNamesPtr, int *
fn	void	XkbFreeComponentList	XkbComponentListPtr
fn	XkbDescPtr	XkbGetKeyboard	Display *, unsigned int, unsigned int
fn	XkbDescPtr	XkbGetKeyboardByName	Display *, unsigned int, XkbComponentNamesPtr, unsigned int, unsigned int, int
fn	int	XkbKeyTypesForCoreSymbols	XkbDescPtr, int, KeySym *, unsigned int, int *, KeySym *
fn	int	XkbApplyCompatMapToKey	XkbDescPtr, KeyCode, XkbChangesPtr
fn	int	XkbUpdateMapFromCore	XkbDescPtr, KeyCode, int, int, KeySym *, XkbChangesPtr
fn	XkbDeviceLedInfoPtr	XkbAddDeviceLedInfo	XkbDeviceInfoPtr, unsigned int, unsigned int
fn	int	XkbResizeDeviceButtonActions	XkbDeviceInfoPtr, unsigned int
fn	XkbDeviceInfoPtr	XkbAllocDeviceInfo	unsigned int, unsigned int, unsigned int
fn	void	XkbFreeDeviceInfo	XkbDeviceInfoPtr, unsigned int, int
fn	void	XkbNoteDeviceChanges	XkbDeviceChangesPtr, XkbExtensionDeviceNotifyEvent *, unsigned int
fn	XkbDeviceInfoPtr	XkbGetDeviceInfo	Display *, unsigned int, unsigned int, unsigned int, unsigned int
fn	int	XkbGetDeviceInfoChanges	Display *, XkbDeviceInfoPtr, XkbDeviceChangesPtr
fn	int	XkbGetDeviceButtonActions	Display *, XkbDeviceInfoPtr, int, unsigned int, unsigned int
fn	int	XkbGetDeviceLedInfo	Display *, XkbDeviceInfoPtr, unsigned int, unsigned int, unsigned int
fn	int	XkbSetDeviceInfo	Display *, unsigned int, XkbDeviceInfoPtr
fn	int	XkbChangeDeviceInfo	Display *, XkbDeviceInfoPtr, XkbDeviceChangesPtr
fn	int	XkbSetDeviceLedInfo	Display *, XkbDeviceInfoPtr, unsigned int, unsigned int, unsigned int
fn	int	XkbSetDeviceButtonActions	Display *, XkbDeviceInfoPtr, unsigned int, unsigned int
fn	char	XkbToControl	char
fn	int	XkbSetDebuggingFlags	Display *, unsigned int, unsigned int, char *, unsigned int, unsigned int, unsigned int *, unsigned int *
fn	int	XkbApplyVirtualModChanges	XkbDescPtr, unsigned int, XkbChangesPtr
fn	int	XkbUpdateActionVirtualMods	XkbDescPtr, XkbAction *, unsigned int
fn	void	XkbUpdateKeyTypeVirtualMods	XkbDescPtr, XkbKeyTypePtr, unsigned int, XkbChangesPtr
