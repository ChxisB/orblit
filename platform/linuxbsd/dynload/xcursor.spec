# Run-time loader for libXcursor.so.1.
name xcursor
soname libXcursor.so.1
output platform/linuxbsd/x11/dynwrappers/xcursor-so_wrap
include <plugins/linuxbsd_headers/X11/Xcursor/Xcursor.h>
fn	XcursorImage *	XcursorImageCreate	int, int
fn	void	XcursorImageDestroy	XcursorImage *
fn	XcursorImages *	XcursorImagesCreate	int
fn	void	XcursorImagesDestroy	XcursorImages *
fn	void	XcursorImagesSetName	XcursorImages *, const char *
fn	XcursorCursors *	XcursorCursorsCreate	Display *, int
fn	void	XcursorCursorsDestroy	XcursorCursors *
fn	XcursorAnimate *	XcursorAnimateCreate	XcursorCursors *
fn	void	XcursorAnimateDestroy	XcursorAnimate *
fn	Cursor	XcursorAnimateNext	XcursorAnimate *
fn	XcursorComment *	XcursorCommentCreate	XcursorUInt, int
fn	void	XcursorCommentDestroy	XcursorComment *
fn	XcursorComments *	XcursorCommentsCreate	int
fn	void	XcursorCommentsDestroy	XcursorComments *
fn	XcursorImage *	XcursorXcFileLoadImage	XcursorFile *, int
fn	XcursorImages *	XcursorXcFileLoadImages	XcursorFile *, int
fn	XcursorImages *	XcursorXcFileLoadAllImages	XcursorFile *
fn	XcursorBool	XcursorXcFileLoad	XcursorFile *, XcursorComments **, XcursorImages **
fn	XcursorBool	XcursorXcFileSave	XcursorFile *, const XcursorComments *, const XcursorImages *
fn	XcursorImage *	XcursorFileLoadImage	FILE *, int
fn	XcursorImages *	XcursorFileLoadImages	FILE *, int
fn	XcursorImages *	XcursorFileLoadAllImages	FILE *
fn	XcursorBool	XcursorFileLoad	FILE *, XcursorComments **, XcursorImages **
fn	XcursorBool	XcursorFileSaveImages	FILE *, const XcursorImages *
fn	XcursorBool	XcursorFileSave	FILE *, const XcursorComments *, const XcursorImages *
fn	XcursorImage *	XcursorFilenameLoadImage	const char *, int
fn	XcursorImages *	XcursorFilenameLoadImages	const char *, int
fn	XcursorImages *	XcursorFilenameLoadAllImages	const char *
fn	XcursorBool	XcursorFilenameLoad	const char *, XcursorComments **, XcursorImages **
fn	XcursorBool	XcursorFilenameSaveImages	const char *, const XcursorImages *
fn	XcursorBool	XcursorFilenameSave	const char *, const XcursorComments *, const XcursorImages *
fn	XcursorImage *	XcursorLibraryLoadImage	const char *, const char *, int
fn	XcursorImages *	XcursorLibraryLoadImages	const char *, const char *, int
fn	const char *	XcursorLibraryPath	void
fn	int	XcursorLibraryShape	const char *
fn	Cursor	XcursorImageLoadCursor	Display *, const XcursorImage *
fn	XcursorCursors *	XcursorImagesLoadCursors	Display *, const XcursorImages *
fn	Cursor	XcursorImagesLoadCursor	Display *, const XcursorImages *
fn	Cursor	XcursorFilenameLoadCursor	Display *, const char *
fn	XcursorCursors *	XcursorFilenameLoadCursors	Display *, const char *
fn	Cursor	XcursorLibraryLoadCursor	Display *, const char *
fn	XcursorCursors *	XcursorLibraryLoadCursors	Display *, const char *
fn	XcursorImage *	XcursorShapeLoadImage	unsigned int, const char *, int
fn	XcursorImages *	XcursorShapeLoadImages	unsigned int, const char *, int
fn	Cursor	XcursorShapeLoadCursor	Display *, unsigned int
fn	XcursorCursors *	XcursorShapeLoadCursors	Display *, unsigned int
fn	Cursor	XcursorTryShapeCursor	Display *, Font, Font, unsigned int, unsigned int, const XColor *, const XColor *
fn	void	XcursorNoticeCreateBitmap	Display *, Pixmap, unsigned int, unsigned int
fn	void	XcursorNoticePutBitmap	Display *, Drawable, XImage *
fn	Cursor	XcursorTryShapeBitmapCursor	Display *, Pixmap, Pixmap, XColor *, XColor *, unsigned int, unsigned int
fn	void	XcursorImageHash	XImage *, unsigned char [16]
fn	XcursorBool	XcursorSupportsARGB	Display *
fn	XcursorBool	XcursorSupportsAnim	Display *
fn	XcursorBool	XcursorSetDefaultSize	Display *, int
fn	int	XcursorGetDefaultSize	Display *
fn	XcursorBool	XcursorSetTheme	Display *, const char *
fn	char *	XcursorGetTheme	Display *
fn	XcursorBool	XcursorGetThemeCore	Display *
fn	XcursorBool	XcursorSetThemeCore	Display *, XcursorBool
