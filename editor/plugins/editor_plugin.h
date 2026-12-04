/**************************************************************************/
/*  editor_plugin.h                                                       */

#pragma once

#include "core/io/config_file.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/stage/entity.h"
#include "scene/ui/control.h"

class Entity3D;
class Button;
class PopupMenu;
class EditorDebuggerPlugin;
class EditorDock;
class EditorExport;
class EditorExportPlugin;
class EditorExportPlatform;
class EditorImportPlugin;
class EditorInspectorPlugin;
class EditorInterface;
class EditorEntity3DGizmoPlugin;
class EditorResourceConversionPlugin;
class EditorSceneFormatImporter;
class EditorScenePostImportPlugin;
class EditorToolAddons;
class EditorTranslationParserPlugin;
class EditorUndoRedoManager;
class ScriptCreateDialog;

class EditorPlugin : public Entity {
	ORBLIT_CLASS(EditorPlugin, Entity);
	friend class EditorData;

	bool input_event_forwarding_always_enabled = false;
	bool force_draw_over_forwarding_enabled = false;

	String last_main_screen_name;
	String plugin_version;

public:
	enum CustomControlContainer {
		CONTAINER_TOOLBAR,
		CONTAINER_SPATIAL_EDITOR_MENU,
		CONTAINER_SPATIAL_EDITOR_SIDE_LEFT,
		CONTAINER_SPATIAL_EDITOR_SIDE_RIGHT,
		CONTAINER_SPATIAL_EDITOR_BOTTOM,
		CONTAINER_CANVAS_EDITOR_MENU,
		CONTAINER_CANVAS_EDITOR_SIDE_LEFT,
		CONTAINER_CANVAS_EDITOR_SIDE_RIGHT,
		CONTAINER_CANVAS_EDITOR_BOTTOM,
		CONTAINER_INSPECTOR_BOTTOM,
		CONTAINER_PROJECT_SETTING_TAB_LEFT,
		CONTAINER_PROJECT_SETTING_TAB_RIGHT,
	};

	enum AfterGUIInput {
		AFTER_GUI_INPUT_PASS,
		AFTER_GUI_INPUT_STOP,
		AFTER_GUI_INPUT_CUSTOM,
	};

protected:
	void _notification(int in_what);

	static void register_members();
	EditorUndoRedoManager *get_undo_redo();

	void add_custom_type(const String &in_type_arg, const String &in_base, const Ref<Script> &in_script, const Ref<Texture2D> &in_icon);
	void remove_custom_type(const String &in_type_arg);

	ORBLIT_VIRTUAL1R(bool, _forward_canvas_gui_input, Ref<InputEvent>)
	ORBLIT_VIRTUAL1(_forward_canvas_draw_over_viewport, Control *)
	ORBLIT_VIRTUAL1(_forward_canvas_force_draw_over_viewport, Control *)
	ORBLIT_VIRTUAL2R(int, _forward_3d_gui_input, Camera3D *, Ref<InputEvent>)
	ORBLIT_VIRTUAL1(_forward_3d_draw_over_viewport, Control *)
	ORBLIT_VIRTUAL1(_forward_3d_force_draw_over_viewport, Control *)
	ORBLIT_VIRTUAL0RC(String, _get_plugin_name)
	ORBLIT_VIRTUAL1(_make_visible, bool)
	ORBLIT_VIRTUAL1(_edit, Object *)
	ORBLIT_VIRTUAL1RC(bool, _handles, Object *)
	ORBLIT_VIRTUAL0RC(Dictionary, _get_state)
	ORBLIT_VIRTUAL1(_set_state, Dictionary)
	ORBLIT_VIRTUAL0(_clear)
	ORBLIT_VIRTUAL1RC(String, _get_unsaved_status, String)
	ORBLIT_VIRTUAL0(_save_external_data)
	ORBLIT_VIRTUAL0(_apply_changes)
	ORBLIT_VIRTUAL0RC(Vector<String>, _get_breakpoints)
	ORBLIT_VIRTUAL1(_set_window_layout, Ref<ConfigFile>)
	ORBLIT_VIRTUAL1(_get_window_layout, Ref<ConfigFile>)
	ORBLIT_VIRTUAL0R(bool, _build)
	ORBLIT_VIRTUAL2RC(Vector<String>, _run_scene, String, Vector<String>)
	ORBLIT_VIRTUAL0(_enable_plugin)
	ORBLIT_VIRTUAL0(_disable_plugin)

public:
	//TODO: send a resource for editing to the editor node?

	void add_control_to_container(CustomControlContainer in_location, Control *in_control);
	void remove_control_from_container(CustomControlContainer in_location, Control *in_control);

	void add_dock(EditorDock *in_dock);
	void remove_dock(EditorDock *in_dock);

	void add_tool_menu_item(const String &in_name_arg, const Callable &in_callable);
	void add_tool_submenu_item(const String &in_name_arg, PopupMenu *in_submenu);
	void remove_tool_menu_item(const String &in_name_arg);

	PopupMenu *get_export_as_menu();

	void set_input_event_forwarding_always_enabled();
	bool is_input_event_forwarding_always_enabled() { return input_event_forwarding_always_enabled; }

	void set_force_draw_over_forwarding_enabled();
	bool is_force_draw_over_forwarding_enabled() { return force_draw_over_forwarding_enabled; }

	void notify_main_screen_changed(const String &screen_name);
	void notify_scene_changed(const Entity *scn_root);
	void notify_scene_closed(const String &scene_filepath);
	void notify_resource_saved(const Ref<Resource> &in_resource);
	void notify_scene_saved(const String &in_scene_filepath);

	virtual bool forward_canvas_gui_input(const Ref<InputEvent> &in_event);
	virtual void forward_canvas_draw_over_viewport(Control *in_overlay);
	virtual void forward_canvas_force_draw_over_viewport(Control *in_overlay);

	virtual EditorPlugin::AfterGUIInput forward_3d_gui_input(Camera3D *in_camera, const Ref<InputEvent> &in_event);
	virtual void forward_3d_draw_over_viewport(Control *in_overlay);
	virtual void forward_3d_force_draw_over_viewport(Control *in_overlay);

	virtual String get_plugin_name() const;
	virtual String get_plugin_version() const;
	virtual void set_plugin_version(const String &in_version_arg);
	virtual void make_visible(bool in_visible);
	virtual void set_current() {}
	virtual void edit(Object *in_object);
	virtual bool handles(Object *in_object) const;
	virtual bool can_auto_hide() const;
	virtual Dictionary get_state() const; //save editor state so it can't be reloaded when reloading scene
	virtual void set_state(const Dictionary &in_state_arg); //restore editor state (likely was saved with the scene)
	virtual void clear(); // clear any temporary data in the editor, reset it (likely new scene or load another scene)
	virtual String get_unsaved_status(const String &in_for_scene = "") const;
	virtual void save_external_data(); // if editor references external resources/scenes, save them
	virtual void apply_changes(); // if changes are pending in editor, apply them
	virtual void get_breakpoints(List<String> *in_breakpoints);
	virtual bool get_remove_list(List<Entity *> *in_list_arg);
	virtual void set_window_layout(Ref<ConfigFile> in_layout);
	virtual void get_window_layout(Ref<ConfigFile> in_layout);
	virtual void edited_scene_changed() {} // if changes are pending in editor, apply them
	virtual bool build(); // builds with external tools. Returns true if safe to continue running scene.
	virtual void run_scene(const String &in_scene_arg, Vector<String> &out_args_arg);

	ScriptCreateDialog *get_script_create_dialog();

	void add_undo_redo_inspector_hook_callback(Callable in_callable);
	void remove_undo_redo_inspector_hook_callback(Callable in_callable);

	int update_overlays() const;

	void queue_save_layout();

	void make_bottom_panel_item_visible(Control *in_item);
	void hide_bottom_panel();

	void add_translation_parser_plugin(const Ref<EditorTranslationParserPlugin> &in_parser);
	void remove_translation_parser_plugin(const Ref<EditorTranslationParserPlugin> &in_parser);

	void add_import_plugin(const Ref<EditorImportPlugin> &in_importer, bool in_first_priority = false);
	void remove_import_plugin(const Ref<EditorImportPlugin> &in_importer);

	void add_export_plugin(const Ref<EditorExportPlugin> &in_exporter);
	void remove_export_plugin(const Ref<EditorExportPlugin> &in_exporter);

	void add_export_platform(const Ref<EditorExportPlatform> &in_platform);
	void remove_export_platform(const Ref<EditorExportPlatform> &in_platform);

	void add_entity_3d_gizmo_plugin(const Ref<EditorEntity3DGizmoPlugin> &in_gizmo_plugin);
	void remove_entity_3d_gizmo_plugin(const Ref<EditorEntity3DGizmoPlugin> &in_gizmo_plugin);

	void add_scene_format_importer_plugin(const Ref<EditorSceneFormatImporter> &in_importer, bool in_first_priority = false);
	void remove_scene_format_importer_plugin(const Ref<EditorSceneFormatImporter> &in_importer);

	void add_scene_post_import_plugin(const Ref<EditorScenePostImportPlugin> &in_importer, bool in_first_priority = false);
	void remove_scene_post_import_plugin(const Ref<EditorScenePostImportPlugin> &in_importer);

	void add_inspector_plugin(const Ref<EditorInspectorPlugin> &in_plugin);
	void remove_inspector_plugin(const Ref<EditorInspectorPlugin> &in_plugin);

	void add_autoload_singleton(const String &in_name_arg, const String &in_path);
	void remove_autoload_singleton(const String &in_name_arg);

	void add_debugger_plugin(const Ref<EditorDebuggerPlugin> &in_plugin);
	void remove_debugger_plugin(const Ref<EditorDebuggerPlugin> &in_plugin);

	void add_resource_conversion_plugin(const Ref<EditorResourceConversionPlugin> &in_plugin);
	void remove_resource_conversion_plugin(const Ref<EditorResourceConversionPlugin> &in_plugin);

	void add_context_menu_plugin(EditorContextMenuPlugin::ContextMenuSlot in_slot, const Ref<EditorContextMenuPlugin> &in_plugin);
	void remove_context_menu_plugin(const Ref<EditorContextMenuPlugin> &in_plugin);

	void enable_plugin();
	void disable_plugin();
};

DECLARE_VARIANT_ENUM(EditorPlugin::CustomControlContainer);
DECLARE_VARIANT_ENUM(EditorPlugin::AfterGUIInput);

typedef EditorPlugin *(*EditorPluginCreateFunc)();

class EditorPlugins {
	enum {
		MAX_CREATE_FUNCS = 128
	};

	static EditorPluginCreateFunc creation_funcs[MAX_CREATE_FUNCS];
	static int creation_func_count;

	template <typename T>
	static EditorPlugin *creator() {
		return heap_new(T);
	}

public:
	static int get_plugin_count() { return creation_func_count; }
	static EditorPlugin *create(int in_idx_arg) {
		RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, creation_func_count, nullptr);
		return creation_funcs[in_idx_arg]();
	}

	template <typename T>
	static void add_by_type() {
		add_create_func(creator<T>);
	}

	static void add_create_func(EditorPluginCreateFunc in_func_arg) {
		RETURN_IF(creation_func_count >= MAX_CREATE_FUNCS);
		creation_funcs[creation_func_count++] = in_func_arg;
	}
};
