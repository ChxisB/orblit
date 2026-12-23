/**************************************************************************/
/*  control_preset_pickers.h                                              */

#pragma once

#include "core/containers/hash_map.h"
#include "scene/ui/button.h"
#include "scene/ui/margin_container.h"

class BoxContainer;
class CheckButton;
class HBoxContainer;
class PopupPanel;
class Separator;
class VBoxContainer;

// A toolbar button that opens a panel of settings below itself.
class ControlEditorPopupButton : public Button {
	ORBLIT_CLASS(ControlEditorPopupButton, Button);

	Ref<Texture2D> arrow_icon;

	PopupPanel *popup_panel = nullptr;
	VBoxContainer *popup_vbox = nullptr;

	void _popup_visibility_changed(bool in_visible);
	void _draw_arrow();

protected:
	void _notification(int in_what);

public:
	virtual Size2 get_minimum_size() const override;
	virtual void toggled(bool in_pressed) override;

	VBoxContainer *get_popup_hbox() const { return popup_vbox; }

	ControlEditorPopupButton();
};

// A grid of preset buttons, one of which shows as current.
class ControlEditorPresetPicker : public MarginContainer {
	ORBLIT_CLASS(ControlEditorPresetPicker, MarginContainer);

	virtual void _preset_button_pressed(const int in_preset) {}

protected:
	static constexpr int grid_separation = 0;
	HashMap<int, Button *> preset_buttons;

	HBoxContainer *_add_button_row(VBoxContainer *in_column);
	void _add_row_button(HBoxContainer *in_row_arg, const int in_preset, const String &in_name_arg);
	void _add_separator(BoxContainer *in_box_arg, Separator *in_separator);
	void _update_preset_button_state(int in_preset);
};

class AnchorPresetPicker : public ControlEditorPresetPicker {
	ORBLIT_CLASS(AnchorPresetPicker, ControlEditorPresetPicker);

	virtual void _preset_button_pressed(const int in_preset) override;

protected:
	void _notification(int in_notification);
	static void register_members();

public:
	void set_selected_preset(int in_preset);

	AnchorPresetPicker();
};

// The size flags along one axis, with Expand and Maximize switches.
class SizeFlagPresetPicker : public ControlEditorPresetPicker {
	ORBLIT_CLASS(SizeFlagPresetPicker, ControlEditorPresetPicker);

	CheckButton *expand_button = nullptr;
	CheckButton *maximize_button = nullptr;
	bool vertical = false;

	CheckButton *_add_modifier_button(VBoxContainer *in_column, const String &in_text, const String &in_hint, const Callable &in_pressed);
	virtual void _preset_button_pressed(const int in_preset) override;
	void _expand_button_pressed();
	void _maximize_button_pressed();

protected:
	void _notification(int in_notification);
	static void register_members();

public:
	// Disables what a parent container does not support.
	void set_allowed_flags(const Vector<SizeFlags> &in_flags_arg);
	void set_selected_preset(int in_preset);
	void set_expand_flag(bool in_expand);
	void set_maximize_flag(bool in_maximize);

	explicit SizeFlagPresetPicker(bool in_vertical);
};
