/**************************************************************************/
/*  editor_node_resource_tracking.cpp                                     */

#include "editor/editor_node.h"

namespace {

// What a walk over the properties of an object carries along.
struct GatherState {
	EditorNode &editor;
	List<Ref<Resource>> &found;
	HashSet<Object *> &scanned;
	bool include_subresources;
	bool allow_external;
};

void gather_deeper(const GatherState &in_state, const Variant &in_value) {
	in_state.editor.gather_resources(in_value, in_state.found, in_state.scanned, in_state.include_subresources, in_state.allow_external);
}

void add_resource(const GatherState &in_state, const Variant &in_value) {
	const Ref<Resource> resource = in_value;
	if (resource.is_valid() && (in_state.allow_external || in_state.editor.is_resource_internal_to_scene(resource))) {
		in_state.found.push_back(resource);
	}
}

// Entities are never walked, because their own resources belong to their own scene.
void add_and_descend(const GatherState &in_state, const Variant &in_value) {
	add_resource(in_state, in_value);
	if (Object::cast_to<Entity>(in_value) == nullptr) {
		gather_deeper(in_state, in_value);
	}
}

void gather_from_dictionary(const GatherState &in_state, const Dictionary &in_dictionary) {
	for (const KeyValue<Variant, Variant> &pair : in_dictionary) {
		add_resource(in_state, pair.key);
		add_resource(in_state, pair.value);
		if (Object::cast_to<Entity>(pair.key) == nullptr) {
			gather_deeper(in_state, pair.key);
		}
		if (Object::cast_to<Entity>(pair.value) == nullptr) {
			gather_deeper(in_state, pair.value);
		}
	}
}

// A built-in resource of another scene, or a resource with its own file, is left out unless external ones count.
bool is_foreign_resource(const Ref<Resource> &in_resource, const String &in_scene_path) {
	const String path = in_resource->get_path();
	const bool owned_by_scene = in_resource->is_built_in() && path.get_slice("::", 0) == in_scene_path;
	return !owned_by_scene && !path.is_empty();
}

void gather_from_object(const GatherState &in_state, Object *in_object, const String &in_scene_path) {
	List<PropertyInfo> properties;
	in_object->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (!(property.usage & PROPERTY_USAGE_EDITOR)) {
			continue;
		}

		const Variant value = in_object->get(property.name);
		if (value.get_type() == Variant::ARRAY || value.get_type() == Variant::DICTIONARY) {
			gather_deeper(in_state, value);
			continue;
		}
		const Ref<Resource> resource = value;
		if (resource.is_null()) {
			continue;
		}
		if (!in_state.allow_external && is_foreign_resource(resource, in_scene_path)) {
			continue;
		}

		in_state.found.push_back(resource);
		if (in_state.include_subresources) {
			gather_deeper(in_state, resource);
		}
	}
}

} //namespace

bool EditorNode::is_resource_internal_to_scene(Ref<Resource> in_resource) {
	const String path = in_resource->get_path();
	return path.is_empty() || !get_edited_scene() || get_edited_scene()->get_scene_file_path() == path.get_slice("::", 0);
}

void EditorNode::gather_resources(const Variant &in_variant, List<Ref<Resource>> &out_list, HashSet<Object *> &out_scanned_objects, bool in_subresources, bool in_allow_external) {
	const Variant::Type type = in_variant.get_type();
	if (type != Variant::OBJECT && type != Variant::ARRAY && type != Variant::DICTIONARY) {
		return;
	}
	if (type == Variant::OBJECT && in_variant.get_validated_object() == nullptr) {
		return;
	}

	const GatherState state{ *this, out_list, out_scanned_objects, in_subresources, in_allow_external };
	if (type == Variant::ARRAY) {
		for (const Variant &item : Array(in_variant)) {
			add_and_descend(state, item);
		}
		return;
	}
	if (type == Variant::DICTIONARY) {
		gather_from_dictionary(state, in_variant);
		return;
	}

	Object *object = in_variant;
	if (out_scanned_objects.has(object)) {
		return;
	}
	out_scanned_objects.insert(object);
	const Entity *scene = get_edited_scene();
	gather_from_object(state, object, scene ? scene->get_scene_file_path() : String());
}

void EditorNode::update_resource_count(Entity *in_node_arg, bool in_remove) {
	if (!get_edited_scene()) {
		return;
	}

	List<Ref<Resource>> resources;
	HashSet<Object *> scanned_objects;
	gather_resources(in_node_arg, resources, scanned_objects, true);

	for (const Ref<Resource> &resource : resources) {
		List<Entity *> &owners = resource_count[resource];
		List<Entity *>::Element *entry = owners.find(in_node_arg);
		if (!entry) {
			owners.push_back(in_node_arg);
		} else if (in_remove) {
			owners.erase(entry);
		}
	}
	_queue_resource_counter_changed();
}

int EditorNode::get_resource_count(Ref<Resource> in_res) {
	const List<Entity *> *owners = resource_count.getptr(in_res);
	return owners ? owners->size() : 0;
}

List<Entity *> EditorNode::get_resource_node_list(Ref<Resource> in_res) {
	const List<Entity *> *owners = resource_count.getptr(in_res);
	return owners ? List<Entity *>(*owners) : List<Entity *>();
}

void EditorNode::update_node_reference(const Variant &in_value, Entity *in_node_arg, bool in_remove) {
	List<Ref<Resource>> resources;
	HashSet<Object *> scanned_objects;
	// A value brings its subresources along, and the node is removed from the lists of all of them.
	gather_resources(in_value, resources, scanned_objects, true);

	const Ref<Resource> value_resource = in_value;
	if (value_resource.is_valid() && is_resource_internal_to_scene(value_resource)) {
		resources.push_back(value_resource);
	}

	for (const Ref<Resource> &resource : resources) {
		List<Entity *> &owners = resource_count[resource];
		if (!in_remove) {
			owners.push_back(in_node_arg);
		} else if (List<Entity *>::Element *entry = owners.find(in_node_arg)) {
			owners.erase(entry);
		}
	}
	_queue_resource_counter_changed();
}

void EditorNode::clear_node_reference(Ref<Resource> in_res) {
	if (is_resource_internal_to_scene(in_res)) {
		return;
	}
	if (List<Entity *> *owners = resource_count.getptr(in_res)) {
		owners->clear();
	}
}

void EditorNode::replace_resources_in_object(Object *in_object, const Vector<Ref<Resource>> &in_source_resources, const Vector<Ref<Resource>> &in_target_resource) {
	// A source resource is swapped for its target. Any other resource is searched inside for sources.
	const auto swap_or_search = [&](const Variant &in_value, Variant &out_replacement) {
		const Ref<Resource> resource = in_value;
		if (resource.is_null()) {
			return false;
		}
		const int index = in_source_resources.find(resource);
		if (index == -1) {
			replace_resources_in_object(in_value, in_source_resources, in_target_resource);
			return false;
		}
		out_replacement = in_target_resource.get(index);
		return true;
	};

	List<PropertyInfo> properties;
	in_object->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (!(property.usage & PROPERTY_USAGE_STORAGE)) {
			continue;
		}

		Variant replacement;
		if (property.type == Variant::OBJECT && property.hint == PROPERTY_HINT_RESOURCE_TYPE) {
			if (swap_or_search(in_object->get(property.name), replacement)) {
				in_object->set(property.name, replacement);
			}
		} else if (property.type == Variant::ARRAY) {
			Array array = in_object->get(property.name);
			bool changed = false;
			for (int i = 0; i < array.size(); i++) {
				if (swap_or_search(array.get(i), replacement)) {
					array.set(i, replacement);
					changed = true;
				}
			}
			if (changed) {
				in_object->set(property.name, array);
			}
		} else if (property.type == Variant::DICTIONARY) {
			Dictionary dictionary = in_object->get(property.name);
			bool changed = false;
			for (const Variant &key : dictionary.get_key_list()) {
				if (swap_or_search(dictionary[key], replacement)) {
					dictionary[key] = replacement;
					changed = true;
				}
			}
			if (changed) {
				in_object->set(property.name, dictionary);
			}
		}
	}

	if (const Entity *entity = Object::cast_to<Entity>(in_object)) {
		for (int i = 0; i < entity->get_child_count(); i++) {
			replace_resources_in_object(entity->get_child(i), in_source_resources, in_target_resource);
		}
	}
}

void EditorNode::replace_resources_in_scenes(const Vector<Ref<Resource>> &in_source_resources, const Vector<Ref<Resource>> &in_target_resource) {
	for (int i = 0; i < editor_data.get_edited_scene_count(); i++) {
		if (Entity *edited_root = editor_data.get_edited_scene_root(i)) {
			replace_resources_in_object(edited_root, in_source_resources, in_target_resource);
		}
	}
}
