/**************************************************************************/
/*  gpu_particles_collision_spatial_gizmo_plugin.cpp                           */

#include "gpu_particles_collision_spatial_gizmo_plugin.h"

#include "core/math/geometry_spatial.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/gizmos/gizmo_spatial_helper.h"
#include "editor/settings/editor_settings.h"
#include "scene/spatial/gpu_particles_collision_spatial.h"

GPUParticlesCollision3DGizmoPlugin::GPUParticlesCollision3DGizmoPlugin() {
	helper.instantiate();

	Color gizmo_color_attractor = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/particle_attractor");
	create_material("shape_material_attractor", gizmo_color_attractor);
	gizmo_color_attractor.a = 0.15;
	create_material("shape_material_attractor_internal", gizmo_color_attractor);

	Color gizmo_color_collision = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/particle_collision");
	create_material("shape_material_collision", gizmo_color_collision);
	gizmo_color_collision.a = 0.15;
	create_material("shape_material_collision_internal", gizmo_color_collision);

	create_handle_material("handles");
}

bool GPUParticlesCollision3DGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	return (Object::cast_to<GPUParticlesCollision3D>(in_spatial) != nullptr) || (Object::cast_to<GPUParticlesAttractor3D>(in_spatial) != nullptr);
}

String GPUParticlesCollision3DGizmoPlugin::get_gizmo_name() const {
	return "GPUParticlesCollision3D";
}

int GPUParticlesCollision3DGizmoPlugin::get_priority() const {
	return -1;
}

String GPUParticlesCollision3DGizmoPlugin::get_handle_name(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	const Entity3D *cs = in_gizmo->get_entity_3d();

	if (Object::cast_to<GPUParticlesCollisionSphere3D>(cs) || Object::cast_to<GPUParticlesAttractorSphere3D>(cs)) {
		return "Radius";
	}

	if (Object::cast_to<GPUParticlesCollisionBox3D>(cs) || Object::cast_to<GPUParticlesAttractorBox3D>(cs) || Object::cast_to<GPUParticlesAttractorVectorField3D>(cs) || Object::cast_to<GPUParticlesCollisionSDF3D>(cs) || Object::cast_to<GPUParticlesCollisionHeightField3D>(cs)) {
		return helper->box_get_handle_name(in_id_arg);
	}

	return "";
}

Variant GPUParticlesCollision3DGizmoPlugin::get_handle_value(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	const Entity3D *cs = in_gizmo->get_entity_3d();

	if (Object::cast_to<GPUParticlesCollisionSphere3D>(cs) || Object::cast_to<GPUParticlesAttractorSphere3D>(cs)) {
		return in_gizmo->get_entity_3d()->call("get_radius");
	}

	if (Object::cast_to<GPUParticlesCollisionBox3D>(cs) || Object::cast_to<GPUParticlesAttractorBox3D>(cs) || Object::cast_to<GPUParticlesAttractorVectorField3D>(cs) || Object::cast_to<GPUParticlesCollisionSDF3D>(cs) || Object::cast_to<GPUParticlesCollisionHeightField3D>(cs)) {
		return Vector3(in_gizmo->get_entity_3d()->call("get_size"));
	}

	return Variant();
}

void GPUParticlesCollision3DGizmoPlugin::begin_handle_action(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) {
	helper->initialize_handle_action(get_handle_value(in_gizmo, in_id_arg, in_secondary), in_gizmo->get_entity_3d()->get_global_transform());
}

void GPUParticlesCollision3DGizmoPlugin::set_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) {
	Entity3D *sn = in_gizmo->get_entity_3d();

	Vector3 sg[2];
	helper->get_segment(in_camera, in_point, sg);

	if (Object::cast_to<GPUParticlesCollisionSphere3D>(sn) || Object::cast_to<GPUParticlesAttractorSphere3D>(sn)) {
		Vector3 ra, rb;
		Geometry3D::get_closest_points_between_segments(Vector3(), Vector3(4096, 0, 0), sg[0], sg[1], ra, rb);
		float d = ra.x;
		if (Entity3DEditor::get_singleton()->is_snap_enabled()) {
			d = Math::snapped(d, Entity3DEditor::get_singleton()->get_translate_snap());
		}

		if (d < 0.001) {
			d = 0.001;
		}

		sn->call("set_radius", d);
	}

	if (Object::cast_to<GPUParticlesCollisionBox3D>(sn) || Object::cast_to<GPUParticlesAttractorBox3D>(sn) || Object::cast_to<GPUParticlesAttractorVectorField3D>(sn) || Object::cast_to<GPUParticlesCollisionSDF3D>(sn) || Object::cast_to<GPUParticlesCollisionHeightField3D>(sn)) {
		Vector3 size = sn->call("get_size");
		Vector3 position;
		helper->box_set_handle(sg, in_id_arg, size, position);
		sn->call("set_size", size);
		sn->set_global_position(position);
	}
}

void GPUParticlesCollision3DGizmoPlugin::commit_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel) {
	Entity3D *sn = in_gizmo->get_entity_3d();

	if (Object::cast_to<GPUParticlesCollisionSphere3D>(sn) || Object::cast_to<GPUParticlesAttractorSphere3D>(sn)) {
		if (in_cancel) {
			sn->call("set_radius", in_restore);
			return;
		}

		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		ur->create_action(TTR("Change Radius"));
		ur->add_do_method(sn, "set_radius", sn->call("get_radius"));
		ur->add_undo_method(sn, "set_radius", in_restore);
		ur->commit_action();
	}

	if (Object::cast_to<GPUParticlesCollisionBox3D>(sn) || Object::cast_to<GPUParticlesAttractorBox3D>(sn) || Object::cast_to<GPUParticlesAttractorVectorField3D>(sn) || Object::cast_to<GPUParticlesCollisionSDF3D>(sn) || Object::cast_to<GPUParticlesCollisionHeightField3D>(sn)) {
		helper->box_commit_handle("Change Box Shape Size", in_cancel, sn);
	}
}

void GPUParticlesCollision3DGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	Entity3D *cs = in_gizmo->get_entity_3d();

	in_gizmo->clear();

	Ref<Material> material;
	Ref<Material> material_internal;
	if (Object::cast_to<GPUParticlesAttractor3D>(cs)) {
		material = get_material("shape_material_attractor", in_gizmo);
		material_internal = get_material("shape_material_attractor_internal", in_gizmo);
	} else {
		material = get_material("shape_material_collision", in_gizmo);
		material_internal = get_material("shape_material_collision_internal", in_gizmo);
	}

	const Ref<Material> handles_material = get_material("handles");

	if (Object::cast_to<GPUParticlesCollisionSphere3D>(cs) || Object::cast_to<GPUParticlesAttractorSphere3D>(cs)) {
		float radius = cs->call("get_radius");

#define PUSH_QUARTER(m_from_x, m_from_y, m_to_x, m_to_y, m_y) \
	points_ptrw[index++] = Vector3(m_from_x, m_y, m_from_y); \
	points_ptrw[index++] = Vector3(m_to_x, m_y, m_to_y); \
	points_ptrw[index++] = Vector3(m_from_x, m_y, -m_from_y); \
	points_ptrw[index++] = Vector3(m_to_x, m_y, -m_to_y); \
	points_ptrw[index++] = Vector3(-m_from_x, m_y, m_from_y); \
	points_ptrw[index++] = Vector3(-m_to_x, m_y, m_to_y); \
	points_ptrw[index++] = Vector3(-m_from_x, m_y, -m_from_y); \
	points_ptrw[index++] = Vector3(-m_to_x, m_y, -m_to_y);

#define PUSH_QUARTER_XY(m_from_x, m_from_y, m_to_x, m_to_y) \
	points_ptrw[index++] = Vector3(m_from_x, -m_from_y, 0); \
	points_ptrw[index++] = Vector3(m_to_x, -m_to_y, 0); \
	points_ptrw[index++] = Vector3(m_from_x, m_from_y, 0); \
	points_ptrw[index++] = Vector3(m_to_x, m_to_y, 0); \
	points_ptrw[index++] = Vector3(-m_from_x, -m_from_y, 0); \
	points_ptrw[index++] = Vector3(-m_to_x, -m_to_y, 0); \
	points_ptrw[index++] = Vector3(-m_from_x, m_from_y, 0); \
	points_ptrw[index++] = Vector3(-m_to_x, m_to_y, 0);

#define PUSH_QUARTER_YZ(m_from_x, m_from_y, m_to_x, m_to_y) \
	points_ptrw[index++] = Vector3(0, -m_from_y, m_from_x); \
	points_ptrw[index++] = Vector3(0, -m_to_y, m_to_x); \
	points_ptrw[index++] = Vector3(0, m_from_y, m_from_x); \
	points_ptrw[index++] = Vector3(0, m_to_y, m_to_x); \
	points_ptrw[index++] = Vector3(0, -m_from_y, -m_from_x); \
	points_ptrw[index++] = Vector3(0, -m_to_y, -m_to_x); \
	points_ptrw[index++] = Vector3(0, m_from_y, -m_from_x); \
	points_ptrw[index++] = Vector3(0, m_to_y, -m_to_x);

		// Number of points in an octant. So there will be 8 * points_in_octant points in total.
		// This corresponds to the smoothness of the circle.
		const uint32_t points_in_octant = 16;
		const real_t octant_angle = Math::PI / 4;
		const real_t inc = (Math::PI / (4 * points_in_octant));
		const real_t radius_squared = radius * radius;
		real_t r = 0;

		Vector<Vector3> points;
		points.resize(3 * 8 * points_in_octant * 2);
		Vector3 *points_ptrw = points.ptrw();

		uint32_t index = 0;
		float previous_x = radius;
		float previous_y = 0.f;

		for (uint32_t i = 0; i < points_in_octant; ++i) {
			r += inc;
			real_t x = Math::cos((i == points_in_octant - 1) ? octant_angle : r) * radius;
			real_t y = Math::sqrt(radius_squared - (x * x));

			PUSH_QUARTER(previous_x, previous_y, x, y, 0);
			PUSH_QUARTER(previous_y, previous_x, y, x, 0);

			PUSH_QUARTER_XY(previous_x, previous_y, x, y);
			PUSH_QUARTER_XY(previous_y, previous_x, y, x);

			PUSH_QUARTER_YZ(previous_x, previous_y, x, y);
			PUSH_QUARTER_YZ(previous_y, previous_x, y, x);

			previous_x = x;
			previous_y = y;
		}

		in_gizmo->add_lines(points, material);
		in_gizmo->add_collision_segments(points);
		Vector<Vector3> handles;
		handles.push_back(Vector3(r, 0, 0));
		in_gizmo->add_handles(handles, handles_material);

#undef PUSH_QUARTER
#undef PUSH_QUARTER_XY
#undef PUSH_QUARTER_YZ
	}

	if (Object::cast_to<GPUParticlesCollisionBox3D>(cs) || Object::cast_to<GPUParticlesAttractorBox3D>(cs) || Object::cast_to<GPUParticlesAttractorVectorField3D>(cs) || Object::cast_to<GPUParticlesCollisionSDF3D>(cs) || Object::cast_to<GPUParticlesCollisionHeightField3D>(cs)) {
		Vector<Vector3> lines;
		AABB aabb;
		aabb.size = cs->call("get_size").operator Vector3();
		aabb.position = aabb.size / -2;

		for (int i = 0; i < 12; i++) {
			Vector3 a, b;
			aabb.get_edge(i, a, b);
			lines.push_back(a);
			lines.push_back(b);
		}

		Vector<Vector3> handles = helper->box_get_handles(aabb.size);

		in_gizmo->add_lines(lines, material);
		in_gizmo->add_collision_segments(lines);
		in_gizmo->add_handles(handles, handles_material);

		GPUParticlesCollisionSDF3D *col_sdf = Object::cast_to<GPUParticlesCollisionSDF3D>(cs);
		if (col_sdf) {
			static const int subdivs[GPUParticlesCollisionSDF3D::RESOLUTION_MAX] = { 16, 32, 64, 128, 256, 512 };
			int subdiv = subdivs[col_sdf->get_resolution()];
			float cell_size = aabb.get_longest_axis_size() / subdiv;

			lines.clear();

			for (int i = 1; i < subdiv; i++) {
				for (int j = 0; j < 3; j++) {
					if (cell_size * i > aabb.size[j]) {
						continue;
					}

					int j_n1 = (j + 1) % 3;
					int j_n2 = (j + 2) % 3;

					for (int k = 0; k < 4; k++) {
						Vector3 from = aabb.position, to = aabb.position;
						from[j] += cell_size * i;
						to[j] += cell_size * i;

						if (k & 1) {
							to[j_n1] += aabb.size[j_n1];
						} else {
							to[j_n2] += aabb.size[j_n2];
						}

						if (k & 2) {
							from[j_n1] += aabb.size[j_n1];
							from[j_n2] += aabb.size[j_n2];
						}

						lines.push_back(from);
						lines.push_back(to);
					}
				}
			}

			in_gizmo->add_lines(lines, material_internal);
		}
	}
}
