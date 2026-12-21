# Run-time loader for libXrandr.so.2.
name xrandr
soname libXrandr.so.2
output platform/linuxbsd/x11/dynwrappers/xrandr-so_wrap
include <plugins/linuxbsd_headers/X11/extensions/Xrandr.h>
fn	int	XRRQueryExtension	Display *, int *, int *
fn	int	XRRQueryVersion	Display *, int *, int *
fn	XRRScreenConfiguration *	XRRGetScreenInfo	Display *, Window
fn	void	XRRFreeScreenConfigInfo	XRRScreenConfiguration *
fn	int	XRRSetScreenConfig	Display *, XRRScreenConfiguration *, Drawable, int, Rotation, Time
fn	int	XRRSetScreenConfigAndRate	Display *, XRRScreenConfiguration *, Drawable, int, Rotation, short, Time
fn	Rotation	XRRConfigRotations	XRRScreenConfiguration *, Rotation *
fn	Time	XRRConfigTimes	XRRScreenConfiguration *, Time *
fn	XRRScreenSize *	XRRConfigSizes	XRRScreenConfiguration *, int *
fn	short *	XRRConfigRates	XRRScreenConfiguration *, int, int *
fn	SizeID	XRRConfigCurrentConfiguration	XRRScreenConfiguration *, Rotation *
fn	short	XRRConfigCurrentRate	XRRScreenConfiguration *
fn	int	XRRRootToScreen	Display *, Window
fn	void	XRRSelectInput	Display *, Window, int
fn	Rotation	XRRRotations	Display *, int, Rotation *
fn	XRRScreenSize *	XRRSizes	Display *, int, int *
fn	short *	XRRRates	Display *, int, int, int *
fn	Time	XRRTimes	Display *, int, Time *
fn	int	XRRGetScreenSizeRange	Display *, Window, int *, int *, int *, int *
fn	void	XRRSetScreenSize	Display *, Window, int, int, int, int
fn	XRRScreenResources *	XRRGetScreenResources	Display *, Window
fn	void	XRRFreeScreenResources	XRRScreenResources *
fn	XRROutputInfo *	XRRGetOutputInfo	Display *, XRRScreenResources *, RROutput
fn	void	XRRFreeOutputInfo	XRROutputInfo *
fn	Atom *	XRRListOutputProperties	Display *, RROutput, int *
fn	XRRPropertyInfo *	XRRQueryOutputProperty	Display *, RROutput, Atom
fn	void	XRRConfigureOutputProperty	Display *, RROutput, Atom, int, int, int, long *
fn	void	XRRChangeOutputProperty	Display *, RROutput, Atom, Atom, int, int, const unsigned char *, int
fn	void	XRRDeleteOutputProperty	Display *, RROutput, Atom
fn	int	XRRGetOutputProperty	Display *, RROutput, Atom, long, long, int, int, Atom, Atom *, int *, unsigned long *, unsigned long *, unsigned char **
fn	XRRModeInfo *	XRRAllocModeInfo	const char *, int
fn	RRMode	XRRCreateMode	Display *, Window, XRRModeInfo *
fn	void	XRRDestroyMode	Display *, RRMode
fn	void	XRRAddOutputMode	Display *, RROutput, RRMode
fn	void	XRRDeleteOutputMode	Display *, RROutput, RRMode
fn	void	XRRFreeModeInfo	XRRModeInfo *
fn	XRRCrtcInfo *	XRRGetCrtcInfo	Display *, XRRScreenResources *, RRCrtc
fn	void	XRRFreeCrtcInfo	XRRCrtcInfo *
fn	int	XRRSetCrtcConfig	Display *, XRRScreenResources *, RRCrtc, Time, int, int, RRMode, Rotation, RROutput *, int
fn	int	XRRGetCrtcGammaSize	Display *, RRCrtc
fn	XRRCrtcGamma *	XRRGetCrtcGamma	Display *, RRCrtc
fn	XRRCrtcGamma *	XRRAllocGamma	int
fn	void	XRRSetCrtcGamma	Display *, RRCrtc, XRRCrtcGamma *
fn	void	XRRFreeGamma	XRRCrtcGamma *
fn	XRRScreenResources *	XRRGetScreenResourcesCurrent	Display *, Window
fn	void	XRRSetCrtcTransform	Display *, RRCrtc, XTransform *, const char *, XFixed *, int
fn	int	XRRGetCrtcTransform	Display *, RRCrtc, XRRCrtcTransformAttributes **
fn	int	XRRUpdateConfiguration	XEvent *
fn	XRRPanning *	XRRGetPanning	Display *, XRRScreenResources *, RRCrtc
fn	void	XRRFreePanning	XRRPanning *
fn	int	XRRSetPanning	Display *, XRRScreenResources *, RRCrtc, XRRPanning *
fn	void	XRRSetOutputPrimary	Display *, Window, RROutput
fn	RROutput	XRRGetOutputPrimary	Display *, Window
fn	XRRProviderResources *	XRRGetProviderResources	Display *, Window
fn	void	XRRFreeProviderResources	XRRProviderResources *
fn	XRRProviderInfo *	XRRGetProviderInfo	Display *, XRRScreenResources *, RRProvider
fn	void	XRRFreeProviderInfo	XRRProviderInfo *
fn	int	XRRSetProviderOutputSource	Display *, XID, XID
fn	int	XRRSetProviderOffloadSink	Display *, XID, XID
fn	Atom *	XRRListProviderProperties	Display *, RRProvider, int *
fn	XRRPropertyInfo *	XRRQueryProviderProperty	Display *, RRProvider, Atom
fn	void	XRRConfigureProviderProperty	Display *, RRProvider, Atom, int, int, int, long *
fn	void	XRRChangeProviderProperty	Display *, RRProvider, Atom, Atom, int, int, const unsigned char *, int
fn	void	XRRDeleteProviderProperty	Display *, RRProvider, Atom
fn	int	XRRGetProviderProperty	Display *, RRProvider, Atom, long, long, int, int, Atom, Atom *, int *, unsigned long *, unsigned long *, unsigned char **
fn	XRRMonitorInfo *	XRRAllocateMonitor	Display *, int
fn	XRRMonitorInfo *	XRRGetMonitors	Display *, Window, int, int *
fn	void	XRRSetMonitor	Display *, Window, XRRMonitorInfo *
fn	void	XRRDeleteMonitor	Display *, Window, Atom
fn	void	XRRFreeMonitors	XRRMonitorInfo *
