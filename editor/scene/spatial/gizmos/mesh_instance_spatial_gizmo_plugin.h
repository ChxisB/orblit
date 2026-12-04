/**************************************************************************/
/*  mesh_instance_spatial_gizmo_plugin.h                                       */

#pragma once

#include "editor/scene/spatial/entity_spatial_editor_gizmos.h"
#include "editor/scene/spatial/gizmos/gizmo_spatial_helper.h"

class MeshInstance3DGizmoPlugin : public EditorEntity3DGizmoPlugin {
	ORBLIT_CLASS(MeshInstance3DGizmoPlugin, EditorEntity3DGizmoPlugin);

	Ref<Gizmo3DHelper> helper;

public:
	bool has_gizmo(Entity3D *in_spatial) override;
	String get_gizmo_name() const override;
	int get_priority() const override;
	bool can_be_hidden() const override;
	void redraw(EditorEntity3DGizmo *in_gizmo) override;

	String get_handle_name(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const override;
	Variant get_handle_value(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const override;
	void begin_handle_action(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) override;
	void set_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) override;
	void commit_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel = false) override;

	MeshInstance3DGizmoPlugin() {
		helper.instantiate();
		create_handle_material("handles");
	}
};
