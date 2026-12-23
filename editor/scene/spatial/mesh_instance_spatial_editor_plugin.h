/**************************************************************************/
/*  mesh_instance_spatial_editor_plugin.h                                      */

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "editor/scene/spatial/mesh_collision_shapes.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/ui/option_button.h"

class AcceptDialog;
class ConfirmationDialog;
class MenuButton;
class PrimitiveMesh;
class SpinBox;

// The "Mesh" menu of the 3D toolbar and the dialogs behind it.
class MeshInstance3DEditor : public Control {
	ORBLIT_CLASS(MeshInstance3DEditor, Control);
	friend class MeshInstance3DEditorPlugin;

	enum Menu {
		MENU_OPTION_CREATE_COLLISION_SHAPE,
		MENU_OPTION_CREATE_NAVMESH,
		MENU_OPTION_CREATE_OUTLINE_MESH,
		MENU_OPTION_CREATE_DEBUG_TANGENTS,
		MENU_OPTION_CREATE_UV2,
		MENU_OPTION_DEBUG_UV1,
		MENU_OPTION_DEBUG_UV2,
	};

	// Item ids of the placement list.
	enum ShapePlacement {
		SHAPE_PLACEMENT_SIBLING,
		SHAPE_PLACEMENT_STATIC_BODY_CHILD,
	};

	// What one confirmation of the collision dialog asked for.
	struct ShapeRequest {
		bool sibling = false;
		MeshShapeKind kind = MeshShapeKind::TRIMESH;
		MeshShapeAxis axis = MeshShapeAxis::LONGEST;
		bool report_failures = false;
	};

	MeshInstance3D *node = nullptr;
	MenuButton *options = nullptr;
	AcceptDialog *err_dialog = nullptr;

	ConfirmationDialog *shape_dialog = nullptr;
	OptionButton *shape_placement = nullptr;
	OptionButton *shape_type = nullptr;
	Label *shape_axis_label = nullptr;
	OptionButton *shape_axis = nullptr;

	ConfirmationDialog *outline_dialog = nullptr;
	SpinBox *outline_size = nullptr;

	AcceptDialog *debug_uv_dialog = nullptr;
	Control *debug_uv = nullptr;
	Vector<Vector2> uv_lines;

	ConfirmationDialog *navigation_mesh_dialog = nullptr;

	void _add_menu();
	void _add_outline_dialog();
	void _add_shape_dialog();
	void _add_uv_dialog();
	void _add_navigation_mesh_dialog();
	ConfirmationDialog *_new_create_dialog(const String &in_title) const;

	void _menu_option(int in_option);
	void _show_error(const String &in_message);

	void _shape_dialog_about_to_popup();
	void _shape_type_selected(int in_option);
	void _show_shape_axis_row(MeshShapeKind in_kind);
	[[nodiscard]] bool _selection_has_built_in_shape() const;
	void _create_collision_shape();
	void _create_shapes_for(Entity *in_target, const ShapeRequest &in_request);
	void _add_static_body(MeshInstance3D *in_instance, const MeshShapeFit &in_fit);
	void _add_sibling_shapes(MeshInstance3D *in_instance, const MeshShapeFit &in_fit);
	// Records the owner and the gizmo of an entity that the pending action adds.
	void _record_added(Entity *in_added);
	void _commit_child(const String &in_action, Entity *in_child);

	void _create_outline_mesh();
	void _create_navigation_mesh();
	void _create_debug_tangents();

	void _unwrap_uv2();
	[[nodiscard]] String _get_unwrap_location_refusal(const String &in_path) const;
	void _add_uv2(const Ref<PrimitiveMesh> &in_mesh);
	void _unwrap_array_mesh(const Ref<ArrayMesh> &in_mesh);

	void _create_uv_lines(int in_layer);
	void _debug_uv_draw();

protected:
	void _notification(int in_what);

public:
	void edit(MeshInstance3D *in_mesh);
	MeshInstance3DEditor();
};

class MeshInstance3DEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(MeshInstance3DEditorPlugin, EditorPlugin);

	MeshInstance3DEditor *mesh_editor = nullptr;

public:
	virtual String get_plugin_name() const override { return "MeshInstance3D"; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;

	MeshInstance3DEditorPlugin();
};
