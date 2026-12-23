/**************************************************************************/
/*  control_editor_toolbar.h                                              */

#pragma once

#include "core/containers/local_vector.h"
#include "editor/scene/ui/control_preset_pickers.h"
#include "scene/ui/box_container.h"

class CheckBox;
class EditorSelection;

// Anchor and size flag tools above the canvas, for the selected Controls.
class ControlEditorToolbar : public HBoxContainer {
	ORBLIT_CLASS(ControlEditorToolbar, HBoxContainer);

	EditorSelection *editor_selection = nullptr;

	ControlEditorPopupButton *anchors_button = nullptr;
	AnchorPresetPicker *anchors_picker = nullptr;
	CheckBox *reposition_button = nullptr;
	Button *anchor_mode_button = nullptr;

	ControlEditorPopupButton *containers_button = nullptr;
	SizeFlagPresetPicker *container_h_picker = nullptr;
	SizeFlagPresetPicker *container_v_picker = nullptr;

	bool anchors_mode = false;

	void _build_anchor_tools();
	void _build_anchor_mode_button();
	void _build_container_tools();
	SizeFlagPresetPicker *_add_size_flag_picker(VBoxContainer *in_popup, const String &in_heading, bool in_vertical);

	LocalVector<Control *> _get_top_selected_controls() const;
	LocalVector<Control *> _get_free_controls() const;
	LocalVector<Control *> _get_edited_controls() const;
	int _get_common_anchor_preset() const;

	void _anchors_preset_selected(int in_preset);
	void _anchors_to_current_ratio();
	void _anchor_mode_toggled(bool in_status);
	void _container_flags_selected(int in_flags_arg, bool in_vertical);
	void _expand_flag_toggled(bool in_expand, bool in_vertical);
	void _maximize_flag_toggled(bool in_maximize, bool in_vertical);
	void _set_modifier_flag(const String &in_action, int in_flag, bool in_enabled, bool in_vertical);
	void _update_anchor_selection_ui(bool in_pressed);
	void _update_container_sizing_selection_ui(bool in_pressed);
	void _show_size_flags(SizeFlagPresetPicker *in_picker, bool in_vertical);
	void _selection_changed();
	void _update_anchor_mode();

protected:
	void _notification(int in_notification);
	static void register_members();

	static ControlEditorToolbar *singleton;

public:
	bool is_anchors_mode_enabled() const { return anchors_mode; }

	static ControlEditorToolbar *get_singleton() { return singleton; }

	ControlEditorToolbar();
};
