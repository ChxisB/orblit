/**************************************************************************/
/*  spring_bone_spatial_gizmo_plugin.h                                         */

#pragma once

#include "editor/scene/spatial/entity_spatial_editor_gizmos.h"

class SpringBoneCollision3D;
class SpringBoneSimulator3D;
class SurfaceTool;

class SpringBoneSimulator3DGizmoPlugin : public EditorEntity3DGizmoPlugin {
	ORBLIT_CLASS(SpringBoneSimulator3DGizmoPlugin, EditorEntity3DGizmoPlugin);

	struct SelectionMaterials {
		Ref<StandardMaterial3D> unselected_mat;
		Ref<ShaderMaterial> selected_mat;
	};
	static SelectionMaterials selection_materials;

public:
	static Ref<ArrayMesh> get_joints_mesh(Skeleton3D *in_skeleton, SpringBoneSimulator3D *in_simulator, bool in_is_selected);
	static void draw_sphere(Ref<SurfaceTool> &in_surface_tool, const Basis &in_basis, const Vector3 &in_center, float in_radius, const Color &in_color);
	static void draw_line(Ref<SurfaceTool> &in_surface_tool, const Vector3 &in_begin_pos, const Vector3 &in_end_pos, const Color &in_color);

	bool has_gizmo(Entity3D *in_spatial) override;
	String get_gizmo_name() const override;
	int get_priority() const override;

	void redraw(EditorEntity3DGizmo *in_gizmo) override;

	SpringBoneSimulator3DGizmoPlugin();
	~SpringBoneSimulator3DGizmoPlugin();
};

class SpringBoneCollision3DGizmoPlugin : public EditorEntity3DGizmoPlugin {
	ORBLIT_CLASS(SpringBoneCollision3DGizmoPlugin, EditorEntity3DGizmoPlugin);

	struct SelectionMaterials {
		Ref<StandardMaterial3D> unselected_mat;
		Ref<ShaderMaterial> selected_mat;
	};
	static SelectionMaterials selection_materials;

public:
	static Ref<ArrayMesh> get_collision_mesh(SpringBoneCollision3D *in_collision, bool in_is_selected);
	static void draw_sphere(Ref<SurfaceTool> &in_surface_tool, float in_radius, const Color &in_color);
	static void draw_capsule(Ref<SurfaceTool> &in_surface_tool, float in_radius, float in_height_arg, const Color &in_color);
	static void draw_plane(Ref<SurfaceTool> &in_surface_tool, const Color &in_color);

	bool has_gizmo(Entity3D *in_spatial) override;
	String get_gizmo_name() const override;
	int get_priority() const override;

	void redraw(EditorEntity3DGizmo *in_gizmo) override;

	SpringBoneCollision3DGizmoPlugin();
	~SpringBoneCollision3DGizmoPlugin();
};
