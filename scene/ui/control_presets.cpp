/**************************************************************************/
/*  control_presets.cpp                                                   */

#include "scene/ui/container.h"
#include "scene/ui/control.h"

namespace control_presets {

// Where the left, top, right and bottom anchors sit, in the order of Control::LayoutPreset.
static const float ANCHORS[16][4] = {
	{ 0, 0, 0, 0 }, // Top left.
	{ 1, 0, 1, 0 }, // Top right.
	{ 0, 1, 0, 1 }, // Bottom left.
	{ 1, 1, 1, 1 }, // Bottom right.
	{ 0, 0.5, 0, 0.5 }, // Center left.
	{ 0.5, 0, 0.5, 0 }, // Center top.
	{ 1, 0.5, 1, 0.5 }, // Center right.
	{ 0.5, 1, 0.5, 1 }, // Center bottom.
	{ 0.5, 0.5, 0.5, 0.5 }, // Center.
	{ 0, 0, 0, 1 }, // Left wide.
	{ 0, 0, 1, 0 }, // Top wide.
	{ 1, 0, 1, 1 }, // Right wide.
	{ 0, 1, 1, 1 }, // Bottom wide.
	{ 0.5, 0, 0.5, 1 }, // Vertical center wide.
	{ 0, 0.5, 1, 0.5 }, // Horizontal center wide.
	{ 0, 0, 1, 1 }, // Full rect.
};

// Both anchors pinned to one edge grow away from it. Otherwise the control grows both ways.
static Control::GrowDirection grow_direction(float in_near, float in_far) {
	if (in_near == 0 && in_far == 0) {
		return Control::GROW_DIRECTION_END;
	}
	if (in_near == 1 && in_far == 1) {
		return Control::GROW_DIRECTION_BEGIN;
	}
	return Control::GROW_DIRECTION_BOTH;
}

} // namespace control_presets

void Control::set_anchors_preset(LayoutPreset in_preset, bool in_keep_offsets) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX((int)in_preset, 16);
	for (int side = 0; side < 4; side++) {
		set_anchor(Side(side), control_presets::ANCHORS[in_preset][side], in_keep_offsets);
	}
}

void Control::set_offsets_preset(LayoutPreset in_preset, LayoutPresetMode in_resize_mode, int in_margin) {
	ERR_MAIN_THREAD_GUARD;
	RETURN_IF_BAD_INDEX((int)in_preset, 16);
	RETURN_IF_BAD_INDEX((int)in_resize_mode, 4);

	// The mode says which sizes are kept. The others shrink to the minimum.
	const Size2 min_size = get_bound_minimum_size();
	Size2 new_size = get_size();
	if (in_resize_mode == PRESET_MODE_MINSIZE || in_resize_mode == PRESET_MODE_KEEP_HEIGHT) {
		new_size.x = min_size.x;
	}
	if (in_resize_mode == PRESET_MODE_MINSIZE || in_resize_mode == PRESET_MODE_KEEP_WIDTH) {
		new_size.y = min_size.y;
	}

	const Size2 parent_size = get_parent_anchorable_rect().size;
	// Right to left layouts scale the horizontal anchors by minus the new width.
	const real_t width = is_layout_rtl() ? 0 - new_size.x : parent_size.x;
	const Size2 extent(width, parent_size.y);
	for (int side = 0; side < 4; side++) {
		const int axis = side % 2;
		const bool is_far = side >= 2;
		const double position = control_presets::ANCHORS[in_preset][side];
		const double from_anchor = extent[axis] * (position - data.anchor[side]);
		if (position == 0.5) {
			data.offset[side] = from_anchor + (is_far ? new_size[axis] / 2 : -new_size[axis] / 2);
		} else if (position == 0) {
			data.offset[side] = from_anchor + (is_far ? new_size[axis] : 0) + in_margin;
		} else {
			data.offset[side] = from_anchor - (is_far ? 0 : new_size[axis]) - in_margin;
		}
	}
	_size_changed();
}

void Control::set_anchors_and_offsets_preset(LayoutPreset in_preset, LayoutPresetMode in_resize_mode, int in_margin) {
	ERR_MAIN_THREAD_GUARD;
	set_anchors_preset(in_preset);
	set_offsets_preset(in_preset, in_resize_mode, in_margin);
}

void Control::set_grow_direction_preset(LayoutPreset in_preset) {
	ERR_MAIN_THREAD_GUARD;
	if (uint32_t(in_preset) >= 16) {
		return;
	}
	const float *anchors = control_presets::ANCHORS[in_preset];
	set_h_grow_direction(control_presets::grow_direction(anchors[SIDE_LEFT], anchors[SIDE_RIGHT]));
	set_v_grow_direction(control_presets::grow_direction(anchors[SIDE_TOP], anchors[SIDE_BOTTOM]));
}

int Control::_get_anchors_layout_preset() const {
	// Other layout modes place the control without anchors.
	if (data.stored_layout_mode != LayoutMode::LAYOUT_MODE_UNCONTROLLED && data.stored_layout_mode != LayoutMode::LAYOUT_MODE_ANCHORS) {
		return LayoutPreset::PRESET_TOP_LEFT;
	}
	// The user asked to edit the anchors by hand.
	if (data.stored_use_custom_anchors) {
		return -1;
	}

	const float anchors[4] = { float(get_anchor(SIDE_LEFT)), float(get_anchor(SIDE_TOP)), float(get_anchor(SIDE_RIGHT)), float(get_anchor(SIDE_BOTTOM)) };
	for (int preset = 0; preset < 16; preset++) {
		const float *expected = control_presets::ANCHORS[preset];
		if (anchors[0] == expected[0] && anchors[1] == expected[1] && anchors[2] == expected[2] && anchors[3] == expected[3]) {
			return preset;
		}
	}
	return -1;
}

void Control::_set_anchors_layout_preset(int in_preset) {
	// -1 is "Custom": the anchors stay as they are and become editable.
	if (in_preset == -1) {
		if (!data.stored_use_custom_anchors) {
			data.stored_use_custom_anchors = true;
			notify_property_list_changed();
		}
		return;
	}
	if (data.stored_layout_mode != LayoutMode::LAYOUT_MODE_UNCONTROLLED && data.stored_layout_mode != LayoutMode::LAYOUT_MODE_ANCHORS) {
		return;
	}

	const bool was_custom = data.stored_use_custom_anchors;
	data.stored_use_custom_anchors = false;

	const LayoutPreset preset = (LayoutPreset)in_preset;
	set_anchors_preset(preset);
	if (in_preset >= 0 && in_preset < 16) {
		// Corner and center presets keep the size. The wide ones shrink to the minimum.
		set_offsets_preset(preset, preset < PRESET_LEFT_WIDE ? PRESET_MODE_KEEP_SIZE : PRESET_MODE_MINSIZE);
	}
	set_grow_direction_preset(preset);

	if (was_custom) {
		notify_property_list_changed();
	}
}

void Control::_set_layout_mode(LayoutMode in_mode) {
	const bool is_new = data.stored_layout_mode != in_mode;
	data.stored_layout_mode = in_mode;
	if (in_mode == LayoutMode::LAYOUT_MODE_POSITION) {
		data.stored_use_custom_anchors = false;
		set_anchors_and_offsets_preset(LayoutPreset::PRESET_TOP_LEFT, LayoutPresetMode::PRESET_MODE_KEEP_SIZE);
		set_grow_direction_preset(LayoutPreset::PRESET_TOP_LEFT);
	}
	if (is_new) {
		notify_property_list_changed();
	}
}

Control::LayoutMode Control::_get_layout_mode() const {
	// Without a parent control, or inside a container, the mode is fixed.
	const LayoutMode fallback = _get_default_layout_mode();
	if (fallback != LayoutMode::LAYOUT_MODE_POSITION) {
		return fallback;
	}
	// Anchors away from the top left preset mean anchors mode.
	if (_get_anchors_layout_preset() != (int)LayoutPreset::PRESET_TOP_LEFT) {
		return LayoutMode::LAYOUT_MODE_ANCHORS;
	}
	return data.stored_layout_mode == LayoutMode::LAYOUT_MODE_ANCHORS ? LayoutMode::LAYOUT_MODE_ANCHORS : fallback;
}

Control::LayoutMode Control::_get_default_layout_mode() const {
	const Control *parent_control = get_parent_control();
	if (!parent_control) {
		return LayoutMode::LAYOUT_MODE_UNCONTROLLED;
	}
	return Object::cast_to<Container>(parent_control) ? LayoutMode::LAYOUT_MODE_CONTAINER : LayoutMode::LAYOUT_MODE_POSITION;
}
