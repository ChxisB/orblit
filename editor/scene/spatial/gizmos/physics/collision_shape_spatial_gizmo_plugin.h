/**************************************************************************/
/*  collision_shape_spatial_gizmo_plugin.h                                     */

#pragma once

#include "editor/scene/spatial/entity_spatial_editor_gizmos.h"

class Gizmo3DHelper;

class CollisionShape3DGizmoPlugin : public EditorEntity3DGizmoPlugin {
	ORBLIT_CLASS(CollisionShape3DGizmoPlugin, EditorEntity3DGizmoPlugin);

	void create_collision_material(const String &in_name_arg, float in_alpha);

	Ref<Gizmo3DHelper> helper;

	inline static bool show_only_when_selected = false;

public:
	bool has_gizmo(Entity3D *in_spatial) override;
	String get_gizmo_name() const override;
	int get_priority() const override;
	void redraw(EditorEntity3DGizmo *in_gizmo) override;
	static void set_show_only_when_selected(bool in_enabled);

	String get_handle_name(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const override;
	Variant get_handle_value(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const override;
	void begin_handle_action(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) override;
	void set_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) override;
	void commit_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel = false) override;

	CollisionShape3DGizmoPlugin();
};
