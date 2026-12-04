/**************************************************************************/
/*  default_theme.h                                                       */

#pragma once

#include "scene/resources/theme.h"
#include "systems/text/text_system.h"

// The four faces a theme needs. Rich text picks bold, italics and
// bold italics from here, so they may be null when there is no regular font.
struct DefaultThemeFonts {
	Ref<Font> regular;
	Ref<Font> bold;
	Ref<Font> bold_italics;
	Ref<Font> italics;
};

// What the engine falls back to when a control asks for an item that no
// theme defines.
struct DefaultThemeContents {
	Ref<Theme> theme;
	Ref<Texture2D> fallback_icon;
	Ref<StyleBox> fallback_style;
};

struct DefaultThemeOptions {
	float scale = 1.0;
	// Null selects the font that is embedded in the binary.
	Ref<Font> font;
	TextSystem::SubpixelPositioning subpixel_positioning = TextSystem::SUBPIXEL_POSITIONING_AUTO;
	TextSystem::Hinting hinting = TextSystem::HINTING_LIGHT;
	TextSystem::FontAntialiasing antialiasing = TextSystem::FONT_ANTIALIASING_GRAY;
	bool msdf = false;
	bool generate_mipmaps = false;
};

// Builds the built-in theme at the given scale without installing it.
DefaultThemeContents build_default_theme(const DefaultThemeFonts &in_fonts, float in_scale);

// Builds the built-in theme and makes it the theme and the fallbacks of ThemeDB.
void install_default_theme(const DefaultThemeOptions &in_options);
