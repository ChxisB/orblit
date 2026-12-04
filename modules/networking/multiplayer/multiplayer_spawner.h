/**************************************************************************/
/*  multiplayer_spawner.h                                                 */

#pragma once

#include "core/containers/local_vector.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"

class MultiplayerSpawner : public Entity {
	ORBLIT_CLASS(MultiplayerSpawner, Entity);

public:
	enum {
		INVALID_ID = 0xFF,
	};

private:
	struct SpawnableScene {
		String path;
		Ref<Prefab> cache;
	};

	LocalVector<SpawnableScene> spawnable_scenes;

	HashSet<ResourceUID::ID> spawnable_ids;
	EntityPath spawn_path;

	struct SpawnInfo {
		Variant args;
		int id = INVALID_ID;
		SpawnInfo(Variant in_args, int in_id_arg) {
			id = in_id_arg;
			args = in_args;
		}
		SpawnInfo() {}
	};

	ObjectID spawn_node;
	HashMap<ObjectID, SpawnInfo> tracked_nodes;
	uint32_t spawn_limit = 0;
	Callable spawn_function;

	void _update_spawn_node();
	void _track(Entity *in_node_arg, const Variant &in_argument, int in_scene_id = INVALID_ID);
	void _node_added(Entity *in_node_arg);
	void _node_exit(ObjectID in_id_arg);
	void _spawn_notify(ObjectID in_id_arg);

	Vector<String> _get_spawnable_scenes() const;
	void _set_spawnable_scenes(const Vector<String> &in_scenes);

protected:
	static void register_members();
	void _notification(int in_what);

#ifdef TOOLS_ENABLED
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
#endif
public:
	PackedStringArray get_configuration_warnings() const override;

	Entity *get_spawn_node() const {
		return spawn_node.is_valid() ? ObjectRegistry::get_instance<Entity>(spawn_node) : nullptr;
	}

	void add_spawnable_scene(const String &in_path);
	int get_spawnable_scene_count() const;
	String get_spawnable_scene(int in_idx_arg) const;
	void clear_spawnable_scenes();

	EntityPath get_spawn_path() const;
	void set_spawn_path(const EntityPath &in_path);
	uint32_t get_spawn_limit() const { return spawn_limit; }
	void set_spawn_limit(uint32_t in_limit) { spawn_limit = in_limit; }
	void set_spawn_function(Callable in_spawn_function) { spawn_function = in_spawn_function; }
	Callable get_spawn_function() const { return spawn_function; }

	const Variant get_spawn_argument(const ObjectID &in_id_arg) const;
	int find_spawnable_scene_index_from_object(const ObjectID &in_id_arg) const;
	int find_spawnable_scene_index_from_path(const String &in_path) const;
	Entity *spawn(const Variant &in_data_arg = Variant());
	Entity *instantiate_custom(const Variant &in_data_arg);
	Entity *instantiate_scene(int in_idx_arg);

	MultiplayerSpawner() {}
};
