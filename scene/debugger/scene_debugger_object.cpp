/**************************************************************************/
/*  scene_debugger_object.cpp                                             */

#ifdef DEBUG_ENABLED

#include "scene_debugger_object.h"

#include "core/debugger/debugger_marshalls.h"
#include "core/io/marshalls.h"
#include "core/object/script_language.h"
#include "scene/stage/entity.h"

SceneDebuggerObject::SceneDebuggerObject(Object *in_obj) {
	if (!in_obj) {
		return;
	}

	id = in_obj->get_instance_id();
	class_name = in_obj->get_class();

	if (ScriptInstance *si = in_obj->get_script_instance()) {
		// Read script instance constants and variables.
		if (si->get_script() != nullptr) {
			Script *s = si->get_script();
			_parse_script_properties(s, si);
		}
	}

	if (Entity *node = Object::cast_to<Entity>(in_obj)) {
		{
			PropertyInfo pi(Variant::STRING_NAME, "name", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE);
			properties.push_back(SceneDebuggerProperty(pi, node->get_name()));
		}

		// For debugging multiplayer.
		{
			PropertyInfo pi(Variant::INT, String("Entity/multiplayer_authority"), PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY);
			properties.push_back(SceneDebuggerProperty(pi, node->get_multiplayer_authority()));
		}

		// Add specialized EntityPath info (if inside tree).
		if (node->is_inside_stage()) {
			PropertyInfo pi(Variant::ENTITY_PATH, String("Entity/path"));
			properties.push_back(SceneDebuggerProperty(pi, node->get_path()));
		} else { // Can't ask for path if a node is not in tree.
			PropertyInfo pi(Variant::STRING, String("Entity/path"));
			properties.push_back(SceneDebuggerProperty(pi, "[Orphan]"));
		}
	} else if (Script *s = Object::cast_to<Script>(in_obj)) {
		// Add script constants (no instance).
		_parse_script_properties(s, nullptr);
	}

	// Add base object properties.
	List<PropertyInfo> pinfo;
	in_obj->get_property_list(&pinfo, true);
	for (PropertyInfo &E : pinfo) {
		const Variant &m = in_obj->get(E.name);

		if (!m.is_null() && E.type == Variant::OBJECT && E.hint == PROPERTY_HINT_ENTITY_TYPE && E.usage & PROPERTY_USAGE_EDITOR) {
			E.hint_string = DebuggerMarshalls::parse_type_from_variant(m);
		}

		if (E.usage & (PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY)) {
			properties.push_back(SceneDebuggerProperty(E, m));
		}
	}
}

void SceneDebuggerObject::_parse_script_properties(Script *in_script, ScriptInstance *in_instance) {
	typedef HashMap<const Script *, HashSet<StringName>> ScriptMemberMap;
	typedef HashMap<const Script *, HashMap<StringName, Variant>> ScriptConstantsMap;

	ScriptMemberMap members;
	if (in_instance) {
		members[in_script] = HashSet<StringName>();
		in_script->get_members(&(members[in_script]));
	}

	ScriptConstantsMap constants;
	constants[in_script] = HashMap<StringName, Variant>();
	in_script->get_constants(&(constants[in_script]));

	Ref<Script> base = in_script->get_base_script();
	while (base.is_valid()) {
		if (in_instance) {
			members[base.ptr()] = HashSet<StringName>();
			base->get_members(&(members[base.ptr()]));
		}

		constants[base.ptr()] = HashMap<StringName, Variant>();
		base->get_constants(&(constants[base.ptr()]));

		base = base->get_base_script();
	}

	HashSet<String> exported_members;
	HashMap<String, PropertyInfo> non_exported_members;

	if (in_instance) {
		List<PropertyInfo> pinfo;
		in_instance->get_property_list(&pinfo);
		for (const PropertyInfo &E : pinfo) {
			if (E.usage & (PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_CATEGORY)) {
				exported_members.insert(E.name);
			} else {
				PropertyInfo pi = E;
				pi.usage |= PROPERTY_USAGE_EDITOR;
				non_exported_members.insert(E.name, pi);
			}
		}
	}

	// Members
	for (KeyValue<const Script *, HashSet<StringName>> sm : members) {
		for (const StringName &E : sm.value) {
			if (exported_members.has(E)) {
				continue; // Exported variables already show up in the inspector.
			}
			if (String(E).begins_with("@")) {
				continue; // Skip groups.
			}

			Variant m;
			if (in_instance->get(E, m)) {
				const String script_path = sm.key == in_script ? "" : sm.key->get_path().get_file() + "/";
				if (!m.is_null() && m.get_type() == Variant::OBJECT) {
					PropertyInfo pi(m.get_type(), "Members/" + script_path + E, PROPERTY_HINT_OBJECT_ID, DebuggerMarshalls::parse_type_from_variant(m));
					properties.push_back(SceneDebuggerProperty(pi, m));
				} else {
					PropertyInfo pi;
					const PropertyInfo *pi_ptr = non_exported_members.getptr(E);
					if (pi_ptr == nullptr) {
						pi.type = m.get_type();
					} else {
						pi = *pi_ptr;
					}
					pi.name = "Members/" + script_path + E;

					properties.push_back(SceneDebuggerProperty(pi, m));
				}
			}
		}
	}
	// Constants
	for (KeyValue<const Script *, HashMap<StringName, Variant>> &sc : constants) {
		for (const KeyValue<StringName, Variant> &E : sc.value) {
			const String script_path = sc.key == in_script ? "" : sc.key->get_path().get_file() + "/";
			if (!E.value.is_null() && E.value.get_type() == Variant::OBJECT) {
				PropertyInfo pi(E.value.get_type(), "Constants/" + E.key, PROPERTY_HINT_OBJECT_ID, DebuggerMarshalls::parse_type_from_variant(E.value), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY);
				properties.push_back(SceneDebuggerProperty(pi, E.value));
			} else {
				PropertyInfo pi(E.value.get_type(), "Constants/" + script_path + E.key);
				pi.usage |= PROPERTY_USAGE_READ_ONLY;

				properties.push_back(SceneDebuggerProperty(pi, E.value));
			}
		}
	}
}

void SceneDebuggerObject::serialize(Array &out_arr, int in_max_size) {
	Array send_props;
	for (SceneDebuggerProperty &property : properties) {
		const PropertyInfo &pi = property.first;
		Variant &var = property.second;

		Ref<Resource> res = var;

		Array prop = { pi.name, pi.type };
		PropertyHint hint = pi.hint;
		String hint_string = pi.hint_string;

		if (res.is_valid()) {
			hint_string = res->get_class();
			// Check the script to see if there's a custom class name.
			ScriptInstance *si = res->get_script_instance();
			if (si) {
				Ref<Script> script = si->get_script();
				while (script.is_valid()) {
					if (!script->get_global_name().is_empty()) {
						hint_string = script->get_global_name();
						break;
					}
					script = script->get_base_script();
				}
			}
		}

		if (res.is_valid() && !res->get_path().is_empty()) {
			// HACK: Overwrite `PropertyInfo` with the current runtime type.
			// This allows untyped variables to be displayed correctly.
			prop[1] = Variant::OBJECT;

			var = res->get_path();
		} else { //only send information that can be sent..
			int len = 0; //test how big is this to encode
			encode_variant(var, nullptr, len);
			if (len > in_max_size) { //limit to max size
				hint = PROPERTY_HINT_OBJECT_TOO_BIG;
				hint_string = "";
				var = Variant();
			}
		}
		prop.push_back(hint);
		prop.push_back(hint_string);
		prop.push_back(pi.usage);
		prop.push_back(var);
		send_props.push_back(prop);
	}
	out_arr.push_back(uint64_t(id));
	out_arr.push_back(class_name);
	out_arr.push_back(send_props);
}

#define CHECK_TYPE(in_what, in_type_arg) RETURN_IF(in_what.get_type() != Variant::in_type_arg)

void SceneDebuggerObject::deserialize(const Array &in_arr) {
	RETURN_IF(in_arr.size() < 3);
	CHECK_TYPE(in_arr[0], INT);
	CHECK_TYPE(in_arr[1], STRING);
	CHECK_TYPE(in_arr[2], ARRAY);

	deserialize(uint64_t(in_arr[0]), in_arr[1], in_arr[2]);
}

void SceneDebuggerObject::deserialize(uint64_t in_id_arg, const String &in_class_name, const Array &in_props) {
	id = in_id_arg;
	class_name = in_class_name;

	for (int i = 0; i < in_props.size(); i++) {
		CHECK_TYPE(in_props[i], ARRAY);
		Array prop = in_props[i];

		RETURN_IF(prop.size() != 6);
		CHECK_TYPE(prop[0], STRING);
		CHECK_TYPE(prop[1], INT);
		CHECK_TYPE(prop[2], INT);
		CHECK_TYPE(prop[3], STRING);
		CHECK_TYPE(prop[4], INT);

		PropertyInfo pinfo;
		pinfo.name = prop[0];
		pinfo.type = Variant::Type(int(prop[1]));
		pinfo.hint = PropertyHint(int(prop[2]));
		pinfo.hint_string = prop[3];
		pinfo.usage = PropertyUsageFlags(int(prop[4]));
		Variant var = prop[5];

		if (pinfo.type == Variant::OBJECT) {
			if (var.is_zero()) {
				var = Ref<Resource>();
			} else if (var.get_type() == Variant::OBJECT) {
				if (((Object *)var)->is_class("EncodedObjectAsID")) {
					var = Object::cast_to<EncodedObjectAsID>(var)->get_object_id();
					pinfo.type = var.get_type();
					pinfo.hint = PROPERTY_HINT_OBJECT_ID;
					if (pinfo.hint_string.is_empty()) {
						pinfo.hint_string = "Object";
					}
				}
			}
		}
		properties.push_back(SceneDebuggerProperty(pinfo, var));
	}
}

SceneDebuggerTree::SceneDebuggerTree(Entity *in_root) {
	// Flatten tree into list, depth first, use stack to avoid recursion.
	List<Entity *> stack;
	stack.push_back(in_root);
	bool is_root = true;
	const StringName &is_visible_in_tree_sn = CACHED_NAME("is_visible_in_stage");
	while (stack.size()) {
		Entity *n = stack.front()->get();
		stack.pop_front();

		int count = n->get_child_count();
		for (int i = 0; i < count; i++) {
			stack.push_front(n->get_child(count - i - 1));
		}

		int view_flags = 0;
		if (is_root) {
			// Prevent root window visibility from being changed.
			is_root = false;
		} else if (n->has_method(SCENE_NAME(is_visible))) {
			const Variant visible = n->call(SCENE_NAME(is_visible));
			if (visible.get_type() == Variant::BOOL) {
				view_flags = RemoteNode::VIEW_HAS_VISIBLE_METHOD;
				view_flags |= uint8_t(visible) * RemoteNode::VIEW_VISIBLE;
			}
			if (n->has_method(is_visible_in_tree_sn)) {
				const Variant visible_in_tree = n->call(is_visible_in_tree_sn);
				if (visible_in_tree.get_type() == Variant::BOOL) {
					view_flags |= uint8_t(visible_in_tree) * RemoteNode::VIEW_VISIBLE_IN_TREE;
				}
			}
		}

		String class_name;
		ScriptInstance *script_instance = n->get_script_instance();
		if (script_instance) {
			Ref<Script> script = script_instance->get_script();
			if (script.is_valid()) {
				class_name = script->get_global_name();

				if (class_name.is_empty()) {
					// If there is no class_name in this script we just take the script path.
					class_name = script->get_path();
				}
			}
		}
		nodes.push_back(RemoteNode(count, n->get_name(), class_name.is_empty() ? n->get_class() : class_name, n->get_instance_id(), n->get_scene_file_path(), view_flags));
	}
}

void SceneDebuggerTree::serialize(Array &in_arr) {
	for (const RemoteNode &n : nodes) {
		in_arr.push_back(n.child_count);
		in_arr.push_back(n.name);
		in_arr.push_back(n.type_name);
		in_arr.push_back(n.id);
		in_arr.push_back(n.scene_file_path);
		in_arr.push_back(n.view_flags);
	}
}

void SceneDebuggerTree::deserialize(const Array &in_arr) {
	int idx = 0;
	while (in_arr.size() > idx) {
		RETURN_IF(in_arr.size() < 6);
		CHECK_TYPE(in_arr[idx], INT); // child_count.
		CHECK_TYPE(in_arr[idx + 1], STRING); // name.
		CHECK_TYPE(in_arr[idx + 2], STRING); // type_name.
		CHECK_TYPE(in_arr[idx + 3], INT); // id.
		CHECK_TYPE(in_arr[idx + 4], STRING); // scene_file_path.
		CHECK_TYPE(in_arr[idx + 5], INT); // view_flags.
		nodes.push_back(RemoteNode(in_arr[idx], in_arr[idx + 1], in_arr[idx + 2], in_arr[idx + 3], in_arr[idx + 4], in_arr[idx + 5]));
		idx += 6;
	}
}

#undef CHECK_TYPE

#endif // DEBUG_ENABLED
