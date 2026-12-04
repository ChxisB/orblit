/**************************************************************************/
/*  csg_gizmos.h                                                          */

#pragma once

#include "../csg_shape.h"

#include "editor/plugins/editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_gizmos.h"
#include "scene/ui/control.h"

class AcceptDialog;
class Gizmo3DHelper;
class MenuButton;

class CSGShape3DGizmoPlugin : public EditorEntity3DGizmoPlugin {
	ORBLIT_CLASS(CSGShape3DGizmoPlugin, EditorEntity3DGizmoPlugin);

	Ref<Gizmo3DHelper> helper;

public:
	virtual bool has_gizmo(Entity3D *in_spatial) override;
	virtual String get_gizmo_name() const override;
	virtual int get_priority() const override;
	virtual bool is_selectable_when_hidden() const override;
	virtual void redraw(EditorEntity3DGizmo *in_gizmo) override;

	virtual String get_handle_name(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const override;
	virtual Variant get_handle_value(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const override;
	void begin_handle_action(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) override;
	virtual void set_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) override;
	virtual void commit_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel) override;

	CSGShape3DGizmoPlugin();
};

class CSGShapeEditor : public Control {
	ORBLIT_CLASS(CSGShapeEditor, Control);

	enum Menu {
		MENU_OPTION_BAKE_MESH_INSTANCE,
		MENU_OPTION_BAKE_COLLISION_SHAPE,
	};

	CSGShape3D *node = nullptr;
	MenuButton *options = nullptr;
	AcceptDialog *err_dialog = nullptr;

	void _menu_option(int in_option);

	void _create_baked_mesh_instance();
	void _create_baked_collision_shape();

protected:
	void _node_removed(Entity *in_node_arg);

	void _notification(int in_what);

public:
	void edit(CSGShape3D *in_csg_shape);
	CSGShapeEditor();
};

class EditorPluginCSG : public EditorPlugin {
	ORBLIT_CLASS(EditorPluginCSG, EditorPlugin);

	CSGShapeEditor *csg_shape_editor = nullptr;

public:
	virtual String get_plugin_name() const override { return "CSGShape3D"; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;

	EditorPluginCSG();
};
