/**************************************************************************/
/*  editor_scene_reloader.h                                               */

#pragma once

#include "editor/editor_node.h"

// Swaps the instances of reimported scenes inside every open scene. The changes of each instance are
// recorded before the reimport, and this class puts them back on the new nodes afterwards.
class EditorSceneReloader final {
	using SceneChanges = EditorNode::SceneModificationsEntry;
	using InstanceChanges = EditorNode::InstanceModificationsEntry;

	struct OpenTab {
		int index = -1;
		Entity *scene = nullptr;
		int history_id = 0;
		bool was_unsaved = false;
	};

	EditorNode &node;
	HashMap<String, Ref<Prefab>> prefab_cache;
	Array replaced_nodes;
	Dictionary view_state;
	int original_tab = -1;

	[[nodiscard]] bool cache_instance_prefabs();
	Ref<Prefab> cached_prefab(const String &in_path);
	Ref<Prefab> load_inheritance_chain(Entity *in_original, const String &in_instance_path, Ref<Prefab> &out_base);
	Entity *instantiate_from_inherited_scene(Entity *in_edited_scene, Entity *in_original, const String &in_instance_path);
	Entity *instantiate_replacement(Entity *in_edited_scene, const InstanceChanges &in_instance);

	OpenTab enter_tab(int in_index);
	void leave_tab(const OpenTab &in_tab);
	[[nodiscard]] bool reload_tab(int in_index, SceneChanges &io_changes);
	[[nodiscard]] bool replace_instance(OpenTab &io_tab, SceneChanges &io_changes, InstanceChanges &io_instance);

	void drop_stale_connections(const InstanceChanges &in_instance);
	List<EntityPath> take_selection_under(Entity *in_original);
	void retarget_additions(SceneChanges &io_changes, Entity *in_original, Entity *in_replacement);
	void promote_replacement_to_root(OpenTab &io_tab, const String &in_original_path, Entity *in_replacement);
	void restore_additions(Entity *in_edited_scene, const InstanceChanges &in_instance, Entity *in_original, Entity *in_replacement);
	void restore_editor_data(Entity *in_owner, const HashMap<EntityPath, EditorNode::SceneEditorDataEntry> &in_table);
	void restore_selection(const List<EntityPath> &in_paths, Entity *in_replacement);

public:
	explicit EditorSceneReloader(EditorNode &in_node) :
			node(in_node) {}

	void run();
};
