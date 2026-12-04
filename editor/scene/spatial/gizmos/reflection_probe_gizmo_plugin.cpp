/**************************************************************************/
/*  reflection_probe_gizmo_plugin.cpp                                     */

#include "reflection_probe_gizmo_plugin.h"

#include "core/math/geometry_spatial.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/gizmos/gizmo_spatial_helper.h"
#include "editor/settings/editor_settings.h"
#include "scene/spatial/reflection_probe.h"

ReflectionProbeGizmoPlugin::ReflectionProbeGizmoPlugin() {
	helper.instantiate();
	Color gizmo_color = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/reflection_probe");

	create_material("reflection_probe_material", gizmo_color);

	gizmo_color.a = 0.5;
	create_material("reflection_internal_material", gizmo_color);

	create_icon_material("reflection_probe_icon", EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("GizmoReflectionProbe"), EditorStringName(EditorIcons)));
	create_handle_material("handles");
}

bool ReflectionProbeGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	return Object::cast_to<ReflectionProbe>(in_spatial) != nullptr;
}

String ReflectionProbeGizmoPlugin::get_gizmo_name() const {
	return "ReflectionProbe";
}

int ReflectionProbeGizmoPlugin::get_priority() const {
	return -1;
}

String ReflectionProbeGizmoPlugin::get_handle_name(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	if (in_id_arg < 6) {
		return helper->box_get_handle_name(in_id_arg);
	}
	switch (in_id_arg) {
		case 6:
			return "Origin X";
		case 7:
			return "Origin Y";
		case 8:
			return "Origin Z";
	}
	return "";
}

Variant ReflectionProbeGizmoPlugin::get_handle_value(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	ReflectionProbe *probe = Object::cast_to<ReflectionProbe>(in_gizmo->get_entity_3d());
	return AABB(probe->get_origin_offset(), probe->get_size());
}

void ReflectionProbeGizmoPlugin::begin_handle_action(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) {
	// The initial value is only used for resizing the box, so we only need AABB size.
	AABB aabb = get_handle_value(in_gizmo, in_id_arg, in_secondary);
	helper->initialize_handle_action(aabb.size, in_gizmo->get_entity_3d()->get_global_transform());
}

void ReflectionProbeGizmoPlugin::set_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) {
	ReflectionProbe *probe = Object::cast_to<ReflectionProbe>(in_gizmo->get_entity_3d());

	Vector3 sg[2];
	helper->get_segment(in_camera, in_point, sg);

	if (in_id_arg < 6) {
		Vector3 size = probe->get_size();
		Vector3 position;
		helper->box_set_handle(sg, in_id_arg, size, position);
		probe->set_size(size);
		probe->set_global_position(position);
	} else {
		in_id_arg -= 6;

		Vector3 origin = probe->get_origin_offset();
		origin[in_id_arg] = 0;

		Vector3 axis;
		axis[in_id_arg] = 1.0;

		Vector3 ra, rb;
		Geometry3D::get_closest_points_between_segments(origin - axis * 16384, origin + axis * 16384, sg[0], sg[1], ra, rb);
		// Adjust the actual position to account for the gizmo handle position
		float d = ra[in_id_arg] + 0.25;
		if (Entity3DEditor::get_singleton()->is_snap_enabled()) {
			d = Math::snapped(d, Entity3DEditor::get_singleton()->get_translate_snap());
		}

		origin[in_id_arg] = d;
		probe->set_origin_offset(origin);
	}
}

void ReflectionProbeGizmoPlugin::commit_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel) {
	ReflectionProbe *probe = Object::cast_to<ReflectionProbe>(in_gizmo->get_entity_3d());

	if (in_id_arg < 6) {
		helper->box_commit_handle(TTR("Change Probe Size"), in_cancel, probe);
		return;
	}

	AABB restore = in_restore;

	if (in_cancel) {
		probe->set_origin_offset(restore.position);
		probe->set_size(restore.size);
		return;
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Change Probe Origin Offset"));
	ur->add_do_method(probe, "set_origin_offset", probe->get_origin_offset());
	ur->add_undo_method(probe, "set_origin_offset", restore.position);
	ur->commit_action();
}

void ReflectionProbeGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	in_gizmo->clear();

	if (in_gizmo->is_selected()) {
		ReflectionProbe *probe = Object::cast_to<ReflectionProbe>(in_gizmo->get_entity_3d());
		Vector<Vector3> lines;
		Vector<Vector3> internal_lines;
		Vector3 size = probe->get_size();

		AABB aabb;
		aabb.position = -size / 2;
		aabb.size = size;

		AABB blend_aabb;
		for (int i = 0; i < 3; i++) {
			blend_aabb.position[i] = aabb.position[i] + probe->get_blend_distance();
			blend_aabb.size[i] = aabb.size[i] - probe->get_blend_distance() * 2.0;
			if (blend_aabb.size[i] < blend_aabb.position[i]) {
				blend_aabb.position[i] = aabb.position[i] + aabb.size[i] / 2.0;
				blend_aabb.size[i] = 0.0;
			}
		}

		if (probe->get_blend_distance() != 0.0) {
			for (int i = 0; i < 12; i++) {
				Vector3 a;
				Vector3 b;
				blend_aabb.get_edge(i, a, b);
				lines.push_back(a);
				lines.push_back(b);
			}

			for (int i = 0; i < 8; i++) {
				Vector3 ep = aabb.get_endpoint(i);
				internal_lines.push_back(blend_aabb.get_endpoint(i));
				internal_lines.push_back(ep);
			}
		}

		Vector<Vector3> handles = helper->box_get_handles(probe->get_size());

		if (probe->get_origin_offset() != Vector3(0.0, 0.0, 0.0)) {
			for (int i = 0; i < 3; i++) {
				Vector3 orig_handle = probe->get_origin_offset();
				orig_handle[i] -= 0.25;
				lines.push_back(orig_handle);

				orig_handle[i] += 0.5;
				lines.push_back(orig_handle);
			}
		}

		Ref<Material> material = get_material("reflection_probe_material", in_gizmo);
		Ref<Material> material_internal = get_material("reflection_internal_material", in_gizmo);

		in_gizmo->add_lines(lines, material);
		in_gizmo->add_lines(internal_lines, material_internal);

		in_gizmo->add_handles(handles, get_material("handles"));
	}

	Ref<Material> icon = get_material("reflection_probe_icon", in_gizmo);
	in_gizmo->add_unscaled_billboard(icon, 0.05);
}
