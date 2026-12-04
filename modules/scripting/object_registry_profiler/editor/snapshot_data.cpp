/**************************************************************************/
/*  snapshot_data.cpp                                                     */

#include "snapshot_data.h"

#include "core/io/compression.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/script_api.h"
#include "scene/debugger/scene_debugger_object.h"

#include <zlib.h>

SnapshotDataObject::SnapshotDataObject(SceneDebuggerObject &in_obj, GameStateSnapshot *in_snapshot, ResourceCache &resource_cache) :
		snapshot(in_snapshot) {
	remote_object_id = in_obj.id;
	type_name = in_obj.class_name;
	remote_name = vformat("<%s:%d> ", type_name, remote_object_id) + TTR("(Runtime Instance)");
	remote_path = "";
	bool is_node = ClassRegistry::is_parent_class(type_name, "Entity");
	bool is_resource = ClassRegistry::is_parent_class(type_name, "Resource");

	for (const SceneDebuggerObject::SceneDebuggerProperty &prop : in_obj.properties) {
		PropertyInfo pinfo = prop.first;
		Variant pvalue = prop.second;

		if (is_node && pinfo.name == "name") {
			remote_name = pvalue;
		} else if (is_node && pinfo.name == "Entity/path") {
			remote_path = pvalue;
		} else if (is_resource && pinfo.name == "resource_path") {
			remote_path = pvalue;
			if (!remote_path.is_empty()) {
				remote_name = remote_path.get_file();
			}
		}

		if (pinfo.type == Variant::OBJECT && pvalue.is_string()) {
			String path = pvalue;
			// If a resource is followed by a ::, it is a nested resource (like a sub_resource in a .oscn file).
			// To get a reference to it, first we load the parent resource (the .oscn, for example), then,
			// we load the child resource. The parent resource (dependency) should not be destroyed before the child
			// resource (pvalue) is loaded.
			if (path.is_resource_file()) {
				// Built-in resource.
				String base_path = path.get_slice("::", 0);
				if (!resource_cache.cache.has(base_path)) {
					if (ResourceLoader::exists(path)) {
						resource_cache.cache[base_path] = ResourceLoader::load(base_path);
					}
					resource_cache.misses++;
				} else {
					resource_cache.hits++;
				}
			}
			if (!resource_cache.cache.has(path)) {
				if (ResourceLoader::exists(path)) {
					resource_cache.cache[path] = ResourceLoader::load(path);
				}
				resource_cache.misses++;
			} else {
				resource_cache.hits++;
			}
			pvalue = resource_cache.cache[path];

			if (pinfo.hint_string == "Script") {
				if (get_script() != pvalue) {
					set_script(Ref<RefCounted>());
					Ref<Script> scr(pvalue);
					if (scr.is_valid()) {
						ScriptInstance *scr_instance = scr->placeholder_instance_create(this);
						if (scr_instance) {
							set_script_instance(scr_instance);
						}
					}
				}
			}
		}
		prop_list.push_back(pinfo);
		prop_values[pinfo.name] = pvalue;
	}
}

bool SnapshotDataObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	String name = in_name_arg;

	if (name.begins_with("Metadata/")) {
		name = name.replace_first("Metadata/", "metadata/");
	}
	if (!prop_values.has(name)) {
		return false;
	}

	out_ret = prop_values[in_name_arg];
	return true;
}

void SnapshotDataObject::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	in_list_arg->clear(); // Sorry, don't want any categories.
	for (const PropertyInfo &prop : prop_list) {
		if (prop.name == "script") {
			// Skip the script property, it's always added by the non-virtual method.
			continue;
		}

		in_list_arg->push_back(prop);
	}
}

void SnapshotDataObject::register_members() {
	ClassRegistry::bind_method(D_METHOD("_is_read_only"), &SnapshotDataObject::_is_read_only);
}

String SnapshotDataObject::get_node_path() {
	if (!is_node()) {
		return "";
	}
	SnapshotDataObject *current = this;
	String path;

	while (true) {
		String current_node_name = current->extra_debug_data["node_name"];
		if (current_node_name != "") {
			if (path != "") {
				path = current_node_name + "/" + path;
			} else {
				path = current_node_name;
			}
		}
		if (!current->extra_debug_data.has("node_parent")) {
			break;
		}
		current = snapshot->objects[current->extra_debug_data["node_parent"]];
	}
	return path;
}

String SnapshotDataObject::_get_script_name(Ref<Script> in_script) {
	return in_script->get_global_name();
}

String SnapshotDataObject::get_name() {
	if (!remote_name.is_empty()) {
		return remote_name;
	}
	String found_type_name = type_name;

	// Ideally, we will name it after the script attached to it.
	Ref<Script> maybe_script = get_script();
	if (maybe_script.is_valid()) {
		String full_name;
		while (maybe_script.is_valid()) {
			String global_name = _get_script_name(maybe_script);
			if (global_name != "") {
				if (full_name != "") {
					full_name = global_name + "/" + full_name;
				} else {
					full_name = global_name;
				}
			}
			maybe_script = maybe_script->get_base_script().ptr();
		}

		found_type_name = type_name + "/" + full_name;
	}

	return found_type_name + "_" + uitos(remote_object_id);
}

bool SnapshotDataObject::is_refcounted() {
	return is_class(RefCounted::get_static_class_name());
}

bool SnapshotDataObject::is_node() {
	return is_class(Entity::get_static_class_name());
}

bool SnapshotDataObject::is_class(const String &in_base_class) {
	return ClassRegistry::is_parent_class(type_name, in_base_class);
}

HashSet<ObjectID> SnapshotDataObject::_unique_references(const HashMap<String, ObjectID> &in_refs) {
	HashSet<ObjectID> obj_set;

	for (const KeyValue<String, ObjectID> &pair : in_refs) {
		obj_set.insert(pair.value);
	}

	return obj_set;
}

HashSet<ObjectID> SnapshotDataObject::get_unique_outbound_refernces() {
	return _unique_references(outbound_references);
}

HashSet<ObjectID> SnapshotDataObject::get_unique_inbound_references() {
	return _unique_references(inbound_references);
}

void GameStateSnapshot::_get_outbound_references(Variant &in_var_arg, HashMap<String, ObjectID> &out_ret_val, const String &in_current_path) {
	String path_divider = in_current_path.size() > 0 ? "/" : ""; // Make sure we don't start with a /.
	switch (in_var_arg.get_type()) {
		case Variant::Type::INT:
		case Variant::Type::OBJECT: { // Means ObjectID.
			ObjectID as_id = ObjectID((uint64_t)in_var_arg);
			if (!objects.has(as_id)) {
				return;
			}
			out_ret_val[in_current_path] = as_id;
			break;
		}
		case Variant::Type::DICTIONARY: {
			Dictionary dict = (Dictionary)in_var_arg;
			LocalVector<Variant> keys = dict.get_key_list();
			for (Variant &k : keys) {
				// The dictionary key _could be_ an object. If it is, we name the key property with the same name as the value, but with _key appended to it.
				_get_outbound_references(k, out_ret_val, in_current_path + path_divider + (String)k + "_key");
				Variant v = dict.get(k, Variant());
				_get_outbound_references(v, out_ret_val, in_current_path + path_divider + (String)k);
			}
			break;
		}
		case Variant::Type::ARRAY: {
			Array arr = (Array)in_var_arg;
			int i = 0;
			for (Variant &v : arr) {
				_get_outbound_references(v, out_ret_val, in_current_path + path_divider + itos(i));
				i++;
			}
			break;
		}
		default: {
			break;
		}
	}
}

void GameStateSnapshot::_get_rc_cycles(
		SnapshotDataObject *in_obj,
		SnapshotDataObject *in_source_obj,
		HashSet<SnapshotDataObject *> in_traversed_objs,
		LocalVector<String> &out_ret_val,
		const String &in_current_path) {
	// We're at the end of this branch and it was a cycle.
	if (in_obj == in_source_obj && in_current_path != "") {
		out_ret_val.push_back(in_current_path);
		return;
	}

	// Go through each of our children and try traversing them.
	for (const KeyValue<String, ObjectID> &next_child : in_obj->outbound_references) {
		SnapshotDataObject *next_obj = in_obj->snapshot->objects[next_child.value];
		String next_name = next_obj == in_source_obj ? "self" : next_obj->get_name();
		String current_name = in_obj == in_source_obj ? "self" : in_obj->get_name();
		String child_path = current_name + "[\"" + next_child.key + U"\"] → " + next_name;
		if (in_current_path != "") {
			child_path = in_current_path + "\n" + child_path;
		}

		SnapshotDataObject *next = objects[next_child.value];
		if (next != nullptr && next->is_class(RefCounted::get_static_class_name()) && !next->is_class("WeakRef") && !in_traversed_objs.has(next)) {
			HashSet<SnapshotDataObject *> traversed_copy(in_traversed_objs);
			if (in_obj != in_source_obj) {
				traversed_copy.insert(in_obj);
			}
			_get_rc_cycles(next, in_source_obj, std::move(traversed_copy), out_ret_val, child_path);
		}
	}
}

void GameStateSnapshot::recompute_references() {
	for (const KeyValue<ObjectID, SnapshotDataObject *> &obj : objects) {
		Dictionary values;
		for (const KeyValue<StringName, Variant> &kv : obj.value->prop_values) {
			// Should only ever be one entry in this context.
			values[kv.key] = kv.value;
		}

		Variant values_variant(values);
		HashMap<String, ObjectID> refs;
		_get_outbound_references(values_variant, refs);

		obj.value->outbound_references = refs;

		for (const KeyValue<String, ObjectID> &kv : refs) {
			// Get the guy we are pointing to, and indicate the name of _our_ property that is pointing to them.
			if (objects.has(kv.value)) {
				objects[kv.value]->inbound_references[kv.key] = obj.key;
			}
		}
	}

	for (const KeyValue<ObjectID, SnapshotDataObject *> &obj : objects) {
		if (!obj.value->is_class(RefCounted::get_static_class_name()) || obj.value->is_class("WeakRef")) {
			continue;
		}
		LocalVector<String> cycles;

		_get_rc_cycles(obj.value, obj.value, HashSet<SnapshotDataObject *>(), cycles, "");
		Array cycles_array;
		for (const String &cycle : cycles) {
			cycles_array.push_back(cycle);
		}
		obj.value->extra_debug_data["ref_cycles"] = cycles_array;
	}
}

Ref<GameStateSnapshot> GameStateSnapshot::create_ref(const String &in_snapshot_name, const Vector<uint8_t> &in_snapshot_buffer) {
	Ref<GameStateSnapshot> snapshot;
	snapshot.instantiate();
	snapshot->name = in_snapshot_name;

	// Snapshots may have been created by an older version of the editor. Handle parsing old snapshot versions here based on the version number.

	Vector<uint8_t> snapshot_buffer_decompressed;
	int success = Compression::decompress_dynamic(&snapshot_buffer_decompressed, -1, in_snapshot_buffer.ptr(), in_snapshot_buffer.size(), Compression::MODE_DEFLATE);
	RETURN_VALUE_IF_MSG(success != Z_OK, nullptr, "ObjectRegistry Snapshot could not be parsed. Failed to decompress snapshot.");
	ScriptApi::Marshalls *m = ScriptApi::Marshalls::get_singleton();
	Array snapshot_data = m->base64_to_variant(m->raw_to_base64(snapshot_buffer_decompressed));
	RETURN_VALUE_IF_MSG(snapshot_data.is_empty(), nullptr, "ObjectRegistry Snapshot could not be parsed. Variant array is empty.");
	const Variant &first_item = snapshot_data[0];
	RETURN_VALUE_IF_MSG(first_item.get_type() != Variant::DICTIONARY, nullptr, "ObjectRegistry Snapshot could not be parsed. First item is not a Dictionary.");
	snapshot->snapshot_context = first_item;

	SnapshotDataObject::ResourceCache resource_cache;
	for (int i = 1; i < snapshot_data.size(); i += 4) {
		SceneDebuggerObject obj;
		obj.deserialize(uint64_t(snapshot_data[i + 0]), snapshot_data[i + 1], snapshot_data[i + 2]);
		RETURN_VALUE_IF_MSG(snapshot_data[i + 3].get_type() != Variant::DICTIONARY, nullptr, "ObjectRegistry Snapshot could not be parsed. Extra debug data is not a Dictionary.");

		if (obj.id.is_null()) {
			continue;
		}

		snapshot->objects[obj.id] = heap_new(SnapshotDataObject(obj, snapshot.ptr(), resource_cache));
		snapshot->objects[obj.id]->extra_debug_data = (Dictionary)snapshot_data[i + 3];
	}

	snapshot->recompute_references();
	print_verbose("Resource cache hits: " + String::num(resource_cache.hits) + ". Resource cache misses: " + String::num(resource_cache.misses));
	return snapshot;
}

GameStateSnapshot::~GameStateSnapshot() {
	for (const KeyValue<ObjectID, SnapshotDataObject *> &item : objects) {
		heap_delete(item.value);
	}
}
