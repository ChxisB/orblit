# Run-time loader for libXrender.so.1.
name xrender
soname libXrender.so.1
output platform/linuxbsd/x11/dynwrappers/xrender-so_wrap
include <plugins/linuxbsd_headers/X11/extensions/Xrender.h>
fn	int	XRenderQueryExtension	Display *, int *, int *
fn	int	XRenderQueryVersion	Display *, int *, int *
fn	int	XRenderQueryFormats	Display *
fn	int	XRenderQuerySubpixelOrder	Display *, int
fn	int	XRenderSetSubpixelOrder	Display *, int, int
fn	XRenderPictFormat *	XRenderFindVisualFormat	Display *, const Visual *
fn	XRenderPictFormat *	XRenderFindFormat	Display *, unsigned long, const XRenderPictFormat *, int
fn	XRenderPictFormat *	XRenderFindStandardFormat	Display *, int
fn	XIndexValue *	XRenderQueryPictIndexValues	Display *, const XRenderPictFormat *, int *
fn	Picture	XRenderCreatePicture	Display *, Drawable, const XRenderPictFormat *, unsigned long, const XRenderPictureAttributes *
fn	void	XRenderChangePicture	Display *, Picture, unsigned long, const XRenderPictureAttributes *
fn	void	XRenderSetPictureClipRectangles	Display *, Picture, int, int, const XRectangle *, int
fn	void	XRenderSetPictureClipRegion	Display *, Picture, Region
fn	void	XRenderSetPictureTransform	Display *, Picture, XTransform *
fn	void	XRenderFreePicture	Display *, Picture
fn	void	XRenderComposite	Display *, int, Picture, Picture, Picture, int, int, int, int, int, int, unsigned int, unsigned int
fn	GlyphSet	XRenderCreateGlyphSet	Display *, const XRenderPictFormat *
fn	GlyphSet	XRenderReferenceGlyphSet	Display *, GlyphSet
fn	void	XRenderFreeGlyphSet	Display *, GlyphSet
fn	void	XRenderAddGlyphs	Display *, GlyphSet, const Glyph *, const XGlyphInfo *, int, const char *, int
fn	void	XRenderFreeGlyphs	Display *, GlyphSet, const Glyph *, int
fn	void	XRenderCompositeString8	Display *, int, Picture, Picture, const XRenderPictFormat *, GlyphSet, int, int, int, int, const char *, int
fn	void	XRenderCompositeString16	Display *, int, Picture, Picture, const XRenderPictFormat *, GlyphSet, int, int, int, int, const unsigned short *, int
fn	void	XRenderCompositeString32	Display *, int, Picture, Picture, const XRenderPictFormat *, GlyphSet, int, int, int, int, const unsigned int *, int
fn	void	XRenderCompositeText8	Display *, int, Picture, Picture, const XRenderPictFormat *, int, int, int, int, const XGlyphElt8 *, int
fn	void	XRenderCompositeText16	Display *, int, Picture, Picture, const XRenderPictFormat *, int, int, int, int, const XGlyphElt16 *, int
fn	void	XRenderCompositeText32	Display *, int, Picture, Picture, const XRenderPictFormat *, int, int, int, int, const XGlyphElt32 *, int
fn	void	XRenderFillRectangle	Display *, int, Picture, const XRenderColor *, int, int, unsigned int, unsigned int
fn	void	XRenderFillRectangles	Display *, int, Picture, const XRenderColor *, const XRectangle *, int
fn	void	XRenderCompositeTrapezoids	Display *, int, Picture, Picture, const XRenderPictFormat *, int, int, const XTrapezoid *, int
fn	void	XRenderCompositeTriangles	Display *, int, Picture, Picture, const XRenderPictFormat *, int, int, const XTriangle *, int
fn	void	XRenderCompositeTriStrip	Display *, int, Picture, Picture, const XRenderPictFormat *, int, int, const XPointFixed *, int
fn	void	XRenderCompositeTriFan	Display *, int, Picture, Picture, const XRenderPictFormat *, int, int, const XPointFixed *, int
fn	void	XRenderCompositeDoublePoly	Display *, int, Picture, Picture, const XRenderPictFormat *, int, int, int, int, const XPointDouble *, int, int
fn	int	XRenderParseColor	Display *, char *, XRenderColor *
fn	Cursor	XRenderCreateCursor	Display *, Picture, unsigned int, unsigned int
fn	XFilters *	XRenderQueryFilters	Display *, Drawable
fn	void	XRenderSetPictureFilter	Display *, Picture, const char *, XFixed *, int
fn	Cursor	XRenderCreateAnimCursor	Display *, int, XAnimCursor *
fn	void	XRenderAddTraps	Display *, Picture, int, int, const XTrap *, int
fn	Picture	XRenderCreateSolidFill	Display *, const XRenderColor *
fn	Picture	XRenderCreateLinearGradient	Display *, const XLinearGradient *, const XFixed *, const XRenderColor *, int
fn	Picture	XRenderCreateRadialGradient	Display *, const XRadialGradient *, const XFixed *, const XRenderColor *, int
fn	Picture	XRenderCreateConicalGradient	Display *, const XConicalGradient *, const XFixed *, const XRenderColor *, int
