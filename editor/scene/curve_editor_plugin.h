/**************************************************************************/
/*  curve_editor_plugin.h                                                 */

#pragma once

#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/resources/curve.h"

class EditorSpinSlider;
class MenuButton;
class PopupMenu;

class CurveEdit : public Control {
	ORBLIT_CLASS(CurveEdit, Control);

public:
	CurveEdit();

	void set_snap_enabled(bool in_enabled);
	void set_snap_count(int in_snap_count);
	void use_preset(int in_preset_id);

	void set_curve(Ref<Curve> in_curve);
	Ref<Curve> get_curve();

	Size2 get_minimum_size() const override;

	enum PresetID {
		PRESET_CONSTANT = 0,
		PRESET_LINEAR,
		PRESET_EASE_IN,
		PRESET_EASE_OUT,
		PRESET_SMOOTHSTEP,
		PRESET_COUNT
	};

	enum TangentIndex {
		TANGENT_NONE = -1,
		TANGENT_LEFT = 0,
		TANGENT_RIGHT = 1
	};

protected:
	void _notification(int in_what);
	static void register_members();

private:
	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	void _curve_changed();

	int get_point_at(const Vector2 &in_pos_arg) const;
	TangentIndex get_tangent_at(const Vector2 &in_pos_arg) const;

	float get_offset_without_collision(int in_current_index, float in_offset_arg, bool in_prioritize_right = true);

	void add_point(const Vector2 &in_pos_arg);
	void remove_point(int in_index);
	void set_point_position(int in_index, const Vector2 &in_pos_arg);

	void set_point_tangents(int in_index, float in_left_arg, float in_right_arg);
	void set_point_left_tangent(int in_index, float in_tangent_arg);
	void set_point_right_tangent(int in_index, float in_tangent_arg);
	void toggle_linear(int in_index, TangentIndex in_tangent_arg = TANGENT_NONE);

	void update_view_transform();

	void plot_curve_accurate(float in_step_arg, const Color &in_line_color, const Color &in_edge_line_color);

	void set_selected_index(int in_index);

	Vector2 get_tangent_view_pos(int in_index, TangentIndex in_tangent_arg) const;
	Vector2 get_view_pos(const Vector2 &in_world_pos) const;
	Vector2 get_world_pos(const Vector2 &in_view_pos) const;

	void _redraw();

private:
	const float ASPECT_RATIO = 6.f / 13.f;
	const float LINE_WIDTH = 0.5f;
	const int STEP_SIZE = 2; // Number of pixels between plot points.

	Transform2D _world_to_view;

	Ref<Curve> curve;

	int selected_index = -1;
	int hovered_index = -1;
	TangentIndex selected_tangent_index = TANGENT_NONE;
	TangentIndex hovered_tangent_index = TANGENT_NONE;

	// Make sure to use the scaled values below.
	const int BASE_POINT_RADIUS = 4;
	const int BASE_HOVER_RADIUS = 10;
	const int BASE_TANGENT_RADIUS = 3;
	const int BASE_TANGENT_HOVER_RADIUS = 8;
	const int BASE_TANGENT_LENGTH = 36;

	int point_radius = BASE_POINT_RADIUS;
	int hover_radius = BASE_HOVER_RADIUS;
	int tangent_radius = BASE_TANGENT_RADIUS;
	int tangent_hover_radius = BASE_TANGENT_HOVER_RADIUS;
	int tangent_length = BASE_TANGENT_LENGTH;

	enum GrabMode {
		GRAB_NONE,
		GRAB_ADD,
		GRAB_MOVE
	};
	GrabMode grabbing = GRAB_NONE;
	Vector2 initial_grab_pos;
	int initial_grab_index = -1;
	float initial_grab_left_tangent = 0;
	float initial_grab_right_tangent = 0;

	bool snap_enabled = false;
	int snap_count = 10;
};

// CurveEdit + toolbar
class CurveEditor : public VBoxContainer {
	ORBLIT_CLASS(CurveEditor, VBoxContainer);

	// Make sure to use the scaled values below.
	const int BASE_SPACING = 4;
	int spacing = BASE_SPACING;

	Button *snap_button = nullptr;
	EditorSpinSlider *snap_count_edit = nullptr;
	MenuButton *presets_button = nullptr;
	CurveEdit *curve_editor_rect = nullptr;

	void _set_snap_enabled(bool in_enabled);
	void _set_snap_count(int in_snap_count);
	void _on_preset_item_selected(int in_preset_id);

protected:
	void _notification(int in_what);

public:
	static const int DEFAULT_SNAP;
	void set_curve(const Ref<Curve> &in_curve);

	CurveEditor();
};

class EditorInspectorPluginCurve : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginCurve, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual void parse_begin(Object *in_object) override;
};

class CurveEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(CurveEditorPlugin, EditorPlugin);

public:
	CurveEditorPlugin();

	virtual String get_plugin_name() const override { return "Curve"; }
};

class CurvePreviewGenerator : public EditorResourcePreviewGenerator {
	ORBLIT_CLASS(CurvePreviewGenerator, EditorResourcePreviewGenerator);

public:
	virtual bool handles(const String &in_type_arg) const override;
	virtual Ref<Texture2D> generate(const Ref<Resource> &in_from, const Size2 &in_size_arg, Dictionary &in_metadata) const override;
};
