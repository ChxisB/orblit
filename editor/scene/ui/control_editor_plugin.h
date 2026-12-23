/**************************************************************************/
/*  control_editor_plugin.h                                               */

#pragma once

#include "editor/inspector/editor_inspector.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/margin_container.h"

class CheckBox;
class CheckButton;
class EditorSelection;
class GridContainer;
class Label;
class OptionButton;
class PanelContainer;
class PopupPanel;
class Separator;
class TextureRect;

// Inspector controls.
class ControlPositioningWarning : public MarginContainer {
	ORBLIT_CLASS(ControlPositioningWarning, MarginContainer);

	Control *control_node = nullptr;

	PanelContainer *bg_panel = nullptr;
	GridContainer *grid = nullptr;
	TextureRect *title_icon = nullptr;
	TextureRect *hint_icon = nullptr;
	Label *title_label = nullptr;
	Label *hint_label = nullptr;
	Control *hint_filler_left = nullptr;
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
	void setup(const Vector<String> &in_options);
	virtual void update_property() override;
	EditorPropertyAnchorsPreset();
};

class EditorPropertySizeFlags : public EditorProperty {
	ORBLIT_CLASS(EditorPropertySizeFlags, EditorProperty);

	enum FlagPreset {
		SIZE_FLAGS_PRESET_FILL,
		SIZE_FLAGS_PRESET_SHRINK_BEGIN,
		SIZE_FLAGS_PRESET_SHRINK_CENTER,
		SIZE_FLAGS_PRESET_SHRINK_END,
		SIZE_FLAGS_PRESET_CUSTOM,
	};

	OptionButton *flag_presets = nullptr;
	CheckBox *flag_expand = nullptr;
	CheckBox *flag_maximize = nullptr;
	VBoxContainer *flag_options = nullptr;
	Vector<CheckBox *> flag_checks;

	bool vertical = false;

	bool keep_selected_preset = false;

	void _preset_selected(int in_which);
	void _expand_toggled();
	void _maximize_toggled();
	void _flag_toggled();

protected:
	virtual void _set_read_only(bool in_read_only) override;

public:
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

// Toolbar controls.
class ControlEditorPopupButton : public Button {
	ORBLIT_CLASS(ControlEditorPopupButton, Button);

	Ref<Texture2D> arrow_icon;

	PopupPanel *popup_panel = nullptr;
	VBoxContainer *popup_vbox = nullptr;

	void _popup_visibility_changed(bool in_visible);

protected:
	void _notification(int in_what);

public:
	virtual Size2 get_minimum_size() const override;
	virtual void toggled(bool in_pressed) override;

	VBoxContainer *get_popup_hbox() const { return popup_vbox; }

	ControlEditorPopupButton();
};

class ControlEditorPresetPicker : public MarginContainer {
	ORBLIT_CLASS(ControlEditorPresetPicker, MarginContainer);

	virtual void _preset_button_pressed(const int in_preset) {}

protected:
	static constexpr int grid_separation = 0;
	HashMap<int, Button *> preset_buttons;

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

class SizeFlagPresetPicker : public ControlEditorPresetPicker {
	ORBLIT_CLASS(SizeFlagPresetPicker, ControlEditorPresetPicker);

	CheckButton *expand_button = nullptr;
	CheckButton *maximize_button = nullptr;

	bool vertical = false;

	virtual void _preset_button_pressed(const int in_preset) override;
	void _expand_button_pressed();
	void _maximize_button_pressed();

protected:
	void _notification(int in_notification);
	static void register_members();

public:
	void set_allowed_flags(Vector<SizeFlags> &in_flags_arg);
	void set_selected_preset(int in_preset);
	void set_expand_flag(bool in_expand);
	void set_maximize_flag(bool in_maximize);

	SizeFlagPresetPicker(bool in_vertical);
};

class ControlEditorToolbar : public HBoxContainer {
	ORBLIT_CLASS(ControlEditorToolbar, HBoxContainer);

	EditorSelection *editor_selection = nullptr;

	ControlEditorPopupButton *anchors_button = nullptr;
	ControlEditorPopupButton *containers_button = nullptr;
	Button *anchor_mode_button = nullptr;
	CheckBox *reposition_button = nullptr;

	AnchorPresetPicker *anchors_picker = nullptr;

	SizeFlagPresetPicker *container_h_picker = nullptr;
	SizeFlagPresetPicker *container_v_picker = nullptr;

	bool anchors_mode = false;

	void _anchors_preset_selected(int in_preset);
	void _anchors_to_current_ratio();
	void _anchor_mode_toggled(bool in_status);
	void _container_flags_selected(int in_flags_arg, bool in_vertical);
	void _expand_flag_toggled(bool in_expand, bool in_vertical);
	void _maximize_flag_toggled(bool in_maximize, bool in_vertical);
	void _update_anchor_selection_ui(bool in_pressed);
	void _update_container_sizing_selection_ui(bool in_pressed);

	List<Control *> _get_edited_controls();
	void _selection_changed();

protected:
	void _notification(int in_notification);

	static void register_members();

	static ControlEditorToolbar *singleton;

public:
	bool is_anchors_mode_enabled() { return anchors_mode; }

	static ControlEditorToolbar *get_singleton() { return singleton; }

	ControlEditorToolbar();
};

class ControlOffsetTransformPreview : public Control {
	ORBLIT_CLASS(ControlOffsetTransformPreview, Control);

	EditorPlugin *plugin = nullptr;
	Control *selected_control = nullptr;

	friend class ControlEditorPlugin;

public:
	void edit(Control *in_control);

	void forward_canvas_draw_over_viewport(Control *in_overlay) const;

	ControlOffsetTransformPreview(EditorPlugin *in_plugin);
};

// Editor plugin.
class ControlEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(ControlEditorPlugin, EditorPlugin);

	ControlEditorToolbar *toolbar = nullptr;
	ControlOffsetTransformPreview *offset_transform_preview = nullptr;

public:
	virtual String get_plugin_name() const override { return "Control"; }

	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;

	virtual void forward_canvas_draw_over_viewport(Control *in_overlay) override;

	ControlEditorPlugin();
};
