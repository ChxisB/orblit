/**************************************************************************/
/*  scene_debugger_object.h                                               */

#pragma once

#ifdef DEBUG_ENABLED

#include "core/containers/list.h"
#include "core/containers/pair.h"
#include "core/object/object.h"
#include "core/string/ustring.h"

class Entity;
class Script;

class SceneDebuggerObject {
private:
	void _parse_script_properties(Script *in_script, ScriptInstance *in_instance);

public:
	typedef Pair<PropertyInfo, Variant> SceneDebuggerProperty;
	ObjectID id;
	String class_name;
	List<SceneDebuggerProperty> properties;

	SceneDebuggerObject(ObjectID in_id_arg);
	SceneDebuggerObject(Object *in_obj);
	SceneDebuggerObject() {}

	void serialize(Array &out_arr, int in_max_size = 1 << 20);
	void deserialize(const Array &in_arr);
	void deserialize(uint64_t in_id_arg, const String &in_class_name, const Array &in_props);
};

class SceneDebuggerTree {
public:
	struct RemoteNode {
		int child_count = 0;
		String name;
		String type_name;
		ObjectID id;
		String scene_file_path;
		uint8_t view_flags = 0;

		enum ViewFlags {
			VIEW_HAS_VISIBLE_METHOD = 1 << 1,
			VIEW_VISIBLE = 1 << 2,
			VIEW_VISIBLE_IN_TREE = 1 << 3,
		};

		RemoteNode(int in_child, const String &in_name_arg, const String &in_type_arg, ObjectID in_id_arg, const String in_scene_file_path, int in_view_flags) {
			child_count = in_child;
			name = in_name_arg;
			type_name = in_type_arg;
			id = in_id_arg;

			scene_file_path = in_scene_file_path;
			view_flags = in_view_flags;
		}

		RemoteNode() {}
	};

	List<RemoteNode> nodes;

	void serialize(Array &out_arr);
	void deserialize(const Array &in_arr);
	SceneDebuggerTree(Entity *in_root);
	SceneDebuggerTree() {}
};
#endif // DEBUG_ENABLED
