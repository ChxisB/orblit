/**************************************************************************/
/*  path_spatial_gizmo_plugin.cpp                                         */

#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/path_spatial_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/curve.h"
#include "scene/stage/stage.h"
#include "scene/ui/button.h"

Path3DGizmoPlugin::Path3DGizmoPlugin() {
	const Color path_color = Stage::get_singleton()->get_debug_paths_color();
	const Color tilt_color = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/path_tilt");

	create_material("path_material", path_color);
	create_material("path_thin_material", Color(0.6, 0.6, 0.6));
	create_material("path_tilt_material", tilt_color);

	const Ref<Theme> theme = EditorNode::get_singleton()->get_editor_theme();
	const Ref<Texture2D> point_icon = theme->get_icon(CACHED_NAME("EditorPathSmoothHandle"), EditorStringName(EditorIcons));
	for (const char *material_name : { "handles", "first_pt_handle", "last_pt_handle", "closed_pt_handle", "selected_pt_handle" }) {
		create_handle_material(material_name, false, point_icon);
	}
	create_handle_material("sec_handles", false, theme->get_icon(CACHED_NAME("EditorCurveHandle"), EditorStringName(EditorIcons)));
}

Ref<EditorEntity3DGizmo> Path3DGizmoPlugin::create_gizmo(Entity3D *p_spatial) {
	Ref<Path3DGizmo> gizmo;
	Path3D *path = Object::cast_to<Path3D>(p_spatial);
	if (path) {
		gizmo.instantiate(path);
	}
	return gizmo;
}

bool Path3DGizmoPlugin::has_gizmo(Entity3D *p_spatial) {
	return Object::cast_to<Path3D>(p_spatial) != nullptr;
}

String Path3DGizmoPlugin::get_gizmo_name() const {
	return "Path3D";
}

int Path3DGizmoPlugin::get_priority() const {
	return -1;
}

int Path3DGizmoPlugin::subgizmos_intersect_ray(const EditorEntity3DGizmo *p_gizmo, Camera3D *p_camera, const Vector2 &p_point) const {
	const Path3D *path = Object::cast_to<Path3D>(p_gizmo->get_entity_3d());
	RETURN_VALUE_IF_NULL(path, -1);
	const Ref<Curve3D> curve = path->get_curve();
	RETURN_VALUE_IF(curve.is_null(), -1);

	int found = -1;
	if (Path3DEditorPlugin::singleton->_is_mode(Path3DEditorPlugin::MODE_EDIT)) {
		for (int i = 0; i < curve->get_point_count() && found < 0; i++) {
			const Vector3 at = path->get_global_transform().xform(curve->get_point_position(i));
			if (p_camera->unproject_position(at).distance_to(p_point) < 20) {
				found = i;
			}
		}
	}
	if (Path3DEditorPlugin::singleton) {
		Path3DEditorPlugin::singleton->update_handles();
	}
	return found;
}

static bool path_spatial_is_inside(const Vector<Plane> &p_frustum, const Vector3 &p_at) {
	for (const Plane &side : p_frustum) {
		if (side.distance_to(p_at) > 0) {
			return false;
		}
	}
	return true;
}

Vector<int> Path3DGizmoPlugin::subgizmos_intersect_frustum(const EditorEntity3DGizmo *p_gizmo, const Camera3D *p_camera, const Vector<Plane> &p_frustum) const {
	Vector<int> inside;
	const Path3D *path = Object::cast_to<Path3D>(p_gizmo->get_entity_3d());
	RETURN_VALUE_IF_NULL(path, inside);
	const Ref<Curve3D> curve = path->get_curve();
	RETURN_VALUE_IF(curve.is_null(), inside);

	if (Path3DEditorPlugin::singleton->_is_mode(Path3DEditorPlugin::MODE_EDIT)) {
		for (int i = 0; i < curve->get_point_count(); i++) {
			if (path_spatial_is_inside(p_frustum, path->get_global_transform().xform(curve->get_point_position(i)))) {
				inside.push_back(i);
			}
		}
	}
	if (Path3DEditorPlugin::singleton) {
		Path3DEditorPlugin::singleton->update_handles();
	}
	return inside;
}

Transform3D Path3DGizmoPlugin::get_subgizmo_transform(const EditorEntity3DGizmo *p_gizmo, int p_id) const {
	const Path3D *path = Object::cast_to<Path3D>(p_gizmo->get_entity_3d());
	RETURN_VALUE_IF_NULL(path, Transform3D());
	const Ref<Curve3D> curve = path->get_curve();
	RETURN_VALUE_IF(curve.is_null(), Transform3D());
	RETURN_VALUE_IF_BAD_INDEX(p_id, curve->get_point_count(), Transform3D());

	const Basis basis = transformation_locked_basis.has(p_id) ? transformation_locked_basis[p_id] : curve->get_point_baked_posture(p_id, true);
	return Transform3D(basis, curve->get_point_position(p_id));
}

void Path3DGizmoPlugin::set_subgizmo_transform(const EditorEntity3DGizmo *p_gizmo, int p_id, Transform3D p_transform) {
	const Path3D *path = Object::cast_to<Path3D>(p_gizmo->get_entity_3d());
	RETURN_IF_NULL(path);
	const Ref<Curve3D> curve = path->get_curve();
	RETURN_IF(curve.is_null());
	RETURN_IF_BAD_INDEX(p_id, curve->get_point_count());

	if (!transformation_locked_basis.has(p_id)) {
		transformation_locked_basis[p_id] = Basis(curve->get_point_baked_posture(p_id, true));
	}
	curve->set_point_position(p_id, p_transform.origin);
}

void Path3DGizmoPlugin::commit_subgizmos(const EditorEntity3DGizmo *p_gizmo, const Vector<int> &p_ids, const Vector<Transform3D> &p_restore, bool p_cancel) {
	const Path3D *path = Object::cast_to<Path3D>(p_gizmo->get_entity_3d());
	RETURN_IF_NULL(path);
	const Ref<Curve3D> curve = path->get_curve();
	RETURN_IF(curve.is_null());

	transformation_locked_basis.clear();

	if (p_cancel) {
		for (int i = 0; i < p_ids.size(); i++) {
			curve->set_point_position(p_ids[i], p_restore[i].origin);
		}
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Set Curve Point Position"));
	for (int i = 0; i < p_ids.size(); i++) {
		undo_redo->add_do_method(curve.ptr(), "set_point_position", p_ids[i], curve->get_point_position(p_ids[i]));
		undo_redo->add_undo_method(curve.ptr(), "set_point_position", p_ids[i], p_restore[i].origin);
	}
	undo_redo->commit_action();
}
