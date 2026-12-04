/**************************************************************************/
/*  prefab.h                                                              */

#pragma once

#include "core/io/resource.h"
#include "scene/stage/entity.h"

class Prefab;

// A scene flattened into tables. Nodes and connections refer by index into
// the name, value and path tables. A node saved by another scene is reached
// by path, and its ids are the fallback when the path no longer resolves.
class SceneState : public RefCounted {
	ORBLIT_CLASS(SceneState, RefCounted);
	friend class Prefab;

public:
	// Bits packed into the node and property indices.
	enum {
		FLAG_ID_IS_PATH = (1 << 30),
		TYPE_INSTANTIATED = 0x7FFFFFFF,
		FLAG_INSTANCE_IS_PLACEHOLDER = (1 << 30),
		FLAG_PATH_PROPERTY_IS_NODE = (1 << 30),
		FLAG_PROP_NAME_MASK = FLAG_PATH_PROPERTY_IS_NODE - 1,
		FLAG_MASK = (1 << 24) - 1,
	};

	enum GenEditState {
		GEN_EDIT_STATE_DISABLED,
		GEN_EDIT_STATE_INSTANCE,
		GEN_EDIT_STATE_MAIN,
		GEN_EDIT_STATE_MAIN_INHERITED,
	};

	// One level of a node's inheritance: a state and the node's index in it.
	struct PackState {
		Ref<SceneState> state;
		int node = -1;
	};

#ifdef TOOLS_ENABLED
	using InstantiationWarningNotify = void (*)(const String &in_warning);
#endif

private:
	enum {
		NO_PARENT_SAVED = 0x7FFFFFFF,
		// A bundled node keeps its name below these bits and its index above.
		NAME_INDEX_BITS = 18,
		NAME_MASK = (1 << NAME_INDEX_BITS) - 1,
	};

	struct NodeData {
		int parent = 0;
		int owner = 0;
		int type = 0;
		int name = 0;
		int instance = 0;
		int index = 0;

		struct Property {
			int name = 0;
			int value = 0;
		};

		Vector<Property> properties;
		Vector<int> groups;
	};

	struct ConnectionData {
		int from = 0;
		int to = 0;
		int signal = 0;
		int method = 0;
		int flags = 0;
		int unbinds = 0;
		Vector<int> binds;
	};

	// A property holding node paths, set once every node exists.
	struct DeferredEntityPathProperties {
		ObjectID base;
		StringName property;
		Variant value;
	};

	class Instantiator;
	class Packer;

	Vector<StringName> names;
	Vector<Variant> variants;
	Vector<EntityPath> node_paths;
	Vector<PackedInt32Array> id_paths;
	mutable PackedInt32Array ids;
	Vector<EntityPath> editable_instances;
	mutable HashMap<EntityPath, int> node_path_cache;
	// Indices handed out for nodes of a base scene, mapped to its own.
	mutable HashMap<int, int> base_scene_node_remap;
	Vector<NodeData> nodes;
	Vector<ConnectionData> connections;

	int base_scene_idx = -1;
	String path;
	uint64_t last_modified_time = 0;

	static bool disable_placeholders;
#ifdef TOOLS_ENABLED
	static InstantiationWarningNotify instantiation_warn_notify;
#endif

	static bool _is_root(const NodeData &in_node);
	static bool _has_local_resource(const Array &in_array);
	static Array _sanitize_pinned_properties(Entity *in_node);
	static const SceneState *_find_state_with_id(const SceneState *in_state, int32_t in_id, int &r_index);

	EntityPath _path_for_id(int in_id) const;
	PackedInt32Array _id_path_for_id(int in_id) const;
	int _find_base_scene_node_remap_key(int in_idx) const;
	Entity *_recover_node_path_index(Entity *in_base, int in_idx) const;
	Vector<String> _get_node_groups(int in_idx) const;

	Entity *_instantiate(GenEditState in_edit_state, LocalVector<DeferredEntityPathProperties> *out_parent_deferred_node_paths) const;

protected:
	static void register_members();

public:
	static void set_disable_placeholders(bool in_disable);
	// The copy of a local-to-scene resource that belongs to one scene. A
	// usable fallback is overwritten in place of making a new copy.
	static Ref<Resource> get_remap_resource(const Ref<Resource> &in_resource, HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> &in_remap_cache, const Ref<Resource> &in_fallback, Entity *in_for_scene);

	int find_node_by_path(const EntityPath &in_path) const;
	Variant get_property_value(int in_node, const StringName &in_property, bool &out_found, bool &out_node_deferred) const;
	bool is_node_in_group(int in_node, const StringName &in_group) const;
	bool is_connection(int in_node, const StringName &in_signal, int in_to_node, const StringName &in_to_method) const;

	void set_bundled_scene(const Dictionary &in_dictionary);
	Dictionary get_bundled_scene() const;

	Error pack(Entity *in_scene);

	void set_path(const String &in_path);
	String get_path() const;

	void clear();
	Error copy_from(const Ref<SceneState> &in_scene_state);

	bool can_instantiate() const;
	Entity *instantiate(GenEditState in_edit_state) const;

	Ref<SceneState> get_base_scene_state() const;

	//unbuild API

	int get_entity_count() const;
	StringName get_entity_type(int in_idx) const;
	StringName get_entity_name(int in_idx) const;
	EntityPath get_entity_path(int in_idx, bool in_for_parent = false) const;
	int32_t get_node_unique_id(int in_idx) const;
	PackedInt32Array get_node_id_path(int in_idx) const;
	PackedInt32Array get_node_parent_id_path(int in_idx) const;
	EntityPath get_entity_owner_path(int in_idx) const;
	PackedInt32Array get_node_owner_id_path(int in_idx) const;
	Ref<Prefab> get_entity_instance(int in_idx) const;
	String get_entity_instance_placeholder(int in_idx) const;
	bool is_entity_instance_placeholder(int in_idx) const;
	Vector<StringName> get_entity_groups(int in_idx) const;
	int get_entity_index(int in_idx) const;

	int get_entity_property_count(int in_idx) const;
	StringName get_entity_property_name(int in_idx, int in_prop) const;
	Variant get_entity_property_value(int in_idx, int in_prop) const;
	Vector<String> get_node_deferred_nodepath_properties(int in_idx) const;

	int get_connection_count() const;
	EntityPath get_connection_source(int in_idx) const;
	StringName get_connection_signal(int in_idx) const;
	EntityPath get_connection_target(int in_idx) const;
	StringName get_connection_method(int in_idx) const;

	PackedInt32Array get_connection_source_id_path(int in_idx) const;
	PackedInt32Array get_connection_target_id_path(int in_idx) const;

	int get_connection_flags(int in_idx) const;
	int get_connection_unbinds(int in_idx) const;
	Array get_connection_binds(int in_idx) const;

	bool has_connection(const EntityPath &in_node_from, const StringName &in_signal, const EntityPath &in_node_to, const StringName &in_method, bool in_no_inheritance = false);

	Vector<EntityPath> get_editable_instances() const;
	Ref<Resource> get_sub_resource(const String &in_path);
	Vector<Ref<Resource>> get_sub_resources();

	//build API

	int add_name(const StringName &in_name);
	int add_value(const Variant &in_value);
	int add_node_path(const EntityPath &in_path, const PackedInt32Array &in_uid_path);
	int add_node(int in_parent, int in_owner, int in_type, int in_name, int in_instance, int in_index, int32_t in_unique_id);
	void add_node_property(int in_node, int in_name, int in_value, bool in_deferred_node_path = false);
	void add_node_group(int in_node, int in_group);
	void set_base_scene(int in_idx);
	void add_connection(int in_from, int in_to, int in_signal, int in_method, int in_flags, int in_unbinds, const Vector<int> &in_binds);
	void add_editable_instance(const EntityPath &in_path);

	bool remove_group_references(const StringName &in_name);
	bool rename_group_references(const StringName &in_old_name, const StringName &in_new_name);
	HashSet<StringName> get_all_groups();

	virtual void set_last_modified_time(uint64_t in_time) { last_modified_time = in_time; }
	uint64_t get_last_modified_time() const { return last_modified_time; }

#ifdef TOOLS_ENABLED
	static void set_instantiation_warning_notify_func(InstantiationWarningNotify in_warn_notify) { instantiation_warn_notify = in_warn_notify; }
#endif

	SceneState();
};

DECLARE_VARIANT_ENUM(SceneState::GenEditState)

class Prefab : public Resource {
	ORBLIT_CLASS(Prefab, Resource);
	RES_BASE_EXTENSION("oscnb");
	friend class SceneState;

	Ref<SceneState> state;

	void _set_bundled_scene(const Dictionary &in_scene);
	Dictionary _get_bundled_scene() const;

protected:
	// The editor reloads scenes itself.
	virtual bool editor_can_reload_from_file() override { return false; }
	static void register_members();
	virtual void reset_state() override;

public:
	enum GenEditState {
		GEN_EDIT_STATE_DISABLED,
		GEN_EDIT_STATE_INSTANCE,
		GEN_EDIT_STATE_MAIN,
		GEN_EDIT_STATE_MAIN_INHERITED,
	};

	Error pack(Entity *in_scene);

	void clear();

	bool can_instantiate() const;
	Entity *instantiate(GenEditState in_edit_state = GEN_EDIT_STATE_DISABLED) const;

private:
	Entity *_instantiate(GenEditState in_edit_state, LocalVector<SceneState::DeferredEntityPathProperties> *out_parent_deferred_node_paths) const;

public:
	void recreate_state();
	void replace_state(Ref<SceneState> in_state);

	virtual void reload_from_file() override;

	virtual void set_path(const String &in_path, bool in_take_over = false) override;
	virtual void set_path_cache(const String &in_path) override;

#ifdef TOOLS_ENABLED
	virtual void set_last_modified_time(uint64_t in_time) override {
		Resource::set_last_modified_time(in_time);
		state->set_last_modified_time(in_time);
	}

	static HashSet<StringName> get_scene_groups(const String &in_path);
#endif
	Ref<SceneState> get_state() const;

	Prefab();
};

DECLARE_VARIANT_ENUM(Prefab::GenEditState)
