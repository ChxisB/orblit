/**************************************************************************/
/*  geometry_instance_spatial_gizmo_plugin.cpp                                 */

#include "geometry_instance_spatial_gizmo_plugin.h"

#include "editor/settings/editor_settings.h"
#include "scene/spatial/visual_instance_spatial.h"

bool GeometryInstance3DGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	return Object::cast_to<GeometryInstance3D>(in_spatial) != nullptr;
}

String GeometryInstance3DGizmoPlugin::get_gizmo_name() const {
	return "MeshInstance3DCustomAABB";
}

int GeometryInstance3DGizmoPlugin::get_priority() const {
	return -1;
}

void GeometryInstance3DGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	GeometryInstance3D *geometry = Object::cast_to<GeometryInstance3D>(in_gizmo->get_entity_3d());

	in_gizmo->clear();

	if (in_gizmo->is_selected()) {
		AABB aabb = geometry->get_custom_aabb();

		Vector<Vector3> lines;
		for (int i = 0; i < 12; i++) {
			Vector3 a;
			Vector3 b;
			aabb.get_edge(i, a, b);

			lines.push_back(a);
			lines.push_back(b);
		}

		Ref<StandardMaterial3D> mat = heap_new(StandardMaterial3D);
		mat->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
		mat->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);
		const Color selection_box_color = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/aabb");
		mat->set_albedo(selection_box_color);
		mat->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
		in_gizmo->add_lines(lines, mat);
	}
}
