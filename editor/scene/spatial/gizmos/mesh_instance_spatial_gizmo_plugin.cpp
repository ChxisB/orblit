/**************************************************************************/
/*  mesh_instance_spatial_gizmo_plugin.cpp                                     */

#include "mesh_instance_spatial_gizmo_plugin.h"

#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/physics/soft_body_spatial.h"

bool MeshInstance3DGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	return Object::cast_to<MeshInstance3D>(in_spatial) != nullptr && Object::cast_to<SoftBody3D>(in_spatial) == nullptr;
}

String MeshInstance3DGizmoPlugin::get_gizmo_name() const {
	return "MeshInstance3D";
}

int MeshInstance3DGizmoPlugin::get_priority() const {
	return -1;
}

bool MeshInstance3DGizmoPlugin::can_be_hidden() const {
	return false;
}

String MeshInstance3DGizmoPlugin::get_handle_name(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(in_gizmo->get_entity_3d());

	if (Object::cast_to<CapsuleMesh>(*mesh->get_mesh())) {
		return helper->capsule_get_handle_name(in_id_arg);
	}

	if (Object::cast_to<CylinderMesh>(*mesh->get_mesh())) {
		return helper->cone_frustum_get_handle_name(in_id_arg);
	}

	if (Object::cast_to<BoxMesh>(*mesh->get_mesh())) {
		return helper->box_get_handle_name(in_id_arg);
	}

	return "";
}

Variant MeshInstance3DGizmoPlugin::get_handle_value(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(in_gizmo->get_entity_3d());

	const Ref<CapsuleMesh> capsule_mesh = mesh->get_mesh();
	if (capsule_mesh.is_valid()) {
		return Vector2(capsule_mesh->get_radius(), capsule_mesh->get_height());
	}

	const Ref<CylinderMesh> cylinder_mesh = mesh->get_mesh();
	if (cylinder_mesh.is_valid()) {
		return Vector3(cylinder_mesh->get_top_radius(), cylinder_mesh->get_bottom_radius(), cylinder_mesh->get_height());
	}

	const Ref<BoxMesh> box_mesh = mesh->get_mesh();
	if (box_mesh.is_valid()) {
		return box_mesh->get_size();
	}

	return Variant();
}

void MeshInstance3DGizmoPlugin::begin_handle_action(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) {
	helper->initialize_handle_action(get_handle_value(in_gizmo, in_id_arg, in_secondary), in_gizmo->get_entity_3d()->get_global_transform());
}

void MeshInstance3DGizmoPlugin::set_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) {
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(in_gizmo->get_entity_3d());

	Vector3 segment[2];
	helper->get_segment(in_camera, in_point, segment);

	const Ref<CapsuleMesh> capsule_mesh = mesh->get_mesh();
	if (capsule_mesh.is_valid()) {
		real_t height, radius;
		Vector3 position;
		helper->capsule_set_handle(segment, in_id_arg, height, radius, position);
		capsule_mesh->set_height(height);
		capsule_mesh->set_radius(radius);
		mesh->set_global_position(position);
	}

	const Ref<CylinderMesh> cylinder_mesh = mesh->get_mesh();
	if (cylinder_mesh.is_valid()) {
		real_t height, radius_top, radius_bottom;
		Vector3 position;
		helper->cone_frustum_set_handle(segment, in_id_arg, height, radius_top, radius_bottom, position);
		cylinder_mesh->set_height(height);
		cylinder_mesh->set_top_radius(radius_top);
		cylinder_mesh->set_bottom_radius(radius_bottom);
		mesh->set_global_position(position);
	}

	const Ref<BoxMesh> box_mesh = mesh->get_mesh();
	if (box_mesh.is_valid()) {
		Vector3 box_size, position;
		helper->box_set_handle(segment, in_id_arg, box_size, position);
		box_mesh->set_size(box_size);
		mesh->set_global_position(position);
	}
}

void MeshInstance3DGizmoPlugin::commit_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel) {
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(in_gizmo->get_entity_3d());

	const Ref<CapsuleMesh> capsule_mesh = mesh->get_mesh();
	if (capsule_mesh.is_valid()) {
		helper->cylinder_commit_handle(in_id_arg, TTR("Change Capsule Mesh Radius"), TTR("Change Capsule Mesh Height"), in_cancel, mesh, *capsule_mesh, *capsule_mesh);
	}

	const Ref<CylinderMesh> cylinder_mesh = mesh->get_mesh();
	if (cylinder_mesh.is_valid()) {
		helper->cone_frustum_commit_handle(in_id_arg, TTR("Change Cylinder Mesh Radius"), TTR("Change Cylinder Mesh Height"), in_cancel, mesh, *cylinder_mesh, *cylinder_mesh, *cylinder_mesh);
	}

	const Ref<BoxMesh> box_mesh = mesh->get_mesh();
	if (box_mesh.is_valid()) {
		helper->box_commit_handle(TTR("Change Box Mesh Size"), in_cancel, mesh, *box_mesh);
	}
}

void MeshInstance3DGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(in_gizmo->get_entity_3d());

	in_gizmo->clear();

	Ref<Mesh> m = mesh->get_mesh();

	const Ref<Material> handles_material = get_material("handles");

	if (m.is_null()) {
		return; //none
	}

	Ref<TriangleMesh> tm;

	Ref<PlaneMesh> plane_mesh = mesh->get_mesh();
	if (plane_mesh.is_valid() && (plane_mesh->get_subdivide_depth() > 0 || plane_mesh->get_subdivide_width() > 0)) {
		// PlaneMesh subdiv makes gizmo redraw very slow due to TriangleMesh BVH calculation for every face.
		// For gizmo collision this is very much unnecessary since a PlaneMesh is always flat, 2 faces is enough.
		Ref<PlaneMesh> simple_plane_mesh;
		simple_plane_mesh.instantiate();
		simple_plane_mesh->set_orientation(plane_mesh->get_orientation());
		simple_plane_mesh->set_size(plane_mesh->get_size());
		simple_plane_mesh->set_center_offset(plane_mesh->get_center_offset());
		tm = simple_plane_mesh->generate_triangle_mesh();
	} else {
		tm = m->generate_triangle_mesh();
	}

	if (tm.is_valid()) {
		in_gizmo->add_collision_triangles(tm);
	}

	const Ref<CapsuleMesh> capsule_mesh = mesh->get_mesh();
	if (capsule_mesh.is_valid()) {
		const Vector<Vector3> handles = helper->capsule_get_handles(capsule_mesh->get_height(), capsule_mesh->get_radius());
		in_gizmo->add_handles(handles, handles_material);
	}

	const Ref<CylinderMesh> cylinder_mesh = mesh->get_mesh();
	if (cylinder_mesh.is_valid()) {
		const Vector<Vector3> handles = helper->cone_frustum_get_handles(cylinder_mesh->get_height(), cylinder_mesh->get_top_radius(), cylinder_mesh->get_bottom_radius());
		in_gizmo->add_handles(handles, handles_material);
	}

	const Ref<BoxMesh> box_mesh = mesh->get_mesh();
	if (box_mesh.is_valid()) {
		const Vector<Vector3> handles = helper->box_get_handles(box_mesh->get_size());
		in_gizmo->add_handles(handles, handles_material);
	}
}
