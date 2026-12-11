/**************************************************************************/
/*  curve_editor_plugin.h                                                 */

#pragma once

#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_resource_preview.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/resources/curve.h"

class EditorSpinSlider;
class MenuButton;

// The plot of a curve, where points and their tangent handles are dragged.
class CurveEdit : public Control {
	ORBLIT_CLASS(CurveEdit, Control);

public:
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

	CurveEdit();

	void set_curve(Ref<Curve> in_curve);
	Ref<Curve> get_curve() { return curve; }
	void set_snap_enabled(bool in_enabled);
	void set_snap_count(int in_snap_count);
	void use_preset(int in_preset_id);

	Size2 get_minimum_size() const override;

protected:
	void _notification(int in_what);
	static void register_members();

private:
	enum GrabMode {
		GRAB_NONE,
		GRAB_ADD, // The held point is not part of the undo history yet.
		GRAB_MOVE,
	};

	// The two sides of a point differ only in the fields and methods they use.
	struct Side {
		real_t Curve::Point::*tangent;
		Curve::TangentMode Curve::Point::*mode;
		void (Curve::*set_tangent)(int, real_t);
		void (Curve::*set_mode)(int, Curve::TangentMode);
		const char *tangent_setter; // The bound names, for undo steps.
		const char *mode_setter;
	};
	static const Side SIDES[2];

	// Sizes at an editor scale of one.
	static constexpr int BASE_POINT_RADIUS = 4;
	static constexpr int BASE_HOVER_RADIUS = 10;
	static constexpr int BASE_TANGENT_RADIUS = 3;
	static constexpr int BASE_TANGENT_HOVER_RADIUS = 8;
	static constexpr int BASE_TANGENT_LENGTH = 36;

	static constexpr int GRID_COLUMNS = 4;
	static constexpr int GRID_ROWS = 2;
	static constexpr float ASPECT_RATIO = 6.f / 13.f;
	static constexpr float LINE_WIDTH = 0.5f;
	static constexpr int PIXELS_PER_SAMPLE = 2;

	Ref<Curve> curve;
	Transform2D _world_to_view;

	int selected_index = -1;
	int hovered_index = -1;
	TangentIndex selected_tangent_index = TANGENT_NONE;
	TangentIndex hovered_tangent_index = TANGENT_NONE;

	GrabMode grabbing = GRAB_NONE;
	// The point as the drag found it, to cancel or undo to.
	Curve::Point grab_start;
	int grab_start_index = -1;

	bool snap_enabled = false;
	int snap_count = 10;

	int point_radius = BASE_POINT_RADIUS;
	int hover_radius = BASE_HOVER_RADIUS;
	int tangent_radius = BASE_TANGENT_RADIUS;
	int tangent_hover_radius = BASE_TANGENT_HOVER_RADIUS;
	int tangent_length = BASE_TANGENT_LENGTH;

	void _curve_changed();
	void _save_setting(const StringName &in_name, const Variant &in_value, bool in_is_default);
	void set_selected_index(int in_index);

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	void _key_input(const InputEventKey &in_key);
	void _button_input(const InputEventMouseButton &in_button);
	void _motion_input(const InputEventMouseMotion &in_motion);

	void _delete_selected();
	void _start_grab(const Vector2 &in_at, bool in_snap);
	void _start_add(const Vector2 &in_at, bool in_snap);
	void _finish_grab();
	void _cancel_grab();
	void _alter_at(const Vector2 &in_at);

	void _drag_point(const InputEventMouseMotion &in_motion);
	void _drag_tangent(const Vector2 &in_at, bool in_keep_other);

	void _commit_add();
	void _commit_move();
	void _commit_tangents(int in_index);
	void _remove_point(int in_index);
	void _toggle_linear(int in_index, TangentIndex in_side);
	void _restore_side(int in_index, TangentIndex in_side);

	int get_point_at(const Vector2 &in_at) const;
	TangentIndex get_tangent_at(const Vector2 &in_at) const;
	Vector2 get_tangent_view_pos(int in_index, TangentIndex in_side) const;
	Vector2 get_view_pos(const Vector2 &in_world_pos) const { return _world_to_view.xform(in_world_pos); }
	Vector2 get_world_pos(const Vector2 &in_view_pos) const { return _world_to_view.affine_inverse().xform(in_view_pos); }

	bool _has_side(int in_index, TangentIndex in_side) const;
	bool _is_offset_taken(float in_offset, int in_ignored_index) const;
	float _free_offset(int in_ignored_index, float in_offset, bool in_prefer_right) const;
	Vector2 _world_pos_in_range(const Vector2 &in_at, bool in_snap) const;
	Vector2 _on_grab_axis(const Vector2 &in_at, const Vector2 &in_position) const;
	Vector2 _neighbor_offsets(double in_margin) const;
	float _grid_offset(int in_column) const;
	float _grid_value(int in_row) const;

	void _scale_to_theme();
	void _update_view_transform();
	void _redraw();
	void _draw_grid();
	void _draw_grid_labels();
	void _draw_curve(const Color &in_color);
	void _draw_section(int in_index, const Color &in_color);
	void _draw_points(const Color &in_color);
	void _draw_selection(const Color &in_color);
	void _draw_handle(TangentIndex in_side, const Color &in_idle, const Color &in_active);
	void _draw_hover_box(const Vector2 &in_at, int in_radius, const Color &in_color);
	void _draw_readout();
	void _draw_drag_guides(const Color &in_color);
};

// The plot under its toolbar.
class CurveEditor : public VBoxContainer {
	ORBLIT_CLASS(CurveEditor, VBoxContainer);

public:
	static const int DEFAULT_SNAP;

	CurveEditor();
	void set_curve(const Ref<Curve> &in_curve);

protected:
	void _notification(int in_what);

private:
	static constexpr int BASE_SPACING = 4;

	CurveEdit *plot = nullptr;
	Button *snap_toggle = nullptr;
	EditorSpinSlider *snap_steps = nullptr;
	MenuButton *preset_menu = nullptr;
	Control *bottom_gap = nullptr;

	void _build_toolbar();
	void _apply_theme();
	void _load_snap_settings();
	void _on_snap_toggled(bool in_enabled);
	void _on_snap_steps_changed(int in_steps);
	void _on_preset_chosen(int in_preset_id);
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
	virtual String get_plugin_name() const override { return "Curve"; }

	CurveEditorPlugin();
};

class CurvePreviewGenerator : public EditorResourcePreviewGenerator {
	ORBLIT_CLASS(CurvePreviewGenerator, EditorResourcePreviewGenerator);

public:
	virtual bool handles(const String &in_type_arg) const override;
	virtual Ref<Texture2D> generate(const Ref<Resource> &in_from, const Size2 &in_size_arg, Dictionary &in_metadata) const override;
};
