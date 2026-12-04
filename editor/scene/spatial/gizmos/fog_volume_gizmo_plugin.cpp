/**************************************************************************/
/*  fog_volume_gizmo_plugin.cpp                                           */

#include "fog_volume_gizmo_plugin.h"

#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/spatial/gizmos/gizmo_spatial_helper.h"
#include "editor/settings/editor_settings.h"
#include "scene/spatial/fog_volume.h"

FogVolumeGizmoPlugin::FogVolumeGizmoPlugin() {
	helper.instantiate();
	Color gizmo_color = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/fog_volume");
	create_material("shape_material", gizmo_color);
	gizmo_color.a = 0.15;
	create_material("shape_material_internal", gizmo_color);

	create_icon_material("fog_volume_icon", EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("GizmoFogVolume"), EditorStringName(EditorIcons)));

	create_handle_material("handles");
}

bool FogVolumeGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	return (Object::cast_to<FogVolume>(in_spatial) != nullptr);
}

String FogVolumeGizmoPlugin::get_gizmo_name() const {
	return "FogVolume";
}

int FogVolumeGizmoPlugin::get_priority() const {
	return -1;
}

String FogVolumeGizmoPlugin::get_handle_name(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	return helper->box_get_handle_name(in_id_arg);
}

Variant FogVolumeGizmoPlugin::get_handle_value(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) const {
	return Vector3(in_gizmo->get_entity_3d()->call("get_size"));
}

void FogVolumeGizmoPlugin::begin_handle_action(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary) {
	helper->initialize_handle_action(get_handle_value(in_gizmo, in_id_arg, in_secondary), in_gizmo->get_entity_3d()->get_global_transform());
}

void FogVolumeGizmoPlugin::set_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, Camera3D *in_camera, const Point2 &in_point) {
	FogVolume *fog_volume = Object::cast_to<FogVolume>(in_gizmo->get_entity_3d());
	Vector3 size = fog_volume->get_size();

	Vector3 sg[2];
	helper->get_segment(in_camera, in_point, sg);

	Vector3 position;
	helper->box_set_handle(sg, in_id_arg, size, position);
	fog_volume->set_size(size);
	fog_volume->set_global_position(position);
}

void FogVolumeGizmoPlugin::commit_handle(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, bool in_secondary, const Variant &in_restore, bool in_cancel) {
	helper->box_commit_handle(TTR("Change FogVolume Size"), in_cancel, in_gizmo->get_entity_3d());
}

void FogVolumeGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	FogVolume *fog_volume = Object::cast_to<FogVolume>(in_gizmo->get_entity_3d());

	in_gizmo->clear();

	if (fog_volume->get_shape() != RenderingSystemEnums::FOG_VOLUME_SHAPE_WORLD) {
		const Ref<Material> material =
				get_material("shape_material", in_gizmo);
		const Ref<Material> material_internal =
				get_material("shape_material_internal", in_gizmo);

		Ref<Material> handles_material = get_material("handles");

		Vector<Vector3> lines;
		AABB aabb;
		aabb.size = fog_volume->get_size();
		aabb.position = aabb.size / -2;

		for (int i = 0; i < 12; i++) {
			Vector3 a, b;
			aabb.get_edge(i, a, b);
			lines.push_back(a);
			lines.push_back(b);
		}

		Vector<Vector3> handles = helper->box_get_handles(fog_volume->get_size());

		in_gizmo->add_lines(lines, material);
		in_gizmo->add_collision_segments(lines);
		const Ref<Material> icon = get_material("fog_volume_icon", in_gizmo);
		in_gizmo->add_unscaled_billboard(icon, 0.05);
		in_gizmo->add_handles(handles, handles_material);
	}
}
