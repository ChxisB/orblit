/**************************************************************************/
/*  entity_duplicate.cpp                                                  */

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"
#include "scene/stage/instance_placeholder.h"

// Adds `in_child` and puts it back where its original sat among its siblings.
static void entity_adopt_duplicate(Entity *in_parent, Entity *in_child, int in_index) {
	in_parent->add_child(in_child);
	if (in_index < in_parent->get_child_count(false) - 1) {
		in_parent->move_child(in_child, in_index);
	}
}

// The node under `in_copy` that stands for `in_original`, a child of the source node.
static Entity *entity_matching_duplicate(const Entity *in_original, int in_index, const Entity *in_copy, bool in_by_name) {
	// Instantiating can change the child order, so the slower search by name is the safe one then.
	return in_by_name ? in_copy->get_entity(EntityPath({ in_original->get_name() }, false)) : in_copy->get_child(in_index, false);
}

// A reference to a node inside the duplicated branch moves to that node's copy. Anything else is kept.
static Variant entity_retarget_reference(const Variant &in_value, const Entity *in_root, const Entity *in_original, const Entity *in_copy) {
	Entity *target = Object::cast_to<Entity>(in_value);
	if (!target || (in_root != target && !in_root->is_ancestor_of(target))) {
		return in_value;
	}
	return in_copy->get_entity_or_null(in_original->get_path_to(target));
}

static void entity_duplicate_property(const Entity *in_root, const Entity *in_original, Entity *in_copy, const PropertyInfo &in_property) {
	const StringName name = in_property.name;
	Variant value = in_original->get(name);
	// Containers are copied deeply. Objects stay shared unless the property asks otherwise.
	if (value.get_type() != Variant::OBJECT) {
		value = value.duplicate(true);
	}

	if (in_property.usage & PROPERTY_USAGE_ALWAYS_DUPLICATE) {
		// Anything but a resource is left as the copy made it.
		Resource *resource = Object::cast_to<Resource>(value);
		if (resource) {
			in_copy->set(name, resource->duplicate());
		}
		return;
	}
	if (value.get_type() == Variant::OBJECT) {
		in_copy->set(name, entity_retarget_reference(value, in_root, in_original, in_copy));
		return;
	}
	if (value.get_type() == Variant::ARRAY) {
		Array items = value;
		if (items.get_typed_builtin() == Variant::OBJECT) {
			for (int i = 0; i < items.size(); i++) {
				items[i] = entity_retarget_reference(items[i], in_root, in_original, in_copy);
			}
		}
	}
	in_copy->set(name, value);
}

// Remakes one saved connection between the copies. A receiver outside the branch stays itself.
static void entity_copy_connection(const Object::Connection &in_connection, const Entity *in_emitter, const Entity *in_original, const Entity *in_copy) {
	Entity *copy = in_copy->get_entity(in_original->get_path_to(in_emitter));
	Entity *target = Object::cast_to<Entity>(in_connection.callable.get_object());
	if (!target) {
		return;
	}
	const EntityPath target_path = in_original->get_path_to(target);
	if (target_path.is_empty()) {
		return;
	}
	Entity *copy_target = in_copy->has_entity(target_path) ? in_copy->get_entity(target_path) : target;

	const StringName method = in_connection.callable.get_method();
	if (!copy || !copy_target || method == StringName()) {
		return;
	}
	const StringName signal_name = in_connection.signal.get_name();
	Callable callable(copy_target, method);
	if (copy->is_connected(signal_name, callable)) {
		return;
	}
	const int unbound_count = in_connection.callable.get_unbound_arguments_count();
	if (unbound_count > 0) {
		callable = callable.unbind(unbound_count);
	}
	if (in_connection.callable.get_bound_arguments_count() > 0) {
		callable = callable.bindv(in_connection.callable.get_bound_arguments());
	}
	copy->connect(signal_name, callable, in_connection.flags);
}

// Makes the bare copy of this node: a placeholder, a fresh instance of its scene or a new object.
Entity *Entity::_create_duplicate_shell(int in_flags_arg, bool &r_instantiated) const {
	const InstancePlaceholder *placeholder = Object::cast_to<const InstancePlaceholder>(this);
	if (placeholder) {
		InstancePlaceholder *node = heap_new(InstancePlaceholder);
		node->set_instance_path(placeholder->get_instance_path());
		return node;
	}

	if ((in_flags_arg & DUPLICATE_USE_INSTANTIATION) && is_instance()) {
		Ref<Prefab> res = ResourceLoader::load(get_scene_file_path());
		RETURN_VALUE_IF(res.is_null(), nullptr);
		Prefab::GenEditState edit_state = Prefab::GEN_EDIT_STATE_DISABLED;
#ifdef TOOLS_ENABLED
		if (in_flags_arg & DUPLICATE_FROM_EDITOR) {
			edit_state = Prefab::GEN_EDIT_STATE_INSTANCE;
		}
#endif
		Entity *node = res->instantiate(edit_state);
		RETURN_VALUE_IF_NULL(node, nullptr);
		node->set_scene_instance_load_placeholder(get_scene_instance_load_placeholder());
		r_instantiated = true;
		return node;
	}

	Object *obj = ClassRegistry::instantiate(get_class());
	RETURN_VALUE_IF_NULL(obj, nullptr);
	Entity *node = Object::cast_to<Entity>(obj);
	if (!node) {
		heap_delete(obj);
	}
	RETURN_VALUE_IF_NULL(node, nullptr);
	return node;
}

// Walks what instantiating the scene recreates. `r_members` gets those nodes.
// `r_strays` gets nodes added under them by hand, which still need duplicating.
void Entity::_survey_instance(LocalVector<const Entity *> &r_members, LocalVector<const Entity *> &r_strays) const {
	LocalVector<const Entity *> instance_roots;
	instance_roots.push_back(this);
	r_members.push_back(this);

	// The list grows while it is walked, which visits the branch level by level.
	for (uint32_t next = 0; next < r_members.size(); next++) {
		const Entity *member = r_members[next];
		for (int i = 0; i < member->get_child_count(false); ++i) {
			const Entity *descendant = member->get_child(i, false);
			if (!instance_roots.has(descendant->get_owner())) {
				const Entity *parent = descendant->get_parent();
				if (parent && parent != this && descendant->data.owner != parent) {
					r_strays.push_back(descendant);
				}
				continue;
			}
			r_members.push_back(descendant);
			if (descendant->is_instance()) {
				instance_roots.push_back(descendant);
			}
		}
	}
}

// Nested instances keep their editable children setting.
void Entity::_copy_editable_flags(Entity *in_copy, const LocalVector<const Entity *> &in_members) const {
	for (const Entity *member : in_members) {
		if (member->get_scene_file_path().is_empty()) {
			continue;
		}
		Entity *duplicated_node = in_copy->get_entity_or_null(get_path_to(member));
		CONTINUE_IF(!duplicated_node);
		duplicated_node->data.editable_instance = member->data.editable_instance;
	}
}

void Entity::_copy_groups_to_duplicate(Entity *in_copy, int in_flags_arg) const {
	List<GroupInfo> memberships;
	get_groups(&memberships);
	for (const GroupInfo &membership : memberships) {
#ifdef TOOLS_ENABLED
		// The editor carries over only what a saved scene would hold.
		if ((in_flags_arg & DUPLICATE_FROM_EDITOR) && !membership.persistent) {
			continue;
		}
#endif
		in_copy->add_to_group(membership.name, membership.persistent);
	}
}

bool Entity::_duplicate_children_into(Entity *in_copy, bool in_instantiated, int in_flags_arg, HashMap<const Entity *, Entity *> *out_duplimap) const {
	for (int i = 0; i < get_child_count(false); i++) {
		const Entity *child = get_child(i, false);
		// The instantiated scene already holds what this node owns.
		if (in_instantiated && child->data.owner == this) {
			continue;
		}
		Entity *child_copy = child->_duplicate(in_flags_arg, out_duplimap);
		if (!child_copy) {
			return false;
		}
		entity_adopt_duplicate(in_copy, child_copy, i);
	}
	return true;
}

bool Entity::_duplicate_strays_into(Entity *in_copy, const LocalVector<const Entity *> &in_strays, int in_flags_arg, HashMap<const Entity *, Entity *> *out_duplimap) const {
	for (const Entity *stray : in_strays) {
		Entity *parent_copy = in_copy->get_entity(get_path_to(stray->data.parent));
		if (!parent_copy) {
			return false;
		}
		Entity *stray_copy = stray->_duplicate(in_flags_arg, out_duplimap);
		if (!stray_copy) {
			return false;
		}
		entity_adopt_duplicate(parent_copy, stray_copy, stray->get_index(false));
	}
	return true;
}

Entity *Entity::_duplicate(int in_flags_arg, HashMap<const Entity *, Entity *> *out_duplimap) const {
	RETURN_VALUE_IF_WRONG_THREAD(nullptr);
	bool instantiated = false;
	Entity *node = _create_duplicate_shell(in_flags_arg, instantiated);
	if (!node) {
		return nullptr;
	}
	if (is_instance()) {
		node->set_scene_file_path(get_scene_file_path());
		node->data.editable_instance = data.editable_instance;
	}

	LocalVector<const Entity *> strays;
	if (instantiated) {
		LocalVector<const Entity *> members;
		_survey_instance(members, strays);
		_copy_editable_flags(node, members);
	}
	if (!get_name().is_empty()) {
		node->set_name(get_name());
	}
#ifdef TOOLS_ENABLED
	if ((in_flags_arg & DUPLICATE_FROM_EDITOR) && out_duplimap) {
		out_duplimap->insert(this, node);
	}
#endif
	if (in_flags_arg & DUPLICATE_GROUPS) {
		_copy_groups_to_duplicate(node, in_flags_arg);
	}

	const bool complete = _duplicate_children_into(node, instantiated, in_flags_arg, out_duplimap) && _duplicate_strays_into(node, strays, in_flags_arg, out_duplimap);
	if (!complete) {
		heap_delete(node);
		return nullptr;
	}
	return node;
}

void Entity::_copy_scripts_and_properties(Entity *in_copy, int in_flags_arg) const {
	// Scripts go first because they decide which properties exist.
	if (in_flags_arg & DUPLICATE_SCRIPTS) {
		_duplicate_scripts(this, in_copy, in_flags_arg);
	}
	_duplicate_properties(this, this, in_copy, in_flags_arg);
}

Entity *Entity::duplicate(int in_flags_arg) const {
	RETURN_VALUE_IF_WRONG_THREAD(nullptr);
	Entity *dupe = _duplicate(in_flags_arg);
	RETURN_VALUE_IF_NULL_MSG(dupe, nullptr, "Failed to duplicate node.");

	_copy_scripts_and_properties(dupe, in_flags_arg);
	if (in_flags_arg & DUPLICATE_SIGNALS) {
		_duplicate_signals(this, dupe);
	}
	return dupe;
}

#ifdef TOOLS_ENABLED
Entity *Entity::duplicate_from_editor(HashMap<const Entity *, Entity *> &out_duplimap) const {
	HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> unused_remap;
	return duplicate_from_editor(out_duplimap, nullptr, unused_remap);
}

Entity *Entity::duplicate_from_editor(HashMap<const Entity *, Entity *> &out_duplimap, Entity *in_scene_root, HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> &in_resource_remap) const {
	const int flags = DUPLICATE_DEFAULT | DUPLICATE_FROM_EDITOR;
	Entity *dupe = _duplicate(flags, &out_duplimap);
	RETURN_VALUE_IF_NULL_MSG(dupe, nullptr, "Failed to duplicate node.");

	_copy_scripts_and_properties(dupe, flags);
	// Pasting into another scene gives the copies their own resources.
	if (in_scene_root) {
		remap_node_resources(dupe, in_scene_root, in_resource_remap);
	}
	// Last, so that both ends of every connection exist.
	_duplicate_signals(this, dupe);
	return dupe;
}

void Entity::_remap_resource_property(Entity *in_node_arg, const StringName &in_property, Entity *in_local_scene, HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> &in_resource_remap) const {
	const Variant value = in_node_arg->get(in_property);
	if (!value.is_ref_counted()) {
		return;
	}
	const Ref<Resource> resource = value;
	if (resource.is_null()) {
		return;
	}
	if (resource->is_local_to_scene()) {
		if (in_local_scene != resource->get_local_scene()) {
			in_node_arg->set(in_property, SceneState::get_remap_resource(resource, in_resource_remap, nullptr, in_local_scene));
		}
		return;
	}
	if (!resource->is_built_in()) {
		return;
	}
	// The null key stands for the scene itself, so the match survives a change of root node.
	HashMap<Ref<Resource>, Ref<Resource>> &scene_remap = in_resource_remap[nullptr];
	if (scene_remap.has(resource)) {
		in_node_arg->set(in_property, scene_remap[resource]);
		remap_nested_resources(resource, scene_remap);
	}
}

void Entity::remap_node_resources(Entity *in_node_arg, Entity *in_scene_root, HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> &in_resource_remap) const {
	Entity *local_scene = in_node_arg;
	if (!in_node_arg->is_instance()) {
		local_scene = in_node_arg->get_owner() ? in_node_arg->get_owner() : in_scene_root;
	}

	List<PropertyInfo> properties;
	in_node_arg->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (property.usage & PROPERTY_USAGE_STORAGE) {
			_remap_resource_property(in_node_arg, property.name, local_scene, in_resource_remap);
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		remap_node_resources(in_node_arg->get_child(i), in_scene_root, in_resource_remap);
	}
}

void Entity::remap_nested_resources(Ref<Resource> in_resource, HashMap<Ref<Resource>, Ref<Resource>> &in_resource_remap) const {
	List<PropertyInfo> properties;
	in_resource->get_property_list(&properties);

	for (const PropertyInfo &property : properties) {
		if (!(property.usage & PROPERTY_USAGE_STORAGE)) {
			continue;
		}
		const Variant value = in_resource->get(property.name);
		if (!value.is_ref_counted()) {
			continue;
		}
		const Ref<Resource> nested = value;
		if (nested.is_valid() && in_resource_remap.has(nested)) {
			in_resource->set(property.name, in_resource_remap[nested]);
			remap_nested_resources(nested, in_resource_remap);
		}
	}
}
#endif

void Entity::_duplicate_scripts(const Entity *in_original, Entity *in_copy, int in_flags_arg) const {
	bool has_script = false;
	const Variant attached_script = in_original->get(CoreStringName(script), &has_script);
	if (has_script) {
		in_copy->set(CoreStringName(script), attached_script);
	}

	const bool by_name = (in_flags_arg & DUPLICATE_USE_INSTANTIATION) && is_instance();
	for (int i = 0; i < in_original->get_child_count(false); i++) {
		const Entity *original = in_original->get_child(i, false);
		Entity *copy = entity_matching_duplicate(original, i, in_copy, by_name);
		RETURN_IF_NULL_MSG(copy, "Child node disappeared while duplicating.");
		_duplicate_scripts(original, copy, in_flags_arg);
	}
}

// Runs after the whole branch exists, so that references between nodes can be retargeted.
void Entity::_duplicate_properties(const Entity *in_root, const Entity *in_original, Entity *in_copy, int in_flags_arg) const {
	List<PropertyInfo> properties;
	in_original->get_property_list(&properties);
	const StringName &script_property = CoreStringName(script);
	for (const PropertyInfo &property : properties) {
		const bool wanted = (in_flags_arg & DUPLICATE_INTERNAL_STATE) || (property.usage & PROPERTY_USAGE_STORAGE);
		// `_duplicate_scripts` owns the script.
		if (wanted && StringName(property.name) != script_property) {
			entity_duplicate_property(in_root, in_original, in_copy, property);
		}
	}

	const bool by_name = (in_flags_arg & DUPLICATE_USE_INSTANTIATION) && is_instance();
	for (int i = 0; i < in_original->get_child_count(false); i++) {
		const Entity *original = in_original->get_child(i, false);
		Entity *copy = entity_matching_duplicate(original, i, in_copy, by_name);
		RETURN_IF_NULL_MSG(copy, "Child node disappeared while duplicating.");
		_duplicate_properties(in_root, original, copy, in_flags_arg);
	}
}

// Runs last, because a receiver can come after its emitter in tree order.
void Entity::_duplicate_signals(const Entity *in_original, Entity *in_copy) const {
	LocalVector<const Entity *> emitters;
	emitters.push_back(this);
	for (uint32_t next = 0; next < emitters.size(); next++) {
		const Entity *emitter = emitters[next];
		List<Connection> connections;
		emitter->get_all_signal_connections(&connections);
		for (const Connection &connection : connections) {
			if (connection.flags & CONNECT_PERSIST) {
				entity_copy_connection(connection, emitter, in_original, in_copy);
			}
		}
		for (int i = 0; i < emitter->get_child_count(); i++) {
			emitters.push_back(emitter->get_child(i));
		}
	}
}
