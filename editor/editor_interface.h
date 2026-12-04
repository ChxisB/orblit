/**************************************************************************/
/*  editor_interface.h                                                    */

#pragma once

#include "core/io/resource.h"
#include "core/object/object.h"
#include "core/object/script_language.h"

class Control;
class CreateDialog;
class EditorCommandPalette;
class EditorDock;
class EditorFileSystem;
class EditorInspector;
class EditorPaths;
class EditorPlugin;
class EditorResourcePreview;
class EditorSelection;
class EditorSettings;
class EditorToaster;
class EditorUndoRedoManager;
class ScenePaint2DEditor;
class FileSystemDock;
class Mesh;
class Entity;
class PropertySelector;
class StageDialog;
class ScriptEditor;
class SubViewport;
class Texture2D;
class Theme;
class VBoxContainer;
class Window;

class EditorInterface : public Object {
	ORBLIT_CLASS(EditorInterface, Object);

	static EditorInterface *singleton;

	// Editor dialogs.

	PropertySelector *property_selector = nullptr;
	PropertySelector *method_selector = nullptr;
	StageDialog *node_selector = nullptr;
	CreateDialog *create_dialog = nullptr;

	void _node_selected(const EntityPath &in_node_paths, const Callable &in_callback);
	void _property_selected(const String &in_property_name, const Callable &in_callback);
	void _method_selected(const String &in_property_name, const Callable &in_callback);
	void _quick_open(const String &in_file_path, const Callable &in_callback);
	void _create_dialog_item_selected(bool in_is_canceled, const Callable &in_callback);
	void _call_dialog_callback(const Callable &in_callback, const Variant &in_selected, const String &in_context_arg);

	// Editor tools.

	TypedArray<Texture2D> _make_mesh_previews(const TypedArray<Mesh> &in_meshes, int in_preview_size);
	AABB _calculate_aabb_for_scene(Entity *in_node_arg, AABB &in_scene_aabb);

protected:
	static void register_members();

public:
	static EditorInterface *get_singleton() { return singleton; }

	bool is_exiting() const;
	void restart_editor(bool in_save = true);

	// Editor tools.

	EditorCommandPalette *get_command_palette() const;
	EditorFileSystem *get_resource_filesystem() const;
	EditorPaths *get_editor_paths() const;
	EditorResourcePreview *get_resource_previewer() const;
	EditorSelection *get_selection() const;
	Ref<EditorSettings> get_editor_settings() const;
	EditorToaster *get_editor_toaster() const;
	EditorUndoRedoManager *get_editor_undo_redo() const;
	ScenePaint2DEditor *get_scene_paint_2d() const;

	Vector<Ref<Texture2D>> make_mesh_previews(const Vector<Ref<Mesh>> &in_meshes, Vector<Transform3D> *in_transforms, int in_preview_size);
	void make_scene_preview(const String &in_path, Entity *in_scene_arg, int in_preview_size);

	void set_plugin_enabled(const String &in_plugin, bool in_enabled);
	bool is_plugin_enabled(const String &in_plugin) const;

	// Editor GUI.

	Ref<Theme> get_editor_theme() const;

	Control *get_base_control() const;
	ScriptEditor *get_script_editor() const;
	SubViewport *get_editor_viewport_2d() const;
	SubViewport *get_editor_viewport_3d(int in_idx_arg = 0) const;

	EditorDock *get_dock_by_name(const String &in_name_arg);
	void set_distraction_free_mode(bool in_enter);
	bool is_distraction_free_mode_enabled() const;
	bool is_multi_window_enabled() const;

	float get_editor_scale() const;
	String get_editor_language() const;

	bool is_entity_3d_snap_enabled() const;
	real_t get_entity_3d_translate_snap() const;
	real_t get_entity_3d_rotate_snap() const;
	real_t get_entity_3d_scale_snap() const;

	void popup_dialog(Window *in_dialog, const Rect2i &in_screen_rect = Rect2i());
	void popup_dialog_centered(Window *in_dialog, const Size2i &in_minsize = Size2i());
	void popup_dialog_centered_ratio(Window *in_dialog, float in_ratio = 0.8);
	void popup_dialog_centered_clamped(Window *in_dialog, const Size2i &in_size_arg = Size2i(), float in_fallback_ratio = 0.75);

	String get_current_feature_profile() const;
	void set_current_feature_profile(const String &in_profile_name);

	// Editor dialogs.

	void popup_entity_selector(const Callable &in_callback, const TypedArray<StringName> &in_valid_types = TypedArray<StringName>(), Entity *in_current_value = nullptr);
	// Must use Vector<int> because exposing Vector<Variant::Type> is not supported.
	void popup_property_selector(Object *in_object, const Callable &in_callback, const PackedInt32Array &in_type_filter = PackedInt32Array(), const String &in_current_value = String());
	void popup_method_selector(Object *in_object, const Callable &in_callback, const String &in_current_value = String());
	void popup_quick_open(const Callable &in_callback, const TypedArray<StringName> &in_base_types = TypedArray<StringName>());
	void popup_create_dialog(const Callable &in_callback, const StringName &in_base_type = "", const String &in_current_type = "", const String &in_dialog_title = "", const TypedArray<StringName> &in_custom_type_blocklist = TypedArray<StringName>());

	// Editor docks.

	FileSystemDock *get_file_system_dock() const;
	void select_file(const String &in_file);
	Vector<String> get_selected_paths() const;
	String get_current_path() const;
	String get_current_directory() const;

	EditorInspector *get_inspector() const;

	// Object/Resource/Entity editing.

	void inspect_object(Object *in_obj, const String &in_for_property = String(), bool in_inspector_only = false);

	void edit_resource(const Ref<Resource> &in_resource);
	void edit_entity(Entity *in_node_arg);
	void edit_script(const Ref<Script> &in_script, int in_line = -1, int in_col = 0, bool in_grab_focus = true);
	void open_scene_from_path(const String &scene_path, bool in_set_inherited = false);
	void reload_scene_from_path(const String &scene_path);

	void set_object_edited(Object *in_object, bool in_edited);
	bool is_object_edited(Object *in_object) const;

	PackedStringArray get_open_scenes() const;
	PackedStringArray get_unsaved_scenes() const;

	TypedArray<Entity> get_open_scene_roots() const;
	Entity *get_edited_scene_root() const;

	void add_root_entity(Entity *in_node_arg);

	Error save_scene();
	void save_scene_as(const String &in_scene_arg, bool in_with_preview = true);
	void mark_scene_as_unsaved();
	void save_all_scenes();
	Error close_scene();

	// Scene playback.

	void play_main_scene();
	void play_current_scene();
	void play_custom_scene(const String &scene_path);
	void stop_playing_scene();
	bool is_playing_scene() const;
	String get_playing_scene() const;

	void set_movie_maker_enabled(bool in_enabled);
	bool is_movie_maker_enabled() const;

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	// Base.
	static void create();
	static void free();

	EditorInterface();
};
