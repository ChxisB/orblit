/**************************************************************************/
/*  scene_import_settings.h                                               */

#pragma once

#include "editor/import/spatial/resource_importer_scene.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/spatial/sky_material.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/spatial/skeleton_spatial.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/slider.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/tree.h"

class EditorFileDialog;
class EditorInspector;
class HBoxContainer;
class MultiMeshInstance3D;
class SceneImportSettingsData;
class SubViewportContainer;
class Timer;
class VBoxContainer;

// Lets every node, mesh, material and animation of a scene file be set up on its own before it is imported.
class SceneImportSettingsDialog : public ConfirmationDialog {
	ORBLIT_CLASS(SceneImportSettingsDialog, ConfirmationDialog)

	enum Actions {
		ACTION_EXTRACT_MATERIALS,
		ACTION_CHOOSE_MESH_SAVE_PATHS,
		ACTION_CHOOSE_ANIMATION_SAVE_PATHS,
	};

	// Where the preview camera looks from. Meshes and materials each remember their own.
	struct PreviewView {
		float rot_x = -Math::PI / 4;
		float rot_y = -Math::PI / 4;
		float zoom = 1;

		void turn(const Vector2 &in_drag);
		void set_zoom(double in_zoom);
	};

	// What every listed thing has: its own settings and a row in the Scene tab.
	struct Entry {
		HashMap<StringName, Variant> settings;
		TreeItem *scene_node = nullptr;
	};

	struct MaterialData : Entry {
		bool has_import_id = false;
		Ref<Material> material;
		TreeItem *mesh_node = nullptr;
		TreeItem *material_node = nullptr;
		PreviewView view;
	};

	struct MeshData : Entry {
		bool has_import_id = false;
		Ref<Mesh> mesh;
		TreeItem *mesh_node = nullptr;
		PreviewView view;
	};

	struct AnimationData : Entry {
		Ref<Animation> animation;
	};

	struct NodeData : Entry {
		Entity *node = nullptr;
	};

	struct SaveTexts;
	struct SaveCandidate;

	struct ThemeCache {
		Ref<Texture2D> light_1_icon;
		Ref<Texture2D> light_2_icon;
		Ref<Texture2D> rotate_icon;
	} theme_cache;

	static SceneImportSettingsDialog *singleton;

	Ref<ResourceImporterScene> _resource_importer_scene;
	SceneImportSettingsData *scene_import_settings_data = nullptr;
	String base_path;
	Dictionary base_subresource_settings;
	HashMap<StringName, Variant> defaults;

	Entity *scene = nullptr;
	HashMap<String, MaterialData> material_map;
	HashMap<Ref<Material>, String> unnamed_material_name_map;
	HashMap<String, MeshData> mesh_map;
	HashSet<Ref<Mesh>> mesh_set;
	HashMap<String, AnimationData> animation_map;
	HashMap<String, NodeData> node_map;

	String selected_type;
	String selected_id;
	bool selecting = false;

	MenuButton *action_menu = nullptr;
	HSplitContainer *tree_split = nullptr;
	HSplitContainer *property_split = nullptr;
	TabContainer *data_mode = nullptr;
	Tree *scene_tree = nullptr;
	Tree *mesh_tree = nullptr;
	Tree *material_tree = nullptr;
	EditorInspector *inspector = nullptr;

	SubViewport *base_viewport = nullptr;
	Camera3D *camera = nullptr;
	Ref<CameraAttributesPractical> camera_attributes;
	Ref<Environment> environment;
	Ref<Sky> sky;
	Ref<ProceduralSkyMaterial> procedural_sky_material;
	DirectionalLight3D *light1 = nullptr;
	DirectionalLight3D *light2 = nullptr;
	Button *light_1_switch = nullptr;
	Button *light_2_switch = nullptr;
	Button *light_rotate_switch = nullptr;

	PreviewView orbit;
	bool first_aabb = false;
	AABB contents_aabb;
	Ref<ArrayMesh> selection_mesh;
	MeshInstance3D *node_selected = nullptr;
	MeshInstance3D *mesh_preview = nullptr;
	Ref<SphereMesh> material_preview;
	MeshInstance3D *bones_mesh_preview = nullptr;
	Ref<StandardMaterial3D> collider_mat;
	bool generate_collider = false;
	bool previous_import_as_skeleton = false;
	bool previous_rest_as_reset = false;
	Timer *update_view_timer = nullptr;

	PanelContainer *animation_preview = nullptr;
	HSlider *animation_slider = nullptr;
	Button *animation_play_button = nullptr;
	Button *animation_stop_button = nullptr;
	Button *animation_toggle_skeleton_visibility = nullptr;
	AnimationPlayer *animation_player = nullptr;
	List<Skeleton3D *> skeletons;
	Animation::LoopMode animation_loop_mode = Animation::LOOP_NONE;
	bool animation_pingpong = false;

	ConfirmationDialog *external_paths = nullptr;
	Tree *external_path_tree = nullptr;
	EditorFileDialog *save_path = nullptr;
	EditorFileDialog *item_save_path = nullptr;
	OptionButton *external_extension_type = nullptr;
	int current_action = 0;
	Vector<TreeItem *> save_path_items;
	TreeItem *save_path_item = nullptr;

	// Building the window.
	void _build_action_menu(VBoxContainer *in_parent);
	void _build_trees();
	Tree *_add_tab_tree(const String &in_title);
	void _build_viewport();
	void _build_animation_bar(VBoxContainer *in_parent);
	void _build_light_switches(SubViewportContainer *in_parent);
	Button *_add_light_switch(VBoxContainer *in_parent, const String &in_tooltip, const Callable &in_pressed);
	void _build_preview_world();
	void _build_preview_overlays();
	void _build_selection_box();
	void _build_inspector();
	void _build_external_paths();
	void _build_save_pickers();

	// Opening and reimporting a file.
	void _close_scene();
	void _limit_to_import_type(const String &in_type);
	void _set_action_enabled(Actions in_action, bool in_enabled);
	void _reset_state();
	void _load_saved_settings(const String &in_path);
	void _pre_import(const String &in_path, const String &in_scene_import_type);
	void _present_scene();
	void _re_import();
	void _cleanup();

	// Filling the trees.
	void _update_scene();
	void _fill_scene(Entity *in_node_arg, TreeItem *in_parent_item);
	MeshInstance3D *_replace_importer_mesh(ImporterMeshInstance3D *in_source);
	TreeItem *_add_node_row(Entity *in_node, const String &in_import_id, TreeItem *in_parent);
	void _record_node(Entity *in_node, const String &in_import_id, bool in_was_importer_mesh);
	void _watch_node(Entity *in_node);
	void _fill_player_animations(AnimationPlayer *in_player, TreeItem *in_parent);
	void _preview_mesh_node(MeshInstance3D *in_node, const Transform3D &in_transform, TreeItem *in_item);
	void _preview_multimesh_node(MultiMeshInstance3D *in_node, const Transform3D &in_transform, TreeItem *in_item);
	void _preview_skeleton(Skeleton3D *in_skeleton, const Transform3D &in_transform);
	void _grow_contents(const AABB &in_aabb);
	void _fill_material(Tree *in_tree_arg, const Ref<Material> &in_material, TreeItem *in_parent);
	void _fill_mesh(Tree *in_tree_arg, const Ref<Mesh> &in_mesh, TreeItem *in_parent);
	void _fill_animation(Tree *in_tree_arg, const Ref<Animation> &in_anim, const String &in_name_arg, TreeItem *in_parent);
	void _load_default_subresource_settings(HashMap<StringName, Variant> &settings, const String &in_type_arg, const String &in_import_id, ResourceImporterScene::InternalImportCategory in_category);
	void _apply_material_extraction(const String &in_import_id, MaterialData &io_material) const;

	// Picking and editing.
	bool _get_current(const StringName &in_name_arg, Variant &out_ret) const;
	void _set_default(const StringName &in_name_arg, const Variant &in_value);
	[[nodiscard]] bool _extracts_materials() const;
	[[nodiscard]] String _get_extract_dir() const;
	[[nodiscard]] String _get_extract_extension() const;
	void _tree_selected(Tree *in_tree);
	void _select(Tree *in_from, const String &in_type_arg, const String &in_id_arg);
	void _select_node(const String &in_id);
	void _select_animation(const String &in_id);
	void _select_mesh(Tree *in_from, const String &in_id);
	void _select_material(Tree *in_from, const String &in_id);
	void _show_selection_box(MeshInstance3D *in_mesh_node);
	void _set_scene_visible(bool in_visible);
	void _show_options();
	void _inspector_property_edited(const String &in_name_arg);
	void _stop_extraction_if_overridden();

	// Preview camera, lights and collision shapes.
	void _update_view_gizmos();
	[[nodiscard]] bool _read_flag(const StringName &in_option, bool in_fallback) const;
	void _update_collider_view(const String &in_id, const NodeData &in_node);
	[[nodiscard]] Ref<ArrayMesh> _build_collider_mesh(const Ref<Mesh> &in_mesh, const HashMap<StringName, Variant> &in_settings) const;
	void _update_camera();
	[[nodiscard]] AABB _get_framed_aabb() const;
	[[nodiscard]] PreviewView &_get_view();
	void _viewport_input(const Ref<InputEvent> &in_input);
	void _on_light_1_switch_pressed();
	void _on_light_2_switch_pressed();
	void _on_light_rotate_switch_pressed();

	// Animation playback.
	void _reset_bone_transforms();
	void _show_play_state(bool in_playing);
	void _play_animation();
	void _stop_current_animation();
	void _reset_animation(const String &in_animation_name = "");
	void _close_animation_bar();
	void _open_animation_bar(const String &in_animation_name);
	void _animation_slider_value_changed(double in_value);
	void _animation_finished(const StringName &in_name_arg);
	void _animation_update_skeleton_visibility();
	void _skeleton_tree_entered(Skeleton3D *in_skeleton);

	// The save path window.
	void _menu_callback(int in_id_arg);
	void _save_dir_callback(const String &in_path);
	void _list_materials(TreeItem *in_root, const String &in_dir);
	void _list_meshes(TreeItem *in_root, const String &in_dir);
	void _list_animations(TreeItem *in_root, const String &in_dir);
	void _add_save_row(TreeItem *in_root, const SaveCandidate &in_candidate, const SaveTexts &in_texts, const String &in_dir);
	void _show_file_status(TreeItem *in_item, const String &in_path, const String &in_replace_tooltip, const String &in_create_status);
	void _save_path_changed(const String &in_path);
	void _browse_save_callback(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);
	void _save_dir_confirm();
	void _extract_material(MaterialData &io_material, const String &in_path);

protected:
	virtual void _update_theme_item_cache() override;
	void _notification(int in_what);

public:
	const Ref<ResourceImporterScene> &get_resource_importer_scene() const { return _resource_importer_scene; }
	void request_generate_collider();
	void update_view();
	void open_settings(const String &in_path, const String &in_scene_import_type = "Prefab");
	static SceneImportSettingsDialog *get_singleton();
	Entity *get_selected_node();
	SceneImportSettingsDialog();
	~SceneImportSettingsDialog();
};
