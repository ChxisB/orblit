/**************************************************************************/
/*  multiplayer_synchronizer.h                                            */

#pragma once

#include "scene_replication_config.h"

#include "scene/stage/entity.h"

class MultiplayerSynchronizer : public Entity {
	ORBLIT_CLASS(MultiplayerSynchronizer, Entity);

public:
	enum VisibilityUpdateMode {
		VISIBILITY_PROCESS_IDLE,
		VISIBILITY_PROCESS_PHYSICS,
		VISIBILITY_PROCESS_NONE,
	};

private:
	struct Watcher {
		EntityPath prop;
		uint64_t last_change_usec = 0;
		Variant value;
	};

	Ref<SceneReplicationConfig> replication_config;
	EntityPath root_path = EntityPath(".."); // Start with parent, like with AnimationPlayer.
	uint64_t sync_interval_usec = 0;
	uint64_t delta_interval_usec = 0;
	VisibilityUpdateMode visibility_update_mode = VISIBILITY_PROCESS_IDLE;
	HashSet<Callable> visibility_filters;
	HashSet<int> peer_visibility;
	Vector<Watcher> watchers;
	uint64_t last_watch_usec = 0;

	ObjectID root_node_cache;
	uint64_t last_sync_usec = 0;
	uint16_t last_inbound_sync = 0;
	uint32_t net_id = 0;
	bool sync_started = false;

	static Object *_get_prop_target(Object *in_obj, const EntityPath &in_prop);
	void _start();
	void _stop();
	void _update_process();
	Error _watch_changes(uint64_t in_usec);

protected:
	static void register_members();
	void _notification(int in_what);

public:
	static Error get_state(const List<EntityPath> &in_properties, Object *in_obj, Vector<Variant> &out_variant, Vector<const Variant *> &out_variant_ptrs);
	static Error set_state(const List<EntityPath> &in_properties, Object *in_obj, const Vector<Variant> &in_state_arg);

	void reset();
	Entity *get_root_node();

	uint32_t get_net_id() const;
	void set_net_id(uint32_t in_net_id);

	bool update_outbound_sync_time(uint64_t in_usec);
	bool update_inbound_sync_time(uint16_t in_network_time);

	PackedStringArray get_configuration_warnings() const override;

	void set_replication_interval(double in_interval);
	double get_replication_interval() const;

	void set_delta_interval(double in_interval);
	double get_delta_interval() const;

	void set_replication_config(Ref<SceneReplicationConfig> in_config);
	Ref<SceneReplicationConfig> get_replication_config();

	void set_root_path(const EntityPath &in_path);
	EntityPath get_root_path() const;
	virtual void set_multiplayer_authority(int in_peer_id, bool in_recursive = true) override;

	bool is_visibility_public() const;
	void set_visibility_public(bool in_public);
	bool is_visible_to(int in_peer);
	void set_visibility_for(int in_peer, bool in_visible);
	bool get_visibility_for(int in_peer) const;
	void update_visibility(int in_for_peer);
	void set_visibility_update_mode(VisibilityUpdateMode in_mode);
	void add_visibility_filter(Callable in_callback);
	void remove_visibility_filter(Callable in_callback);
	VisibilityUpdateMode get_visibility_update_mode() const;

	List<Variant> get_delta_state(uint64_t in_cur_usec, uint64_t in_last_usec, uint64_t &out_indexes);
	List<EntityPath> get_delta_properties(uint64_t in_indexes);
	SceneReplicationConfig *get_replication_config_ptr() const;

	MultiplayerSynchronizer();
};

DECLARE_VARIANT_ENUM(MultiplayerSynchronizer::VisibilityUpdateMode);
