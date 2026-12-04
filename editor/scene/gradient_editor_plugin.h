/**************************************************************************/
/*  gradient_editor_plugin.h                                              */

#pragma once

#include "editor/inspector/editor_inspector.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/resources/gradient.h"

class EditorSpinSlider;
class ColorPicker;
class PopupPanel;
class GradientTexture1D;

class GradientEdit : public Control {
	ORBLIT_CLASS(GradientEdit, Control);

	Ref<Gradient> gradient;
	Ref<GradientTexture1D> preview_texture;

	PopupPanel *popup = nullptr;
	ColorPicker *picker = nullptr;

	bool snap_enabled = false;
	int snap_count = 10;

	enum GrabMode {
		GRAB_NONE,
		GRAB_ADD,
		GRAB_MOVE
	};

	GrabMode grabbing = GRAB_NONE;
	float pre_grab_offset = 0.5;
	int pre_grab_index = -1;
	int selected_index = -1;
	int hovered_index = -1;

	// Make sure to use the scaled values below.
	const int BASE_SPACING = 4;
	const int BASE_HANDLE_WIDTH = 8;

	int draw_spacing = BASE_SPACING;
	int handle_width = BASE_HANDLE_WIDTH;

	int _get_gradient_rect_width() const;

	void _color_changed(const Color &in_color);
	void _redraw();

	int _get_point_at(int in_xpos) const;
	int _predict_insertion_index(float in_offset_arg);
	void _show_color_picker();

protected:
	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	void _notification(int in_what);
	static void register_members();

public:
	void set_gradient(const Ref<Gradient> &in_gradient);
	const Ref<Gradient> &get_gradient() const;

	ColorPicker *get_picker() const;
	PopupPanel *get_popup() const;

	void set_selected_index(int in_index);

	void add_point(float in_offset_arg, const Color &in_color);
	void remove_point(int in_index);
	void set_offset(int in_index, float in_offset_arg);
	void set_color(int in_index, const Color &in_color);
	void reverse_gradient();

	void set_snap_enabled(bool in_enabled);
	void set_snap_count(int in_count);

	GradientEdit();
};

class GradientEditor : public VBoxContainer {
	ORBLIT_CLASS(GradientEditor, VBoxContainer);

	Button *reverse_button = nullptr;
	Button *snap_button = nullptr;
	EditorSpinSlider *snap_count_edit = nullptr;
	GradientEdit *gradient_editor_rect = nullptr;

	void _set_snap_enabled(bool in_enabled);
	void _set_snap_count(int in_count);

protected:
	void _notification(int in_what);

public:
	static const int DEFAULT_SNAP;
	void set_gradient(const Ref<Gradient> &in_gradient);

	GradientEditor();
};

class EditorInspectorPluginGradient : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginGradient, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual void parse_begin(Object *in_object) override;
};

class GradientEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(GradientEditorPlugin, EditorPlugin);

public:
	virtual String get_plugin_name() const override { return "Gradient"; }

	GradientEditorPlugin();
};
