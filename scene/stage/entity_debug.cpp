/**************************************************************************/
/*  entity_debug.cpp                                                      */

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/variant/typed_array.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"

void Entity::print_entity_tree_pretty() {
	print_line(get_entity_tree_string_pretty());
}

void Entity::print_entity_tree() {
	print_line(get_entity_tree_string());
}

// Each line starts with the rules of every ancestor that still has siblings to come.
String Entity::_get_entity_tree_string_pretty(const String &in_prefix, bool in_last) {
	const String branch = in_last ? String::utf8(" ┖╴") : String::utf8(" ┠╴");
	const String indent = in_prefix + (in_last ? String::utf8("   ") : String::utf8(" ┃ "));

	_update_children_cache();
	String text = in_prefix + branch + String(get_name()) + "\n";
	for (uint32_t i = 0; i < data.children_cache.size(); i++) {
		text += data.children_cache[i]->_get_entity_tree_string_pretty(indent, i == data.children_cache.size() - 1);
	}
	return text;
}

String Entity::get_entity_tree_string_pretty() {
	return _get_entity_tree_string_pretty("", true);
}

// One path per line, each relative to `in_node_arg`.
String Entity::_get_entity_tree_string(const Entity *in_node_arg) {
	_update_children_cache();
	String text = String(in_node_arg->get_path_to(this)) + "\n";
	for (Entity *child : data.children_cache) {
		text += child->_get_entity_tree_string(in_node_arg);
	}
	return text;
}

String Entity::get_entity_tree_string() {
	return _get_entity_tree_string(this);
}

#ifdef TOOLS_ENABLED
// Saved with the scene. Lists the properties that keep their value when a base scene changes.
static constexpr const char *ENTITY_PINNED_META = "_edit_pinned_properties_";

void Entity::set_property_pinned(const String &in_property, bool in_pinned) {
	RETURN_IF_WRONG_THREAD
	Array pinned = get_meta(ENTITY_PINNED_META, Array());
	const StringName alias = get_property_store_alias(in_property);
	if (pinned.has(alias) != in_pinned) {
		if (in_pinned) {
			pinned.append(alias);
		} else {
			pinned.erase(alias);
		}
	}

	// An empty list is not worth saving.
	if (pinned.is_empty()) {
		remove_meta(ENTITY_PINNED_META);
	} else {
		set_meta(ENTITY_PINNED_META, pinned);
	}
}

bool Entity::is_property_pinned(const StringName &in_property) const {
	const Array pinned = get_meta(ENTITY_PINNED_META, Array());
	return pinned.has(get_property_store_alias(in_property));
}

StringName Entity::get_property_store_alias(const StringName &in_property) const {
	return in_property;
}

bool Entity::is_part_of_edited_scene() const {
	if (!Engine::get_singleton()->is_editor_hint() || !is_inside_stage()) {
		return false;
	}
	const Entity *root = data.tree->get_edited_scene_root();
	// A scene being created can have a root that is not attached yet.
	return root && root->get_parent() && root->get_parent()->is_ancestor_of(this);
}
#endif

void Entity::get_storable_properties(HashSet<StringName> &out_storable_properties) const {
	RETURN_IF_WRONG_THREAD
	List<PropertyInfo> properties;
	get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (property.usage & PROPERTY_USAGE_STORAGE) {
			out_storable_properties.insert(property.name);
		}
	}
}

#ifdef DEBUG_ENABLED
// Visitor for `ObjectRegistry::debug_objects`. Keeps every entity that is outside a stage.
static void entity_collect_orphan(Object *in_obj, void *in_user_data) {
	const Entity *entity = Object::cast_to<Entity>(in_obj);
	if (entity && !entity->is_inside_stage()) {
		static_cast<LocalVector<const Entity *> *>(in_user_data)->push_back(entity);
	}
}

static String entity_describe_orphan(const Entity *in_orphan) {
	const Entity *top = in_orphan;
	while (top->get_parent()) {
		top = top->get_parent();
	}
	String path = in_orphan->get_name();
	if (top != in_orphan) {
		path = String(top->get_name()) + "/" + String(top->get_path_to(in_orphan));
	}

	String source;
	const Variant attached_script = in_orphan->get_script();
	if (!attached_script.is_null()) {
		source = Object::cast_to<Resource>(attached_script)->get_path();
	}
	return itos(in_orphan->get_instance_id()) + " - Stray Entity: " + path + " (Type: " + in_orphan->get_class() + ") (Source:" + source + ")";
}
#endif

void Entity::print_orphan_entities() {
#ifdef DEBUG_ENABLED
	LocalVector<const Entity *> orphans;
	ObjectRegistry::debug_objects(entity_collect_orphan, &orphans);
	for (const Entity *orphan : orphans) {
		print_line(entity_describe_orphan(orphan));
	}
#endif
}

TypedArray<int> Entity::get_orphan_entity_ids() {
	TypedArray<int> ids;
#ifdef DEBUG_ENABLED
	LocalVector<const Entity *> orphans;
	ObjectRegistry::debug_objects(entity_collect_orphan, &orphans);
	for (const Entity *orphan : orphans) {
		ids.push_back(orphan->get_instance_id());
	}
#endif
	return ids;
}

#ifdef TOOLS_ENABLED
// Suggests every path `get_entity` accepts from `in_base` for the branch at `in_node_arg`.
static void entity_collect_path_options(const Entity *in_base, const Entity *in_node_arg, List<String> *out_options) {
	if (in_node_arg != in_base && !in_node_arg->get_owner()) {
		return;
	}
	if (in_node_arg->is_unique_name_in_owner() && in_node_arg->get_owner() == in_base) {
		const String unique_path = "%" + in_node_arg->get_name();
		out_options->push_back(unique_path.quote());
	}
	out_options->push_back(String(in_base->get_path_to(in_node_arg)).quote());
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		entity_collect_path_options(in_base, in_node_arg->get_child(i), out_options);
	}
}

void Entity::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String function = in_function;
	const bool takes_path = function == "has_entity" || function == "get_entity" || function == "get_entity_or_null";
	const bool takes_group = function == "add_to_group" || function == "remove_from_group" || function == "is_in_group";

	if (in_idx_arg == 0 && takes_path) {
		entity_collect_path_options(this, this, out_options);
	} else if (in_idx_arg == 0 && takes_group) {
		for (const KeyValue<StringName, String> &group : ProjectSettings::get_singleton()->get_global_groups_list()) {
			out_options->push_back(group.key.string().quote());
		}
	}
	Object::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif
