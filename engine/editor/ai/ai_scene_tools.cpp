/**************************************************************************/
/*  ai_scene_tools.cpp                                                    */

#include "ai_scene_tools.h"

#include "engine/editor/ai/ai_catalogue.h"
#include "engine/editor/ai/ai_property_json.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"

namespace {

const char *PATH_HELP = "The entity's path from the scene root, such as Field/Lamp. A dot is the root.";
const char *SCENE_HELP = "A scene file path under res://, ending in .oscn.";
const char *ROOT_PATH = ".";

AiArg _path_arg() {
	return AiArg::text("path", PATH_HELP);
}

AiArg _parent_arg(const String &p_description = "The path of the parent. The scene root when left out.") {
	return AiArg::text("parent", p_description).optional();
}

AiCall _call(Object *p_target, const StringName &p_method, const Vector<Variant> &p_args = Vector<Variant>()) {
	AiCall call;
	call.target = p_target;
	call.method = p_method;
	call.args = p_args;
	return call;
}

Vector<Variant> _args(const Variant &p_a) {
	Vector<Variant> args;
	args.push_back(p_a);
	return args;
}

Vector<Variant> _args(const Variant &p_a, const Variant &p_b) {
	Vector<Variant> args = _args(p_a);
	args.push_back(p_b);
	return args;
}

String _check_scene_file(const String &p_scene) {
	if (!p_scene.begins_with("res://") || p_scene.get_extension() != "oscn") {
		return vformat("The scene %s must be a path under res:// that ends in .oscn.", p_scene);
	}
	return String();
}

bool _has_child_named(Entity *p_parent, const String &p_name, const Entity *p_except = nullptr) {
	for (int i = 0; i < p_parent->get_child_count(false); i++) {
		const Entity *child = p_parent->get_child(i, false);
		if (child != p_except && String(child->get_name()) == p_name) {
			return true;
		}
	}
	return false;
}

String _check_name(const String &p_name) {
	if (p_name.is_empty() || p_name != p_name.validate_node_name()) {
		return vformat("The name \"%s\" is empty or holds a character an entity name cannot have.", p_name);
	}
	return String();
}

// A new entity of a class, or null when the class is not an entity that can be made.
Entity *_make_entity(const String &p_class) {
	if (!ClassRegistry::class_exists(p_class) || !ClassRegistry::is_parent_class(p_class, "Entity") || !ClassRegistry::can_instantiate(p_class)) {
		return nullptr;
	}
	return Object::cast_to<Entity>(ClassRegistry::instantiate(p_class));
}

String _path_of(Entity *p_root, Entity *p_entity) {
	return p_entity == p_root ? String(ROOT_PATH) : String(p_root->get_path_to(p_entity));
}

Dictionary _path_answer(Entity *p_root, Entity *p_entity) {
	Dictionary answer;
	answer["path"] = _path_of(p_root, p_entity);
	return answer;
}

void _list_entities(Entity *p_root, Entity *p_entity, Array &r_into) {
	Dictionary item;
	item["path"] = _path_of(p_root, p_entity);
	item["class"] = p_entity->get_class();
	const Ref<Script> script = p_entity->get_script();
	if (script.is_valid() && !script->get_path().is_empty()) {
		item["script"] = script->get_path();
	}
	r_into.push_back(item);
	for (int i = 0; i < p_entity->get_child_count(false); i++) {
		_list_entities(p_root, p_entity->get_child(i, false), r_into);
	}
}

} // namespace

Entity *AiSceneTools::_find(const String &p_path, AiResult &r_failure) const {
	Entity *root = hooks.get_root();
	if (!root) {
		r_failure = AiResult::fail("no_scene", "No scene is open. Call scene_open or scene_create first.");
		return nullptr;
	}
	Entity *entity = root;
	String walked = ROOT_PATH;
	for (const String &name : p_path.split("/", false)) {
		if (name == ROOT_PATH) {
			continue;
		}
		Entity *found = nullptr;
		for (int i = 0; i < entity->get_child_count(false) && !found; i++) {
			Entity *child = entity->get_child(i, false);
			found = String(child->get_name()) == name ? child : nullptr;
		}
		if (!found) {
			Vector<String> names;
			for (int i = 0; i < entity->get_child_count(false); i++) {
				names.push_back(entity->get_child(i, false)->get_name());
			}
			const String holds = names.is_empty() ? String("has no children") : "has " + String(", ").join(names);
			r_failure = AiResult::fail("not_found", vformat("There is no entity at \"%s\". \"%s\" %s.", p_path, walked, holds));
			return nullptr;
		}
		walked = walked == ROOT_PATH ? name : walked + "/" + name;
		entity = found;
	}
	return entity;
}

AiResult AiSceneTools::_outline(const AiArgs &) const {
	Entity *root = hooks.get_root();
	if (!root) {
		return AiResult::fail("no_scene", "No scene is open. Call scene_open or scene_create first.");
	}
	Array entities;
	_list_entities(root, root, entities);
	Dictionary answer;
	answer["scene"] = hooks.get_scene_file();
	answer["entities"] = entities;
	return AiResult::ok(answer);
}

AiResult AiSceneTools::_open(const AiArgs &p_args) const {
	const String scene = p_args.get_text("scene");
	const String problem = _check_scene_file(scene);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	if (hooks.open(scene) != OK) {
		return AiResult::fail("io", vformat("The scene %s could not be opened.", scene));
	}
	Dictionary answer;
	answer["scene"] = scene;
	return AiResult::ok(answer);
}

AiResult AiSceneTools::_create(const AiArgs &p_args) const {
	const String scene = p_args.get_text("scene");
	const String root_class = p_args.get_text("class");
	const String problem = _check_scene_file(scene);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	Entity *probe = _make_entity(root_class);
	if (!probe) {
		return AiResult::fail("bad_argument", vformat("%s is not an entity class that can be made. The classes tool lists them.", root_class));
	}
	memdelete(probe);
	if (hooks.create(scene, root_class) != OK) {
		return AiResult::fail("io", vformat("The scene %s could not be written.", scene));
	}
	Dictionary answer;
	answer["scene"] = scene;
	return AiResult::ok(answer);
}

AiResult AiSceneTools::_save(const AiArgs &) const {
	if (!hooks.get_root()) {
		return AiResult::fail("no_scene", "No scene is open. Call scene_open or scene_create first.");
	}
	if (hooks.save() != OK) {
		return AiResult::fail("io", "The scene could not be saved.");
	}
	Dictionary answer;
	answer["saved"] = hooks.get_scene_file();
	return AiResult::ok(answer);
}

Dictionary AiSceneTools::_describe_property(const PropertyInfo &p_info, const Variant &p_value) {
	Dictionary property;
	property["name"] = p_info.name;
	property["type"] = Variant::get_type_name(p_info.type);
	property["value"] = AiPropertyJson::to_json(p_value);
	if (!p_info.hint_string.is_empty()) {
		property["hint"] = p_info.hint_string;
	}
	if (!AiPropertyJson::can_set(p_info.type)) {
		property["settable"] = false;
	}
	return property;
}

Array AiSceneTools::_describe_signals(Entity *p_root, Entity *p_entity) {
	Array signals;
	List<MethodInfo> list;
	p_entity->get_signal_list(&list);
	for (const MethodInfo &info : list) {
		Dictionary signal;
		signal["name"] = info.name;
		Array arguments;
		for (const PropertyInfo &argument : info.arguments) {
			arguments.push_back(argument.name);
		}
		signal["arguments"] = arguments;
		Array links;
		List<Object::Connection> connections;
		p_entity->get_signal_connection_list(info.name, &connections);
		for (const Object::Connection &connection : connections) {
			Entity *target = Object::cast_to<Entity>(connection.callable.get_object());
			Dictionary link;
			const bool inside = target && (target == p_root || p_root->is_ancestor_of(target));
			link["target"] = inside ? _path_of(p_root, target) : String("(outside the scene)");
			link["method"] = connection.callable.get_method();
			links.push_back(link);
		}
		if (!links.is_empty()) {
			signal["links"] = links;
		}
		signals.push_back(signal);
	}
	return signals;
}

AiResult AiSceneTools::_get(const AiArgs &p_args) const {
	AiResult failure;
	Entity *entity = _find(p_args.get_text("path"), failure);
	if (!entity) {
		return failure;
	}
	Entity *root = hooks.get_root();
	Array children;
	for (int i = 0; i < entity->get_child_count(false); i++) {
		children.push_back(String(entity->get_child(i, false)->get_name()));
	}
	Array properties;
	List<PropertyInfo> list;
	entity->get_property_list(&list);
	for (const PropertyInfo &info : list) {
		if ((info.usage & PROPERTY_USAGE_EDITOR) && info.name != "script" && !info.name.begins_with("metadata/")) {
			properties.push_back(_describe_property(info, entity->get(info.name)));
		}
	}
	Dictionary answer;
	answer["path"] = _path_of(root, entity);
	answer["class"] = entity->get_class();
	const Ref<Script> script = entity->get_script();
	answer["script"] = script.is_valid() ? script->get_path() : String();
	answer["children"] = children;
	answer["properties"] = properties;
	answer["signals"] = _describe_signals(root, entity);
	return AiResult::ok(answer);
}

AiResult AiSceneTools::_place(Entity *p_root, const Placement &p_placement) const {
	AiChange change;
	change.redo.push_back(_call(p_placement.parent, "add_child", _args(p_placement.entity, true)));
	if (p_placement.index >= 0) {
		change.redo.push_back(_call(p_placement.parent, "move_child", _args(p_placement.entity, p_placement.index)));
	}
	for (Entity *owned : p_placement.owned) {
		change.redo.push_back(_call(owned, "set_owner", _args(p_root)));
	}
	change.undo.push_back(_call(p_placement.parent, "remove_child", _args(p_placement.entity)));
	undo.own_on_redo(p_placement.entity);
	undo.apply(change);
	return AiResult::ok(_path_answer(p_root, p_placement.entity));
}

AiResult AiSceneTools::_add(const AiArgs &p_args) const {
	AiResult failure;
	Entity *parent = _find(p_args.get_text("parent", ROOT_PATH), failure);
	if (!parent) {
		return failure;
	}
	const String name = p_args.get_text("name");
	const String problem = _check_name(name);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	if (_has_child_named(parent, name)) {
		return AiResult::fail("bad_argument", vformat("%s already has a child named %s.", p_args.get_text("parent", ROOT_PATH), name));
	}
	Entity *entity = _make_entity(p_args.get_text("class"));
	if (!entity) {
		return AiResult::fail("bad_argument", vformat("%s is not an entity class that can be made. The classes tool lists them.", p_args.get_text("class")));
	}
	entity->set_name(name);
	Placement placement;
	placement.parent = parent;
	placement.entity = entity;
	placement.owned.push_back(entity);
	return _place(hooks.get_root(), placement);
}

AiResult AiSceneTools::_set(const AiArgs &p_args) const {
	AiResult failure;
	const String path = p_args.get_text("path");
	Entity *entity = _find(path, failure);
	if (!entity) {
		return failure;
	}
	List<PropertyInfo> list;
	entity->get_property_list(&list);
	const Dictionary values = p_args.get_object("values");
	Vector<AiChange> changes;
	// Every value is checked before the first is set, so a wrong one leaves the entity as it was.
	for (const Variant &key : values.keys()) {
		const PropertyInfo *info = nullptr;
		for (const PropertyInfo &candidate : list) {
			if ((candidate.usage & PROPERTY_USAGE_EDITOR) && candidate.name == String(key)) {
				info = &candidate;
			}
		}
		if (!info) {
			return AiResult::fail("bad_argument", vformat("%s has no property %s. entity_get lists its properties.", path, String(key)));
		}
		String problem;
		const Variant value = AiPropertyJson::from_json(info->type, values[key], problem);
		if (!problem.is_empty()) {
			return AiResult::fail("bad_argument", vformat("%s is a %s. %s Got %s.", info->name, Variant::get_type_name(info->type), problem, String(values[key]).left(60)));
		}
		AiChange change;
		change.redo.push_back(_call(entity, "set", _args(StringName(info->name), value)));
		change.undo.push_back(_call(entity, "set", _args(StringName(info->name), entity->get(info->name))));
		changes.push_back(change);
	}
	Dictionary now;
	for (const AiChange &change : changes) {
		undo.apply(change);
		const String name = change.redo[0].args[0];
		now[name] = AiPropertyJson::to_json(entity->get(name));
	}
	Dictionary answer;
	answer["path"] = path;
	answer["values"] = now;
	return AiResult::ok(answer);
}

AiResult AiSceneTools::_move(const AiArgs &p_args) const {
	AiResult failure;
	Entity *entity = _find(p_args.get_text("path"), failure);
	if (!entity) {
		return failure;
	}
	Entity *root = hooks.get_root();
	if (!p_args.has("parent") && !p_args.has("index")) {
		return AiResult::fail("bad_argument", "Give a parent, an index or both.");
	}
	if (entity == root) {
		return AiResult::fail("refused", "The scene root cannot be moved.");
	}
	if (entity->get_owner() != root) {
		return AiResult::fail("refused", "A part of a placed scene cannot be moved. Move it in the scene that holds it.");
	}
	if (p_args.has("parent")) {
		Entity *parent = _find(p_args.get_text("parent"), failure);
		if (!parent) {
			return failure;
		}
		if (parent == entity || entity->is_ancestor_of(parent)) {
			return AiResult::fail("refused", "An entity cannot be moved under itself.");
		}
		if (_has_child_named(parent, entity->get_name(), entity)) {
			return AiResult::fail("bad_argument", vformat("%s already has a child named %s.", p_args.get_text("parent"), String(entity->get_name())));
		}
		Entity *old_parent = entity->get_parent();
		const int old_index = entity->get_index(false);
		const bool keep_global = p_args.get_flag("keep_global", true);
		AiChange change;
		change.redo.push_back(_call(entity, "reparent", _args(parent, keep_global)));
		change.undo.push_back(_call(entity, "reparent", _args(old_parent, keep_global)));
		change.undo.push_back(_call(old_parent, "move_child", _args(entity, old_index)));
		undo.apply(change);
	}
	if (p_args.has("index")) {
		const int last = entity->get_parent()->get_child_count(false) - 1;
		AiChange change;
		change.redo.push_back(_call(entity->get_parent(), "move_child", _args(entity, CLAMP(p_args.get_whole("index"), 0, last))));
		change.undo.push_back(_call(entity->get_parent(), "move_child", _args(entity, entity->get_index(false))));
		undo.apply(change);
	}
	return AiResult::ok(_path_answer(root, entity));
}

AiResult AiSceneTools::_rename(const AiArgs &p_args) const {
	AiResult failure;
	Entity *entity = _find(p_args.get_text("path"), failure);
	if (!entity) {
		return failure;
	}
	Entity *root = hooks.get_root();
	const String name = p_args.get_text("name");
	String problem = _check_name(name);
	if (problem.is_empty() && entity != root && entity->get_owner() != root) {
		problem = "A part of a placed scene cannot be renamed. Rename it in the scene that holds it.";
	}
	if (problem.is_empty() && entity != root && _has_child_named(entity->get_parent(), name, entity)) {
		problem = vformat("A sibling is already named %s.", name);
	}
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	AiChange change;
	change.redo.push_back(_call(entity, "set_name", _args(StringName(name))));
	change.undo.push_back(_call(entity, "set_name", _args(entity->get_name())));
	undo.apply(change);
	return AiResult::ok(_path_answer(root, entity));
}

AiResult AiSceneTools::_remove(const AiArgs &p_args) const {
	AiResult failure;
	const String path = p_args.get_text("path");
	Entity *entity = _find(path, failure);
	if (!entity) {
		return failure;
	}
	Entity *root = hooks.get_root();
	if (entity == root) {
		return AiResult::fail("refused", "The scene root cannot be removed.");
	}
	if (entity->get_owner() != root) {
		return AiResult::fail("refused", "A part of a placed scene cannot be removed. Remove it in the scene that holds it.");
	}
	Entity *parent = entity->get_parent();
	List<Entity *> owned;
	entity->get_owned_by(root, &owned);
	AiChange change;
	change.redo.push_back(_call(parent, "remove_child", _args(entity)));
	change.undo.push_back(_call(parent, "add_child", _args(entity, true)));
	change.undo.push_back(_call(parent, "move_child", _args(entity, entity->get_index(false))));
	// Taking an entity out of the scene clears the owner of everything under it.
	for (Entity *each : owned) {
		change.undo.push_back(_call(each, "set_owner", _args(root)));
	}
	undo.own_on_undo(entity);
	undo.apply(change);
	Dictionary answer;
	answer["removed"] = path;
	return AiResult::ok(answer);
}

AiResult AiSceneTools::_duplicate(const AiArgs &p_args) const {
	AiResult failure;
	Entity *entity = _find(p_args.get_text("path"), failure);
	if (!entity) {
		return failure;
	}
	Entity *root = hooks.get_root();
	if (entity == root) {
		return AiResult::fail("refused", "The scene root cannot be duplicated.");
	}
	if (entity->get_owner() != root) {
		return AiResult::fail("refused", "A part of a placed scene cannot be duplicated. Duplicate it in the scene that holds it.");
	}
	HashMap<const Entity *, Entity *> copies;
	Entity *copy = entity->duplicate_from_editor(copies);
	Placement placement;
	placement.parent = entity->get_parent();
	placement.entity = copy;
	placement.index = entity->get_index(false) + 1;
	for (const KeyValue<const Entity *, Entity *> &pair : copies) {
		if (pair.key->get_owner() == root) {
			placement.owned.push_back(pair.value);
		}
	}
	return _place(root, placement);
}

AiResult AiSceneTools::_instance(const AiArgs &p_args) const {
	AiResult failure;
	Entity *parent = _find(p_args.get_text("parent", ROOT_PATH), failure);
	if (!parent) {
		return failure;
	}
	const String scene = p_args.get_text("scene");
	const String problem = _check_scene_file(scene);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	if (scene == hooks.get_scene_file()) {
		return AiResult::fail("refused", "A scene cannot hold itself.");
	}
	const Ref<Prefab> prefab = ResourceLoader::load(scene);
	Entity *entity = prefab.is_valid() ? prefab->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE) : nullptr;
	if (!entity) {
		return AiResult::fail("io", vformat("The scene %s could not be loaded.", scene));
	}
	entity->set_scene_file_path(ProjectSettings::get_singleton()->localize_path(scene));
	Placement placement;
	placement.parent = parent;
	placement.entity = entity;
	placement.owned.push_back(entity);
	return _place(hooks.get_root(), placement);
}

AiResult AiSceneTools::_set_script(const AiArgs &p_args) const {
	AiResult failure;
	const String path = p_args.get_text("path");
	Entity *entity = _find(path, failure);
	if (!entity) {
		return failure;
	}
	const String file = p_args.get_text("script");
	Variant script;
	if (!file.is_empty()) {
		const Ref<Script> loaded = ResourceLoader::load(file);
		if (loaded.is_null()) {
			return AiResult::fail("not_found", vformat("There is no script at %s.", file));
		}
		script = loaded;
	}
	AiChange change;
	change.redo.push_back(_call(entity, "set_script", _args(script)));
	change.undo.push_back(_call(entity, "set_script", _args(entity->get_script())));
	undo.apply(change);
	Dictionary answer;
	answer["path"] = path;
	answer["script"] = file;
	return AiResult::ok(answer);
}

AiResult AiSceneTools::_connect(const AiArgs &p_args, bool p_connect) const {
	AiResult failure;
	Entity *entity = _find(p_args.get_text("path"), failure);
	Entity *target = entity ? _find(p_args.get_text("target"), failure) : nullptr;
	if (!target) {
		return failure;
	}
	const StringName signal = p_args.get_text("signal");
	const String method = p_args.get_text("method");
	if (!entity->has_signal(signal)) {
		return AiResult::fail("bad_argument", vformat("%s has no signal %s. entity_get lists its signals.", p_args.get_text("path"), String(signal)));
	}
	const Callable callable(target, method);
	if (entity->is_connected(signal, callable) == p_connect) {
		return AiResult::fail("refused", p_connect ? "That connection is already there." : "There is no such connection.");
	}
	const Vector<Variant> link = _args(signal, callable);
	Vector<Variant> link_saved = link;
	link_saved.push_back(int(Object::CONNECT_PERSIST));
	AiChange change;
	change.redo.push_back(_call(entity, p_connect ? "connect" : "disconnect", p_connect ? link_saved : link));
	change.undo.push_back(_call(entity, p_connect ? "disconnect" : "connect", p_connect ? link : link_saved));
	undo.apply(change);
	Dictionary answer;
	answer["path"] = p_args.get_text("path");
	answer["signal"] = String(signal);
	answer["target"] = p_args.get_text("target");
	answer["method"] = method;
	return AiResult::ok(answer);
}

Vector<String> AiSceneTools::get_addable_classes() {
	LocalVector<StringName> inheriters;
	ClassRegistry::get_inheriters_from_class("Entity", inheriters);
	Vector<String> names;
	names.push_back("Entity");
	for (const StringName &name : inheriters) {
		if (ClassRegistry::can_instantiate(name)) {
			names.push_back(name);
		}
	}
	names.sort();
	return names;
}

AiResult AiSceneTools::_classes(const AiArgs &) const {
	Array list;
	for (const String &name : get_addable_classes()) {
		list.push_back(name);
	}
	Dictionary answer;
	answer["classes"] = list;
	return AiResult::ok(answer);
}

void AiSceneTools::add_tools(AiCatalogue &p_catalogue) {
	const auto scene_arg = []() { return AiArg::text("scene", SCENE_HELP); };
	const auto link_args = []() {
		Vector<AiArg> args;
		args.push_back(AiArg::text("path", "The path of the entity that has the signal."));
		args.push_back(AiArg::text("signal", "The signal's name."));
		args.push_back(AiArg::text("target", "The path of the entity that receives it."));
		args.push_back(AiArg::text("method", "The method to call on the target."));
		return args;
	};
	p_catalogue.add({ "scene_outline", "Lists every entity of the open scene with its path, class and script. Start here to see what the scene holds.", {}, AiKind::READ, [this](const AiArgs &a) { return _outline(a); } });
	p_catalogue.add({ "scene_open", "Opens a scene file in its own tab and makes it the open scene. The scene that was open stays in its tab with its own undo history.", { scene_arg() }, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _open(a); } });
	p_catalogue.add({ "scene_create", "Writes a new scene file with one root entity and opens it. Use an Entity3D root for a 3D scene and an Entity2D root for a 2D one.", { scene_arg(), AiArg::text("class", "The class of the root entity.") }, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _create(a); } });
	p_catalogue.add({ "scene_save", "Saves the open scene to its file. Call it when the changes should reach the disk.", {}, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _save(a); } });
	p_catalogue.add({ "entity_get", "Reads one entity: its class, script, children, properties with their types and values, and signals with their connections. A property that is not settable says so.", { _path_arg() }, AiKind::READ, [this](const AiArgs &a) { return _get(a); } });
	p_catalogue.add({ "entity_add", "Adds a new entity of a class under a parent and answers its path. The classes tool lists what can be added.", { _parent_arg(), AiArg::text("class", "The class to add, such as Camera3D or ColorRect."), AiArg::text("name", "The new entity's name.") }, AiKind::EDIT, [this](const AiArgs &a) { return _add(a); } });
	p_catalogue.add({ "entity_set", "Sets properties of an entity. A vector is an array such as [1, 2, 3]. A colour is [r, g, b, a] with each part from 0 to 1. Nothing is set when one value is wrong. Answers the values as the engine holds them.", { _path_arg(), AiArg::object("values", "Property names mapped to values, such as {\"position\": [0, 1, 0], \"visible\": true}.") }, AiKind::EDIT, [this](const AiArgs &a) { return _set(a); } });
	p_catalogue.add({ "entity_move", "Moves an entity under another parent, to a place among its siblings, or both. It keeps the place it is drawn at unless keep_global is false.", { _path_arg(), _parent_arg("The path of the new parent. Leave it out to keep the parent."), AiArg::whole("index", "The place among the siblings, counting from 0.").optional(), AiArg::flag("keep_global", "Whether the entity stays where it is drawn. True when left out.").optional() }, AiKind::EDIT, [this](const AiArgs &a) { return _move(a); } });
	p_catalogue.add({ "entity_rename", "Renames an entity and answers its new path.", { _path_arg(), AiArg::text("name", "The new name.") }, AiKind::EDIT, [this](const AiArgs &a) { return _rename(a); } });
	p_catalogue.add({ "entity_remove", "Takes an entity and everything under it out of the scene. Undo brings it back. The scene root cannot be removed.", { _path_arg() }, AiKind::EDIT, [this](const AiArgs &a) { return _remove(a); } });
	p_catalogue.add({ "entity_duplicate", "Copies an entity with everything under it, right after the original, and answers the path of the copy.", { _path_arg() }, AiKind::EDIT, [this](const AiArgs &a) { return _duplicate(a); } });
	p_catalogue.add({ "entity_instance", "Adds another scene file under a parent as a placed scene and not a copy, and answers its path.", { _parent_arg(), scene_arg() }, AiKind::EDIT, [this](const AiArgs &a) { return _instance(a); } });
	p_catalogue.add({ "entity_script", "Attaches a script or a graph script to an entity. An empty script clears it.", { _path_arg(), AiArg::text("script", "A script path under res://, or an empty string to clear.") }, AiKind::EDIT, [this](const AiArgs &a) { return _set_script(a); } });
	p_catalogue.add({ "signal_connect", "Connects a signal of an entity to a method on another entity. The connection is saved with the scene.", link_args(), AiKind::EDIT, [this](const AiArgs &a) { return _connect(a, true); } });
	p_catalogue.add({ "signal_disconnect", "Removes a saved connection of a signal.", link_args(), AiKind::EDIT, [this](const AiArgs &a) { return _connect(a, false); } });
	p_catalogue.add({ "classes", "Lists the classes entity_add can create.", {}, AiKind::READ, [this](const AiArgs &a) { return _classes(a); } });
}
