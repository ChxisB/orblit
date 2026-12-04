/**************************************************************************/
/*  os_macos_font_traits.h                                                */

#pragma once

#include "core/string/ustring.h"

// Core Text describes a weight from -1 to 1 and a width from -0.5 to 0.5. These
// map the CSS style numbers (weight 100 to 900, stretch in percent) onto them.
double macos_font_weight_trait(int in_weight);
double macos_font_stretch_trait(int in_stretch);

// Replaces the generic CSS family names with a font that every Mac has. Any
// other name comes back as given.
String macos_generic_font_family(const String &in_font_name);
