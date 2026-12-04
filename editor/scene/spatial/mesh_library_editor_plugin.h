/**************************************************************************/
/*  mesh_library_editor_plugin.h                                          */

#pragma once

#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"

class ConfirmationDialog;
class EditorFileDialog;
class EditorInspector;
class EditorZoomWidget;
class FilterLineEdit;
class HSplitContainer;
class ItemList;
class MenuButton;
class MeshInstance3D;
class MeshLibrary;
class Timer;

class MeshLibraryEditor : public EditorDock {
	ORBLIT_CLASS(MeshLibraryEditor, EditorDock);

	class MeshLibraryItem : public RefCounted {
		ORBLIT_CLASS(MeshLibraryItem, RefCounted);

		friend MeshLibraryEditor;

		Ref<MeshLibrary> mesh_library;
		int mesh_id = -1;

	protected:
		bool _set(const StringName &in_name_arg, const Variant &in_value);
		bool _get(const StringName &in_name_arg, Variant &out_ret) const;
		void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	};

	enum {
		MENU_OPTION_ADD_ITEM,
		MENU_OPTION_REMOVE_ITEM,
		MENU_OPTION_UPDATE_FROM_SCENE,
		MENU_OPTION_IMPORT_FROM_SCENE,
		MENU_OPTION_IMPORT_FROM_SCENE_APPLY_XFORMS
	};

	const float UPDATE_ITEMS_DELAY_TIMEOUT = 0.1;

	Ref<MeshLibrary> mesh_library;
	Ref<MeshLibraryItem> mesh_library_item; // Keep a reference to avoid crashes.
	int selected_item = -1;

	Button *add_item = nullptr;
	Button *remove_item = nullptr;
	MenuButton *import_scene = nullptr;
	FilterLineEdit *search_box = nullptr;
	EditorZoomWidget *zoom_widget = nullptr;
	HSplitContainer *item_split = nullptr;
	ItemList *mesh_items = nullptr;
	EditorInspector *inspector = nullptr;
	Label *empty_lib = nullptr;
	Timer *update_items_delay = nullptr;

	EditorFileDialog *file = nullptr;
	ConfirmationDialog *cd_update = nullptr;

	bool apply_xforms = false;
	bool import_update = false;

	void _update_mesh_items(bool in_reselect = true, Ref<MeshLibrary> in_lib_check = Ref<MeshLibrary>());
	void _update_resource_preview(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_idx_arg);

	void _select_item(int in_id_arg, Ref<MeshLibrary> in_lib_check = Ref<MeshLibrary>());
	void _select_item_and_button(int in_id_arg, Ref<MeshLibrary> in_lib_check = Ref<MeshLibrary>());
	void _select_prev_item_and_button(int in_id_arg, Ref<MeshLibrary> in_lib_check = Ref<MeshLibrary>());

	void _mesh_items_cbk(int in_idx_arg);
	void _mesh_items_input(const Ref<InputEvent> &in_event);

	void _menu_cbk(int in_option);
	void _menu_update_confirm(bool in_apply_xforms);

	void _import_scene_cbk(const String &in_str);
	static void _import_scene(Entity *in_scene_arg, Ref<MeshLibrary> in_library, bool in_merge, bool in_apply_xforms);
	static void _import_scene_parse_node(Ref<MeshLibrary> in_library, HashMap<int, MeshInstance3D *> &in_mesh_instances, Entity *in_node_arg, bool in_merge, bool in_apply_xforms);

	void _icon_size_changed(float in_value);

private:
	void _notification(int in_what);
	static void register_members();

public:
	void edit(const Ref<MeshLibrary> &in_mesh_library);
	static Error update_library_file(Entity *in_base_scene, Ref<MeshLibrary> ml, bool in_merge = true, bool in_apply_xforms = false);

	MeshLibraryEditor();
};

class MeshLibraryEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(MeshLibraryEditorPlugin, EditorPlugin);

	static inline MeshLibraryEditorPlugin *singleton = nullptr;

	MeshLibraryEditor *mesh_library_editor = nullptr;

public:
	_FORCE_INLINE_ static MeshLibraryEditorPlugin *get_singleton() { return singleton; }

	virtual void edit(Object *in_node_arg) override;
	virtual bool handles(Object *in_node_arg) const override;
	virtual void make_visible(bool in_visible) override;

	void open_editor();

	MeshLibraryEditorPlugin();
	~MeshLibraryEditorPlugin() { singleton = nullptr; }
};
