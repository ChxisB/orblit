/**************************************************************************/
/*  sprite_base_spatial_gizmo_plugin.cpp                                       */

#include "sprite_base_spatial_gizmo_plugin.h"

#include "scene/spatial/sprite_spatial.h"

bool SpriteBase3DGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	return Object::cast_to<SpriteBase3D>(in_spatial) != nullptr;
}

String SpriteBase3DGizmoPlugin::get_gizmo_name() const {
	return "SpriteBase3D";
}

int SpriteBase3DGizmoPlugin::get_priority() const {
	return -1;
}

bool SpriteBase3DGizmoPlugin::can_be_hidden() const {
	return false;
}

void SpriteBase3DGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	SpriteBase3D *sprite_base = Object::cast_to<SpriteBase3D>(in_gizmo->get_entity_3d());

	in_gizmo->clear();

	Ref<TriangleMesh> tm = sprite_base->generate_triangle_mesh();
	if (tm.is_valid()) {
		in_gizmo->add_collision_triangles(tm);
	}
}
