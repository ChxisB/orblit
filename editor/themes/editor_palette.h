/**************************************************************************/
/*  editor_palette.h                                                      */

#pragma once

#include "core/math/color.h"
#include "core/string/ustring.h"

// One colour set of the editor. The tokens match the design board of each
// palette. Tones the board does not list are mixed from these in the theme.
struct EditorPalette {
	String name;

	// Surfaces, darkest first.
	Color window;
	Color field;
	Color panel;
	Color raised;
	Color lifted;
	Color lifted_lit;

	Color line;
	// The border of a text field or a drop-down list.
	Color control_edge;
	// The border of a button.
	Color control_edge_lit;

	Color text;
	Color text_soft;
	Color text_dim;

	Color accent;
	Color accent_tint_edge;
	Color accent_tint_fill;
	// Icons and text that sit on the tint fill, such as the selected tool.
	Color accent_text;

	// The palette with this name, or null when the name is not one of ours.
	static const EditorPalette *find(const String &in_name_arg);
};
