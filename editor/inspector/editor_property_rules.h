/**************************************************************************/
/*  editor_property_rules.h                                               */

#pragma once

#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/math/quaternion.h"
#include "core/math/rect2.h"
#include "core/math/vector3.h"
#include "core/string/ustring.h"
#include "editor/inspector/editor_properties.h"

// Rules behind the inspector property editors that need no widgets:
// hint parsing, flag and layer arithmetic, easing math and drop checks.
namespace EditorPropertyRules {

// One checkbox of a flags property.
struct FlagOption {
	String name;
	uint32_t value = 0;
};

// "Name" takes the bit of its position in the hint, "Name:7" sets the value.
// Blank entries and entries with value 0 are not flags.
Vector<FlagOption> parse_flag_options(const Vector<String> &in_options);

// One entry of an enum property after entries with the same value are merged.
struct EnumChoice {
	String label;
	int64_t value = 0;
};

// "A", "B:5", "C" gives A=0, B=5, C=6. Names that share a value join with ", ".
Vector<EnumChoice> group_enum_options(const Vector<String> &in_options);

// A path property takes dropped files, or dropped files and folders when it edits a folder.
bool accepts_path_drag_type(const String &in_drag_type, bool in_folder);

// Several dropped folders are fine when each one is a directory path. A single file must
// end with one of the extensions of the hint.
bool can_drop_paths(const Vector<String> &in_files, bool in_folder, const Vector<String> &in_extensions);

// Layer cells. A plain click flips one cell. The replace mode keeps only that cell,
// or inverts the whole mask when that cell is already the only one set.
uint32_t toggle_layer_cell(uint32_t in_mask, uint32_t in_cell, bool in_replace);

struct LayersGridLayout {
	Vector<Rect2> cells;
	int expansion_rows = 0;
	Point2 arrow_position;
	uint32_t laid_out = 0;
};

// Places the layer cells in blocks of two rows. A block that no longer fits starts a new
// row of blocks when the grid is expanded, and ends the layout otherwise.
LayersGridLayout layout_layers_grid(const Size2 &in_size, int in_group_size, uint32_t in_count, bool in_expanded);

// Moves an easing exponent along a base 2 scale. The result is never exactly zero.
float drag_easing_exponent(float in_exponent, float in_delta_x, bool in_flip);

// Small exponents need more digits to be adjusted by hand.
int get_easing_decimals(float in_exponent);

// Points of the ease curve in a box of the given size. `in_flip` mirrors it left to right.
Vector<Point2> sample_easing_curve(float in_exponent, bool in_flip, const Size2 &in_size, int in_segments);

// Sorts the tokens of a hint such as "0,1,0.1,or_greater,suffix:m" into a range hint.
EditorPropertyRangeHint parse_range_hint(PropertyHint in_hint, const String &in_hint_text, double in_default_step, bool in_is_int = false);

// Quaternion values are shown as Euler angles in degrees next to the raw components.
Vector3 quaternion_to_euler_degrees(const Quaternion &in_quaternion);
Quaternion euler_degrees_to_quaternion(const Vector3 &in_degrees);

// Tooltip of a color button: each channel with two decimals.
String format_color_tooltip(const Color &in_color, bool in_with_alpha);

} //namespace EditorPropertyRules
