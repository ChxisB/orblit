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

class EditorInspectorPluginSkeleton;
class EditorPropertyVector3;
class Joint;
class PhysicalBone3D;
class Skeleton3DEditorPlugin;
class Button;
class Tree;
class TreeItem;
class VSeparator;

class BonePropertiesEditor : public VBoxContainer {
	ORBLIT_CLASS(BonePropertiesEditor, VBoxContainer);

	EditorInspectorSection *section = nullptr;

	EditorPropertyCheck *enabled_checkbox = nullptr;
	EditorPropertyVector3 *position_property = nullptr;
	EditorPropertyQuaternion *rotation_property = nullptr;
	EditorPropertyVector3 *scale_property = nullptr;

	EditorInspectorSection *rest_section = nullptr;
	EditorPropertyTransform3D *rest_matrix = nullptr;

	EditorInspectorSection *skin_section = nullptr;
	EditorPropertyVector3 *skin_scale_property = nullptr;

	EditorInspectorSection *meta_section = nullptr;
	AddMetadataDialog *add_meta_dialog = nullptr;

	Skeleton3D *skeleton = nullptr;
	// String property;

	bool toggle_enabled = false;
	bool updating = false;

	String label;

	void create_editors();

	void _value_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing);

	void _property_keyed(const String &in_path, bool in_advance);

	void _meta_changed(const String &in_property, const Variant &in_value, const String &in_name_arg, bool in_changing);
	void _meta_deleted(const String &in_property);
	void _show_add_meta_dialog();
	void _add_meta_confirm();

	HashMap<StringName, EditorProperty *> meta_editors;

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

	enum SkeletonOption {
		SKELETON_OPTION_RESET_ALL_POSES,
		SKELETON_OPTION_RESET_SELECTED_POSES,
		SKELETON_OPTION_RESET_ALL_POSES_AND_SKIN_SCALES,
		SKELETON_OPTION_RESET_SELECTED_POSES_AND_SKIN_SCALES,
		SKELETON_OPTION_ALL_POSES_TO_RESTS,
		SKELETON_OPTION_SELECTED_POSES_TO_RESTS,
		SKELETON_OPTION_CREATE_PHYSICAL_SKELETON,
		SKELETON_OPTION_EXPORT_SKELETON_PROFILE,
	};

	struct BoneInfo {
		PhysicalBone3D *physical_bone = nullptr;
		Transform3D relative_rest; // Relative to skeleton node.
	};

	EditorInspectorPluginSkeleton *editor_plugin = nullptr;

	Skeleton3D *skeleton = nullptr;

	enum {
		JOINT_BUTTON_REVERT = 0,
	};

	Tree *joint_tree = nullptr;
	BonePropertiesEditor *rest_editor = nullptr;
	BonePropertiesEditor *pose_editor = nullptr;

	HBoxContainer *topmenu_bar = nullptr;
	MenuButton *skeleton_options = nullptr;
	Button *edit_mode_button = nullptr;

	bool edit_mode = false;

	HBoxContainer *animation_hb = nullptr;
	Button *key_loc_button = nullptr;
	Button *key_rot_button = nullptr;
	Button *key_scale_button = nullptr;
	Button *key_insert_button = nullptr;
	Button *key_insert_new_button = nullptr;
	Button *key_mod_insert_button = nullptr;
	Button *key_mod_insert_new_button = nullptr;

	// To maintain the status while running editor.
	void _loc_toggled(bool in_toggled_on);
	void _rot_toggled(bool in_toggled_on);
	void _scl_toggled(bool in_toggled_on);

	EditorInspectorSection *bones_section = nullptr;

	EditorFileDialog *file_dialog = nullptr;

	bool keyable = false;

	static Skeleton3DEditor *singleton;

	void _on_click_skeleton_option(int in_skeleton_option);
	void _file_selected(const String &in_file);
	TreeItem *_find(TreeItem *in_node_arg, const EntityPath &in_path);
	void edit_mode_toggled(const bool pressed);

	EditorFileDialog *file_export_lib = nullptr;

	void update_joint_tree();
	void update_all();

	void create_editors();

	void reset_pose(const bool in_all_bones, const bool in_reset_bone_skin_scale);
	void pose_to_rest(const bool in_all_bones);

	void _insert_keys(const bool in_all_bones);
	void insert_keys(const bool in_all_bones, const bool in_enable_modifier);

	void create_physical_skeleton();
	PhysicalBone3D *create_physical_bone(int bone_id, int bone_child_id, const Vector<BoneInfo> &bones_infos);

	void export_skeleton_profile();

	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);

	void set_keyable(const bool in_keyable);
	void set_bone_options_enabled(const bool in_bone_options_enabled);

	// Handle.
	MeshInstance3D *handles_mesh_instance = nullptr;
	Ref<ImmediateMesh> handles_mesh;
	Ref<ShaderMaterial> handle_material;
	Ref<Shader> handle_shader;

	Vector3 bone_original_position;
	Quaternion bone_original_rotation;
	Vector3 bone_original_scale;

	void _update_gizmo_visible();
	void _bone_enabled_changed(const int in_bone_id);

	void _hide_handles();

	void _draw_gizmo();
	void _draw_handles();

	void _joint_tree_selection_changed();
	void _joint_tree_rmb_select(const Vector2 &in_pos_arg, MouseButton in_button);
	void _joint_tree_button_clicked(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);
	void _update_properties();

	void _subgizmo_selection_change();
	void _disconnect_from_skeleton();
	void _disconnect_from_tree();

	int selected_bone = -1;

protected:
	void _notification(int in_what);
	void _node_removed(Entity *in_node_arg);

public:
	static Skeleton3DEditor *get_singleton() { return singleton; }

	void select_bone(int in_idx_arg);

	int get_selected_bone() const;

	void move_skeleton_bone(EntityPath in_skeleton_path, int32_t in_selected_boneidx, int32_t in_target_boneidx);

	Skeleton3D *get_skeleton() const { return skeleton; }

	bool is_edit_mode() const { return edit_mode; }

	void update_bone_original();
	Vector3 get_bone_original_position() const { return bone_original_position; }
	Quaternion get_bone_original_rotation() const { return bone_original_rotation; }
	Vector3 get_bone_original_scale() const { return bone_original_scale; }

	Skeleton3DEditor(EditorInspectorPluginSkeleton *e_plugin, Skeleton3D *skeleton);
	~Skeleton3DEditor();
};

class EditorInspectorPluginSkeleton : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginSkeleton, EditorInspectorPlugin);

	friend class Skeleton3DEditorPlugin;

	Skeleton3DEditor *skel_editor = nullptr;

public:
	bool loc_pressed = false;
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

	struct SelectionMaterials {
		Ref<StandardMaterial3D> unselected_mat;
		Ref<ShaderMaterial> selected_mat;
	};
	static SelectionMaterials selection_materials;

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
