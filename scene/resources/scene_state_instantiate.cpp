/**************************************************************************/
/*  scene_state_instantiate.cpp                                           */

#include "core/config/engine.h"
#include "core/io/missing_resource.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/variant/container_type_validate.h"
#include "scene/resources/prefab.h"
#include "scene/stage/instance_placeholder.h"
#include "scene/stage/missing_node.h"
#include "scene/ui/control.h"

#ifndef PLANAR_DISABLED
#include "scene/planar/entity_planar.h"
#endif // PLANAR_DISABLED

#ifndef SPATIAL_DISABLED
#include "scene/spatial/entity_spatial.h"
#endif // SPATIAL_DISABLED

// One instantiation of a state: the nodes built so far and the resources
// copied for each local scene among them.
class SceneState::Instantiator {
	using LocalCopies = HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>>;

	// The node a saved node turned into.
	struct Built {
		Entity *node = nullptr;
		MissingNode *missing = nullptr;
		bool inherited = false;
	};

	const SceneState &scene;
	const GenEditState edit_state;
	Entity **const built; // One per saved node.
	LocalCopies local_copies;
	LocalVector<DeferredEntityPathProperties> deferred;
	// Nodes whose parent is gone, freed once connecting is done.
	LocalVector<Entity *> strays;
	bool warned_of_search = false;

	[[nodiscard]] bool _node_for_id(int in_id, Entity *&r_node) const;
	[[nodiscard]] bool _find_parent(int in_i, Entity *&r_parent, String &r_vanished_path) const;

	Prefab::GenEditState _sub_scene_state() const;
	[[nodiscard]] bool _make_node(int in_i, Entity *in_parent, Built &r_built);
	[[nodiscard]] bool _make_inherited_root(Built &r_built);
	[[nodiscard]] bool _make_placeholder(const String &in_scene_path, Built &r_built) const;
	[[nodiscard]] bool _make_instance(const Ref<Resource> &in_resource, Built &r_built) const;
	void _make_missing_node(Built &r_built) const;
	void _make_new(const NodeData &in_node, Built &r_built) const;
	Entity *_stand_in_for(const NodeData &in_node) const;
	Entity *_find_inherited(int in_i, Entity *in_parent);
	Entity *_search_by_id(Entity *in_parent, int32_t in_id);

	[[nodiscard]] bool _apply_properties(int in_i, const Built &in_built);
	[[nodiscard]] bool _apply_property(int in_i, const NodeData::Property &in_property, const Built &in_built, Dictionary &r_missing_resources);
	[[nodiscard]] bool _apply_node_path(const NodeData::Property &in_property, Entity *in_node);
	void _apply_script(Entity *in_node, const StringName &in_node_name, const Variant &in_script) const;
	void _set_script(Entity *in_node, const StringName &in_node_name, const Variant &in_script) const;
	Variant _value_for_node(int in_i, Entity *in_node, const StringName &in_property, const Variant &in_value, bool in_inherited);

	Variant _localize(int in_i, Entity *in_node, const StringName &in_property, const Variant &in_value);
	Array _localize_array(int in_i, Entity *in_node, const StringName &in_property, Array in_array);
	Variant _adopt_array(int in_i, Entity *in_node, const StringName &in_property, const Array &in_array);
	Variant _adopt_dictionary(int in_i, Entity *in_node, const StringName &in_property, const Dictionary &in_dictionary);

	void _attach(int in_i, Entity *in_node, Entity *in_parent);
	bool _try_add_renamed(Entity *in_parent, Entity *in_node, const StringName &in_name) const;
	[[nodiscard]] bool _finish_node(int in_i, Entity *in_node, Entity *in_parent, const String &in_vanished_path);

	void _resolve_path_property(const DeferredEntityPathProperties &in_deferred) const;
	static void _resolve_path_array(Entity *in_base, const DeferredEntityPathProperties &in_deferred);
	static void _resolve_path_dictionary(Entity *in_base, const DeferredEntityPathProperties &in_deferred);
	[[nodiscard]] bool _connect(const ConnectionData &in_connection) const;

public:
	Instantiator(const SceneState &in_scene, GenEditState in_edit_state, Entity **in_built) :
			scene(in_scene), edit_state(in_edit_state), built(in_built) {}

	// Each step returns false when the data is too damaged to carry on.
	[[nodiscard]] bool build_node(int in_i);
	void finish_properties(LocalVector<DeferredEntityPathProperties> *out_parent_deferred);
	[[nodiscard]] bool finish_tree();
};

static Entity *_find_scene_node_by_id(Entity *in_owner, Entity *in_node, int32_t in_id) {
	if ((in_owner == in_node || in_node->get_owner() == in_owner) && in_node->get_unique_scene_id() == in_id) {
		return in_node;
	}
	for (int i = 0; i < in_node->get_child_count(); i++) {
		Entity *found = _find_scene_node_by_id(in_owner, in_node->get_child(i), in_id);
		if (found) {
			return found;
		}
	}
	return nullptr;
}

namespace {

// Copies the containers and local-to-scene resources inside a value, so the
// copy shares nothing that belongs to one scene.
struct LocalValueCopier {
	HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> &remap_cache;
	Entity *const scene;

	Variant copy(const Variant &in_value, const Variant &in_fallback) {
		switch (in_value.get_type()) {
			case Variant::OBJECT: {
				// A local-to-scene resource keeps its sharing, which matters
				// when a sub-scene root is reset inside the main scene.
				const Ref<Resource> resource = in_value;
				if (resource.is_valid() && resource->is_local_to_scene()) {
					return SceneState::get_remap_resource(resource, remap_cache, in_fallback, scene);
				}
			} break;
			case Variant::ARRAY:
				return copy_array(in_value, in_fallback);
			case Variant::DICTIONARY:
				return copy_dictionary(in_value, in_fallback);
			default: {
			}
		}
		return in_value;
	}

	Array copy_array(const Array &in_source, const Array &in_fallback) {
		Array result;
		bool use_fallback = true;
		if (in_source.is_typed()) {
			result.set_typed(in_source.get_element_type());
			use_fallback = in_fallback.is_typed() && in_source.get_element_type() == in_fallback.get_element_type();
		}
		result.resize(in_source.size());
		for (int i = 0; i < in_source.size(); i++) {
			Variant fallback;
			if (use_fallback && in_fallback.size() > i) {
				fallback = in_fallback[i];
			}
			result[i] = copy(in_source[i], fallback);
		}
		return result;
	}

	Dictionary copy_dictionary(const Dictionary &in_source, const Dictionary &in_fallback) {
		Dictionary result;
		bool use_fallback = true;
		if (in_source.is_typed()) {
			result.set_typed(in_source.get_key_type(), in_source.get_value_type());
			use_fallback = in_fallback.is_typed() && in_source.get_key_type() == in_fallback.get_key_type() && in_source.get_value_type() == in_fallback.get_value_type();
		}
		// Keys are already remapped, so a resource used as a key finds no
		// fallback.
		for (const KeyValue<Variant, Variant> &pair : in_source) {
			Variant fallback;
			if (use_fallback && in_fallback.has(pair.key)) {
				fallback = in_fallback[pair.key];
			}
			const Variant key = copy(pair.key, Variant());
			const Variant value = copy(pair.value, fallback);
			result.set(key, value);
		}
		return result;
	}
};

} // namespace

// Fills an existing local resource with the source's data, keeping the
// object that others already hold.
static void _overwrite_resource(const Ref<Resource> &in_source, const Ref<Resource> &in_target, LocalValueCopier in_copier) {
	in_target->reset_state();
	List<PropertyInfo> properties;
	in_source->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		if ((info.usage & PROPERTY_USAGE_STORAGE) && info.name != "resource_path") {
			in_target->set(info.name, in_copier.copy(in_source->get(info.name), in_target->get(info.name)));
		}
	}
}

// A fallback stands in for one source only.
static bool _is_taken(const HashMap<Ref<Resource>, Ref<Resource>> &in_copies, const Ref<Resource> &in_fallback) {
	for (const KeyValue<Ref<Resource>, Ref<Resource>> &pair : in_copies) {
		if (pair.value == in_fallback) {
			return true;
		}
	}
	return false;
}

Ref<Resource> SceneState::get_remap_resource(const Ref<Resource> &in_resource, HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> &in_remap_cache, const Ref<Resource> &in_fallback, Entity *in_for_scene) {
	RETURN_VALUE_IF(in_resource.is_null(), Ref<Resource>());

	HashMap<Ref<Resource>, Ref<Resource>> &copies = in_remap_cache[in_for_scene];
	if (const Ref<Resource> *copy = copies.getptr(in_resource)) {
		return *copy;
	}

	const bool usable = in_fallback.is_valid() && in_fallback->is_local_to_scene() && in_fallback->get_class_name() == in_resource->get_class_name();
	if (usable && !_is_taken(copies, in_fallback)) {
		_overwrite_resource(in_resource, in_fallback, { in_remap_cache, in_for_scene });
		in_remap_cache[in_for_scene][in_resource] = in_fallback;
		return in_fallback;
	}

	const Ref<Resource> copy = in_resource->duplicate_for_local_scene(in_for_scene, copies);
	in_remap_cache[in_for_scene][in_resource] = copy;
	return copy;
}

// A node is named by its index or, when another scene saved it, by a path
// from the root.
bool SceneState::Instantiator::_node_for_id(int in_id, Entity *&r_node) const {
	if (in_id & FLAG_ID_IS_PATH) {
		r_node = built[0]->get_entity_or_null(scene.node_paths[in_id & FLAG_MASK]);
		if (!r_node) {
			r_node = scene._recover_node_path_index(built[0], in_id & FLAG_MASK);
		}
		return true;
	}
	RETURN_VALUE_IF_BAD_INDEX(in_id & FLAG_MASK, scene.nodes.size(), false);
	r_node = built[in_id & FLAG_MASK];
	return true;
}

bool SceneState::Instantiator::_find_parent(int in_i, Entity *&r_parent, String &r_vanished_path) const {
	const NodeData &node = scene.nodes[in_i];
	if (in_i == 0) {
		RETURN_VALUE_IF_MSG(node.parent != -1, false, vformat("Invalid scene: root node %s cannot specify a parent node.", scene.names[node.name]));
		RETURN_VALUE_IF_MSG(node.type == TYPE_INSTANTIATED && scene.base_scene_idx < 0, false, vformat("Invalid scene: root node %s in an instance, but there's no base scene.", scene.names[node.name]));
		return true;
	}

	RETURN_VALUE_IF_MSG(node.parent == -1, false, vformat("Invalid scene: node %s does not specify its parent node.", scene.names[node.name]));
	if (!_node_for_id(node.parent, r_parent)) {
		return false;
	}
#ifdef DEBUG_ENABLED
	// The node is kept under the root, with its old path in its name.
	if (!r_parent && (node.parent & FLAG_ID_IS_PATH)) {
		const String parent_path = String(scene.node_paths[node.parent & FLAG_MASK]);
		PRINT_WARNING(String("Parent path '" + parent_path + "' for node '" + String(scene.names[node.name]) + "' has vanished when instantiating: '" + scene.get_path() + "'.").ascii().get_data());
		r_vanished_path = parent_path.trim_prefix("./").replace_char('/', '@');
		r_parent = built[0];
	}
#endif
	return true;
}

// Only the scene being opened is edited as the main one.
Prefab::GenEditState SceneState::Instantiator::_sub_scene_state() const {
	return edit_state == GEN_EDIT_STATE_DISABLED ? Prefab::GEN_EDIT_STATE_DISABLED : Prefab::GEN_EDIT_STATE_INSTANCE;
}

bool SceneState::Instantiator::_make_node(int in_i, Entity *in_parent, Built &r_built) {
	const NodeData &node = scene.nodes[in_i];
	if (in_i == 0 && scene.base_scene_idx >= 0) {
		return _make_inherited_root(r_built);
	}
	if (node.instance >= 0) {
		if (!(node.instance & FLAG_INSTANCE_IS_PLACEHOLDER)) {
			return _make_instance(scene.variants[node.instance & FLAG_MASK], r_built);
		}
		return _make_placeholder(scene.variants[node.instance & FLAG_MASK], r_built);
	}
	if (node.type == TYPE_INSTANTIATED) {
		r_built.node = _find_inherited(in_i, in_parent);
		return true;
	}
	_make_new(node, r_built);
	return true;
}

bool SceneState::Instantiator::_make_inherited_root(Built &r_built) {
	const Ref<Prefab> base = scene.variants[scene.base_scene_idx];
	RETURN_VALUE_IF(base.is_null(), false);
	r_built.node = base->_instantiate(_sub_scene_state(), &deferred);
	RETURN_VALUE_IF_NULL(r_built.node, false);
	if (edit_state != GEN_EDIT_STATE_DISABLED) {
		r_built.node->set_scene_inherited_state(base->get_state());
	}
	r_built.inherited = true;
	return true;
}

void SceneState::Instantiator::_make_missing_node(Built &r_built) const {
	r_built.missing = heap_new(MissingNode);
	r_built.missing->set_recording_properties(true);
	r_built.node = r_built.missing;
}

bool SceneState::Instantiator::_make_placeholder(const String &in_scene_path, Built &r_built) const {
	if (!disable_placeholders) {
		InstancePlaceholder *placeholder = heap_new(InstancePlaceholder);
		placeholder->set_instance_path(in_scene_path);
		r_built.node = placeholder;
	} else {
		const Ref<Prefab> prefab = ResourceLoader::load(in_scene_path, "Prefab");
		if (prefab.is_valid()) {
			r_built.node = prefab->instantiate(_sub_scene_state());
			RETURN_VALUE_IF_NULL(r_built.node, false);
		} else if (ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled()) {
			_make_missing_node(r_built);
			r_built.missing->set_original_scene(in_scene_path);
		} else {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "Placeholder scene is missing.");
		}
	}
	r_built.node->set_scene_instance_load_placeholder(true);
	return true;
}

bool SceneState::Instantiator::_make_instance(const Ref<Resource> &in_resource, Built &r_built) const {
	const Ref<Prefab> prefab = in_resource;
	if (prefab.is_valid()) {
		r_built.node = prefab->instantiate(_sub_scene_state());
		RETURN_VALUE_IF_NULL_MSG(r_built.node, false, vformat("Failed to load scene dependency: \"%s\". Make sure the required scene is valid.", prefab->get_path()));
		return true;
	}
	RETURN_VALUE_IF_MSG(!ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled(), false, "Scene instance is missing.");
	_make_missing_node(r_built);
#ifdef TOOLS_ENABLED
	if (in_resource.is_valid()) {
		r_built.missing->set_original_scene(in_resource->get_meta("__load_path__", ""));
	}
#endif
	return true;
}

// A node of a type that cannot be created still has to hold its place, so it
// takes the family of its parent.
Entity *SceneState::Instantiator::_stand_in_for(const NodeData &in_node) const {
	Entity *parent = in_node.parent >= 0 && in_node.parent < scene.nodes.size() ? built[in_node.parent] : nullptr;
	if (Object::cast_to<Control>(parent)) {
		return heap_new(Control);
	}
#ifndef PLANAR_DISABLED
	if (Object::cast_to<Entity2D>(parent)) {
		return heap_new(Entity2D);
	}
#endif // PLANAR_DISABLED
#ifndef SPATIAL_DISABLED
	if (Object::cast_to<Entity3D>(parent)) {
		return heap_new(Entity3D);
	}
#endif // SPATIAL_DISABLED
	return heap_new(Entity);
}

void SceneState::Instantiator::_make_new(const NodeData &in_node, Built &r_built) const {
	const StringName &type = scene.names[in_node.type];
	Object *object = ClassRegistry::instantiate(type);
	r_built.node = Object::cast_to<Entity>(object);
	if (r_built.node) {
		return;
	}
	if (object) {
		heap_delete(object);
	}
	if (ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled()) {
		_make_missing_node(r_built);
		r_built.missing->set_original_class(type);
		return;
	}
	PRINT_WARNING(vformat("Entity %s of type %s cannot be created. A placeholder will be created instead.", scene.names[in_node.name], type).ascii().get_data());
	r_built.node = _stand_in_for(in_node);
}

// The name is gone, so the id is tried. This is slow until the scene is
// saved again.
Entity *SceneState::Instantiator::_search_by_id(Entity *in_parent, int32_t in_id) {
	if (!warned_of_search) {
		PRINT_WARNING(vformat("%sA node in the scene this one inherits from has been removed or moved, so a recovery process needs to take place. Please re-save this scene to avoid the cost of this process next time.", !scene.get_path().is_empty() ? scene.get_path() + ": " : ""));
		warned_of_search = true;
	}
	// A parent that lost its own parent is the top of what can be searched.
	Entity *base = in_parent;
	while (base != built[0] && !base->is_instance() && base->get_parent()) {
		base = base->get_parent();
	}
	return _find_scene_node_by_id(base, base, in_id);
}

// The node already exists, made by the scene this one instances or inherits.
Entity *SceneState::Instantiator::_find_inherited(int in_i, Entity *in_parent) {
	if (!in_parent) {
		return nullptr;
	}
	const StringName &name = scene.names[scene.nodes[in_i].name];
	Entity *node = in_parent->_get_child_by_name(name);
	if (in_i < scene.ids.size()) {
		const int32_t id = scene.ids[in_i];
		if (!node && id != Entity::UNIQUE_SCENE_ID_UNASSIGNED) {
			node = _search_by_id(in_parent, id);
		} else if (node && id != node->get_unique_scene_id()) {
			// A scene saved before its parent had ids takes the parent's.
			scene.ids.write[in_i] = node->get_unique_scene_id();
		}
	}
#ifdef DEBUG_ENABLED
	if (!node) {
		PRINT_WARNING(String("Entity '" + String(built[0]->get_path_to(in_parent)) + "/" + String(name) + "' was modified from inside an instance, but it has vanished.").ascii().get_data());
	}
#endif
	return node;
}

// The first copy of a local-to-scene resource for a node's scene. The main
// scene being edited keeps the original.
Variant SceneState::Instantiator::_localize(int in_i, Entity *in_node, const StringName &in_property, const Variant &in_value) {
	const Ref<Resource> resource = in_value;
	if (resource.is_null() || !resource->is_local_to_scene()) {
		return in_value;
	}

	Entity *local_scene = in_node;
	if (in_i != 0 && !in_node->is_instance()) {
		local_scene = in_node->get_owner() ? in_node->get_owner() : built[0];
	}

	// The roots of sub-scenes count as parts of those scenes.
	if (scene.nodes[in_i].type == TYPE_INSTANTIATED) {
		return get_remap_resource(resource, local_copies, in_node->get(in_property), local_scene);
	}

	HashMap<Ref<Resource>, Ref<Resource>> &copies = local_copies[local_scene];
	if (const Ref<Resource> *copy = copies.getptr(resource)) {
		return *copy;
	}
	Ref<Resource> local = resource;
	if (edit_state == GEN_EDIT_STATE_MAIN) {
		local->configure_for_local_scene(local_scene, copies);
	} else {
		local = resource->duplicate_for_local_scene(local_scene, copies);
	}
	local_copies[local_scene][resource] = local;
	return local;
}

Array SceneState::Instantiator::_localize_array(int in_i, Entity *in_node, const StringName &in_property, Array in_array) {
	for (int i = 0; i < in_array.size(); i++) {
		if (in_array[i].get_type() == Variant::OBJECT) {
			in_array[i] = _localize(in_i, in_node, in_property, in_array[i]);
		}
	}
	return in_array;
}

// A stored array takes the element type the property expects. When the node
// cannot say, the stored array itself is edited.
Variant SceneState::Instantiator::_adopt_array(int in_i, Entity *in_node, const StringName &in_property, const Array &in_array) {
	Array result = in_array;
	bool valid = false;
	const Variant current = in_node->get(in_property, &valid);
	if (valid && current.get_type() == Variant::ARRAY) {
		const Array expected = current;
		result = result.is_same_typed(expected) ? result.duplicate() : Array(result, expected.get_element_type());
	}
	return _localize_array(in_i, in_node, in_property, result);
}

Variant SceneState::Instantiator::_adopt_dictionary(int in_i, Entity *in_node, const StringName &in_property, const Dictionary &in_dictionary) {
	Dictionary result = in_dictionary;
	bool valid = false;
	const Variant current = in_node->get(in_property, &valid);
	if (valid && current.get_type() == Variant::DICTIONARY) {
		const Dictionary expected = current;
		result = result.is_same_typed(expected) ? result.duplicate() : Dictionary(result, expected.get_key_type(), expected.get_value_type());
	}

	const Array keys = result.keys();
	const Array values = result.values();
	if (!_has_local_resource(values) && !_has_local_resource(keys)) {
		return result;
	}
	const Array local_keys = _localize_array(in_i, in_node, in_property, keys.duplicate(true));
	const Array local_values = _localize_array(in_i, in_node, in_property, values.duplicate(true));
	result.clear();
	for (int i = 0; i < local_keys.size(); i++) {
		result[local_keys[i]] = local_values[i];
	}
	return result;
}

Variant SceneState::Instantiator::_value_for_node(int in_i, Entity *in_node, const StringName &in_property, const Variant &in_value, bool in_inherited) {
	Variant value = in_value;
	if (value.get_type() == Variant::OBJECT && edit_state == GEN_EDIT_STATE_DISABLED) {
		const Ref<Resource> resource = value;
		if (resource.is_valid()) {
			value = _localize(in_i, in_node, in_property, value);
		}
	} else if (in_inherited) {
		// Instances of an inherited scene must not share references.
		value = value.duplicate(true);
	}

	if (value.get_type() == Variant::ARRAY) {
		return _adopt_array(in_i, in_node, in_property, value);
	}
	if (value.get_type() == Variant::DICTIONARY) {
		return _adopt_dictionary(in_i, in_node, in_property, value);
	}
	return value;
}

void SceneState::Instantiator::_set_script(Entity *in_node, const StringName &in_node_name, const Variant &in_script) const {
#ifdef TOOLS_ENABLED
	// A script can turn abstract after it was attached. The node then needs
	// a different one.
	const Ref<Script> script = in_script;
	if (script.is_valid() && script->is_abstract()) {
		const String global_name = script->get_global_name();
		const String what = global_name.is_empty() ? String("script, but that script") : "class of type \"" + global_name + "\", but that class";
		PRINT_ERROR("Entity \"" + in_node_name + "\" previously had a " + what + " is now abstract. Please assign a different script (right-click -> Attach Script...) or change the node to a different type (right-click -> Change Type...) to fix this, then re-save the scene.");
		member_callable((Object *)in_node, &Object::remove_meta).call_deferred(SCENE_NAME(_custom_type_script));
		return;
	}
#endif // TOOLS_ENABLED
	in_node->set_script(in_script);
}

// Setting a script drops the variables of the one before, so they are
// carried across.
void SceneState::Instantiator::_apply_script(Entity *in_node, const StringName &in_node_name, const Variant &in_script) const {
	List<Pair<StringName, Variant>> old_state;
	if (in_node->get_script_instance()) {
		in_node->get_script_instance()->get_property_state(old_state);
	}
	_set_script(in_node, in_node_name, in_script);
	for (const Pair<StringName, Variant> &variable : old_state) {
		in_node->set(variable.first, variable.second);
	}
}

bool SceneState::Instantiator::_apply_node_path(const NodeData::Property &in_property, Entity *in_node) {
	const uint32_t name = in_property.name & (FLAG_PATH_PROPERTY_IS_NODE - 1);
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(name, (uint32_t)scene.names.size(), false);
	const Variant &value = scene.variants[in_property.value];
	// A placeholder's nodes do not exist yet, so it keeps the paths themselves.
	// The editor otherwise loads the real scene, which takes the nodes.
	if (Object::cast_to<InstancePlaceholder>(in_node)) {
		in_node->set(scene.names[name], value);
	} else {
		deferred.push_back({ in_node->get_instance_id(), scene.names[name], value });
	}
	return true;
}

bool SceneState::Instantiator::_apply_property(int in_i, const NodeData::Property &in_property, const Built &in_built, Dictionary &r_missing_resources) {
	RETURN_VALUE_IF_BAD_INDEX(in_property.value, scene.variants.size(), false);
	if (in_property.name & FLAG_PATH_PROPERTY_IS_NODE) {
		return _apply_node_path(in_property, in_built.node);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_property.name, scene.names.size(), false);

	const StringName &name = scene.names[in_property.name];
	if (name == CoreStringName(script)) {
		_apply_script(in_built.node, scene.names[scene.nodes[in_i].name], scene.variants[in_property.value]);
		return true;
	}

	Variant value = _value_for_node(in_i, in_built.node, name, scene.variants[in_property.value], in_built.inherited);
	// A missing resource is remembered aside, so saving does not lose it.
	Ref<MissingResource> missing;
	if (value.get_type() == Variant::OBJECT && ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled()) {
		missing = value;
	}
	if (missing.is_valid()) {
		r_missing_resources[name] = missing;
	} else {
		in_built.node->set(name, value);
	}
	return true;
}

bool SceneState::Instantiator::_apply_properties(int in_i, const Built &in_built) {
	Dictionary missing_resources;
	for (const NodeData::Property &property : scene.nodes[in_i].properties) {
		if (!_apply_property(in_i, property, in_built, missing_resources)) {
			return false;
		}
	}
	if (!missing_resources.is_empty()) {
		in_built.node->set_meta(META_MISSING_RESOURCES, missing_resources);
	}
	return true;
}

// A node can arrive both from this scene and from one it instances. Renaming
// it keeps both and shows the user that something is wrong.
bool SceneState::Instantiator::_try_add_renamed(Entity *in_parent, Entity *in_node, const StringName &in_name) const {
#ifdef TOOLS_ENABLED
	if (!Engine::get_singleton()->is_editor_hint()) {
		return false;
	}
	Entity *existing = in_parent->_get_child_by_name(in_name);
	if (!existing) {
		return false;
	}
	if (instantiation_warn_notify) {
		instantiation_warn_notify(vformat(
				TTR("An incoming node's name clashes with %s already in the scene (presumably, from a more nested instance).\nThe less nested node will be renamed. Please fix and re-save the scene."),
				built[0]->get_path_to(existing)));
	}
	in_node->set_name(in_name);
	in_parent->add_child(in_node, true);
	return true;
#else
	return false;
#endif // TOOLS_ENABLED
}

// Names, parents and places a node that this scene created.
void SceneState::Instantiator::_attach(int in_i, Entity *in_node, Entity *in_parent) {
	const NodeData &node = scene.nodes[in_i];
	const StringName &name = scene.names[node.name];
	if (in_i == 0) {
		// A root that parented itself in its constructor is listed in that
		// parent under another name, which only a full rename updates. The
		// editor also needs the name checked.
		if (Engine::get_singleton()->is_editor_hint() || in_node->get_parent()) {
			in_node->set_name(name);
		} else {
			in_node->_set_name_nocheck(name);
		}
		return;
	}
	if (!in_parent) {
		// The instanced scene changed and the node has nowhere to go.
		strays.push_back(in_node);
		return;
	}
	if (!_try_add_renamed(in_parent, in_node, name)) {
		in_parent->_add_child_nocheck(in_node, name);
	}
	if (node.index >= 0 && node.index < in_parent->get_child_count() - 1) {
		in_parent->move_child(in_node, node.index);
	}
}

bool SceneState::Instantiator::_finish_node(int in_i, Entity *in_node, Entity *in_parent, const String &in_vanished_path) {
	const NodeData &node = scene.nodes[in_i];
	for (const int group : node.groups) {
		RETURN_VALUE_IF_BAD_INDEX(group, scene.names.size(), false);
		in_node->add_to_group(scene.names[group], true);
	}

	// A node taken from an instance is already named and placed.
	if (node.instance >= 0 || node.type != TYPE_INSTANTIATED || in_i == 0) {
		_attach(in_i, in_node, in_parent);
	}
	if (!in_vanished_path.is_empty()) {
		in_node->set_name(in_vanished_path + "#" + in_node->get_name());
	}

	if (node.owner >= 0) {
		Entity *owner = nullptr;
		if (!_node_for_id(node.owner, owner)) {
			return false;
		}
		if (owner) {
			in_node->_set_owner_nocheck(owner);
			if (in_node->data.unique_name_in_owner) {
				in_node->_acquire_unique_name_in_owner();
			}
		}
	}

	// Pins mean something only in a scene edited on its own.
	if (edit_state == GEN_EDIT_STATE_MAIN) {
		_sanitize_pinned_properties(in_node);
	} else {
		in_node->remove_meta("_edit_pinned_properties_");
	}
	return true;
}

bool SceneState::Instantiator::build_node(int in_i) {
	Entity *parent = nullptr;
	String vanished_path;
	Built result;
	if (!_find_parent(in_i, parent, vanished_path) || !_make_node(in_i, parent, result)) {
		return false;
	}
	if (result.node) {
		if (in_i < scene.ids.size()) {
			result.node->set_unique_scene_id(scene.ids[in_i]);
		}
		if (!_apply_properties(in_i, result) || !_finish_node(in_i, result.node, parent, vanished_path)) {
			return false;
		}
	}
	if (result.missing) {
		result.missing->set_recording_properties(false);
	}
	built[in_i] = result.node;
	return true;
}

void SceneState::Instantiator::_resolve_path_array(Entity *in_base, const DeferredEntityPathProperties &in_deferred) {
	const Array paths = in_deferred.value;
	bool valid = false;
	Array array = in_base->get(in_deferred.property, &valid);
	RETURN_IF_EDITOR_MSG(!valid, vformat("Failed to get property '%s' from node '%s'.", in_deferred.property, in_base->get_name()));
	array = array.duplicate();
	array.resize(paths.size());
	for (int i = 0; i < array.size(); i++) {
		array.set(i, in_base->get_entity_or_null(paths[i]));
	}
	in_base->set(in_deferred.property, array);
}

void SceneState::Instantiator::_resolve_path_dictionary(Entity *in_base, const DeferredEntityPathProperties &in_deferred) {
	const Dictionary paths = in_deferred.value;
	bool valid = false;
	Dictionary dictionary = in_base->get(in_deferred.property, &valid);
	RETURN_IF_EDITOR_MSG(!valid, vformat("Failed to get property '%s' from node '%s'.", in_deferred.property, in_base->get_name()));
	dictionary = dictionary.duplicate();
	const bool node_keys = dictionary.get_typed_key_builtin() == Variant::OBJECT && ClassRegistry::is_parent_class(dictionary.get_typed_key_class_name(), "Entity");
	const bool node_values = dictionary.get_typed_value_builtin() == Variant::OBJECT && ClassRegistry::is_parent_class(dictionary.get_typed_value_class_name(), "Entity");
	for (const KeyValue<Variant, Variant> &pair : paths) {
		Variant key = pair.key;
		if (node_keys) {
			key = in_base->get_entity_or_null(key);
		}
		Variant value = pair.value;
		if (node_values) {
			value = in_base->get_entity_or_null(value);
		}
		dictionary[key] = value;
	}
	in_base->set(in_deferred.property, dictionary);
}

void SceneState::Instantiator::_resolve_path_property(const DeferredEntityPathProperties &in_deferred) const {
	Entity *base = ObjectRegistry::get_instance<Entity>(in_deferred.base);
	RETURN_IF_EDITOR_MSG(!base, vformat("Failed to set deferred property '%s' as the base node disappeared.", in_deferred.property));
	if (in_deferred.value.get_type() == Variant::ARRAY) {
		_resolve_path_array(base, in_deferred);
	} else if (in_deferred.value.get_type() == Variant::DICTIONARY) {
		_resolve_path_dictionary(base, in_deferred);
	} else {
		base->set(in_deferred.property, base->get_entity_or_null(in_deferred.value));
	}
}

void SceneState::Instantiator::finish_properties(LocalVector<DeferredEntityPathProperties> *out_parent_deferred) {
	for (const DeferredEntityPathProperties &property : deferred) {
		// An inheriting scene resolves these once its own nodes exist too.
		if (out_parent_deferred) {
			out_parent_deferred->push_back(property);
		} else {
			_resolve_path_property(property);
		}
	}
	for (const KeyValue<Entity *, HashMap<Ref<Resource>, Ref<Resource>>> &local_scene : local_copies) {
		for (const KeyValue<Ref<Resource>, Ref<Resource>> &pair : local_scene.value) {
			pair.value->setup_local_to_scene();
		}
	}
}

bool SceneState::Instantiator::_connect(const ConnectionData &in_connection) const {
	Entity *from = nullptr;
	Entity *to = nullptr;
	if (!_node_for_id(in_connection.from, from) || !_node_for_id(in_connection.to, to)) {
		return false;
	}
	if (!from || !to) {
		return true;
	}

	Callable callable(to, scene.names[in_connection.method]);
	Array binds;
	for (const int bind : in_connection.binds) {
		binds.push_back(scene.variants[bind]);
	}
	if (!binds.is_empty()) {
		callable = callable.bindv(binds);
	}
	if (in_connection.unbinds > 0) {
		callable = callable.unbind(in_connection.unbinds);
	}
	const uint32_t inherited = edit_state == GEN_EDIT_STATE_MAIN ? 0 : CONNECT_INHERITED;
	from->connect(scene.names[in_connection.signal], callable, CONNECT_PERSIST | in_connection.flags | inherited);
	return true;
}

bool SceneState::Instantiator::finish_tree() {
	for (const ConnectionData &connection : scene.connections) {
		if (!_connect(connection)) {
			return false;
		}
	}
	for (Entity *stray : strays) {
		heap_delete(stray);
	}
	for (const EntityPath &editable : scene.editable_instances) {
		Entity *instance = built[0]->get_entity_or_null(editable);
		if (instance) {
			built[0]->set_editable_instance(instance, true);
		}
	}
	return true;
}

Entity *SceneState::instantiate(GenEditState in_edit_state) const {
	return _instantiate(in_edit_state, nullptr);
}

Entity *SceneState::_instantiate(GenEditState in_edit_state, LocalVector<DeferredEntityPathProperties> *out_parent_deferred_node_paths) const {
	const int count = nodes.size();
	RETURN_VALUE_IF_MSG(count == 0, nullptr, vformat("Failed to instantiate scene state of \"%s\", node count is 0. Make sure the Prefab resource is valid.", path));

	// On the stack, because instancing is a hot path.
	Entity **built = (Entity **)alloca(sizeof(Entity *) * count);
	memset(built, 0, sizeof(Entity *) * count);

	const bool build_path_cache = in_edit_state != GEN_EDIT_STATE_DISABLED && node_path_cache.is_empty();
	Instantiator instantiator(*this, in_edit_state, built);
	for (int i = 0; i < count; i++) {
		if (!instantiator.build_node(i)) {
			return nullptr;
		}
		if (build_path_cache && built[i] && built[0]) {
			node_path_cache[built[0]->get_path_to(built[i])] = i;
		}
	}
	instantiator.finish_properties(out_parent_deferred_node_paths);
	if (!instantiator.finish_tree()) {
		return nullptr;
	}
	return built[0];
}
