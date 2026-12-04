/**************************************************************************/
/*  android_launcher_icons.h                                              */

#pragma once

#include "core/containers/vector.h"
#include "core/io/image.h"
#include "core/string/ustring.h"

// Preset option names for the images of the Android export.
inline constexpr const char *ANDROID_OPTION_LAUNCHER_ICON = "launcher_icons/main_192x192";
inline constexpr const char *ANDROID_OPTION_ICON_FOREGROUND = "launcher_icons/adaptive_foreground_432x432";
inline constexpr const char *ANDROID_OPTION_ICON_BACKGROUND = "launcher_icons/adaptive_background_432x432";
inline constexpr const char *ANDROID_OPTION_ICON_MONOCHROME = "launcher_icons/adaptive_monochrome_432x432";
inline constexpr const char *ANDROID_OPTION_SPLASH_ICON = "splash_screen/icon";
inline constexpr const char *ANDROID_OPTION_SPLASH_BACKGROUND = "splash_screen/background_color";
inline constexpr const char *ANDROID_OPTION_SPLASH_BRANDING = "splash_screen/branding_image";
inline constexpr const char *ANDROID_OPTION_DISABLE_ENGINE_SPLASH = "splash_screen/disable_orblit_boot_splash";

// Paths inside the APK or the Gradle resource folder.
inline constexpr const char *ANDROID_ICON_XML_PATH = "res/mipmap-anydpi-v26/icon.xml";
inline constexpr const char *ANDROID_THEMED_ICON_XML_PATH = "res/mipmap-anydpi-v26/themed_icon.xml";
inline constexpr const char *ANDROID_SPLASH_ICON_PATH = "res/drawable/splash_icon.webp";
inline constexpr const char *ANDROID_SPLASH_BRANDING_PATH = "res/drawable/splash_branding_image.webp";

enum class AndroidIconKind {
	MAIN,
	FOREGROUND,
	BACKGROUND,
	MONOCHROME,
};

struct AndroidIconSlot {
	String path;
	int dimensions = 0;
};

struct AndroidLauncherImages {
	Ref<Image> main;
	Ref<Image> foreground;
	Ref<Image> background;
	Ref<Image> monochrome;
	Ref<Image> splash_icon;
	Ref<Image> splash_branding;
};

inline bool android_image_usable(const Ref<Image> &in_image) {
	return in_image.is_valid() && !in_image->is_empty();
}

// Lists the file every screen density needs for one icon kind, from the
// largest to the smallest, followed by the density independent fallback.
Vector<AndroidIconSlot> android_icon_slots(AndroidIconKind in_kind);

// The image as WebP bytes. A source of another size is scaled to a square of the given edge.
[[nodiscard]] Vector<uint8_t> android_render_icon(const Ref<Image> &in_source, int in_dimension);

// The adaptive icon definition, with an optional monochrome layer for themed icons.
String android_icon_xml(bool in_with_monochrome);
