/**************************************************************************/
/*  control_layout_rules.cpp                                              */

#include "control_layout_rules.h"

uint32_t ControlLayoutRules::get_preset_size_flags(int in_preset) {
	switch (in_preset) {
		case SIZE_FLAGS_PRESET_FILL:
			return Control::SIZE_FILL;
		case SIZE_FLAGS_PRESET_SHRINK_CENTER:
			return Control::SIZE_SHRINK_CENTER;
		case SIZE_FLAGS_PRESET_SHRINK_END:
			return Control::SIZE_SHRINK_END;
		default:
			return Control::SIZE_SHRINK_BEGIN;
	}
}

ControlLayoutRules::SizeFlagPreset ControlLayoutRules::get_size_flags_preset(uint32_t in_flags) {
	switch (get_shrink_fill_flags(in_flags)) {
		case Control::SIZE_FILL:
			return SIZE_FLAGS_PRESET_FILL;
		case Control::SIZE_SHRINK_BEGIN:
			return SIZE_FLAGS_PRESET_SHRINK_BEGIN;
		case Control::SIZE_SHRINK_CENTER:
			return SIZE_FLAGS_PRESET_SHRINK_CENTER;
		case Control::SIZE_SHRINK_END:
			return SIZE_FLAGS_PRESET_SHRINK_END;
		default:
			return SIZE_FLAGS_PRESET_CUSTOM;
	}
}

int ControlLayoutRules::get_shrink_fill_flags(int in_flags) {
	return in_flags & ~(Control::SIZE_EXPAND | Control::SIZE_MAXIMIZE);
}

int ControlLayoutRules::get_common_value(const LocalVector<int> &in_values) {
	int common = -1;
	for (const int value : in_values) {
		if (common == -1) {
			common = value;
		} else if (value != common) {
			return -1;
		}
	}
	return common;
}

void ControlLayoutRules::keep_allowed_flags(Vector<Control::SizeFlags> &r_flags, const Vector<int> &in_allowed) {
	for (int i = r_flags.size() - 1; i >= 0; i--) {
		if (!in_allowed.has((int)r_flags[i])) {
			r_flags.remove_at(i);
		}
	}
}

const char *ControlLayoutRules::get_anchor_preset_icon(Control::LayoutPreset in_preset) {
	// In the order of Control::LayoutPreset.
	static const char *const icons[] = {
		"ControlAlignTopLeft",
		"ControlAlignTopRight",
		"ControlAlignBottomLeft",
		"ControlAlignBottomRight",
		"ControlAlignCenterLeft",
		"ControlAlignCenterTop",
		"ControlAlignCenterRight",
		"ControlAlignCenterBottom",
		"ControlAlignCenter",
		"ControlAlignLeftWide",
		"ControlAlignTopWide",
		"ControlAlignRightWide",
		"ControlAlignBottomWide",
		"ControlAlignVCenterWide",
		"ControlAlignHCenterWide",
		"ControlAlignFullRect",
	};
	return icons[in_preset];
}

const char *ControlLayoutRules::get_size_flag_icon(Control::SizeFlags in_flag, bool in_vertical) {
	switch (in_flag) {
		case Control::SIZE_FILL:
			return in_vertical ? "ControlAlignVCenterWide" : "ControlAlignHCenterWide";
		case Control::SIZE_SHRINK_BEGIN:
			return in_vertical ? "ControlAlignCenterTop" : "ControlAlignCenterLeft";
		case Control::SIZE_SHRINK_END:
			return in_vertical ? "ControlAlignCenterBottom" : "ControlAlignCenterRight";
		default:
			return "ControlAlignCenter";
	}
}
