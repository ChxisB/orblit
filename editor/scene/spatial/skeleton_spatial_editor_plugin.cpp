/**************************************************************************/
/*  skeleton_spatial_editor_plugin.cpp                                    */

#include "skeleton_spatial_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/skeleton_spatial_editor_shaders.h"
#include "scene/stage/stage.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/tree.h"

Skeleton3DEditor *Skeleton3DEditor::singleton = nullptr;

void Skeleton3DEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("update_all"), &Skeleton3DEditor::update_all);
	ClassRegistry::bind_method(D_METHOD("update_joint_tree"), &Skeleton3DEditor::update_joint_tree);
}

void Skeleton3DEditor::set_keyable(const bool in_keyable) {
	keyable = in_keyable;
	animation_hb->set_visible(in_keyable);
}

void Skeleton3DEditor::set_bone_options_enabled(const bool in_bone_options_enabled) {
	PopupMenu *popup = skeleton_options->get_popup();
	for (const SkeletonOption option : { SKELETON_OPTION_RESET_SELECTED_POSES, SKELETON_OPTION_RESET_SELECTED_POSES_AND_SKIN_SCALES, SKELETON_OPTION_SELECTED_POSES_TO_RESTS }) {
		popup->set_item_disabled(option, !in_bone_options_enabled);
	}
}

// The key masks are kept in the inspector plugin, so they survive a new editor.
void Skeleton3DEditor::_loc_toggled(bool in_toggled_on) {
	if (editor_plugin) {
		editor_plugin->loc_pressed = in_toggled_on;
	}
}

void Skeleton3DEditor::_rot_toggled(bool in_toggled_on) {
	if (editor_plugin) {
		editor_plugin->rot_pressed = in_toggled_on;
	}
}

void Skeleton3DEditor::_scl_toggled(bool in_toggled_on) {
	if (editor_plugin) {
		editor_plugin->scl_pressed = in_toggled_on;
	}
}

void Skeleton3DEditor::_connect_signals() {
	joint_tree->connect(SCENE_NAME(item_selected), member_callable(this, &Skeleton3DEditor::_joint_tree_selection_changed));
	joint_tree->connect("item_mouse_selected", member_callable(this, &Skeleton3DEditor::_joint_tree_rmb_select));
	joint_tree->connect("button_clicked", member_callable(this, &Skeleton3DEditor::_joint_tree_button_clicked));

	for (const auto &link : _get_skeleton_links()) {
		skeleton->connect(link.first, link.second);
	}
	get_stage()->connect("entity_removed", member_callable(this, &Skeleton3DEditor::_node_removed));
}

std::array<std::pair<StringName, Callable>, 4> Skeleton3DEditor::_get_skeleton_links() {
	return { {
			{ SCENE_NAME(pose_updated), member_callable(this, &Skeleton3DEditor::_draw_gizmo) },
			{ SCENE_NAME(pose_updated), member_callable(this, &Skeleton3DEditor::_update_properties) },
			{ SCENE_NAME(bone_enabled_changed), member_callable(this, &Skeleton3DEditor::_bone_enabled_changed) },
			{ SCENE_NAME(show_rest_only_changed), member_callable(this, &Skeleton3DEditor::_update_gizmo_visible) },
	} };
}

void Skeleton3DEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			update_joint_tree();
			_connect_signals();
		} break;
		case NOTIFICATION_START: {
			// The theme changes once more because of this, but that does not loop.
			add_theme_constant_override("separation", 0);
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			struct ButtonIcon {
				Button *button;
				const char *icon;
			};
			const ButtonIcon icons[] = {
				{ edit_mode_button, "ToolBoneSelect" },
				{ key_loc_button, "KeyPosition" },
				{ key_rot_button, "KeyRotation" },
				{ key_scale_button, "KeyScale" },
				{ key_insert_button, "InsertKey" },
				{ key_insert_new_button, "NewKey" },
				{ key_mod_insert_button, "InsertModKey" },
				{ key_mod_insert_new_button, "NewModKey" },
			};
			skeleton_options->set_button_icon(get_editor_theme_icon(CACHED_NAME("Skeleton3D")));
			for (const ButtonIcon &entry : icons) {
				entry.button->set_button_icon(get_editor_theme_icon(entry.icon));
			}
			bones_section->set_bg_color(get_theme_color(CACHED_NAME("prop_subsection"), EditorStringName(Editor)));

			update_joint_tree();
		} break;
		case NOTIFICATION_PREDELETE: {
			_release_skeleton();
		} break;
	}
}

// Gives the skeleton back to the scene as it was before the editor took it.
void Skeleton3DEditor::_release_skeleton() {
	_disconnect_from_tree();
	if (skeleton) {
		// The joint tree must still exist for this.
		select_bone(-1);
		_disconnect_from_skeleton();
		skeleton->set_transform_gizmo_visible(true);

		Entity *handles_parent = handles_mesh_instance->get_parent();
		if (handles_parent) {
			handles_parent->remove_child(handles_mesh_instance);
		}
	}
	edit_mode_toggled(false);
}

void Skeleton3DEditor::_node_removed(Entity *in_node_arg) {
	if (!skeleton || in_node_arg != skeleton) {
		return;
	}

	// The skeleton is gone, so nothing listens to it or to the scene any more.
	_disconnect_from_tree();
	_disconnect_from_skeleton();

	// The pose editor has nothing to show. The editor itself stays with no skeleton to edit.
	if (pose_editor) {
		pose_editor->set_skeleton(nullptr);
		pose_editor->set_visible(false);
	}
	skeleton = nullptr;
	edit_mode = false;
	skeleton_options->hide();

	_update_properties();
}

void Skeleton3DEditor::_disconnect_from_skeleton() {
	if (!skeleton) {
		return;
	}
	// Only the links that exist are cut, because a repeated disconnect is an error.
	for (const auto &link : _get_skeleton_links()) {
		if (skeleton->is_connected(link.first, link.second)) {
			skeleton->disconnect(link.first, link.second);
		}
	}
}

void Skeleton3DEditor::_disconnect_from_tree() {
	if (!is_inside_stage() || !get_stage()) {
		return;
	}
	const Callable on_removed = member_callable(this, &Skeleton3DEditor::_node_removed);
	if (get_stage()->is_connected("entity_removed", on_removed)) {
		get_stage()->disconnect("entity_removed", on_removed);
	}
}

void Skeleton3DEditor::edit_mode_toggled(const bool pressed) {
	edit_mode = pressed;
	// The handles and the transform gizmo depend on the mode.
	_update_gizmo_visible();
}

Skeleton3DEditor::Skeleton3DEditor(EditorInspectorPluginSkeleton *e_plugin, Skeleton3D *in_skeleton) :
		editor_plugin(e_plugin),
		skeleton(in_skeleton) {
	singleton = this;

	// The handles are points that the shader draws as the icon of a bone.
	handle_material.instantiate();
	handle_shader.instantiate();
	handle_shader->set_code(SKELETON_HANDLE_SHADER);
	handle_material->set_shader(handle_shader);

	// A point is as big as the icon of the handle, and shows that icon.
	const Ref<Texture2D> handle_icon = EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("EditorBoneHandle"), EditorStringName(EditorIcons));
	handle_material->set_shader_parameter("point_size", handle_icon->get_width());
	handle_material->set_shader_parameter("texture_albedo", handle_icon);

	// Handles do not cast shadows.
	handles_mesh.instantiate();
	handles_mesh_instance = heap_new(MeshInstance3D);
	handles_mesh_instance->set_mesh(handles_mesh);
	handles_mesh_instance->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);

	create_editors();
}

Skeleton3DEditor::~Skeleton3DEditor() {
	singleton = nullptr;

	handles_mesh_instance->queue_destroy();

	Entity3DEditor *editor = Entity3DEditor::get_singleton();
	editor->remove_control_from_menu_panel(topmenu_bar);
	heap_delete(topmenu_bar);
}

// Handles

void Skeleton3DEditor::update_bone_original() {
	if (!skeleton || skeleton->get_bone_count() == 0 || selected_bone == -1) {
		return;
	}
	// The undo of a drag goes back to this pose.
	bone_original_scale = skeleton->get_bone_pose_scale(selected_bone);
	bone_original_rotation = skeleton->get_bone_pose_rotation(selected_bone);
	bone_original_position = skeleton->get_bone_pose_position(selected_bone);
}

void Skeleton3DEditor::_hide_handles() {
	handles_mesh_instance->set_visible(false);
}

void Skeleton3DEditor::_draw_gizmo() {
	if (!skeleton) {
		return;
	}

	// The update has to happen before the drawing, because asking for a global pose while the surface
	// is drawn would update the skeleton in the middle of it, and the drawing would stop with an error.
	skeleton->force_update_all_dirty_bones();

	// Handles are only drawn in edit mode.
	if (!edit_mode) {
		_hide_handles();
		return;
	}
	_draw_handles();
}

void Skeleton3DEditor::_draw_handles() {
	handles_mesh->clear_surfaces();

	const int bone_count = skeleton->get_bone_count();
	if (!bone_count) {
		handles_mesh_instance->hide();
		return;
	}

	handles_mesh_instance->set_visible(true);
	handles_mesh->surface_begin(Mesh::PRIMITIVE_POINTS);
	for (int i = 0; i < bone_count; i++) {
		// The selected bone is yellow, and the others blue.
		handles_mesh->surface_set_color(i == selected_bone ? Color(1, 1, 0) : Color(0.1, 0.25, 0.8));
		handles_mesh->surface_add_vertex(skeleton->get_bone_global_pose(i).origin);
	}
	handles_mesh->surface_end();
	handles_mesh->surface_set_material(0, handle_material);
}

void Skeleton3DEditor::_subgizmo_selection_change() {
	if (!skeleton) {
		return;
	}

	// Once validated by subgizmos_intersect_ray, but required if through inspector's bones tree.
	if (!edit_mode) {
		skeleton->clear_subgizmo_selection();
		return;
	}

	Skeleton3DEditor *se = Skeleton3DEditor::get_singleton();
	const int selected = se ? se->get_selected_bone() : -1;
	if (selected < 0) {
		skeleton->clear_subgizmo_selection();
		return;
	}

	// The bone is selected on the first gizmo that belongs to this plugin.
	const Vector<Ref<Entity3DGizmo>> gizmos = skeleton->get_gizmos();
	for (const Ref<Entity3DGizmo> &entry : gizmos) {
		Ref<EditorEntity3DGizmo> gizmo = entry;
		if (gizmo.is_null()) {
			continue;
		}
		Ref<Skeleton3DGizmoPlugin> plugin = gizmo->get_plugin();
		if (plugin.is_valid()) {
			skeleton->set_subgizmo_selection(gizmo, selected, skeleton->get_bone_global_pose(selected));
			break;
		}
	}
}

void Skeleton3DEditor::_bone_enabled_changed(const int in_bone_id) {
	_update_gizmo_visible();
}

void Skeleton3DEditor::_update_gizmo_visible() {
	if (!skeleton) {
		return;
	}

	_subgizmo_selection_change();

	// In edit mode the transform gizmo shows only for a selected bone that can move.
	bool bone_visible = true;
	if (edit_mode) {
		bone_visible = selected_bone != -1 && skeleton->is_bone_enabled(selected_bone) && !skeleton->is_show_rest_only();
	}
	skeleton->set_transform_gizmo_visible(bone_visible);
	_draw_gizmo();
}

int Skeleton3DEditor::get_selected_bone() const {
	return selected_bone;
}

// The plugins

bool EditorInspectorPluginSkeleton::can_handle(Object *in_object) {
	return Object::cast_to<Skeleton3D>(in_object) != nullptr;
}

void EditorInspectorPluginSkeleton::parse_begin(Object *in_object) {
	Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_object);
	RETURN_IF_NULL(skeleton);

	skel_editor = heap_new(Skeleton3DEditor(this, skeleton));
	add_custom_control(skel_editor);
}

Skeleton3DEditorPlugin::Skeleton3DEditorPlugin() {
	skeleton_plugin = heap_new(EditorInspectorPluginSkeleton);
	EditorInspector::add_inspector_plugin(skeleton_plugin);

	Ref<Skeleton3DGizmoPlugin> gizmo_plugin = Ref<Skeleton3DGizmoPlugin>(heap_new(Skeleton3DGizmoPlugin));
	Entity3DEditor::get_singleton()->add_gizmo_plugin(gizmo_plugin);
}

EditorPlugin::AfterGUIInput Skeleton3DEditorPlugin::forward_3d_gui_input(Camera3D *in_camera, const Ref<InputEvent> &in_event) {
	Skeleton3DEditor *se = Skeleton3DEditor::get_singleton();
	if (!se || !se->is_edit_mode()) {
		return EditorPlugin::AFTER_GUI_INPUT_PASS;
	}

	// A press on the left button starts a drag, so the pose before it is kept for the undo.
	const Ref<InputEventMouseButton> press = in_event;
	const bool starts_drag = press.is_valid() && press->is_pressed() && press->get_button_index() == MouseButton::LEFT;
	if (starts_drag) {
		se->update_bone_original();
	}

	// The editor takes all input in edit mode.
	return EditorPlugin::AFTER_GUI_INPUT_CUSTOM;
}

bool Skeleton3DEditorPlugin::handles(Object *in_object) const {
	return in_object->is_class("Skeleton3D");
}
