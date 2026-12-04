/**************************************************************************/
/*  label_spatial_gizmo_plugin.cpp                                             */

#include "label_spatial_gizmo_plugin.h"

#include "scene/spatial/label_spatial.h"

bool Label3DGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	return Object::cast_to<Label3D>(in_spatial) != nullptr;
}

String Label3DGizmoPlugin::get_gizmo_name() const {
	return "Label3D";
}

int Label3DGizmoPlugin::get_priority() const {
	return -1;
}

bool Label3DGizmoPlugin::can_be_hidden() const {
	return false;
}

void Label3DGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	Label3D *label = Object::cast_to<Label3D>(in_gizmo->get_entity_3d());

	in_gizmo->clear();

	Ref<TriangleMesh> tm = label->generate_triangle_mesh();
	if (tm.is_valid()) {
		in_gizmo->add_collision_triangles(tm);
	}
}
