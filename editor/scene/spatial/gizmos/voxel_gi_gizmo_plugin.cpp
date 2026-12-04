/**************************************************************************/
/*  voxel_gi_gizmo_plugin.cpp                                             */

#include "voxel_gi_gizmo_plugin.h"

#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/spatial/gizmos/gizmo_spatial_helper.h"
#include "editor/settings/editor_settings.h"
#include "scene/spatial/voxel_gi.h"

VoxelGIGizmoPlugin::VoxelGIGizmoPlugin() {
	helper.instantiate();

	Color gizmo_color = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/voxel_gi");

	create_material("voxel_gi_material", gizmo_color);

	// This gizmo draws a lot of lines. Use a low opacity to make it not too intrusive.
	gizmo_color.a = 0.02;
	create_material("voxel_gi_internal_material", gizmo_color);

	create_icon_material("voxel_gi_icon", EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("GizmoVoxelGI"), EditorStringName(EditorIcons)));
	create_handle_material("handles");
}

bool VoxelGIGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	return Object::cast_to<VoxelGI>(in_spatial) != nullptr;
}

String VoxelGIGizmoPlugin::get_gizmo_name() const {
	return "VoxelGI";
}

int VoxelGIGizmoPlugin::get_priority() const {
	return -1;
}

String VoxelGIGizmoPlugin::get_handle_name(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	return helper->box_get_handle_name(in_id_arg);
}

Variant VoxelGIGizmoPlugin::get_handle_value(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	VoxelGI *probe = Object::cast_to<VoxelGI>(in_gizmo->get_entity_3d());
	return probe->get_size();
}

void VoxelGIGizmoPlugin::begin_handle_action(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) {
	helper->initialize_handle_action(get_handle_value(in_gizmo, in_id_arg, in_secondary), in_gizmo->get_entity_3d()->get_global_transform());
}

void VoxelGIGizmoPlugin::set_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) {
	VoxelGI *probe = Object::cast_to<VoxelGI>(in_gizmo->get_entity_3d());

	Vector3 sg[2];
	helper->get_segment(in_camera, in_point, sg);

	Vector3 size = probe->get_size();
	Vector3 position;
	helper->box_set_handle(sg, in_id_arg, size, position);
	probe->set_size(size);
	probe->set_global_position(position);
}

void VoxelGIGizmoPlugin::commit_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel) {
	helper->box_commit_handle(TTR("Change Probe Size"), in_cancel, in_gizmo->get_entity_3d());
}

void VoxelGIGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	in_gizmo->clear();

	if (in_gizmo->is_selected()) {
		VoxelGI *probe = Object::cast_to<VoxelGI>(in_gizmo->get_entity_3d());
		Ref<Material> material = get_material("voxel_gi_material", in_gizmo);
		Ref<Material> material_internal = get_material("voxel_gi_internal_material", in_gizmo);

		Vector<Vector3> lines;
		Vector3 size = probe->get_size();

		static const int subdivs[VoxelGI::SUBDIV_MAX] = { 64, 128, 256, 512 };

		AABB aabb = AABB(-size / 2, size);
		int subdiv = subdivs[probe->get_subdiv()];
		float cell_size = aabb.get_longest_axis_size() / subdiv;

		for (int i = 0; i < 12; i++) {
			Vector3 a, b;
			aabb.get_edge(i, a, b);
			lines.push_back(a);
			lines.push_back(b);
		}

		in_gizmo->add_lines(lines, material);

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

		Vector<Vector3> handles = helper->box_get_handles(probe->get_size());

		in_gizmo->add_handles(handles, get_material("handles"));
	}

	Ref<Material> icon = get_material("voxel_gi_icon", in_gizmo);
	in_gizmo->add_unscaled_billboard(icon, 0.05);
}
