/**************************************************************************/
/*  tile_set_scenes_collection_source_editor.h                            */

#pragma once

#include "../tile_set.h"

#include "editor/inspector/editor_inspector.h"
#include "scene/ui/box_container.h"

class Button;
class ItemList;
class Label;
class EditorFileDialog;

class TileSetScenesCollectionSourceEditor : public HBoxContainer {
	ORBLIT_CLASS(TileSetScenesCollectionSourceEditor, HBoxContainer);

private:
	// -- Proxy object for an atlas source, needed by the inspector --
	class TileSetScenesCollectionProxyObject : public RefCounted {
		ORBLIT_CLASS(TileSetScenesCollectionProxyObject, RefCounted);

	private:
		Ref<TileSet> tile_set;
		Ref<TileSetScenesCollectionSource> tile_set_scenes_collection_source;
		int source_id = -1;

	protected:
		bool _set(const StringName &in_name_arg, const Variant &in_value);
		bool _get(const StringName &in_name_arg, Variant &out_ret) const;
		void _get_property_list(List<PropertyInfo> *in_list_arg) const;
		static void register_members();

	public:
		void set_id(int in_id_arg);
		int get_id();

		void edit(Ref<TileSet> in_tile_set, TileSetScenesCollectionSource *in_tile_set_scenes_collection_source, int in_source_id);
	};

	// -- Proxy object for a tile, needed by the inspector --
	class SceneTileProxyObject : public RefCounted {
		ORBLIT_CLASS(SceneTileProxyObject, RefCounted);

	private:
		TileSetScenesCollectionSourceEditor *tile_set_scenes_collection_source_editor = nullptr;

		Ref<TileSetScenesCollectionSource> tile_set_scenes_collection_source;
		int source_id;
		int scene_id;

	protected:
		bool _set(const StringName &in_name_arg, const Variant &in_value);
		bool _get(const StringName &in_name_arg, Variant &out_ret) const;
		void _get_property_list(List<PropertyInfo> *in_list_arg) const;

		static void register_members();

	public:
		// Update the proxied object.
		void edit(TileSetScenesCollectionSource *in_tile_set_atlas_source, int in_scene_id);

		SceneTileProxyObject(TileSetScenesCollectionSourceEditor *in_tiles_set_scenes_collection_source_editor) {
			tile_set_scenes_collection_source_editor = in_tiles_set_scenes_collection_source_editor;
		}
	};

private:
	bool read_only = false;

	Ref<TileSet> tile_set;
	Ref<TileSetScenesCollectionSource> tile_set_scenes_collection_source;
	int tile_set_source_id = -1;

	bool tile_set_scenes_collection_source_changed_needs_update = false;

	// Source inspector.
	Ref<TileSetScenesCollectionProxyObject> scenes_collection_source_proxy_object;
	Label *scenes_collection_source_inspector_label = nullptr;
	EditorInspector *scenes_collection_source_inspector = nullptr;

	// Tile inspector.
	Ref<SceneTileProxyObject> tile_proxy_object;
	Label *tile_inspector_label = nullptr;
	EditorInspector *tile_inspector = nullptr;

	ItemList *scene_tiles_list = nullptr;
	Button *scene_tile_add_button = nullptr;
	Button *scene_tile_delete_button = nullptr;
	EditorFileDialog *scene_select_dialog = nullptr;

	void _tile_set_scenes_collection_source_changed();
	void _scenes_collection_source_proxy_object_changed(const String &in_what, const Ref<TileSetScenesCollectionProxyObject> &in_object);
	void _scene_thumbnail_done(const String &in_path, const Ref<Texture2D> &in_preview, const Ref<Texture2D> &in_small_preview, int in_idx_arg);
	void _scenes_list_item_activated(int in_index);

	void _source_add_pressed();
	void _scene_file_selected(const String &in_path);
	void _source_delete_pressed();

	// Update methods.
	void _update_source_inspector();
	void _update_tile_inspector();
	void _update_scenes_list();
	void _update_action_buttons();
	void _update_all();

	void _drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	bool _can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void edit(Ref<TileSet> in_tile_set, TileSetScenesCollectionSource *in_tile_set_scenes_collection_source, int in_source_id);
	TileSetScenesCollectionSourceEditor();
};
