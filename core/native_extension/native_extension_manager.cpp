/**************************************************************************/
/*  native_extension_manager.cpp                                          */

#include "native_extension_manager.h"

#include "core/config/engine.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/native_extension/native_extension_function_loader.h"
#include "core/native_extension/native_extension_library_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/os/os.h"

NativeExtensionManager::LoadStatus NativeExtensionManager::_load_extension_internal(const Ref<NativeExtension> &in_extension, bool in_first_load) {
	if (level >= 0) { // Already initialized up to some level.
		int32_t minimum_level = 0;
		if (!in_first_load) {
			minimum_level = in_extension->get_minimum_library_initialization_level();
			if (minimum_level < MIN(level, NativeExtension::INITIALIZATION_LEVEL_SCENE)) {
				return LOAD_STATUS_NEEDS_RESTART;
			}
		}
		// Initialize up to current level.
		for (int32_t i = minimum_level; i <= level; i++) {
			in_extension->initialize_library(NativeExtension::InitializationLevel(i));
		}
	}

	for (const KeyValue<String, String> &kv : in_extension->class_icon_paths) {
		native_extension_class_icon_paths[kv.key] = kv.value;
	}

	return LOAD_STATUS_OK;
}

void NativeExtensionManager::_finish_load_extension(const Ref<NativeExtension> &in_extension) {
#ifdef TOOLS_ENABLED
	// Signals that a new extension is loaded so script languages can register new class names.
	emit_signal("extension_loaded", in_extension);
#endif

	if (startup_callback_called) {
		// Extension is loading after the startup callback has already been called,
		// so we call it now for this extension to make sure it doesn't miss it.
		if (in_extension->startup_callback) {
			in_extension->startup_callback();
		}
	}
}

NativeExtensionManager::LoadStatus NativeExtensionManager::_unload_extension_internal(const Ref<NativeExtension> &in_extension) {
#ifdef TOOLS_ENABLED
	// Signals that a new extension is unloading so script languages can unregister class names.
	emit_signal("extension_unloading", in_extension);
#endif

	if (!shutdown_callback_called) {
		// Extension is unloading before the shutdown callback has been called,
		// which means the engine hasn't shutdown yet but we want to make sure
		// to call the shutdown callback so it doesn't miss it.
		if (in_extension->shutdown_callback) {
			in_extension->shutdown_callback();
		}
	}

	if (level >= 0) { // Already initialized up to some level.
		// Deinitialize down from current level.
		for (int32_t i = level; i >= NativeExtension::INITIALIZATION_LEVEL_CORE; i--) {
			in_extension->deinitialize_library(NativeExtension::InitializationLevel(i));
		}
	}

	for (const KeyValue<String, String> &kv : in_extension->class_icon_paths) {
		native_extension_class_icon_paths.erase(kv.key);
	}

	// Clear main loop callbacks.
	in_extension->startup_callback = nullptr;
	in_extension->shutdown_callback = nullptr;
	in_extension->frame_callback = nullptr;

	return LOAD_STATUS_OK;
}

NativeExtensionManager::LoadStatus NativeExtensionManager::load_extension(const String &in_path) {
	if (Engine::get_singleton()->is_recovery_mode_hint()) {
		return LOAD_STATUS_FAILED;
	}

	Ref<NativeExtensionLibraryLoader> loader;
	loader.instantiate();
	return load_extension_with_loader(in_path, loader);
}

NativeExtensionManager::LoadStatus NativeExtensionManager::load_extension_from_function(const String &in_path, NativeExtensionPtr<const NativeExtensionInitializationFunction> in_init_func) {
	Ref<NativeExtensionFunctionLoader> func_loader;
	func_loader.instantiate();
	func_loader->set_initialization_function((NativeExtensionInitializationFunction)*in_init_func.data);
	return load_extension_with_loader(in_path, func_loader);
}

NativeExtensionManager::LoadStatus NativeExtensionManager::load_extension_with_loader(const String &in_path, const Ref<NativeExtensionLoader> &in_loader) {
	ASSERT_IN_DEV_BUILD(in_loader.is_valid());

	if (native_extension_map.has(in_path)) {
		return LOAD_STATUS_ALREADY_LOADED;
	}

	Ref<NativeExtension> extension;
	extension.instantiate();
	Error err = extension->open_library(in_path, in_loader);
	if (err != OK) {
		if (err == ERR_SKIP) {
			return LOAD_STATUS_NOT_LOADED;
		}
		return LOAD_STATUS_FAILED;
	}

	LoadStatus status = _load_extension_internal(extension, true);
	if (status != LOAD_STATUS_OK) {
		return status;
	}

	_finish_load_extension(extension);

	extension->set_path(in_path);
	native_extension_map[in_path] = extension;
	return LOAD_STATUS_OK;
}

NativeExtensionManager::LoadStatus NativeExtensionManager::reload_extension(const String &in_path) {
#ifndef TOOLS_ENABLED
	RETURN_VALUE_AFTER_ERROR_MSG(LOAD_STATUS_FAILED, "NativeExtensions can only be reloaded in an editor build.");
#else
	RETURN_VALUE_IF_MSG(!Engine::get_singleton()->is_extension_reloading_enabled(), LOAD_STATUS_FAILED, "NativeExtension reloading is disabled.");

	if (Engine::get_singleton()->is_recovery_mode_hint()) {
		return LOAD_STATUS_FAILED;
	}

	if (!native_extension_map.has(in_path)) {
		return LOAD_STATUS_NOT_LOADED;
	}

	Ref<NativeExtension> extension = native_extension_map[in_path];
	RETURN_VALUE_IF_MSG(!extension->is_reloadable(), LOAD_STATUS_FAILED, vformat("This NativeExtension is not marked as 'reloadable' or doesn't support reloading: %s.", in_path));

	LoadStatus status;

	extension->prepare_reload();

	// Unload library if it's open. It may not be open if the developer made a
	// change that broke loading in a previous hot-reload attempt.
	if (extension->is_library_open()) {
		status = _unload_extension_internal(extension);
		if (status != LOAD_STATUS_OK) {
			// We need to clear these no matter what.
			extension->clear_instance_bindings();
			return status;
		}

		extension->clear_instance_bindings();
		extension->close_library();
	}

	Error err = extension->open_library(in_path, extension->loader);
	if (err != OK) {
		if (err == ERR_SKIP) {
			return LOAD_STATUS_NOT_LOADED;
		}
		return LOAD_STATUS_FAILED;
	}

	status = _load_extension_internal(extension, false);
	if (status != LOAD_STATUS_OK) {
		return status;
	}

	extension->finish_reload();

	// Needs to come after reload is fully finished, so all objects using
	// extension classes are in a consistent state.
	_finish_load_extension(extension);

	return LOAD_STATUS_OK;
#endif
}

NativeExtensionManager::LoadStatus NativeExtensionManager::unload_extension(const String &in_path) {
	if (Engine::get_singleton()->is_recovery_mode_hint()) {
		return LOAD_STATUS_FAILED;
	}

	if (!native_extension_map.has(in_path)) {
		return LOAD_STATUS_NOT_LOADED;
	}

	Ref<NativeExtension> extension = native_extension_map[in_path];

	LoadStatus status = _unload_extension_internal(extension);
	if (status != LOAD_STATUS_OK) {
		return status;
	}

	native_extension_map.erase(in_path);
	return LOAD_STATUS_OK;
}

bool NativeExtensionManager::is_extension_loaded(const String &in_path) const {
	return native_extension_map.has(in_path);
}

Vector<String> NativeExtensionManager::get_loaded_extensions() const {
	Vector<String> ret;
	for (const KeyValue<String, Ref<NativeExtension>> &E : native_extension_map) {
		ret.push_back(E.key);
	}
	return ret;
}
Ref<NativeExtension> NativeExtensionManager::get_extension(const String &in_path) {
	HashMap<String, Ref<NativeExtension>>::Iterator E = native_extension_map.find(in_path);
	RETURN_VALUE_IF(!E, Ref<NativeExtension>());
	return E->value;
}

bool NativeExtensionManager::class_has_icon_path(const String &in_class) const {
	// TODO: Check that the icon belongs to a registered class somehow.
	return native_extension_class_icon_paths.has(in_class);
}

String NativeExtensionManager::class_get_icon_path(const String &in_class) const {
	// TODO: Check that the icon belongs to a registered class somehow.
	if (native_extension_class_icon_paths.has(in_class)) {
		return native_extension_class_icon_paths[in_class];
	}
	return "";
}

void NativeExtensionManager::initialize_extensions(NativeExtension::InitializationLevel in_level) {
	if (Engine::get_singleton()->is_recovery_mode_hint()) {
		return;
	}

	RETURN_IF(int32_t(in_level) - 1 != level);
	for (KeyValue<String, Ref<NativeExtension>> &E : native_extension_map) {
		E.value->initialize_library(in_level);

		if (in_level == NativeExtension::INITIALIZATION_LEVEL_EDITOR) {
			for (const KeyValue<String, String> &kv : E.value->class_icon_paths) {
				native_extension_class_icon_paths[kv.key] = kv.value;
			}
		}
	}
	level = in_level;
}

void NativeExtensionManager::deinitialize_extensions(NativeExtension::InitializationLevel in_level) {
	if (Engine::get_singleton()->is_recovery_mode_hint()) {
		return;
	}

	RETURN_IF(int32_t(in_level) != level);
	for (KeyValue<String, Ref<NativeExtension>> &E : native_extension_map) {
		E.value->deinitialize_library(in_level);
	}
	level = int32_t(in_level) - 1;
}

#ifdef TOOLS_ENABLED
void NativeExtensionManager::track_instance_binding(void *in_token, Object *in_object) {
	for (KeyValue<String, Ref<NativeExtension>> &E : native_extension_map) {
		if (E.value.ptr() == in_token) {
			if (E.value->is_reloadable()) {
				E.value->track_instance_binding(in_object);
				return;
			}
		}
	}
}

void NativeExtensionManager::untrack_instance_binding(void *in_token, Object *in_object) {
	for (KeyValue<String, Ref<NativeExtension>> &E : native_extension_map) {
		if (E.value.ptr() == in_token) {
			if (E.value->is_reloadable()) {
				E.value->untrack_instance_binding(in_object);
				return;
			}
		}
	}
}

void NativeExtensionManager::_reload_all_scripts() {
	for (int i = 0; i < ScriptSystem::get_language_count(); i++) {
		ScriptSystem::get_language(i)->reload_all_scripts();
	}
}
#endif // TOOLS_ENABLED

void NativeExtensionManager::load_extensions() {
	if (Engine::get_singleton()->is_recovery_mode_hint()) {
		return;
	}

	Ref<FileAccess> f = FileAccess::open(NativeExtension::get_extension_list_config_file(), FileAccess::READ);
	while (f.is_valid() && !f->eof_reached()) {
		String s = f->get_line().strip_edges();
		if (!s.is_empty()) {
			LoadStatus err = load_extension(s);
			CONTINUE_IF_MSG(err == LOAD_STATUS_FAILED, vformat("Error loading extension: '%s'.", s));
		}
	}

	OS::get_singleton()->load_platform_native_extensions();
}

void NativeExtensionManager::reload_extensions() {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_recovery_mode_hint()) {
		return;
	}
	bool reloaded = false;
	for (const KeyValue<String, Ref<NativeExtension>> &E : native_extension_map) {
		if (!E.value->is_reloadable()) {
			continue;
		}

		if (E.value->has_library_changed()) {
			reloaded = true;
			reload_extension(E.value->get_path());
		}
	}

	if (reloaded) {
		emit_signal("extensions_reloaded");

		// Reload all scripts to clear out old references.
		static_callable(&NativeExtensionManager::_reload_all_scripts).call_deferred();
	}
#endif
}

bool NativeExtensionManager::ensure_extensions_loaded(const HashSet<String> &in_extensions) {
	Vector<String> extensions_added;
	Vector<String> extensions_removed;

	for (const String &E : in_extensions) {
		if (!is_extension_loaded(E)) {
			extensions_added.push_back(E);
		}
	}

	Vector<String> loaded_extensions = get_loaded_extensions();
	for (const String &loaded_extension : loaded_extensions) {
		if (!in_extensions.has(loaded_extension)) {
			// The extension may not have a .oext file.
			const Ref<NativeExtension> extension = NativeExtensionManager::get_singleton()->get_extension(loaded_extension);
			if (!extension->get_loader()->library_exists()) {
				extensions_removed.push_back(loaded_extension);
			}
		}
	}

	String extension_list_config_file = NativeExtension::get_extension_list_config_file();
	if (in_extensions.size()) {
		if (extensions_added.size() || extensions_removed.size()) {
			// Extensions were added or removed.
			Ref<FileAccess> f = FileAccess::open(extension_list_config_file, FileAccess::WRITE);
			for (const String &E : in_extensions) {
				f->store_line(E);
			}
		}
	} else {
		if (loaded_extensions.size() || FileAccess::exists(extension_list_config_file)) {
			// Extensions were removed.
			Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
			da->remove(extension_list_config_file);
		}
	}

	bool needs_restart = false;
#ifdef TOOLS_ENABLED
	bool trigger_reload = false;
#endif
	for (const String &extension : extensions_added) {
		NativeExtensionManager::LoadStatus st = NativeExtensionManager::get_singleton()->load_extension(extension);
		if (st == NativeExtensionManager::LOAD_STATUS_NEEDS_RESTART) {
			needs_restart = true;
		}
#ifdef TOOLS_ENABLED
		if (st == NativeExtensionManager::LOAD_STATUS_OK) {
			trigger_reload = true;
		}
#endif
	}

	for (const String &extension : extensions_removed) {
		NativeExtensionManager::LoadStatus st = NativeExtensionManager::get_singleton()->unload_extension(extension);
		if (st == NativeExtensionManager::LOAD_STATUS_NEEDS_RESTART) {
			needs_restart = true;
		}
#ifdef TOOLS_ENABLED
		if (st == NativeExtensionManager::LOAD_STATUS_OK) {
			trigger_reload = true;
		}
#endif
	}

#ifdef TOOLS_ENABLED
	if (trigger_reload) {
		// Emitting extensions_reloaded so EditorNode can reload Inspector and regenerate documentation.
		emit_signal("extensions_reloaded");

		// Reload all scripts to clear out old references.
		static_callable(&NativeExtensionManager::_reload_all_scripts).call_deferred();
	}
#endif

	return needs_restart;
}

void NativeExtensionManager::startup() {
	startup_callback_called = true;

	for (const KeyValue<String, Ref<NativeExtension>> &E : native_extension_map) {
		const Ref<NativeExtension> &extension = E.value;
		if (extension->startup_callback) {
			extension->startup_callback();
		}
	}
}

void NativeExtensionManager::shutdown() {
	shutdown_callback_called = true;

	for (const KeyValue<String, Ref<NativeExtension>> &E : native_extension_map) {
		const Ref<NativeExtension> &extension = E.value;
		if (extension->shutdown_callback) {
			extension->shutdown_callback();
		}
	}
}

void NativeExtensionManager::frame() {
	for (const KeyValue<String, Ref<NativeExtension>> &E : native_extension_map) {
		const Ref<NativeExtension> &extension = E.value;
		if (extension->frame_callback) {
			extension->frame_callback();
		}
	}
}

NativeExtensionManager *NativeExtensionManager::get_singleton() {
	return singleton;
}

void NativeExtensionManager::register_members() {
	ClassRegistry::bind_method(D_METHOD("load_extension", "path"), &NativeExtensionManager::load_extension);
	ClassRegistry::bind_method(D_METHOD("load_extension_from_function", "path", "init_func"), &NativeExtensionManager::load_extension_from_function);
	ClassRegistry::bind_method(D_METHOD("reload_extension", "path"), &NativeExtensionManager::reload_extension);
	ClassRegistry::bind_method(D_METHOD("unload_extension", "path"), &NativeExtensionManager::unload_extension);
	ClassRegistry::bind_method(D_METHOD("is_extension_loaded", "path"), &NativeExtensionManager::is_extension_loaded);

	ClassRegistry::bind_method(D_METHOD("get_loaded_extensions"), &NativeExtensionManager::get_loaded_extensions);
	ClassRegistry::bind_method(D_METHOD("get_extension", "path"), &NativeExtensionManager::get_extension);

	BIND_ENUM_VALUE(LOAD_STATUS_OK);
	BIND_ENUM_VALUE(LOAD_STATUS_FAILED);
	BIND_ENUM_VALUE(LOAD_STATUS_ALREADY_LOADED);
	BIND_ENUM_VALUE(LOAD_STATUS_NOT_LOADED);
	BIND_ENUM_VALUE(LOAD_STATUS_NEEDS_RESTART);

	ADD_SIGNAL(MethodInfo("extensions_reloaded"));
	ADD_SIGNAL(MethodInfo("extension_loaded", PropertyInfo(Variant::OBJECT, "extension", PROPERTY_HINT_RESOURCE_TYPE, NativeExtension::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("extension_unloading", PropertyInfo(Variant::OBJECT, "extension", PROPERTY_HINT_RESOURCE_TYPE, NativeExtension::get_static_class_name())));
}

NativeExtensionManager::NativeExtensionManager() {
	RETURN_IF(singleton != nullptr);
	singleton = this;
}

NativeExtensionManager::~NativeExtensionManager() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
