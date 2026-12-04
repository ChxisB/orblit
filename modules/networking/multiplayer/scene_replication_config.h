/**************************************************************************/
/*  scene_replication_config.h                                            */

#pragma once

#include "core/io/resource.h"
#include "core/variant/typed_array.h"

class SceneReplicationConfig : public Resource {
	ORBLIT_CLASS(SceneReplicationConfig, Resource);
	OBJ_SAVE_TYPE(SceneReplicationConfig);
	RES_BASE_EXTENSION("repl");

public:
	enum ReplicationMode {
		REPLICATION_MODE_NEVER,
		REPLICATION_MODE_ALWAYS,
		REPLICATION_MODE_ON_CHANGE,
	};

private:
	struct ReplicationProperty {
		EntityPath name;
		bool spawn = true;
		ReplicationMode mode = REPLICATION_MODE_ALWAYS;

		bool operator==(const ReplicationProperty &in_to) {
			return name == in_to.name;
		}

		ReplicationProperty() {}

		ReplicationProperty(const EntityPath &in_name_arg) {
			name = in_name_arg;
		}
	};

	List<ReplicationProperty> properties;
	List<EntityPath> spawn_props;
	List<EntityPath> sync_props;
	List<EntityPath> watch_props;
	bool dirty = false;

	void _update();

protected:
	static void register_members();

	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

public:
	virtual void reset_state() override; // Required since we use variable amount of properties.

	TypedArray<EntityPath> get_properties() const;

	void add_property(const EntityPath &in_path, int in_index = -1);
	void remove_property(const EntityPath &in_path);
	bool has_property(const EntityPath &in_path) const;

	int property_get_index(const EntityPath &in_path) const;
	bool property_get_spawn(const EntityPath &in_path);
	void property_set_spawn(const EntityPath &in_path, bool in_enabled);

	ReplicationMode property_get_replication_mode(const EntityPath &in_path);
	void property_set_replication_mode(const EntityPath &in_path, ReplicationMode in_mode);

	const List<EntityPath> &get_spawn_properties();
	const List<EntityPath> &get_sync_properties();
	const List<EntityPath> &get_watch_properties();

	SceneReplicationConfig() {}
};

DECLARE_VARIANT_ENUM(SceneReplicationConfig::ReplicationMode);
