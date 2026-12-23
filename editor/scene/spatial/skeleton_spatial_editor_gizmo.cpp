/**************************************************************************/
/*  skeleton_spatial_editor_gizmo.cpp                                     */

#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/skeleton_gizmo_math.h"
#include "editor/scene/spatial/skeleton_spatial_editor_plugin.h"
#include "editor/scene/spatial/skeleton_spatial_editor_shaders.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/surface_tool.h"
#include "scene/ui/tree.h"

using namespace SkeletonGizmoMath;

Skeleton3DGizmoPlugin::SelectionMaterials Skeleton3DGizmoPlugin::selection_materials;

Skeleton3DGizmoPlugin::Skeleton3DGizmoPlugin() {
	Ref<StandardMaterial3D> &unselected = selection_materials.unselected_mat;
	unselected.instantiate();
	unselected->set_shading_mode(StandardMaterial3D::SHADING_MODE_UNSHADED);
	unselected->set_transparency(StandardMaterial3D::TRANSPARENCY_ALPHA);
	unselected->set_flag(StandardMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	unselected->set_flag(StandardMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
	unselected->set_flag(StandardMaterial3D::FLAG_DISABLE_FOG, true);

	selection_materials.selected_mat.instantiate();
	Ref<Shader> selected_sh = Ref<Shader>(heap_new(Shader));
	selected_sh->set_code(SKELETON_BONE_SHADER);
	selection_materials.selected_mat->set_shader(selected_sh);
}

Skeleton3DGizmoPlugin::~Skeleton3DGizmoPlugin() {
	selection_materials.unselected_mat.unref();
	selection_materials.selected_mat.unref();
}

bool Skeleton3DGizmoPlugin::has_gizmo(Entity3D *in_spatial) {
	return Object::cast_to<Skeleton3D>(in_spatial) != nullptr;
}

String Skeleton3DGizmoPlugin::get_gizmo_name() const {
	return "Skeleton3D";
}

int Skeleton3DGizmoPlugin::get_priority() const {
	return -1;
}

int Skeleton3DGizmoPlugin::subgizmos_intersect_ray(const EditorEntity3DGizmo *in_gizmo, Camera3D *in_camera, const Vector2 &in_point) const {
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_gizmo->get_entity_3d());
	RETURN_VALUE_IF_NULL(skeleton, -1);

	Skeleton3DEditor *se = Skeleton3DEditor::get_singleton();
	if (!se || !se->is_edit_mode()) {
		return -1;
	}

	// A click on a joint selects its bone. A click on nothing clears the selection.
	const int closest_idx = skeleton_intersect_ray(skeleton, in_camera, in_point);
	if (closest_idx < 0) {
		se->select_bone(-1);
		return -1;
	}
	se->select_bone(closest_idx);
	se->update_bone_original();
	return closest_idx;
}

int Skeleton3DGizmoPlugin::skeleton_intersect_ray(const Skeleton3D *in_skeleton, Camera3D *in_camera, const Vector2 &in_point) {
	const Vector3 ray_from = in_camera->get_global_transform().origin;
	const Transform3D skeleton_transform = in_skeleton->get_global_transform();

	// Where each joint is on the screen, and how far it is from the camera.
	Vector<Vector2> screen;
	Vector<real_t> distance;
	for (int i = 0; i < in_skeleton->get_bone_count(); i++) {
		const Vector3 joint_position = skeleton_transform.xform(in_skeleton->get_bone_global_pose(i).origin);
		screen.push_back(in_camera->unproject_position(joint_position));
		distance.push_back(ray_from.distance_to(joint_position));
	}
	return find_closest_joint(screen, distance, in_point, 8 * EDSCALE);
}

Transform3D Skeleton3DGizmoPlugin::get_subgizmo_transform(const EditorEntity3DGizmo *in_gizmo, int in_id_arg) const {
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_gizmo->get_entity_3d());
	RETURN_VALUE_IF_NULL(skeleton, Transform3D());

	return skeleton->get_bone_global_pose(in_id_arg);
}

void Skeleton3DGizmoPlugin::set_subgizmo_transform(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, Transform3D in_transform) {
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_gizmo->get_entity_3d());
	RETURN_IF_NULL(skeleton);

	// The gizmo moves the bone in global space. The pose is local to the parent.
	const int parent_idx = skeleton->get_bone_parent(in_id_arg);
	const Transform3D parent_global = parent_idx >= 0 ? skeleton->get_bone_global_pose(parent_idx) : Transform3D();
	const Transform3D pose = get_local_pose(parent_global, skeleton->get_bone_pose(in_id_arg).origin, skeleton->get_bone_global_pose(in_id_arg).origin, in_transform);

	skeleton->set_bone_pose_position(in_id_arg, pose.origin);
	skeleton->set_bone_pose_rotation(in_id_arg, pose.basis.get_rotation_quaternion());
	skeleton->set_bone_pose_scale(in_id_arg, pose.basis.get_scale());
}

void Skeleton3DGizmoPlugin::commit_subgizmos(const EditorEntity3DGizmo *in_gizmo, const Vector<int> &in_ids, const Vector<Transform3D> &in_restore, bool in_cancel) {
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_gizmo->get_entity_3d());
	RETURN_IF_NULL(skeleton);

	Skeleton3DEditor *se = Skeleton3DEditor::get_singleton();
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Set Bone Transform"));

	// One part of the pose: the property that is changed, how to read it now, and the value it had when the drag began.
	struct PoseChannel {
		const char *method;
		Variant (*current)(const Skeleton3D *, int);
		Variant original;
		bool used;
	};
	const Entity3DEditor::ToolMode tool_mode = Entity3DEditor::get_singleton()->get_tool_mode();
	const PoseChannel channels[] = {
		{ "set_bone_pose_position", [](const Skeleton3D *s, int id) -> Variant { return s->get_bone_pose_position(id); }, se->get_bone_original_position(), tool_mode == Entity3DEditor::TOOL_MODE_MOVE || tool_mode == Entity3DEditor::TOOL_MODE_TRANSFORM },
		{ "set_bone_pose_rotation", [](const Skeleton3D *s, int id) -> Variant { return s->get_bone_pose_rotation(id); }, se->get_bone_original_rotation(), tool_mode == Entity3DEditor::TOOL_MODE_ROTATE || tool_mode == Entity3DEditor::TOOL_MODE_TRANSFORM },
		{ "set_bone_pose_scale", [](const Skeleton3D *s, int id) -> Variant { return s->get_bone_pose_scale(id); }, se->get_bone_original_scale(), tool_mode == Entity3DEditor::TOOL_MODE_SCALE || tool_mode == Entity3DEditor::TOOL_MODE_TRANSFORM },
	};

	if (in_cancel) {
		// A cancel puts the original pose back at once, and undo goes back to the pose of the drag.
		for (const int id : in_ids) {
			for (const PoseChannel &channel : channels) {
				ur->add_do_method(skeleton, channel.method, id, channel.original);
			}
			for (const PoseChannel &channel : channels) {
				ur->add_undo_method(skeleton, channel.method, id, channel.current(skeleton, id));
			}
		}
	} else {
		// A commit keeps the pose of the drag, and undo goes back to the original. Only the parts
		// that the tool changes are recorded.
		for (const PoseChannel &channel : channels) {
			if (!channel.used) {
				continue;
			}
			for (const int id : in_ids) {
				ur->add_do_method(skeleton, channel.method, id, channel.current(skeleton, id));
				ur->add_undo_method(skeleton, channel.method, id, channel.original);
			}
		}
	}

	ur->add_do_method(se, "update_joint_tree");
	ur->add_undo_method(se, "update_joint_tree");

	ur->commit_action();
}

void Skeleton3DGizmoPlugin::redraw(EditorEntity3DGizmo *in_gizmo) {
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_gizmo->get_entity_3d());
	in_gizmo->clear();

	if (!skeleton->get_bone_count()) {
		return;
	}

	Skeleton3DEditor *se = Skeleton3DEditor::get_singleton();
	const int selected = se ? se->get_selected_bone() : -1;

	Ref<ArrayMesh> mesh = get_bones_mesh(skeleton, selected, in_gizmo->is_selected());
	in_gizmo->add_mesh(mesh, Ref<Material>(), Transform3D(), skeleton->register_skin(skeleton->create_skin_from_rest_transforms()));
}

Ref<ArrayMesh> Skeleton3DGizmoPlugin::get_bones_mesh(Skeleton3D *in_skeleton, int in_selected, bool in_is_selected) {
	const Color bone_color = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/skeleton");
	const Color selected_bone_color = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_colors/selected_bone");
	const real_t bone_axis_length = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_settings/bone_axis_length");
	const int bone_shape = GET_EDITOR_SETTING("editors/spatial_gizmos/gizmo_settings/bone_shape");

	// A color slot of the lines is a color of the settings or the axis colors of the theme.
	Entity3DEditor *editor = Entity3DEditor::get_singleton();
	const Color slot_colors[] = {
		bone_color,
		selected_bone_color,
		editor->get_theme_color(CACHED_NAME("axis_x_color"), EditorStringName(Editor)),
		editor->get_theme_color(CACHED_NAME("axis_y_color"), EditorStringName(Editor)),
		editor->get_theme_color(CACHED_NAME("axis_z_color"), EditorStringName(Editor)),
	};

	Ref<SurfaceTool> surface_tool(heap_new(SurfaceTool));
	surface_tool->begin(Mesh::PRIMITIVE_LINES);
	if (in_is_selected) {
		surface_tool->set_material(selection_materials.selected_mat);
	} else {
		selection_materials.unselected_mat->set_albedo(bone_color);
		surface_tool->set_material(selection_materials.unselected_mat);
	}

	// Each bone's rest pose and its children, as the pure math needs them.
	Vector<BoneRest> rests;
	for (int i = 0; i < in_skeleton->get_bone_count(); i++) {
		BoneRest rest;
		rest.global_rest = in_skeleton->get_bone_global_rest(i);
		rest.children = in_skeleton->get_bone_children(i);
		rests.push_back(rest);
	}

	// Every vertex is moved by one bone with the full weight.
	const Vector<float> weights = { 1, 0, 0, 0 };
	Vector<int> bones = { 0, 0, 0, 0 };
	for (const Vertex &vertex : build_bone_lines(rests, in_skeleton->get_parentless_bones(), in_selected, bone_shape, bone_axis_length)) {
		bones.write[0] = vertex.bone;
		surface_tool->set_color(slot_colors[vertex.color]);
		surface_tool->set_bones(bones);
		surface_tool->set_weights(weights);
		surface_tool->add_vertex(vertex.position);
	}

	return surface_tool->commit();
}
