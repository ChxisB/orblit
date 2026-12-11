/**************************************************************************/
/*  control_inspector_editors.h                                           */

#pragma once

#include "editor/inspector/editor_inspector.h"
#include "scene/ui/margin_container.h"

class CheckBox;
class GridContainer;
class Label;
class OptionButton;
class PanelContainer;
class TextureRect;
class VBoxContainer;

// The note above the Layout group that says what positions this Control.
class ControlPositioningWarning : public MarginContainer {
	ORBLIT_CLASS(ControlPositioningWarning, MarginContainer);

	Control *control_node = nullptr;

	PanelContainer *bg_panel = nullptr;
	TextureRect *title_icon = nullptr;
	Label *title_label = nullptr;
	// The second row, folded until the note is clicked.
	TextureRect *hint_icon = nullptr;
	Control *hint_filler_left = nullptr;
	Label *hint_label = nullptr;
	Control *hint_filler_right = nullptr;

	void _update_warning();
	void _update_toggler();
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

protected:
	void _notification(int in_notification);

public:
	void set_control(Control *in_node_arg);

	ControlPositioningWarning();
};

class EditorPropertyAnchorsPreset : public EditorProperty {
	ORBLIT_CLASS(EditorPropertyAnchorsPreset, EditorProperty);

	OptionButton *options = nullptr;

	void _option_selected(int in_which);

protected:
	virtual void _set_read_only(bool in_read_only) override;
	void _notification(int in_what);

public:
	// Each option reads "name:preset".
	void setup(const Vector<String> &in_options);
	virtual void update_property() override;

	EditorPropertyAnchorsPreset();
};

// A menu of the usual size flags, with check boxes for any other mix.
class EditorPropertySizeFlags : public EditorProperty {
	ORBLIT_CLASS(EditorPropertySizeFlags, EditorProperty);

	OptionButton *flag_presets = nullptr;
	VBoxContainer *flag_options = nullptr;
	Vector<CheckBox *> flag_checks;
	CheckBox *flag_expand = nullptr;
	CheckBox *flag_maximize = nullptr;
	// Set by the check boxes, so their change does not close the custom list.
	bool keep_selected_preset = false;

	void _add_flag_checks(const Vector<String> &in_options, HashSet<int64_t> &r_offered);
	void _fill_presets(const HashSet<int64_t> &in_offered, bool in_vertical);
	CheckBox *_add_modifier_check(VBoxContainer *in_box, const String &in_text, const Callable &in_pressed);
	uint32_t _get_checked_modifiers() const;
	void _emit_custom(uint32_t in_value);
	void _toggle_modifier(const CheckBox *in_check, uint32_t in_flag);
	void _preset_selected(int in_which);
	void _expand_toggled();
	void _maximize_toggled();
	void _flag_toggled();

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
	// Each option reads "name:flag". No options means the container decides.
	void setup(const Vector<String> &in_options, bool in_vertical);
	virtual void update_property() override;

	EditorPropertySizeFlags();
};

class EditorInspectorPluginControl : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginControl, EditorInspectorPlugin);

	bool inside_control_category = false;

public:
	virtual bool can_handle(Object *in_object) override;
	virtual void parse_category(Object *in_object, const String &in_category) override;
	virtual void parse_group(Object *in_object, const String &in_group_arg) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide = false) override;
};
