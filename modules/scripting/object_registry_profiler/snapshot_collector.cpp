/**************************************************************************/
/*  snapshot_collector.cpp                                                */

#include "snapshot_collector.h"

#include "core/debugger/engine_debugger.h"
#include "core/io/compression.h"
#include "core/os/time.h"
#include "core/script_api.h"
#include "core/version.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h" // IWYU pragma: keep. FIXME: Couldn't figure out how to make RequiredResult<T> equality checks be analyzed properly by include-cleaner.

void SnapshotCollector::initialize() {
	pending_snapshots.clear();
	EngineDebugger::register_message_capture("snapshot", EngineDebugger::Capture(nullptr, SnapshotCollector::parse_message));
}

void SnapshotCollector::deinitialize() {
	EngineDebugger::unregister_message_capture("snapshot");
	pending_snapshots.clear();
}

void SnapshotCollector::snapshot_objects(Array *in_arr, Dictionary &in_snapshot_context) {
	print_verbose("Starting to snapshot");
	in_arr->clear();

	// Gather all ObjectIDs first. The ObjectRegistry will be locked in debug_objects, so we can't serialize until it exits.

	// In rare cases, the object may be deleted as the snapshot is taken. So, we store the object's class name to give users a clue about what went wrong.
	LocalVector<Pair<ObjectID, StringName>> debugger_object_ids;
	debugger_object_ids.reserve(ObjectRegistry::get_object_count());

	ObjectRegistry::debug_objects(
			[](Object *in_obj, void *in_user_data) {
				LocalVector<Pair<ObjectID, StringName>> *debugger_object_ids_ptr = (LocalVector<Pair<ObjectID, StringName>> *)in_user_data;
				debugger_object_ids_ptr->push_back(Pair<ObjectID, StringName>(in_obj->get_instance_id(), in_obj->get_class_name()));
			},
			(void *)&debugger_object_ids);

	// Get SnapshotDataTransportObject from ObjectID list now that DB is unlocked.
	LocalVector<SnapshotDataTransportObject> debugger_objects;
	debugger_objects.reserve(debugger_object_ids.size());
	for (Pair<ObjectID, StringName> ids : debugger_object_ids) {
		ObjectID oid = ids.first;
		Object *obj = ObjectRegistry::get_instance(oid);
		if (unlikely(obj == nullptr)) {
			print_verbose(vformat("Object of class '%s' with ID %ud was found to be deleted after ObjectRegistry was snapshotted.", ids.second, (uint64_t)oid));
			continue;
		}

		if (ids.second == CACHED_NAME("EditorInterface")) {
			// The EditorInterface + EditorNode is _kind of_ constructed in a debug game, but many properties are null
			// We can prevent it from being constructed, but that would break other projects so better to just skip it.
			continue;
		}

		// This is the same way objects in the remote scene tree are serialized,
		// but here we add a few extra properties via the extra_debug_data dictionary.
		SnapshotDataTransportObject debug_data(obj);

		// If we're RefCounted, send over our RefCount too. Could add code here to add a few other interesting properties.
		RefCounted *ref = Object::cast_to<RefCounted>(obj);
		if (ref) {
			debug_data.extra_debug_data["ref_count"] = ref->get_reference_count();
		}

		Entity *node = Object::cast_to<Entity>(obj);
		if (node) {
			debug_data.extra_debug_data["node_name"] = node->get_name();
			if (node->get_parent() != nullptr) {
				debug_data.extra_debug_data["node_parent"] = node->get_parent()->get_instance_id();
			}

			debug_data.extra_debug_data["node_is_scene_root"] = Stage::get_singleton()->get_root() == node;

			Array children;
			for (int i = 0; i < node->get_child_count(); i++) {
				children.push_back(node->get_child(i)->get_instance_id());
			}
			debug_data.extra_debug_data["node_children"] = children;
		}

		debugger_objects.push_back(debug_data);
	}

	// Add a header to the snapshot with general data about the state of the game, not tied to any particular object.
	in_snapshot_context["mem_usage"] = Memory::get_mem_usage();
	in_snapshot_context["mem_max_usage"] = Memory::get_mem_max_usage();
	in_snapshot_context["timestamp"] = Time::get_singleton()->get_unix_time_from_system();
	in_snapshot_context["game_version"] = get_orblit_version_string();
	in_arr->push_back(in_snapshot_context);
	for (SnapshotDataTransportObject &debug_data : debugger_objects) {
		debug_data.serialize(*in_arr);
		in_arr->push_back(debug_data.extra_debug_data);
	}

	print_verbose("Snapshot size: " + String::num_uint64(in_arr->size()));
}

Error SnapshotCollector::parse_message(void *in_user, const String &in_msg_arg, const Array &in_args, bool &out_captured) {
	out_captured = true;
	if (in_msg_arg == "request_prepare_snapshot") {
		int request_id = in_args[0];
		Dictionary snapshot_context;
		snapshot_context["editor_version"] = (String)in_args[1];
		Array objects;
		snapshot_objects(&objects, snapshot_context);
		// Debugger networking has a limit on both how many objects can be queued to send and how
		// many bytes can be queued to send. Serializing to a string means we never hit the object
		// limit, and only have to deal with the byte limit.
		// Compress the snapshot in the game client to make sending the snapshot from game to editor a little faster.
		ScriptApi::Marshalls *m = ScriptApi::Marshalls::get_singleton();
		Vector<uint8_t> objs_buffer = m->base64_to_raw(m->variant_to_base64(objects));
		Vector<uint8_t> objs_buffer_compressed;
		objs_buffer_compressed.resize(objs_buffer.size());
		int new_size = Compression::compress(objs_buffer_compressed.ptrw(), objs_buffer.ptrw(), objs_buffer.size(), Compression::MODE_DEFLATE);
		objs_buffer_compressed.resize(new_size);
		pending_snapshots[request_id] = objs_buffer_compressed;

		// Tell the editor how long the snapshot is.
		Array resp = { request_id, pending_snapshots[request_id].size() };
		EngineDebugger::get_singleton()->send_message("snapshot:snapshot_prepared", resp);

	} else if (in_msg_arg == "request_snapshot_chunk") {
		int request_id = in_args[0];
		int begin = in_args[1];
		int end = in_args[2];

		Array resp = { request_id, pending_snapshots[request_id].slice(begin, end) };
		EngineDebugger::get_singleton()->send_message("snapshot:snapshot_chunk", resp);

		// If we sent the last part of the string, delete it locally.
		if (end >= pending_snapshots[request_id].size()) {
			pending_snapshots.erase(request_id);
		}
	} else {
		out_captured = false;
	}
	return OK;
}

String SnapshotCollector::get_orblit_version_string() {
	String hash = String(ORBLIT_VERSION_HASH);
	if (hash.length() != 0) {
		hash = " " + vformat("[%s]", hash.left(9));
	}
	return "v" ORBLIT_VERSION_FULL_BUILD + hash;
}
