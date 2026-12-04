/**************************************************************************/
/*  snapshot_data.h                                                       */

#pragma once

#include "editor/debugger/editor_debugger_inspector.h"

class GameStateSnapshot;

class SnapshotDataObject : public Object {
	ORBLIT_CLASS(SnapshotDataObject, Object);

	HashSet<ObjectID> _unique_references(const HashMap<String, ObjectID> &in_refs);
	String _get_script_name(Ref<Script> in_script);

public:
	GameStateSnapshot *snapshot = nullptr;
	Dictionary extra_debug_data;
	HashMap<String, ObjectID> outbound_references;
	HashMap<String, ObjectID> inbound_references;

	HashSet<ObjectID> get_unique_outbound_refernces();
	HashSet<ObjectID> get_unique_inbound_references();

	uint64_t remote_object_id = 0;
	String type_name;
	String remote_name;
	String remote_path;
	LocalVector<PropertyInfo> prop_list;
	HashMap<StringName, Variant> prop_values;
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	struct ResourceCache {
		HashMap<String, Ref<Resource>> cache;
		int misses = 0;
		int hits = 0;
	};

	SnapshotDataObject(SceneDebuggerObject &in_obj, GameStateSnapshot *in_snapshot, ResourceCache &resource_cache);

	String get_name();
	String get_node_path();
	bool is_refcounted();
	bool is_node();
	bool is_class(const String &in_base_class);

protected:
	// Snapshots are inherently read-only. Can't edit the past.
	bool _is_read_only() { return true; }
	static void register_members();
};

class GameStateSnapshot : public RefCounted {
	ORBLIT_CLASS(GameStateSnapshot, RefCounted);

	void _get_outbound_references(Variant &in_var_arg, HashMap<String, ObjectID> &out_ret_val, const String &in_current_path = "");
	void _get_rc_cycles(SnapshotDataObject *in_obj, SnapshotDataObject *in_source_obj, HashSet<SnapshotDataObject *> in_traversed_objs, LocalVector<String> &out_ret_val, const String &in_current_path = "");

public:
	String name;
	HashMap<ObjectID, SnapshotDataObject *> objects;
	Dictionary snapshot_context;

	static Ref<GameStateSnapshot> create_ref(const String &in_snapshot_name, const Vector<uint8_t> &in_snapshot_buffer);
	~GameStateSnapshot();

	void recompute_references();
};
