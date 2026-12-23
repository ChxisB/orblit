/**************************************************************************/
/*  control_layout_rules.h                                                */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/vector.h"
#include "scene/ui/control.h"

// Choices about Control layout that the editor makes without widgets.
namespace ControlLayoutRules {

// The entries of the size flags menu in the inspector, used as item ids.
enum SizeFlagPreset {
	SIZE_FLAGS_PRESET_FILL,
	SIZE_FLAGS_PRESET_SHRINK_BEGIN,
	SIZE_FLAGS_PRESET_SHRINK_CENTER,
	SIZE_FLAGS_PRESET_SHRINK_END,
	SIZE_FLAGS_PRESET_CUSTOM,
};

// The size flags a preset stands for, before Expand and Maximize.
[[nodiscard]] uint32_t get_preset_size_flags(int in_preset);
// The preset that matches `in_flags`, ignoring Expand and Maximize.
[[nodiscard]] SizeFlagPreset get_size_flags_preset(uint32_t in_flags);
[[nodiscard]] int get_shrink_fill_flags(int in_flags);

// The value every entry shares, or -1. A -1 before the first other value does
// not count, so a custom anchor preset never hides the next one.
[[nodiscard]] int get_common_value(const LocalVector<int> &in_values);

// Drops the flags that a parent container does not allow.
void keep_allowed_flags(Vector<Control::SizeFlags> &r_flags, const Vector<int> &in_allowed);

[[nodiscard]] const char *get_anchor_preset_icon(Control::LayoutPreset in_preset);
[[nodiscard]] const char *get_size_flag_icon(Control::SizeFlags in_flag, bool in_vertical);

} // namespace ControlLayoutRules
