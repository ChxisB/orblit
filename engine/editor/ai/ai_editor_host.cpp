/**************************************************************************/
/*  ai_editor_host.cpp                                                    */

#include "ai_editor_host.h"

#include "engine/editor/ai/ai_guide.h"
#include "engine/editor/ai/ai_link_record.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"

namespace {

// The user's keys sit under a name that starts with an underscore, so the Editor Settings dialog does not list them.
const char *USER_PREFIX = "_ai/";
const char *PROJECT_PREFIX = "ai/";

void _add_call(EditorUndoRedoManager *p_manager, const AiCall &p_call, bool p_is_redo) {
	Vector<const Variant *> args;
	for (const Variant &arg : p_call.args) {
		args.push_back(&arg);
	}
	const Variant **pointers = args.is_empty() ? nullptr : args.ptrw();
	if (p_is_redo) {
		p_manager->add_do_methodp(p_call.target, p_call.method, pointers, args.size());
	} else {
		p_manager->add_undo_methodp(p_call.target, p_call.method, pointers, args.size());
	}
}

Entity *_get_root() {
	return EditorNode::get_singleton()->get_edited_scene();
}

String _get_scene_file() {
	const Entity *root = _get_root();
	return root ? root->get_scene_file_path() : String();
}

Error _save_scene() {
	const String file = _get_scene_file();
	if (file.is_empty()) {
		return ERR_UNCONFIGURED;
	}
	// A save from a tool skips the thumbnail, which would render a frame for each save.
	EditorNode::get_singleton()->save_scene_to_path(file, false);
	return OK;
}

// A scene file holding one entity of the class, opened in a new tab.
Error _create_scene(const String &p_scene, const String &p_class) {
	Object *object = ClassRegistry::instantiate(p_class);
	Entity *root = Object::cast_to<Entity>(object);
	if (!root) {
		if (object) {
			memdelete(object);
		}
		return ERR_INVALID_PARAMETER;
	}
	root->set_name(p_scene.get_file().get_basename().to_pascal_case());
	Ref<Prefab> prefab;
	prefab.instantiate();
	const Error packed = prefab->pack(root);
	memdelete(root);
	if (packed != OK) {
		return packed;
	}
	DirAccess::make_dir_recursive_absolute(p_scene.get_base_dir());
	const Error saved = ResourceSaver::save(prefab, p_scene);
	if (saved != OK) {
		return saved;
	}
	EditorFileSystem::get_singleton()->update_file(p_scene);
	return EditorNode::get_singleton()->load_scene(p_scene);
}

void _collect_files(EditorFileSystemDirectory *p_directory, const String &p_extension, Vector<String> &r_files) {
	for (int i = 0; i < p_directory->get_file_count(); i++) {
		if (p_directory->get_file_path(i).get_extension() == p_extension) {
			r_files.push_back(p_directory->get_file_path(i));
		}
	}
	for (int i = 0; i < p_directory->get_subdir_count(); i++) {
		_collect_files(p_directory->get_subdir(i), p_extension, r_files);
	}
}

Vector<String> _find_files(const String &p_extension) {
	Vector<String> files;
	_collect_files(EditorFileSystem::get_singleton()->get_filesystem(), p_extension, files);
	return files;
}

// How often the editor looks at the engine it waits for.
constexpr int ENGINE_POLL_MSEC = 50;

bool _has_open_scene_edits() {
	return EditorNode::get_singleton()->is_scene_unsaved(EditorNode::get_editor_data().get_edited_scene());
}

// Starts this program again to play a scene, and waits for it.
AiEngineRun _run_engine(const Vector<String> &p_arguments, int p_limit_seconds) {
	OS *os = OS::get_singleton();
	List<String> arguments;
	for (const String &argument : p_arguments) {
		arguments.push_back(argument);
	}
	AiEngineRun run;
	ProcessID process = 0;
	if (os->create_process(os->get_executable_path(), arguments, &process) != OK) {
		run.started = false;
		return run;
	}
	const uint64_t begun = os->get_ticks_msec();
	while (os->is_process_running(process)) {
		if (os->get_ticks_msec() - begun > uint64_t(p_limit_seconds) * 1000) {
			os->kill(process);
			run.timed_out = true;
			return run;
		}
		os->delay_usec(ENGINE_POLL_MSEC * 1000);
	}
	run.exit_code = os->get_process_exit_code(process);
	return run;
}

} // namespace

// One undo action holds the whole tool call. The changes already ran, so the action is recorded and not run again.
void AiEditorHost::_push(const AiStep &p_step) {
	EditorUndoRedoManager *manager = EditorUndoRedoManager::get_singleton();
	manager->create_action_for_history(p_step.label, EditorNode::get_editor_data().get_current_edited_scene_history_id());
	for (const AiCall &call : p_step.get_redo_calls()) {
		_add_call(manager, call, true);
	}
	for (const AiCall &call : p_step.get_undo_calls()) {
		_add_call(manager, call, false);
	}
	for (Object *owned : p_step.redo_owned) {
		manager->add_do_reference(owned);
	}
	for (Object *owned : p_step.undo_owned) {
		manager->add_undo_reference(owned);
	}
	manager->commit_action(false);
}

AiSceneHooks AiEditorHost::_make_scene_hooks() {
	AiSceneHooks hooks;
	hooks.get_root = _get_root;
	hooks.get_scene_file = _get_scene_file;
	hooks.open = [](const String &p_scene) { return EditorNode::get_singleton()->load_scene(p_scene); };
	hooks.create = _create_scene;
	hooks.save = _save_scene;
	return hooks;
}

AiProjectHooks AiEditorHost::_make_project_hooks() {
	AiProjectHooks hooks;
	hooks.get_open_scene = _get_scene_file;
	hooks.find_files = _find_files;
	hooks.get_engine_version = []() { return String(Engine::get_singleton()->get_version_info()["string"]); };
	hooks.save_settings = []() { return ProjectSettings::get_singleton()->save(); };
	return hooks;
}

AiGraphHooks AiEditorHost::_make_graph_hooks() {
	AiGraphHooks hooks;
	hooks.find_graphs = []() { return _find_files("ograph"); };
	hooks.on_written = [](const String &p_path) {
		EditorFileSystem::get_singleton()->update_file(p_path);
		// The loader hands out one copy per path, so this is the copy an open tab edits.
		EditorNode::get_singleton()->emit_signal(SNAME("resource_saved"), ResourceLoader::load(p_path));
	};
	return hooks;
}

AiRenderHooks AiEditorHost::_make_render_hooks() {
	AiRenderHooks hooks;
	hooks.get_open_scene = _get_scene_file;
	hooks.find_scenes = []() { return _find_files("oscn"); };
	hooks.has_edits = _has_open_scene_edits;
	hooks.save_scene = _save_scene;
	hooks.get_project_folder = []() { return ProjectSettings::get_singleton()->get_resource_path(); };
	hooks.run_engine = _run_engine;
	return hooks;
}

AiStore AiEditorHost::_make_user_store() {
	AiStore store;
	store.get = [](const String &p_key) {
		const EditorSettings *settings = EditorSettings::get_singleton();
		const String name = USER_PREFIX + p_key;
		return settings->has_setting(name) ? String(settings->get_setting(name)) : String();
	};
	// shortcut: the settings file is written when the editor exits or the settings dialog saves. A crash loses a key typed since.
	store.set = [](const String &p_key, const String &p_value) {
		EditorSettings *settings = EditorSettings::get_singleton();
		if (p_value.is_empty()) {
			settings->erase(USER_PREFIX + p_key);
		} else {
			settings->set_setting(USER_PREFIX + p_key, p_value);
		}
		return OK;
	};
	return store;
}

AiStore AiEditorHost::_make_project_store() {
	AiStore store;
	store.get = [](const String &p_key) {
		return String(ProjectSettings::get_singleton()->get_setting(PROJECT_PREFIX + p_key, String()));
	};
	store.set = [](const String &p_key, const String &p_value) {
		ProjectSettings *settings = ProjectSettings::get_singleton();
		settings->set_setting(PROJECT_PREFIX + p_key, p_value.is_empty() ? Variant() : Variant(p_value));
		return settings->save();
	};
	return store;
}

AiLinkSetup AiEditorHost::_make_link_setup() {
	AiLinkSetup setup;
	setup.version = String(Engine::get_singleton()->get_version_info()["string"]);
	setup.record_file = AiLinkRecord::get_path_for(AiLinkRecord::get_folder(), ProjectSettings::get_singleton()->get_resource_path());
	setup.store = _make_user_store();
	setup.get_time = []() { return Time::get_singleton()->get_time_string_from_system(); };
	return setup;
}

AiClientConfig AiEditorHost::_make_clients() {
	OS *os = OS::get_singleton();
#ifdef WINDOWS_ENABLED
	const String home = os->get_environment("USERPROFILE");
#else
	const String home = os->get_environment("HOME");
#endif
	// A client starts the editor from its own folder, so the project is given as a full path.
	return AiClientConfig(home, os->get_config_path(), os->get_executable_path(), ProjectSettings::get_singleton()->get_resource_path());
}

AiEditorHost::AiEditorHost() :
		undo(_push),
		scene_tools(undo, _make_scene_hooks()),
		project_tools(_make_project_hooks()),
		graph_tools(_make_graph_hooks()),
		render_tools(_make_render_hooks()),
		catalog(undo),
		keys(_make_user_store(), [](const String &p_name) { return OS::get_singleton()->get_environment(p_name); }),
		choice(_make_project_store()),
		link(catalog, _make_link_setup()),
		clients(_make_clients()) {
	AiGuide::add_tools(catalog);
	scene_tools.add_tools(catalog);
	project_tools.add_tools(catalog);
	graph_tools.add_tools(catalog);
	render_tools.add_tools(catalog);
	// A link that cannot start stays off, and the panel shows it off.
	(void)link.restore();
}
