/**************************************************************************/
/*  path_spatial_gizmo.h                                                  */

#pragma once

#include "core/containers/hash_map.h"
#include "editor/scene/spatial/entity_spatial_editor_gizmos.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/path_spatial.h"

// The lines and handles of one Path3D, and the dragging of its control and tilt
// handles.
class Path3DGizmo : public EditorEntity3DGizmo {
	ORBLIT_CLASS(Path3DGizmo, EditorEntity3DGizmo);

	// A secondary handle id is three times its point index plus one of these.
	enum HandleType {
		HANDLE_TYPE_IN,
		HANDLE_TYPE_OUT,
		HANDLE_TYPE_TILT,
	};

	struct HandleInfo {
		int point_idx;
		HandleType type;
	};

	// The secondary handles gathered by one redraw.
	struct HandleList {
		PackedVector3Array points;
		PackedInt32Array ids;
	};

	Path3D *path = nullptr;
	Ref<StandardMaterial3D> debug_material;
	// Where the handle being dragged was last seen, which places the drag plane.
	mutable Vector3 original;

	// Both control handles of the dragged point, as the drag found them.
	Vector3 start_in;
	Vector3 start_out;

	// The point whose two handles have traded places so the curve bends outwards.
	int swapped_control_points_idx = -1;
	bool control_points_overlapped = false;

	// Indexed by secondary handle id.
	Vector<HandleInfo> _secondary_handles_info;

	void _update_transform_gizmo();

	void _drag_point(const Ref<Curve3D> &p_curve, int p_index, Camera3D *p_camera, const Point2 &p_mouse);
	void _drag_control(const Ref<Curve3D> &p_curve, const HandleInfo &p_info, Camera3D *p_camera, const Point2 &p_mouse);
	void _drag_tilt(const Ref<Curve3D> &p_curve, int p_index, Camera3D *p_camera, const Point2 &p_mouse);
	void _resolve_overlap(const Ref<Curve3D> &p_curve, const HandleInfo &p_info, const Vector3 &p_offset);
	[[nodiscard]] Plane _drag_plane(const Camera3D *p_camera) const;

	void _commit_position(const Ref<Curve3D> &p_curve, int p_index, const Variant &p_restore, bool p_cancel);
	void _commit_tilt(const Ref<Curve3D> &p_curve, int p_index, const Variant &p_restore, bool p_cancel);
	void _commit_control(const Ref<Curve3D> &p_curve, const HandleInfo &p_info, const Variant &p_restore, bool p_cancel);

	void _draw_curve(const Ref<Curve3D> &p_curve, const Ref<Material> &p_material);
	void _draw_edit_handles(const Ref<Curve3D> &p_curve);
	void _draw_control_handles(const Ref<Curve3D> &p_curve, HandleList &r_handles);
	void _draw_tilt_handles(const Ref<Curve3D> &p_curve, HandleList &r_handles);
	void _list_handle(const HandleInfo &p_info, const Vector3 &p_at, HandleList &r_handles);
	void _add_point_handles(const Ref<Curve3D> &p_curve);

public:
	String get_handle_name(int p_id, bool p_secondary) const override;
	Variant get_handle_value(int p_id, bool p_secondary) const override;
	void begin_handle_action(int p_id, bool p_secondary) override;
	void set_handle(int p_id, bool p_secondary, Camera3D *p_camera, const Point2 &p_point) override;
	void commit_handle(int p_id, bool p_secondary, const Variant &p_restore, bool p_cancel = false) override;

	void redraw() override;
	Path3DGizmo(Path3D *p_path = nullptr);
};

// Makes the Path3D gizmos and moves curve points picked as subgizmos.
class Path3DGizmoPlugin : public EditorEntity3DGizmoPlugin {
	ORBLIT_CLASS(Path3DGizmoPlugin, EditorEntity3DGizmoPlugin);

	// A point keeps the basis it started a drag with. Its baked posture follows
	// the curve, so the gizmo would twist away from a straight drag.
	HashMap<int, Basis> transformation_locked_basis;

protected:
	Ref<EditorEntity3DGizmo> create_gizmo(Entity3D *p_spatial) override;

public:
	bool has_gizmo(Entity3D *p_spatial) override;
	String get_gizmo_name() const override;

	void redraw(EditorEntity3DGizmo *p_gizmo) override;

	int subgizmos_intersect_ray(const EditorEntity3DGizmo *p_gizmo, Camera3D *p_camera, const Vector2 &p_point) const override;
	Vector<int> subgizmos_intersect_frustum(const EditorEntity3DGizmo *p_gizmo, const Camera3D *p_camera, const Vector<Plane> &p_frustum) const override;
	Transform3D get_subgizmo_transform(const EditorEntity3DGizmo *p_gizmo, int p_id) const override;
	void set_subgizmo_transform(const EditorEntity3DGizmo *p_gizmo, int p_id, Transform3D p_transform) override;
	void commit_subgizmos(const EditorEntity3DGizmo *p_gizmo, const Vector<int> &p_ids, const Vector<Transform3D> &p_restore, bool p_cancel = false) override;

	int get_priority() const override;
	Path3DGizmoPlugin();
};
