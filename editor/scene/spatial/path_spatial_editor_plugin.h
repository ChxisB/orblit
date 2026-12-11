/**************************************************************************/
/*  path_spatial_editor_plugin.h                                          */

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "editor/scene/spatial/path_spatial_gizmo.h"

class Button;
class ConfirmationDialog;
class Entity3DEditorViewport;
class HBoxContainer;
class InputEventMouseButton;
class MenuButton;

// The toolbar for the selected Path3D, and the adding and removing of curve
// points by clicking in a 3D viewport.
class Path3DEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(Path3DEditorPlugin, EditorPlugin);

	friend class Path3DGizmo;
	friend class Path3DGizmoPlugin;

	// The tools of the toolbar. One of them is on.
	enum Mode {
		MODE_CREATE,
		MODE_EDIT,
		MODE_EDIT_CURVE,
		MODE_EDIT_TILT,
		MODE_DELETE,
		MODE_MAX,
	};

	enum HandleOption {
		HANDLE_OPTION_ANGLE,
		HANDLE_OPTION_LENGTH,
		HANDLE_OPTION_SNAP_COLLIDER,
	};

	// Clicks and drags wait for a physics frame, where the physics space can be
	// read.
	struct PendingPoint {
		bool waiting = false;
		Vector3 ray_from;
		// The direction of the click, as long as the camera sees.
		Vector3 ray;
		// A click that hits nothing lands as deep as this.
		Vector3 depth;
		const Camera3D *camera = nullptr;
	};

	struct PendingDrag {
		bool waiting = false;
		int point = 0;
		Point2 mouse;
		Camera3D *camera = nullptr;
	};

	PendingPoint pending_point;
	PendingDrag pending_drag;
	bool in_physics_frame = false;
	// Redrawn when the picked points change.
	Ref<Path3DGizmo> dragged_gizmo;

	Ref<Path3DGizmoPlugin> path_3d_gizmo_plugin;

	HBoxContainer *topmenu_bar = nullptr;
	HBoxContainer *toolbar = nullptr;
	Button *mode_buttons[MODE_MAX] = {};
	Button *curve_closed = nullptr;
	Button *curve_clear_points = nullptr;
	Button *create_curve_button = nullptr;
	MenuButton *handle_menu = nullptr;
	ConfirmationDialog *clear_points_dialog = nullptr;

	Path3D *path = nullptr;
	bool mirror_handle_angle = true;
	bool mirror_handle_length = true;
	bool snap_to_collider = true;

	[[nodiscard]] bool _is_mode(Mode p_mode) const;

	void _build_toolbar();
	void _build_options_menu();
	Button *_add_button(const String &p_tooltip);
	Button *_add_mode_button(const String &p_tooltip, Mode p_mode);

	void _update_theme();
	void _update_toolbar();
	void _mode_changed(int p_mode);
	void _toggle_closed_curve();
	void _handle_option_pressed(int p_option);
	void _create_curve();
	void _confirm_clear_points();
	void _clear_points();
	void _clear_curve_points();
	void _restore_curve_points(const PackedVector3Array &p_points);

	[[nodiscard]] Entity3DEditorViewport *_viewport_of(const Camera3D *p_camera) const;
	AfterGUIInput _add_at_click(Entity3DEditorViewport *p_viewport, Camera3D *p_camera, const Point2 &p_mouse);
	bool _split_at_click(Entity3DEditorViewport *p_viewport, const Point2 &p_mouse, const Vector<Vector3> &p_tessellated, int p_hit_segment, int p_hit_edge);
	AfterGUIInput _delete_at_click(Entity3DEditorViewport *p_viewport, const Point2 &p_mouse);
	bool _delete_at_point(int p_index, const Vector<Vector2> &p_screen, const Point2 &p_mouse);

	void _place_pending_point();
	void _apply_pending_drag();
	void _commit_appended_point(const Vector3 &p_global);

protected:
	virtual void _notification(int p_what);
	static void register_members();

public:
	Path3D *get_edited_path() { return path; }

	void update_handles();

	inline static Path3DEditorPlugin *singleton = nullptr;
	AfterGUIInput forward_3d_gui_input(Camera3D *p_camera, const Ref<InputEvent> &p_event) override;

	String get_plugin_name() const override;
	void edit(Object *p_object) override;
	bool handles(Object *p_object) const override;
	void make_visible(bool p_visible) override;

	bool mirror_angle_enabled() const { return mirror_handle_angle; }
	bool mirror_length_enabled() const { return mirror_handle_length; }

	Path3DEditorPlugin();
};
