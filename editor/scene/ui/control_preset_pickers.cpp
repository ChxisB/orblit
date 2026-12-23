/**************************************************************************/
/*  control_preset_pickers.cpp                                            */

#include "control_preset_pickers.h"

#include "core/object/callable_mp.h"
#include "editor/scene/ui/control_layout_rules.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/viewport.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_button.h"
#include "scene/ui/popup.h"
#include "scene/ui/separator.h"

namespace {

struct AnchorPickerButton {
	Control::LayoutPreset preset;
	const char *label;
};

// Three aligned presets per row, then the wide preset that matches the row.
const AnchorPickerButton anchor_picker_rows[4][4] = {
	{ { Control::PRESET_TOP_LEFT, TTRC("Top Left") }, { Control::PRESET_CENTER_TOP, TTRC("Center Top") }, { Control::PRESET_TOP_RIGHT, TTRC("Top Right") }, { Control::PRESET_TOP_WIDE, TTRC("Top Wide") } },
	{ { Control::PRESET_CENTER_LEFT, TTRC("Center Left") }, { Control::PRESET_CENTER, TTRC("Center") }, { Control::PRESET_CENTER_RIGHT, TTRC("Center Right") }, { Control::PRESET_HCENTER_WIDE, TTRC("HCenter Wide") } },
	{ { Control::PRESET_BOTTOM_LEFT, TTRC("Bottom Left") }, { Control::PRESET_CENTER_BOTTOM, TTRC("Center Bottom") }, { Control::PRESET_BOTTOM_RIGHT, TTRC("Bottom Right") }, { Control::PRESET_BOTTOM_WIDE, TTRC("Bottom Wide") } },
	{ { Control::PRESET_LEFT_WIDE, TTRC("Left Wide") }, { Control::PRESET_VCENTER_WIDE, TTRC("VCenter Wide") }, { Control::PRESET_RIGHT_WIDE, TTRC("Right Wide") }, { Control::PRESET_FULL_RECT, TTRC("Full Rect") } },
};

struct SizeFlagPickerButton {
	Control::SizeFlags flag;
	const char *label;
};

const SizeFlagPickerButton size_flag_picker_buttons[] = {
	{ Control::SIZE_SHRINK_BEGIN, TTRC("Shrink Begin") },
	{ Control::SIZE_SHRINK_CENTER, TTRC("Shrink Center") },
	{ Control::SIZE_SHRINK_END, TTRC("Shrink End") },
	{ Control::SIZE_FILL, TTRC("Fill") },
};

const char *const expand_hint = TTRC("Enable to also set the Expand flag.\nDisable to only set Shrink/Fill flags.");
const char *const maximize_hint = TTRC("Enable to also set the Maximize flag.\nDisable to only set Shrink/Fill/Expand flags.");

void _apply_modifier_support(CheckButton *in_button, bool in_supported, const String &in_hint, const String &in_refusal) {
	in_button->set_disabled(!in_supported);
	if (in_supported) {
		in_button->set_tooltip_text(in_hint);
	} else {
		in_button->set_pressed(false);
		in_button->set_tooltip_text(in_refusal);
	}
}

} // namespace

ControlEditorPopupButton::ControlEditorPopupButton() {
	set_theme_type_variation(SCENE_NAME(FlatButton));
	set_toggle_mode(true);
	set_focus_mode(FOCUS_NONE);

	popup_panel = heap_new(PopupPanel);
	add_child(popup_panel);
	popup_panel->connect("about_to_popup", member_callable(this, &ControlEditorPopupButton::_popup_visibility_changed).bind(true));
	popup_panel->connect("popup_hide", member_callable(this, &ControlEditorPopupButton::_popup_visibility_changed).bind(false));

	popup_vbox = heap_new(VBoxContainer);
	popup_panel->add_child(popup_vbox);
}

Size2 ControlEditorPopupButton::get_minimum_size() const {
	const Vector2 base = Vector2(26, 26) * EDSCALE;
	if (arrow_icon.is_null()) {
		return base;
	}
	return Vector2(base.x + arrow_icon->get_width(), MAX(base.y, arrow_icon->get_height()));
}

void ControlEditorPopupButton::toggled(bool in_pressed) {
	if (!in_pressed) {
		return;
	}

	const Size2 size = get_size() * get_viewport()->get_canvas_transform().get_scale();
	popup_panel->set_size(Size2(size.width, 0));

	// Below the button, and against its right edge in right to left layouts.
	Point2 position = get_screen_position();
	position.y += size.y;
	if (is_layout_rtl()) {
		position.x += size.width - popup_panel->get_size().width;
	}
	popup_panel->set_position(position);
	popup_panel->popup();
}

void ControlEditorPopupButton::_popup_visibility_changed(bool in_visible) {
	set_pressed(in_visible);
}

void ControlEditorPopupButton::_draw_arrow() {
	if (arrow_icon.is_null()) {
		return;
	}
	Vector2 position = Point2(26, 0) * EDSCALE;
	if (is_layout_rtl()) {
		position.x = get_size().x - position.x - arrow_icon->get_width();
	}
	position.y = get_size().y / 2 - arrow_icon->get_height() / 2;
	draw_texture(arrow_icon, position);
}

void ControlEditorPopupButton::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			arrow_icon = get_theme_icon("select_arrow", "Tree");
		} break;
		case NOTIFICATION_DRAW: {
			_draw_arrow();
		} break;
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			popup_panel->set_layout_direction((Window::LayoutDirection)get_layout_direction());
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible_in_stage()) {
				popup_panel->hide();
			}
		} break;
	}
}

HBoxContainer *ControlEditorPresetPicker::_add_button_row(VBoxContainer *in_column) {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	row->add_theme_constant_override("separation", grid_separation);
	in_column->add_child(row);
	return row;
}

void ControlEditorPresetPicker::_add_row_button(HBoxContainer *in_row_arg, const int in_preset, const String &in_name_arg) {
	RETURN_IF(preset_buttons.has(in_preset));

	Button *button = heap_new(Button);
	button->set_custom_minimum_size(Size2i(36, 36) * EDSCALE);
	button->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	button->set_tooltip_text(in_name_arg);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	in_row_arg->add_child(button);
	button->connect(SCENE_NAME(pressed), member_callable(this, &ControlEditorPresetPicker::_preset_button_pressed).bind(in_preset));

	preset_buttons[in_preset] = button;
}

void ControlEditorPresetPicker::_add_separator(BoxContainer *in_box_arg, Separator *in_separator) {
	in_separator->add_theme_constant_override("separation", grid_separation);
	in_separator->set_custom_minimum_size(Size2i(1, 1));
	in_box_arg->add_child(in_separator);
}

void ControlEditorPresetPicker::_update_preset_button_state(int in_preset) {
	for (const KeyValue<int, Button *> &entry : preset_buttons) {
		Button *button = entry.value;
		if (!button) {
			continue;
		}

		button->begin_bulk_theme_override();
		if (entry.key == in_preset) {
			const Color current = get_theme_color(CACHED_NAME("icon_pressed_color"), "Button");
			button->add_theme_color_override(CACHED_NAME("icon_normal_color"), current);
			button->add_theme_color_override(CACHED_NAME("icon_hover_color"), current);
		} else {
			button->remove_theme_color_override(CACHED_NAME("icon_normal_color"));
			button->remove_theme_color_override(CACHED_NAME("icon_hover_color"));
		}
		button->end_bulk_theme_override();
	}
}

void AnchorPresetPicker::register_members() {
	ADD_SIGNAL(MethodInfo("anchors_preset_selected", PropertyInfo(Variant::INT, "preset")));
}

AnchorPresetPicker::AnchorPresetPicker() {
	VBoxContainer *column = heap_new(VBoxContainer);
	column->add_theme_constant_override("separation", grid_separation);
	add_child(column);

	for (int row_index = 0; row_index < 4; row_index++) {
		// The last row holds the presets that span the whole rect.
		if (row_index == 3) {
			_add_separator(column, heap_new(HSeparator));
		}
		HBoxContainer *row = _add_button_row(column);
		// The grid mirrors screen positions, so it never flips.
		row->set_layout_direction(LayoutDirection::LAYOUT_DIRECTION_LTR);
		for (int i = 0; i < 4; i++) {
			if (i == 3) {
				_add_separator(row, heap_new(VSeparator));
			}
			const AnchorPickerButton &spec = anchor_picker_rows[row_index][i];
			_add_row_button(row, spec.preset, spec.label);
		}
	}
}

void AnchorPresetPicker::_preset_button_pressed(const int in_preset) {
	emit_signal("anchors_preset_selected", in_preset);
	_update_preset_button_state(in_preset);
}

void AnchorPresetPicker::_notification(int in_notification) {
	if (in_notification != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	for (const AnchorPickerButton(&specs)[4] : anchor_picker_rows) {
		for (const AnchorPickerButton &spec : specs) {
			preset_buttons[spec.preset]->set_button_icon(get_editor_theme_icon(StringName(ControlLayoutRules::get_anchor_preset_icon(spec.preset))));
		}
	}
}

void AnchorPresetPicker::set_selected_preset(int in_preset) {
	_update_preset_button_state(in_preset);
}

void SizeFlagPresetPicker::register_members() {
	ADD_SIGNAL(MethodInfo("size_flags_selected", PropertyInfo(Variant::INT, "size_flags")));
	ADD_SIGNAL(MethodInfo("expand_flag_toggled", PropertyInfo(Variant::BOOL, "expand_flag")));
	ADD_SIGNAL(MethodInfo("maximize_flag_toggled", PropertyInfo(Variant::BOOL, "maximize_flag")));
}

SizeFlagPresetPicker::SizeFlagPresetPicker(bool in_vertical) :
		vertical(in_vertical) {
	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);

	HBoxContainer *row = _add_button_row(column);
	for (const SizeFlagPickerButton &spec : size_flag_picker_buttons) {
		if (spec.flag == SIZE_FILL) {
			_add_separator(row, heap_new(VSeparator));
		}
		_add_row_button(row, spec.flag, spec.label);
	}

	expand_button = _add_modifier_button(column, TTRC("Expand"), expand_hint, member_callable(this, &SizeFlagPresetPicker::_expand_button_pressed));
	maximize_button = _add_modifier_button(column, TTRC("Maximize"), maximize_hint, member_callable(this, &SizeFlagPresetPicker::_maximize_button_pressed));
}

CheckButton *SizeFlagPresetPicker::_add_modifier_button(VBoxContainer *in_column, const String &in_text, const String &in_hint, const Callable &in_pressed) {
	CheckButton *button = heap_new(CheckButton);
	button->set_flat(true);
	button->set_text(in_text);
	button->set_tooltip_text(in_hint);
	button->connect(SCENE_NAME(pressed), in_pressed);
	in_column->add_child(button);
	return button;
}

void SizeFlagPresetPicker::_preset_button_pressed(const int in_preset) {
	int flags = (SizeFlags)in_preset;
	if (expand_button->is_pressed()) {
		flags |= SIZE_EXPAND;
	}
	if (maximize_button->is_pressed()) {
		flags |= SIZE_MAXIMIZE;
	}

	emit_signal("size_flags_selected", flags);
	_update_preset_button_state(in_preset);
}

void SizeFlagPresetPicker::_expand_button_pressed() {
	emit_signal("expand_flag_toggled", expand_button->is_pressed());
}

void SizeFlagPresetPicker::_maximize_button_pressed() {
	emit_signal("maximize_flag_toggled", maximize_button->is_pressed());
}

void SizeFlagPresetPicker::set_allowed_flags(const Vector<SizeFlags> &in_flags_arg) {
	for (const SizeFlagPickerButton &spec : size_flag_picker_buttons) {
		preset_buttons[spec.flag]->set_disabled(!in_flags_arg.has(spec.flag));
	}
	_apply_modifier_support(expand_button, in_flags_arg.has(SIZE_EXPAND), expand_hint, TTRC("Some parents of the selected nodes do not support the Expand flag."));
	_apply_modifier_support(maximize_button, in_flags_arg.has(SIZE_MAXIMIZE), maximize_hint, TTRC("Some parents of the selected nodes do not support the Maximize flag."));
}

void SizeFlagPresetPicker::set_selected_preset(int in_preset) {
	_update_preset_button_state(in_preset);
}

void SizeFlagPresetPicker::set_expand_flag(bool in_expand) {
	expand_button->set_pressed(in_expand);
}

void SizeFlagPresetPicker::set_maximize_flag(bool in_maximize) {
	maximize_button->set_pressed(in_maximize);
}

void SizeFlagPresetPicker::_notification(int in_notification) {
	if (in_notification != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	for (const SizeFlagPickerButton &spec : size_flag_picker_buttons) {
		preset_buttons[spec.flag]->set_button_icon(get_editor_theme_icon(StringName(ControlLayoutRules::get_size_flag_icon(spec.flag, vertical))));
	}
}
