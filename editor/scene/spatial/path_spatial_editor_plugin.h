/**************************************************************************/
/*  path_spatial_editor_plugin.h                                               */

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_gizmos.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/path_spatial.h"

class HBoxContainer;
class MenuButton;
class ConfirmationDialog;

class Path3DGizmo : public EditorEntity3DGizmo {
	ORBLIT_CLASS(Path3DGizmo, EditorEntity3DGizmo);

	// Map handle id to control point id and handle type.
	enum HandleType {
		HANDLE_TYPE_IN,
		HANDLE_TYPE_OUT,
		HANDLE_TYPE_TILT,
	};

	struct HandleInfo {
		int point_idx; // Index of control point.
		HandleType type; // Type of this handle.
	};

	Path3D *path = nullptr;
	Ref<StandardMaterial3D> debug_material;
	mutable Vector3 original;
	mutable float orig_in_length;
	mutable float orig_out_length;

	// Index that should have swapped control points for achieving an outwards curve.
	int swapped_control_points_idx = -1;
	bool control_points_overlapped = false;

	// Cache information of secondary handles.
	Vector<HandleInfo> _secondary_handles_info;

	void _update_transform_gizmo();

public:
	virtual String get_handle_name(int in_id_arg, bool in_secondary) const override;
	virtual Variant get_handle_value(int in_id_arg, bool in_secondary) const override;
	virtual void set_handle(int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) override;
	virtual void commit_handle(int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel = false) override;

	virtual void redraw() override;
	Path3DGizmo(Path3D *in_path = nullptr);
};

class Path3DGizmoPlugin : public EditorEntity3DGizmoPlugin {
	ORBLIT_CLASS(Path3DGizmoPlugin, EditorEntity3DGizmoPlugin);

	// Locking basis is meant to ensure a predictable behavior during translation of the curve points in "local space transform mode".
	// Without the locking, the gizmo/point, in "local space transform mode", wouldn't follow a straight path and would curve and twitch in an unpredictable way.
	HashMap<int, Basis> transformation_locked_basis;

protected:
	Ref<EditorEntity3DGizmo> create_gizmo(Entity3D *in_spatial) override;

public:
	virtual bool has_gizmo(Entity3D *in_spatial) override;
	String get_gizmo_name() const override;

	virtual void redraw(EditorEntity3DGizmo *in_gizmo) override;

	virtual int subgizmos_intersect_ray(const EditorEntity3DGizmo *in_gizmo, Camera3D *in_camera, const Vector2 &in_point) const override;
	virtual Vector<int> subgizmos_intersect_frustum(const EditorEntity3DGizmo *in_gizmo, const Camera3D *in_camera, const Vector<Plane> &in_frustum_arg) const override;
	virtual Transform3D get_subgizmo_transform(const EditorEntity3DGizmo *in_gizmo, int in_id_arg) const override;
	virtual void set_subgizmo_transform(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, Transform3D in_transform) override;
	virtual void commit_subgizmos(const EditorEntity3DGizmo *in_gizmo, const Vector<int> &in_ids, const Vector<Transform3D> &in_restore, bool in_cancel = false) override;

	int get_priority() const override;
	Path3DGizmoPlugin();
};

class Path3DEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(Path3DEditorPlugin, EditorPlugin);

	friend class Path3DGizmo;
	friend class Path3DGizmoPlugin;

	Ref<Path3DGizmoPlugin> path_3d_gizmo_plugin;

	HBoxContainer *topmenu_bar = nullptr;

	HBoxContainer *toolbar = nullptr;
	Button *curve_create = nullptr;
	Button *curve_edit = nullptr;
	Button *curve_edit_curve = nullptr;
	Button *curve_edit_tilt = nullptr;
	Button *curve_del = nullptr;
	Button *curve_closed = nullptr;
	Button *curve_clear_points = nullptr;
	MenuButton *handle_menu = nullptr;

	Button *create_curve_button = nullptr;
	ConfirmationDialog *clear_points_dialog = nullptr;

	enum Mode {
		MODE_CREATE,
		MODE_EDIT,
		MODE_EDIT_CURVE,
		MODE_EDIT_TILT,
		MODE_DELETE,
		ACTION_CLOSE
	};

	Path3D *path = nullptr;

	void _update_theme();
	void _update_toolbar();

	void _mode_changed(int in_mode);
	void _toggle_closed_curve();
	void _handle_option_pressed(int in_option);
	bool handle_clicked = false;
	bool mirror_handle_angle = true;
	bool mirror_handle_length = true;
	bool snap_to_collider = true;

	void _create_curve();
	void _confirm_clear_points();
	void _clear_points();
	void _clear_curve_points();
	void _restore_curve_points(const PackedVector3Array &in_points_arg);

	enum HandleOption {
		HANDLE_OPTION_ANGLE,
		HANDLE_OPTION_LENGTH,
		HANDLE_OPTION_SNAP_COLLIDER,
	};

protected:
	virtual void _notification(int in_what);
	static void register_members();

public:
	Path3D *get_edited_path() { return path; }

	void update_handles();

	inline static Path3DEditorPlugin *singleton = nullptr;
	virtual EditorPlugin::AfterGUIInput forward_3d_gui_input(Camera3D *in_camera, const Ref<InputEvent> &in_event) override;

	virtual String get_plugin_name() const override { return "Path3D"; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;

	bool mirror_angle_enabled() { return mirror_handle_angle; }
	bool mirror_length_enabled() { return mirror_handle_length; }
	bool is_handle_clicked() { return handle_clicked; }
	void set_handle_clicked(bool clicked) { handle_clicked = clicked; }

	Path3DEditorPlugin();

private:
	struct EditData {
		Vector3 click_ray_dir;
		Vector3 click_ray_pos;
		Vector3 origin;
		Point2 mouse_pos;
		bool show_rotation_line = false;
		Ref<Path3DGizmo> gizmo;
		int gizmo_handle = 0;
		bool gizmo_handle_secondary = false;
		Camera3D *gizmo_camera;
		bool waiting_point_physics = false;
		bool waiting_handle_physics = false;
		bool in_physics_frame = false;
	} _edit;
};
