/**************************************************************************/
/*  resource_loader.h                                                     */

#pragma once

#include "core/io/resource.h"
#include "core/io/resource_format_loader.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/thread.h"

namespace ScriptApi {
class ResourceLoader;
}

class ConditionVariable;

template <int Tag>
class SafeBinaryMutex;

using ResourceLoadErrorNotify = void (*)(const String &in_text);
using DependencyErrorNotify = void (*)(const String &in_loading, const String &in_which, const String &in_type_arg);
using ResourceLoaderImport = Error (*)(const String &in_path);
using ResourceLoadedCallback = void (*)(Ref<Resource> in_resource, const String &in_path);

// Loads resources through the registered formats. Loads of one path are shared, can run on the
// worker pool and can wait for each other. Most of the private state is about that.
class ResourceLoader {
	friend class ScriptApi::ResourceLoader;
	friend class Resource;
	friend class ResourceFormatImporter;

	enum {
		MAX_LOADERS = 64
	};

	struct ThreadLoadTask;
	struct NestingPause;

public:
	using CacheMode = ResourceLoaderConstants::CacheMode;
	static constexpr CacheMode CACHE_MODE_IGNORE = ResourceLoaderConstants::CACHE_MODE_IGNORE;
	static constexpr CacheMode CACHE_MODE_REUSE = ResourceLoaderConstants::CACHE_MODE_REUSE;
	static constexpr CacheMode CACHE_MODE_REPLACE = ResourceLoaderConstants::CACHE_MODE_REPLACE;
	static constexpr CacheMode CACHE_MODE_IGNORE_DEEP = ResourceLoaderConstants::CACHE_MODE_IGNORE_DEEP;
	static constexpr CacheMode CACHE_MODE_REPLACE_DEEP = ResourceLoaderConstants::CACHE_MODE_REPLACE_DEEP;

	enum ThreadLoadStatus {
		THREAD_LOAD_INVALID_RESOURCE,
		THREAD_LOAD_IN_PROGRESS,
		THREAD_LOAD_FAILED,
		THREAD_LOAD_LOADED
	};

	enum LoadThreadMode {
		LOAD_THREAD_FROM_CURRENT,
		LOAD_THREAD_SPAWN_SINGLE,
		LOAD_THREAD_DISTRIBUTE,
	};

	// Keeps one load alive. User requests for a path share a token and are counted apart.
	struct LoadToken : public RefCounted {
		String local_path;
		String user_path;
		uint32_t user_rc = 0; // While above zero it also holds one plain reference.
		ThreadLoadTask *task_if_unregistered = nullptr;

		void clear();

		~LoadToken() override;

	private:
		[[nodiscard]] WorkerThreadPool::TaskID _drop_task();
	};

	static const int BINARY_MUTEX_TAG = 1;

	// Loading.
	static Ref<Resource> load(const String &in_path, const String &in_type_hint = "", CacheMode in_cache_mode = CACHE_MODE_REUSE, Error *out_error_arg = nullptr);
	static Error load_threaded_request(const String &in_path, const String &in_type_hint = "", bool in_use_sub_threads = false, CacheMode in_cache_mode = CACHE_MODE_REUSE);
	static ThreadLoadStatus load_threaded_get_status(const String &in_path, float *out_progress = nullptr);
	static Ref<Resource> load_threaded_get(const String &in_path, Error *out_error_arg = nullptr);
	static Ref<LoadToken> _load_start(const String &in_path, const String &in_type_hint, LoadThreadMode in_thread_mode, CacheMode in_cache_mode, bool in_for_user = false);
	static Ref<Resource> _load_complete(LoadToken &in_load_token, Error *out_error_arg);
	static bool is_within_load() { return load_nesting > 0; }
	static bool is_cleaning_tasks();
	static void clear_thread_load_tasks();

	// Questions about a file.
	static bool exists(const String &in_path, const String &in_type_hint = "");
	static String get_resource_type(const String &in_path);
	static String get_resource_script_class(const String &in_path);
	static void get_classes_used(const String &in_path, HashSet<StringName> *out_classes);
	static void get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types = false);
	static Error rename_dependencies(const String &in_path, const HashMap<String, String> &in_map);
	static ResourceUID::ID get_resource_uid(const String &in_path);
	static bool should_create_uid_file(const String &in_path);
	static bool is_imported(const String &in_path);
	static bool is_import_valid(const String &in_path);
	static String get_import_group_file(const String &in_path);
	static Vector<String> list_directory(const String &in_directory);

	// Formats.
	static void add_resource_format_loader(Ref<ResourceFormatLoader> in_format_loader, bool in_at_front = false);
	static void remove_resource_format_loader(Ref<ResourceFormatLoader> in_format_loader);
	static bool add_custom_resource_format_loader(const String &in_script_path);
	static void add_custom_loaders();
	static void remove_custom_loaders();
	static void get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions);

	// Remaps.
	static String path_remap(const String &in_path);
	static String import_remap(const String &in_path);
	static void load_translation_remaps();
	static void reload_translation_remaps();
	static void clear_translation_remaps();

	// For formats that load other resources while they load one.
	static Ref<Resource> ensure_resource_ref_override_for_outer_load(const String &in_path, const String &in_res_type);
	static Ref<Resource> get_resource_ref_override(const String &in_path);
	static void resource_changed_connect(Resource *in_source, const Callable &in_callable, uint32_t in_flags_arg);
	static void resource_changed_disconnect(Resource *in_source, const Callable &in_callable);
	static void resource_changed_emit(Resource *in_source);

	// Errors may be reported from any thread. The handlers run on the main one.
	static void notify_load_error(const String &in_err);
	static void notify_dependency_error(const String &in_path, const String &in_dependency, const String &in_type_arg);
	static void set_error_notify_func(ResourceLoadErrorNotify in_err_notify) { err_notify = in_err_notify; }
	static void set_dependency_error_notify_func(DependencyErrorNotify in_err_notify) { dep_err_notify = in_err_notify; }

	// Settings and hooks.
	static ResourceLoaderImport import;
	static void set_load_callback(ResourceLoadedCallback in_callback);
	static void set_is_import_thread(bool in_import_thread);
	static void set_timestamp_on_load(bool in_timestamp) { timestamp_on_load = in_timestamp; }
	static bool get_timestamp_on_load() { return timestamp_on_load; }
	static void set_abort_on_missing_resources(bool in_abort) { abort_on_missing_resource = in_abort; }
	static bool get_abort_on_missing_resources() { return abort_on_missing_resource; }
	static void set_create_missing_resources_if_class_unavailable(bool in_enable);
	_FORCE_INLINE_ static bool is_creating_missing_resources_if_class_unavailable_enabled() { return create_missing_resources_if_class_unavailable; }

	static void initialize();
	static void finalize();

private:
	using LoadLock = MutexLock<SafeBinaryMutex<BINARY_MUTEX_TAG>>;

	static Ref<ResourceFormatLoader> loader[MAX_LOADERS];
	static int loader_count;
	static ResourceFormatLoader *_loader_for(const String &in_path);
	static String _first_answer(const String &in_path, String (ResourceFormatLoader::*in_question)(const String &) const);
	static Ref<ResourceFormatLoader> _find_custom_resource_format_loader(const String &in_path);

	static HashMap<String, Vector<String>> translation_remaps;
	static SelfList<Resource>::List remapped_list;
	static String _validate_local_path(const String &in_path);
	static String _path_remap(const String &in_path, bool *out_translation_remapped = nullptr);
	static String _resolve_path(const String &in_path);

	static void _store_error(Error *out_error_arg, Error in_error) {
		if (out_error_arg) {
			*out_error_arg = in_error;
		}
	}
	static Ref<Resource> _load(const String &in_path, const String &in_original_path, const String &in_type_hint, CacheMode in_cache_mode, Error *out_error_arg, bool in_use_sub_threads, float *out_progress);
	static Ref<Resource> _report_load_failure(const String &in_path, const String &in_type_hint, bool in_recognized, Error *out_error_arg);

	static SafeBinaryMutex<BINARY_MUTEX_TAG> thread_load_mutex;
	friend SafeBinaryMutex<BINARY_MUTEX_TAG> &_get_res_loader_mutex();

	// Guarded by thread_load_mutex.
	static HashMap<String, ThreadLoadTask> thread_load_tasks;
	static HashMap<String, LoadToken *> user_load_tokens;
	static HashMap<int, String> thread_waiting_on;
	static LocalVector<int> yielders;
	static bool cleaning_tasks;

	static thread_local bool import_thread;
	static thread_local int load_nesting;
	static thread_local HashMap<int, HashMap<String, Ref<Resource>>> res_ref_overrides; // By nesting level.
	static thread_local ThreadLoadTask *curr_load_task;

	static Ref<LoadToken> _join_load(const String &in_path, const String &in_local_path, CacheMode in_cache_mode, bool in_for_user);
	static void _setup_user_token(LoadToken *in_token, const String &in_path);
	static ThreadLoadTask *_register_task(LoadToken &in_load_token, const String &in_type_hint, LoadThreadMode in_thread_mode, CacheMode in_cache_mode);
	static void _run_load_task(void *in_userdata);
	static Ref<Resource> _load_complete_inner(LoadToken &in_load_token, Error *out_error_arg, LoadLock &in_thread_load_lock);
	static float _dependency_get_progress(const String &in_path);
	static bool _ensure_load_progress();
	static bool _wake_running_tasks();
	static void _forget_user_tokens();

	static bool timestamp_on_load;
	static ResourceLoadErrorNotify err_notify;
	static DependencyErrorNotify dep_err_notify;
	static bool abort_on_missing_resource;
	static bool create_missing_resources_if_class_unavailable;
	static ResourceLoadedCallback _loaded_callback;
};
