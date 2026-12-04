/**************************************************************************/
/*  two_bone_ik_spatial_gizmo_plugin.h                                         */

#pragma once

#include "editor/scene/spatial/entity_spatial_editor_gizmos.h"

class TwoBoneIK3D;
class SurfaceTool;

class TwoBoneIK3DGizmoPlugin : public EditorEntity3DGizmoPlugin {
	ORBLIT_CLASS(TwoBoneIK3DGizmoPlugin, EditorEntity3DGizmoPlugin);

	struct SelectionMaterials {
		Ref<StandardMaterial3D> unselected_mat;
		Ref<ShaderMaterial> selected_mat;
	};
	static SelectionMaterials selection_materials;

public:
	static Ref<ArrayMesh> get_joints_mesh(Skeleton3D *in_skeleton, TwoBoneIK3D *in_ik, bool in_is_selected);
	static void draw_line(Ref<SurfaceTool> &in_surface_tool, const Vector3 &in_begin_pos, const Vector3 &in_end_pos, const Color &in_color);
	static void draw_arrow(Ref<SurfaceTool> &in_surface_tool, const Vector3 &in_origin, const Vector3 &in_direction, real_t in_length_arg, const Color &in_color);

	bool has_gizmo(Entity3D *in_spatial) override;
	String get_gizmo_name() const override;
	int get_priority() const override;

	void redraw(EditorEntity3DGizmo *in_gizmo) override;

	TwoBoneIK3DGizmoPlugin();
	~TwoBoneIK3DGizmoPlugin();
};
