/**************************************************************************/
/*  main_autoload.cpp                                                     */

#include "startup/main_autoload.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "scene/resources/prefab.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace {

void set_global_constant_everywhere(const StringName &in_name, const Variant &in_value) {
	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		ScriptSystem::get_language(i)->add_global_constant(in_name, in_value);
	}
}

// The path names neither a prefab nor a script that makes an entity.
Entity *unusable_autoload(const ProjectSettings::AutoloadInfo &in_info) {
	PRINT_ERROR(vformat("Failed to instantiate an autoload, path is not pointing to a scene or a script: %s.", in_info.path));
	return nullptr;
}

Entity *instantiate_prefab_autoload(const ProjectSettings::AutoloadInfo &in_info) {
	// The path is set before loading, so a prefab that refers back to itself finds the cached one.
	Ref<Prefab> prefab;
	prefab.instantiate();
	prefab->set_path(ResourceUID::ensure_path(in_info.path));
	prefab->reload_from_file();
	RETURN_VALUE_IF_MSG(prefab.is_null(), nullptr, vformat("Failed to instantiate an autoload, can't load from path: %s.", in_info.path));
	Entity *entity = prefab->instantiate();
	return entity ? entity : unusable_autoload(in_info);
}

Entity *instantiate_script_autoload(const ProjectSettings::AutoloadInfo &in_info) {
	Ref<Resource> resource = ResourceLoader::load(in_info.path);
	RETURN_VALUE_IF_MSG(resource.is_null(), nullptr, vformat("Failed to instantiate an autoload, can't load from path: %s.", in_info.path));

	Ref<Script> script = resource;
	if (script.is_null()) {
		return unusable_autoload(in_info);
	}
	const StringName base_type = script->get_instance_base_type();
	RETURN_VALUE_IF_MSG(!ClassRegistry::is_parent_class(base_type, "Entity"), nullptr, vformat("Failed to instantiate an autoload, script '%s' does not inherit from 'Entity'.", in_info.path));

	Object *object = ClassRegistry::instantiate(base_type);
	RETURN_VALUE_IF_MSG(!object, nullptr, vformat("Failed to instantiate an autoload, cannot instantiate '%s'.", base_type));

	Entity *entity = Object::cast_to<Entity>(object);
	entity->set_script(script);
	return entity;
}

Entity *instantiate_autoload(const ProjectSettings::AutoloadInfo &in_info) {
	if (ResourceLoader::get_resource_type(in_info.path) == "Prefab") {
		return instantiate_prefab_autoload(in_info);
	}
	return instantiate_script_autoload(in_info);
}

} // namespace

void add_autoloads(Stage *in_stage) {
	OS::get_singleton()->benchmark_begin_measure("Startup", "Load Autoloads");
	const HashMap<StringName, ProjectSettings::AutoloadInfo> autoloads(ProjectSettings::get_singleton()->get_autoload_list());

	// Every name exists as a constant before a script loads, so scripts may refer to each other.
	for (const KeyValue<StringName, ProjectSettings::AutoloadInfo> &entry : autoloads) {
		if (entry.value.is_singleton) {
			set_global_constant_everywhere(entry.value.name, Variant());
		}
	}

	// The nodes are added last, so every reference is valid when _start() runs.
	List<Entity *> created;
	for (const KeyValue<StringName, ProjectSettings::AutoloadInfo> &entry : autoloads) {
		const ProjectSettings::AutoloadInfo &info = entry.value;
		Entity *entity = instantiate_autoload(info);
		if (!entity) {
			continue;
		}
		entity->set_name(info.name);
		created.push_back(entity);

		if (info.is_singleton) {
			set_global_constant_everywhere(info.name, entity);
		}
	}

	for (Entity *entity : created) {
		in_stage->get_root()->add_child(entity);
	}
	OS::get_singleton()->benchmark_end_measure("Startup", "Load Autoloads");
}
