/**************************************************************************/
/*  skeleton_spatial_editor_plugin.h                                           */

#pragma once

#include "editor/inspector/add_metadata_dialog.h"
#include "editor/inspector/editor_properties.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/resources/immediate_mesh.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

#include <array>

// The classes of this file that refer to each other.
class EditorInspectorPluginSkeleton;
class Skeleton3DEditorPlugin;
// The widgets and the scene objects the declarations name.
class PhysicalBone3D;
class EditorPropertyVector3;
class Joint;
class VSeparator;
class Button;
class Tree;
class TreeItem;

class BonePropertiesEditor : public VBoxContainer {
	ORBLIT_CLASS(BonePropertiesEditor, VBoxContainer);

	EditorInspectorSection *section = nullptr; // The section of the pose of one bone.

	EditorPropertyCheck *enabled_checkbox = nullptr; // Turns the pose of the bone on or off.
	EditorPropertyVector3 *position_property = nullptr; // The pose, as three editors that can key it.
	EditorPropertyQuaternion *rotation_property = nullptr; // Rotations are quaternions.
	EditorPropertyVector3 *scale_property = nullptr;

	EditorInspectorSection *rest_section = nullptr; // The rest pose, as one matrix.
	EditorPropertyTransform3D *rest_matrix = nullptr;

	EditorInspectorSection *skin_section = nullptr; // The scale that only the skin uses.
	EditorPropertyVector3 *skin_scale_property = nullptr;

	EditorInspectorSection *meta_section = nullptr; // The metadata of the bone, one editor for each key.
	AddMetadataDialog *add_meta_dialog = nullptr; // Made the first time a key is added.

	Skeleton3D *skeleton = nullptr; // The skeleton whose bones the editors show. Null once it is gone.
	// String property;

	bool toggle_enabled = false;
	bool updating = false; // Set while the editors are filled, so that this does not count as a change.

	String label; // The title of the section.

	void create_editors(); // Builds the widgets.
	void _create_pose_editors();
	void _create_rest_and_skin_editors();
	void _create_meta_section();
	std::array<EditorProperty *, 6> _get_pose_editors() const;
	bool _get_meta_target(const String &in_property, int &out_bone, String &out_key) const;
	void _refresh_editor(EditorProperty *in_editor, const PropertyInfo &in_info);
	void _add_meta_editor(const PropertyInfo &in_info, const PackedStringArray &in_parts);

	void _value_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing);

	void _property_keyed(const String &in_path, bool in_advance);

	void _meta_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing);
	void _meta_deleted(const String &in_property);
	void _show_add_meta_dialog();
	void _add_meta_confirm();

	HashMap<StringName, EditorProperty *> meta_editors; // By property name.

protected:
	void _notification(int in_what);

public:
	BonePropertiesEditor(Skeleton3D *in_skeleton);

	// Which transform target to modify.
	void set_target(const String &in_prop);
	void set_label(const String &in_label) { label = in_label; }
	void set_keyable(const bool in_keyable);
	void set_skeleton(Skeleton3D *in_skeleton);

	void _update_properties();
};

class Skeleton3DEditor : public VBoxContainer {
	ORBLIT_CLASS(Skeleton3DEditor, VBoxContainer);

	static void register_members();

	friend class Skeleton3DEditorPlugin;

	enum SkeletonOption { // The entries of the Skeleton3D menu.
		SKELETON_OPTION_RESET_ALL_POSES, // The reset entries come as all and selected bones, with and without the skin scales.
		SKELETON_OPTION_RESET_SELECTED_POSES, // The same for the selected bone only.
		SKELETON_OPTION_RESET_ALL_POSES_AND_SKIN_SCALES, // The skin scale is reset too.
		SKELETON_OPTION_RESET_SELECTED_POSES_AND_SKIN_SCALES,
		SKELETON_OPTION_ALL_POSES_TO_RESTS, // Makes the pose of the bones the rest pose.
		SKELETON_OPTION_SELECTED_POSES_TO_RESTS,
		SKELETON_OPTION_CREATE_PHYSICAL_SKELETON, // Adds a physical bone for each bone that has a child.
		SKELETON_OPTION_EXPORT_SKELETON_PROFILE,
	};

	struct BoneInfo { // Used while a physical skeleton is made.
		PhysicalBone3D *physical_bone = nullptr; // The physical bone of this bone, once it has one.
		Transform3D relative_rest; // Relative to skeleton node.
	};

	EditorInspectorPluginSkeleton *editor_plugin = nullptr; // Keeps the key masks between editors.

	Skeleton3D *skeleton = nullptr; // The skeleton whose bones the editors show. Null once it is gone.

	enum {
		JOINT_BUTTON_REVERT = 0,
	};

	Tree *joint_tree = nullptr; // The bones as a tree. An item holds the path bones/<index> as its metadata.
	BonePropertiesEditor *rest_editor = nullptr;
	BonePropertiesEditor *pose_editor = nullptr; // Shows the pose of the selected bone.

	HBoxContainer *topmenu_bar = nullptr; // Sits in the menu panel of the 3D editor.
	MenuButton *skeleton_options = nullptr;
	Button *edit_mode_button = nullptr; // Shows a button on every joint.

	bool edit_mode = false;

	HBoxContainer *animation_hb = nullptr; // The key buttons, shown while an animation can be keyed.
	Button *key_loc_button = nullptr; // The masks of the parts of the pose that a key takes.
	Button *key_rot_button = nullptr;
	Button *key_scale_button = nullptr;
	Button *key_insert_button = nullptr; // Insert a key for the bones that have a track.
	Button *key_insert_new_button = nullptr; // Insert a key for all bones.
	Button *key_mod_insert_button = nullptr; // The same two, for modified bones only.
	Button *key_mod_insert_new_button = nullptr;

	// To maintain the status while running editor.
	void _loc_toggled(bool in_toggled_on);
	void _rot_toggled(bool in_toggled_on);
	void _scl_toggled(bool in_toggled_on);

	EditorInspectorSection *bones_section = nullptr; // Holds the joint tree.

	EditorFileDialog *file_dialog = nullptr; // Saves the skeleton profile.

	bool keyable = false; // True while the animation track editor can take keys.

	static Skeleton3DEditor *singleton;

	void _on_click_skeleton_option(int in_skeleton_option);
	void _file_selected(const String &in_file);
	TreeItem *_find(TreeItem *in_node_arg, const EntityPath &in_path);
	void edit_mode_toggled(const bool pressed); // The edit mode button.

	EditorFileDialog *file_export_lib = nullptr;

	void update_joint_tree(); // Builds the tree again from the skeleton.
	void update_all(); // The properties and the tree.

	void create_editors(); // Builds the widgets.
	void _build_skeleton_menu();
	void _build_edit_mode_button();
	void _build_keying_buttons();
	void _build_bone_tree();
	void _connect_signals();
	std::array<std::pair<StringName, Callable>, 4> _get_skeleton_links();
	bool _can_revert_bone(int in_bone) const;
	bool _resolve_drop(const Point2 &in_point, const Variant &in_data_arg, TreeItem *&out_target, TreeItem *&out_source) const;

	Vector<int> _get_action_bones(bool in_all_bones) const;
	void reset_pose(const bool in_all_bones, const bool in_reset_bone_skin_scale);
	void pose_to_rest(const bool in_all_bones);

	void _insert_keys(const bool in_all_bones);
	void insert_keys(const bool in_all_bones, const bool in_enable_modifier);

	void create_physical_skeleton(); // A menu entry. Needs the skeleton to have bones.
	PhysicalBone3D *create_physical_bone(int bone_id, int bone_child_id, const Vector<BoneInfo> &bones_infos); // The capsule for one bone.

	void export_skeleton_profile(); // A menu entry that asks for a file.

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	void set_keyable(const bool in_keyable);
	void set_bone_options_enabled(const bool in_bone_options_enabled);

	// Handle.
	MeshInstance3D *handles_mesh_instance = nullptr; // The points drawn on the joints in edit mode.
	Ref<ImmediateMesh> handles_mesh; // One point for every joint.
	Ref<ShaderMaterial> handle_material; // Draws the points as icons.
	Ref<Shader> handle_shader;

	Vector3 bone_original_position; // The pose of the selected bone when a drag began, for the undo.
	Quaternion bone_original_rotation;
	Vector3 bone_original_scale;

	void _update_gizmo_visible(); // Hides or shows the transform gizmo and redraws the handles.
	void _bone_enabled_changed(const int in_bone_id);

	void _hide_handles();

	void _draw_gizmo(); // Redraws the handles after the pose changed.
	void _draw_handles();

	void _joint_tree_selection_changed(); // Reads the selected bone from the tree.
	void _joint_tree_rmb_select(const Vector2 &in_pos_arg, MouseButton in_button);
	void _joint_tree_button_clicked(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);
	void _update_properties();

	void _subgizmo_selection_change(); // Tells the skeleton which bone the gizmo moves.
	void _disconnect_from_skeleton(); // Cuts the signals that were connected for the skeleton.
	void _disconnect_from_tree(); // Cuts the signal of the scene.
	void _release_skeleton();

	int selected_bone = -1; // The index of the selected bone, or -1.

protected:
	void _notification(int in_what);
	void _node_removed(Entity *in_node_arg);

public:
	static Skeleton3DEditor *get_singleton() { return singleton; }

	void select_bone(int in_idx_arg);

	int get_selected_bone() const;

	void move_skeleton_bone(EntityPath in_skeleton_path, int32_t in_selected_boneidx, int32_t in_target_boneidx);

	Skeleton3D *get_skeleton() const { return skeleton; }

	bool is_edit_mode() const { return edit_mode; } // True while the joints show buttons.

	void update_bone_original(); // Keeps the pose of the selected bone as the one to return to.
	Vector3 get_bone_original_position() const { return bone_original_position; }
	Quaternion get_bone_original_rotation() const { return bone_original_rotation; }
	Vector3 get_bone_original_scale() const { return bone_original_scale; }

	Skeleton3DEditor(EditorInspectorPluginSkeleton *e_plugin, Skeleton3D *skeleton);
	~Skeleton3DEditor();
};

class EditorInspectorPluginSkeleton : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginSkeleton, EditorInspectorPlugin);

	friend class Skeleton3DEditorPlugin;

	Skeleton3DEditor *skel_editor = nullptr; // The editor of the skeleton in the inspector.

public:
	bool loc_pressed = false; // The key masks. Rotation is on by default.
	bool rot_pressed = true;
	bool scl_pressed = false;

	virtual bool can_handle(Object *in_object) override;
	virtual void parse_begin(Object *in_object) override;
};

class Skeleton3DEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(Skeleton3DEditorPlugin, EditorPlugin);

	Ref<EditorInspectorPluginSkeleton> skeleton_plugin;

public:
	virtual EditorPlugin::AfterGUIInput forward_3d_gui_input(Camera3D *in_camera, const Ref<InputEvent> &in_event) override;

	virtual bool handles(Object *in_object) const override;

	virtual String get_plugin_name() const override { return "Skeleton3D"; }

	Skeleton3DEditorPlugin();
};

class Skeleton3DGizmoPlugin : public EditorEntity3DGizmoPlugin {
	ORBLIT_CLASS(Skeleton3DGizmoPlugin, EditorEntity3DGizmoPlugin);

	struct SelectionMaterials { // The two materials of the gizmo lines: one for a selected skeleton and one for the rest.
		Ref<StandardMaterial3D> unselected_mat;
		Ref<ShaderMaterial> selected_mat; // Draws over the scene, so the lines show through meshes.
	};
	static SelectionMaterials selection_materials; // Shared by every gizmo of the plugin.

public:
	static Ref<ArrayMesh> get_bones_mesh(Skeleton3D *in_skeleton, int in_selected, bool in_is_selected);
	static int skeleton_intersect_ray(const Skeleton3D *in_skeleton, Camera3D *in_camera, const Vector2 &in_point);

	bool has_gizmo(Entity3D *in_spatial) override;
	String get_gizmo_name() const override;
	int get_priority() const override;

	virtual int subgizmos_intersect_ray(const EditorEntity3DGizmo *in_gizmo, Camera3D *in_camera, const Vector2 &in_point) const override;
	virtual Transform3D get_subgizmo_transform(const EditorEntity3DGizmo *in_gizmo, int in_id_arg) const override;
	virtual void set_subgizmo_transform(const EditorEntity3DGizmo *in_gizmo, int in_id_arg, Transform3D in_transform) override;
	virtual void commit_subgizmos(const EditorEntity3DGizmo *in_gizmo, const Vector<int> &in_ids, const Vector<Transform3D> &in_restore, bool in_cancel) override;

	void redraw(EditorEntity3DGizmo *in_gizmo) override;

	Skeleton3DGizmoPlugin();
	~Skeleton3DGizmoPlugin();
};
