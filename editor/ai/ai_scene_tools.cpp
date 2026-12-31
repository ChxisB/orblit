/**************************************************************************/
/*  ai_scene_tools.cpp                                                    */

#include "ai_scene_tools.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_path.h"
#include "editor/ai/ai_property_json.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"

namespace {

const char *PATH_HELP = "The entity's path from the scene root, such as Field/Lamp. A dot is the root.";
const char *SCENE_HELP = "A scene file path under res://, ending in .oscn.";
const char *ROOT_PATH = ".";

AiArg _path_arg() {
	return AiArg::text("path", PATH_HELP);
}

AiArg _parent_arg(const String &in_description = "The path of the parent. The scene root when left out.") {
	return AiArg::text("parent", in_description).optional();
}

AiCall _call(Object *in_target, const StringName &in_method, const Vector<Variant> &in_args = Vector<Variant>()) {
	AiCall call;
	call.target = in_target;
	call.method = in_method;
	call.args = in_args;
	return call;
}

Vector<Variant> _args(const Variant &in_a_arg) {
	Vector<Variant> args;
	args.push_back(in_a_arg);
	return args;
}

Vector<Variant> _args(const Variant &in_a_arg, const Variant &in_b_arg) {
	Vector<Variant> args = _args(in_a_arg);
	args.push_back(in_b_arg);
	return args;
}

String _check_scene_file(const String &in_scene_arg) {
	if (!AiPath::get_problem(in_scene_arg).is_empty() || in_scene_arg.get_extension() != "oscn") {
		return vformat("The scene %s must be a path under res:// that ends in .oscn.", in_scene_arg);
	}
	return String();
}

bool _has_child_named(Entity *in_parent, const String &in_name_arg, const Entity *in_except = nullptr) {
	for (int i = 0; i < in_parent->get_child_count(false); i++) {
		const Entity *child = in_parent->get_child(i, false);
		if (child != in_except && String(child->get_name()) == in_name_arg) {
			return true;
		}
	}
	return false;
}

String _check_name(const String &in_name_arg) {
	if (in_name_arg.is_empty() || in_name_arg != in_name_arg.validate_node_name()) {
		return vformat("The name \"%s\" is empty or holds a character an entity name cannot have.", in_name_arg);
	}
	return String();
}

// A new entity of a class, or null when the class is not an entity that can be made.
Entity *_make_entity(const String &in_class) {
	if (!ClassRegistry::class_exists(in_class) || !ClassRegistry::is_parent_class(in_class, "Entity") || !ClassRegistry::can_instantiate(in_class)) {
		return nullptr;
	}
	return Object::cast_to<Entity>(ClassRegistry::instantiate(in_class));
}

String _path_of(Entity *in_root, Entity *in_entity) {
	return in_entity == in_root ? String(ROOT_PATH) : String(in_root->get_path_to(in_entity));
}

Dictionary _path_answer(Entity *in_root, Entity *in_entity) {
	Dictionary answer;
	answer["path"] = _path_of(in_root, in_entity);
	return answer;
}

void _list_entities(Entity *in_root, Entity *in_entity, Array &out_into) {
	Dictionary item;
	item["path"] = _path_of(in_root, in_entity);
	item["class"] = in_entity->get_class();
	const Ref<Script> script = in_entity->get_script();
	if (script.is_valid() && !script->get_path().is_empty()) {
		item["script"] = script->get_path();
	}
	out_into.push_back(item);
	for (int i = 0; i < in_entity->get_child_count(false); i++) {
		_list_entities(in_root, in_entity->get_child(i, false), out_into);
	}
}

Array _list_groups(Entity *in_entity) {
	List<Entity::GroupInfo> groups;
	in_entity->get_groups(&groups);
	Array names;
	for (const Entity::GroupInfo &group : groups) {
		// The engine's own groups start with an underscore.
		if (!String(group.name).begins_with("_")) {
			names.push_back(String(group.name));
		}
	}
	return names;
}

// A group a placed scene brings comes back on every load, so taking it off here would not be saved.
bool _is_group_of_placed_scene(Entity *in_root, Entity *in_entity, const StringName &in_group) {
	if (in_entity == in_root || in_entity->get_scene_file_path().is_empty()) {
		return false;
	}
	const Ref<Prefab> prefab = ResourceLoader::load(in_entity->get_scene_file_path());
	return prefab.is_valid() && prefab->get_state()->get_entity_groups(0).has(in_group);
}

} // namespace

Entity *AiSceneTools::_find(const String &in_path, AiResult &out_failure) const {
	Entity *root = hooks.get_root();
	if (!root) {
		out_failure = AiResult::fail("no_scene", "No scene is open. Call scene_open or scene_create first.");
		return nullptr;
	}
	Entity *entity = root;
	String walked = ROOT_PATH;
	for (const String &name : in_path.split("/", false)) {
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
			out_failure = AiResult::fail("not_found", vformat("There is no entity at \"%s\". \"%s\" %s.", in_path, walked, holds));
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

AiResult AiSceneTools::_open(const AiArgs &in_args) const {
	const String scene = in_args.get_text("scene");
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

AiResult AiSceneTools::_create(const AiArgs &in_args) const {
	const String scene = in_args.get_text("scene");
	const String root_class = in_args.get_text("class");
	const String problem = _check_scene_file(scene);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	Entity *probe = _make_entity(root_class);
	if (!probe) {
		return AiResult::fail("bad_argument", vformat("%s is not an entity class that can be made. The classes tool lists them.", root_class));
	}
	heap_delete(probe);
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

Array AiSceneTools::_describe_signals(Entity *in_root, Entity *in_entity) {
	Array signals;
	List<MethodInfo> list;
	in_entity->get_signal_list(&list);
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
		in_entity->get_signal_connection_list(info.name, &connections);
		for (const Object::Connection &connection : connections) {
			Entity *target = Object::cast_to<Entity>(connection.callable.get_object());
			Dictionary link;
			const bool inside = target && (target == in_root || in_root->is_ancestor_of(target));
			link["target"] = inside ? _path_of(in_root, target) : String("(outside the scene)");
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

AiResult AiSceneTools::_get(const AiArgs &in_args) const {
	AiResult failure;
	Entity *entity = _find(in_args.get_text("path"), failure);
	if (!entity) {
		return failure;
	}
	Entity *root = hooks.get_root();
	Array children;
	for (int i = 0; i < entity->get_child_count(false); i++) {
		children.push_back(String(entity->get_child(i, false)->get_name()));
	}
	Dictionary answer;
	answer["path"] = _path_of(root, entity);
	answer["class"] = entity->get_class();
	const Ref<Script> script = entity->get_script();
	answer["script"] = script.is_valid() ? script->get_path() : String();
	answer["children"] = children;
	answer["groups"] = _list_groups(entity);
	answer["properties"] = AiPropertyJson::describe_properties(entity);
	answer["signals"] = _describe_signals(root, entity);
	return AiResult::ok(answer);
}

AiResult AiSceneTools::_place(Entity *in_root, const Placement &in_placement) const {
	AiChange change;
	change.redo.push_back(_call(in_placement.parent, "add_child", _args(in_placement.entity, true)));
	if (in_placement.index >= 0) {
		change.redo.push_back(_call(in_placement.parent, "move_child", _args(in_placement.entity, in_placement.index)));
	}
	for (Entity *owned : in_placement.owned) {
		change.redo.push_back(_call(owned, "set_owner", _args(in_root)));
	}
	change.undo.push_back(_call(in_placement.parent, "remove_child", _args(in_placement.entity)));
	undo.own_on_redo(in_placement.entity);
	undo.apply(change);
	return AiResult::ok(_path_answer(in_root, in_placement.entity));
}

AiResult AiSceneTools::_add(const AiArgs &in_args) const {
	AiResult failure;
	Entity *parent = _find(in_args.get_text("parent", ROOT_PATH), failure);
	if (!parent) {
		return failure;
	}
	const String name = in_args.get_text("name");
	const String problem = _check_name(name);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", problem);
	}
	if (_has_child_named(parent, name)) {
		return AiResult::fail("bad_argument", vformat("%s already has a child named %s.", in_args.get_text("parent", ROOT_PATH), name));
	}
	Entity *entity = _make_entity(in_args.get_text("class"));
	if (!entity) {
		return AiResult::fail("bad_argument", vformat("%s is not an entity class that can be made. The classes tool lists them.", in_args.get_text("class")));
	}
	entity->set_name(name);
	Placement placement;
	placement.parent = parent;
	placement.entity = entity;
	placement.owned.push_back(entity);
	return _place(hooks.get_root(), placement);
}

AiResult AiSceneTools::_set(const AiArgs &in_args) const {
	AiResult failure;
	const String path = in_args.get_text("path");
	Entity *entity = _find(path, failure);
	if (!entity) {
		return failure;
	}
	List<PropertyInfo> list;
	entity->get_property_list(&list);
	const Dictionary values = in_args.get_object("values");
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
		const Variant value = AiPropertyJson::from_json(*info, values[key], problem);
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

AiResult AiSceneTools::_move(const AiArgs &in_args) const {
	AiResult failure;
	Entity *entity = _find(in_args.get_text("path"), failure);
	if (!entity) {
		return failure;
	}
	Entity *root = hooks.get_root();
	if (!in_args.has("parent") && !in_args.has("index")) {
		return AiResult::fail("bad_argument", "Give a parent, an index or both.");
	}
	if (entity == root) {
		return AiResult::fail("refused", "The scene root cannot be moved.");
	}
	if (entity->get_owner() != root) {
		return AiResult::fail("refused", "A part of a placed scene cannot be moved. Move it in the scene that holds it.");
	}
	if (in_args.has("parent")) {
		Entity *parent = _find(in_args.get_text("parent"), failure);
		if (!parent) {
			return failure;
		}
		if (parent == entity || entity->is_ancestor_of(parent)) {
			return AiResult::fail("refused", "An entity cannot be moved under itself.");
		}
		if (_has_child_named(parent, entity->get_name(), entity)) {
			return AiResult::fail("bad_argument", vformat("%s already has a child named %s.", in_args.get_text("parent"), String(entity->get_name())));
		}
		Entity *old_parent = entity->get_parent();
		const int old_index = entity->get_index(false);
		const bool keep_global = in_args.get_flag("keep_global", true);
		AiChange change;
		change.redo.push_back(_call(entity, "reparent", _args(parent, keep_global)));
		change.undo.push_back(_call(entity, "reparent", _args(old_parent, keep_global)));
		change.undo.push_back(_call(old_parent, "move_child", _args(entity, old_index)));
		undo.apply(change);
	}
	if (in_args.has("index")) {
		const int last = entity->get_parent()->get_child_count(false) - 1;
		AiChange change;
		change.redo.push_back(_call(entity->get_parent(), "move_child", _args(entity, CLAMP(in_args.get_whole("index"), 0, last))));
		change.undo.push_back(_call(entity->get_parent(), "move_child", _args(entity, entity->get_index(false))));
		undo.apply(change);
	}
	return AiResult::ok(_path_answer(root, entity));
}

AiResult AiSceneTools::_rename(const AiArgs &in_args) const {
	AiResult failure;
	Entity *entity = _find(in_args.get_text("path"), failure);
	if (!entity) {
		return failure;
	}
	Entity *root = hooks.get_root();
	const String name = in_args.get_text("name");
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

AiResult AiSceneTools::_remove(const AiArgs &in_args) const {
	AiResult failure;
	const String path = in_args.get_text("path");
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

AiResult AiSceneTools::_duplicate(const AiArgs &in_args) const {
	AiResult failure;
	Entity *entity = _find(in_args.get_text("path"), failure);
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

AiResult AiSceneTools::_instance(const AiArgs &in_args) const {
	AiResult failure;
	Entity *parent = _find(in_args.get_text("parent", ROOT_PATH), failure);
	if (!parent) {
		return failure;
	}
	const String scene = in_args.get_text("scene");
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

AiResult AiSceneTools::_set_script(const AiArgs &in_args) const {
	AiResult failure;
	const String path = in_args.get_text("path");
	Entity *entity = _find(path, failure);
	if (!entity) {
		return failure;
	}
	const String file = in_args.get_text("script");
	Variant script;
	if (!file.is_empty()) {
		const String problem = AiPath::get_problem(file);
		if (!problem.is_empty()) {
			return AiResult::fail("bad_argument", problem);
		}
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

AiResult AiSceneTools::_group(const AiArgs &in_args) const {
	AiResult failure;
	const String path = in_args.get_text("path");
	Entity *entity = _find(path, failure);
	if (!entity) {
		return failure;
	}
	Entity *root = hooks.get_root();
	const StringName group = in_args.get_text("group");
	const bool add = in_args.get_text("action") == "add";
	if (String(group).is_empty() || String(group).begins_with("_")) {
		return AiResult::fail("bad_argument", "A group name cannot be empty or start with an underscore.");
	}
	if (entity != root && entity->get_owner() != root) {
		return AiResult::fail("refused", "A part of a placed scene cannot change groups. Change it in the scene that holds it.");
	}
	if (entity->is_in_group(group) == add) {
		return AiResult::fail("refused", vformat(add ? "%s is already in %s." : "%s is not in %s.", path, String(group)));
	}
	if (!add && _is_group_of_placed_scene(root, entity, group)) {
		return AiResult::fail("refused", vformat("%s comes from the placed scene. Remove it there.", String(group)));
	}
	const AiCall join = _call(entity, "add_to_group", _args(group, true));
	const AiCall leave = _call(entity, "remove_from_group", _args(group));
	AiChange change;
	change.redo.push_back(add ? join : leave);
	change.undo.push_back(add ? leave : join);
	undo.apply(change);
	Dictionary answer;
	answer["path"] = path;
	answer["groups"] = _list_groups(entity);
	return AiResult::ok(answer);
}

AiResult AiSceneTools::_undo(const AiArgs &) const {
	const String name = hooks.get_undo_name();
	if (name.is_empty()) {
		return AiResult::fail("refused", "There is nothing to undo.");
	}
	if (!name.begins_with(AI_STEP_PREFIX)) {
		return AiResult::fail("refused", vformat("The newest step is \"%s\", which the person did. It is left alone.", name));
	}
	if (!hooks.undo()) {
		return AiResult::fail("refused", vformat("The step \"%s\" could not be undone.", name));
	}
	Dictionary answer;
	answer["undone"] = name;
	return AiResult::ok(answer);
}

AiResult AiSceneTools::_connect(const AiArgs &in_args, bool in_connect) const {
	AiResult failure;
	Entity *entity = _find(in_args.get_text("path"), failure);
	Entity *target = entity ? _find(in_args.get_text("target"), failure) : nullptr;
	if (!target) {
		return failure;
	}
	const StringName signal = in_args.get_text("signal");
	const String method = in_args.get_text("method");
	if (!entity->has_signal(signal)) {
		return AiResult::fail("bad_argument", vformat("%s has no signal %s. entity_get lists its signals.", in_args.get_text("path"), String(signal)));
	}
	const Callable callable(target, method);
	if (entity->is_connected(signal, callable) == in_connect) {
		return AiResult::fail("refused", in_connect ? "That connection is already there." : "There is no such connection.");
	}
	const Vector<Variant> link = _args(signal, callable);
	Vector<Variant> link_saved = link;
	link_saved.push_back(int(Object::CONNECT_PERSIST));
	AiChange change;
	change.redo.push_back(_call(entity, in_connect ? "connect" : "disconnect", in_connect ? link_saved : link));
	change.undo.push_back(_call(entity, in_connect ? "disconnect" : "connect", in_connect ? link : link_saved));
	undo.apply(change);
	Dictionary answer;
	answer["path"] = in_args.get_text("path");
	answer["signal"] = String(signal);
	answer["target"] = in_args.get_text("target");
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

void AiSceneTools::add_tools(AiCatalogue &in_catalogue) {
	const auto scene_arg = []() { return AiArg::text("scene", SCENE_HELP); };
	const auto link_args = []() {
		Vector<AiArg> args;
		args.push_back(AiArg::text("path", "The path of the entity that has the signal."));
		args.push_back(AiArg::text("signal", "The signal's name."));
		args.push_back(AiArg::text("target", "The path of the entity that receives it."));
		args.push_back(AiArg::text("method", "The method to call on the target."));
		return args;
	};
	in_catalogue.add({ "scene_outline", "Lists every entity of the open scene with its path, class and script. Start here to see what the scene holds.", {}, AiKind::READ, [this](const AiArgs &a) { return _outline(a); } });
	in_catalogue.add({ "scene_open", "Opens a scene file in its own tab and makes it the open scene. The scene that was open stays in its tab with its own undo history.", { scene_arg() }, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _open(a); } });
	in_catalogue.add({ "scene_create", "Writes a new scene file with one root entity and opens it. Use an Entity3D root for a 3D scene and an Entity2D root for a 2D one.", { scene_arg(), AiArg::text("class", "The class of the root entity.") }, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _create(a); } });
	in_catalogue.add({ "scene_save", "Saves the open scene to its file. Call it when the changes should reach the disk.", {}, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _save(a); } });
	in_catalogue.add({ "entity_get", "Reads one entity: its class, script, children, groups, properties with their types and values, and signals with their connections. A value is shown in the form entity_set takes. A resource made in the scene is its class with the properties that differ from the default. left_out names what such a value does not hold. A property that is not settable says so.", { _path_arg() }, AiKind::READ, [this](const AiArgs &a) { return _get(a); } });
	in_catalogue.add({ "entity_add", "Adds a new entity of a class under a parent and answers its path. The classes tool lists what can be added.", { _parent_arg(), AiArg::text("class", "The class to add, such as Camera3D or ColorRect."), AiArg::text("name", "The new entity's name.") }, AiKind::EDIT, [this](const AiArgs &a) { return _add(a); } });
	in_catalogue.add({ "entity_set", "Sets properties of an entity. A vector is an array such as [1, 2, 3]. A colour is [r, g, b, a] with each part from 0 to 1. A resource is a path under res://, or {\"class\": \"BoxMesh\", \"properties\": {\"size\": [1, 2, 3]}} to make one in the scene, or null to clear it. A resource value that has left_out is refused. Any other kind is a string in the engine's text form, such as \"Rect2(0, 0, 4, 4)\". Nothing is set when one value is wrong. Answers the values as the engine holds them.", { _path_arg(), AiArg::object("values", "Property names mapped to values, such as {\"position\": [0, 1, 0], \"visible\": true}.") }, AiKind::EDIT, [this](const AiArgs &a) { return _set(a); } });
	in_catalogue.add({ "entity_move", "Moves an entity under another parent, to a place among its siblings, or both. It keeps the place it is drawn at unless keep_global is false.", { _path_arg(), _parent_arg("The path of the new parent. Leave it out to keep the parent."), AiArg::whole("index", "The place among the siblings, counting from 0.").optional(), AiArg::flag("keep_global", "Whether the entity stays where it is drawn. True when left out.").optional() }, AiKind::EDIT, [this](const AiArgs &a) { return _move(a); } });
	in_catalogue.add({ "entity_rename", "Renames an entity and answers its new path.", { _path_arg(), AiArg::text("name", "The new name.") }, AiKind::EDIT, [this](const AiArgs &a) { return _rename(a); } });
	in_catalogue.add({ "entity_remove", "Takes an entity and everything under it out of the scene. Undo brings it back. The scene root cannot be removed.", { _path_arg() }, AiKind::EDIT, [this](const AiArgs &a) { return _remove(a); } });
	in_catalogue.add({ "entity_duplicate", "Copies an entity with everything under it, right after the original, and answers the path of the copy.", { _path_arg() }, AiKind::EDIT, [this](const AiArgs &a) { return _duplicate(a); } });
	in_catalogue.add({ "entity_instance", "Adds another scene file under a parent as a placed scene and not a copy, and answers its path.", { _parent_arg(), scene_arg() }, AiKind::EDIT, [this](const AiArgs &a) { return _instance(a); } });
	in_catalogue.add({ "entity_script", "Attaches a script or a graph script to an entity. An empty script clears it.", { _path_arg(), AiArg::text("script", "A script path under res://, or an empty string to clear.") }, AiKind::EDIT, [this](const AiArgs &a) { return _set_script(a); } });
	Vector<String> group_actions;
	group_actions.push_back("add");
	group_actions.push_back("remove");
	in_catalogue.add({ "entity_group", "Puts an entity in a group or takes it out. The group is saved with the scene.", { _path_arg(), AiArg::text("group", "The group's name."), AiArg::text("action", "What to do.").with_choices(group_actions) }, AiKind::EDIT, [this](const AiArgs &a) { return _group(a); } });
	in_catalogue.add({ "undo", "Takes back the newest step of the open scene, but only a step a tool made. A change to a file or a graph script is not undone by it.", {}, AiKind::RUN, [this](const AiArgs &a) { return _undo(a); } });
	in_catalogue.add({ "signal_connect", "Connects a signal of an entity to a method on another entity. The connection is saved with the scene.", link_args(), AiKind::EDIT, [this](const AiArgs &a) { return _connect(a, true); } });
	in_catalogue.add({ "signal_disconnect", "Removes a saved connection of a signal.", link_args(), AiKind::EDIT, [this](const AiArgs &a) { return _connect(a, false); } });
	in_catalogue.add({ "classes", "Lists the classes entity_add can create.", {}, AiKind::READ, [this](const AiArgs &a) { return _classes(a); } });
}
