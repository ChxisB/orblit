/**************************************************************************/
/*  snapshot_collector.h                                                  */

#pragma once

#include "core/variant/dictionary.h"
#include "scene/debugger/scene_debugger_object.h"

struct SnapshotDataTransportObject : public SceneDebuggerObject {
	SnapshotDataTransportObject() {}
	SnapshotDataTransportObject(Object *in_obj) :
			SceneDebuggerObject(in_obj) {}

	Dictionary extra_debug_data;
};

class SnapshotCollector {
	inline static HashMap<int, Vector<uint8_t>> pending_snapshots;

public:
	static void snapshot_objects(Array *in_arr, Dictionary &in_snapshot_context);
	static Error parse_message(void *in_user, const String &in_msg_arg, const Array &in_args, bool &out_captured);
	static void initialize();
	static void deinitialize();
	static String get_orblit_version_string();
};
