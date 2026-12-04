/**************************************************************************/
/*  resource_loader.h                                                     */

#pragma once

#include "core/io/resource.h"
#include "core/io/resource_loader_constants.h"
#include "core/object/orblit_virtual.gen.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/thread.h"

namespace ScriptApi {
class ResourceLoader;
}

class ConditionVariable;

template <int Tag>
class SafeBinaryMutex;

class ResourceFormatLoader : public RefCounted {
	ORBLIT_CLASS(ResourceFormatLoader, RefCounted);

public:
	using CacheMode = ResourceLoaderConstants::CacheMode;
	static constexpr CacheMode CACHE_MODE_IGNORE = ResourceLoaderConstants::CACHE_MODE_IGNORE;
	static constexpr CacheMode CACHE_MODE_REUSE = ResourceLoaderConstants::CACHE_MODE_REUSE;
	static constexpr CacheMode CACHE_MODE_REPLACE = ResourceLoaderConstants::CACHE_MODE_REPLACE;
	static constexpr CacheMode CACHE_MODE_IGNORE_DEEP = ResourceLoaderConstants::CACHE_MODE_IGNORE_DEEP;
	static constexpr CacheMode CACHE_MODE_REPLACE_DEEP = ResourceLoaderConstants::CACHE_MODE_REPLACE_DEEP;

protected:
	static void register_members();

	ORBLIT_VIRTUAL0RC(Vector<String>, _get_recognized_extensions)
	ORBLIT_VIRTUAL2RC(bool, _recognize_path, String, StringName)
	ORBLIT_VIRTUAL1RC(bool, _handles_type, StringName)
	ORBLIT_VIRTUAL1RC(String, _get_resource_type, String)
	ORBLIT_VIRTUAL1RC(String, _get_resource_script_class, String)
	ORBLIT_VIRTUAL1RC(ResourceUID::ID, _get_resource_uid, String)
	ORBLIT_VIRTUAL2RC(Vector<String>, _get_dependencies, String, bool)
	ORBLIT_VIRTUAL1RC(Vector<String>, _get_classes_used, String)
	ORBLIT_VIRTUAL2RC(Error, _rename_dependencies, String, Dictionary)
	ORBLIT_VIRTUAL1RC(bool, _exists, String)

	ORBLIT_VIRTUAL4RC_REQUIRED(Variant, _load, String, String, bool, int)

public:
	virtual Ref<Resource> load(const String &in_path, const String &in_original_path = "", Error *out_error_arg = nullptr, bool in_use_sub_threads = false, float *out_progress = nullptr, CacheMode in_cache_mode = CACHE_MODE_REUSE);
	virtual bool exists(const String &in_path) const;
	virtual void get_recognized_extensions(List<String> *in_extensions) const;
	virtual void get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions) const;
	virtual bool recognize_path(const String &in_path, const String &in_for_type = String()) const;
	virtual bool handles_type(const String &in_type_arg) const;
	virtual void get_classes_used(const String &in_path, HashSet<StringName> *out_classes);
	virtual String get_resource_type(const String &in_path) const;
	virtual String get_resource_script_class(const String &in_path) const;
	virtual ResourceUID::ID get_resource_uid(const String &in_path) const;
	virtual bool has_custom_uid_support() const;
	virtual void get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types = false);
	virtual Error rename_dependencies(const String &in_path, const HashMap<String, String> &in_map);
	virtual bool is_import_valid(const String &in_path) const { return true; }
	virtual bool is_imported(const String &in_path) const { return false; }
	virtual int get_import_order(const String &in_path) const { return 0; }
	virtual String get_import_group_file(const String &in_path) const { return ""; } //no group

	virtual ~ResourceFormatLoader() {}
};

typedef void (*ResourceLoadErrorNotify)(const String &in_text);
typedef void (*DependencyErrorNotify)(const String &in_loading, const String &in_which, const String &in_type_arg);

typedef Error (*ResourceLoaderImport)(const String &in_path);
typedef void (*ResourceLoadedCallback)(Ref<Resource> in_resource, const String &in_path);

class ResourceLoader {
	friend class LoadToken;
	friend class ScriptApi::ResourceLoader;

	enum {
		MAX_LOADERS = 64
	};

	struct ThreadLoadTask;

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

	struct LoadToken : public RefCounted {
		String local_path;
		String user_path;
		uint32_t user_rc = 0; // Having user RC implies regular RC incremented in one, until the user RC reaches zero.
		ThreadLoadTask *task_if_unregistered = nullptr;

		void clear();

		virtual ~LoadToken();
	};

	static const int BINARY_MUTEX_TAG = 1;

	static Ref<LoadToken> _load_start(const String &in_path, const String &in_type_hint, LoadThreadMode in_thread_mode, CacheMode in_cache_mode, bool in_for_user = false);
	static Ref<Resource> _load_complete(LoadToken &in_load_token, Error *out_error_arg);

private:
	static LoadToken *_load_threaded_request_reuse_user_token(const String &in_path);
	static void _load_threaded_request_setup_user_token(LoadToken *in_token, const String &in_path);

	static Ref<Resource> _load_complete_inner(LoadToken &in_load_token, Error *out_error_arg, MutexLock<SafeBinaryMutex<BINARY_MUTEX_TAG>> &in_thread_load_lock);

	static Ref<ResourceFormatLoader> loader[MAX_LOADERS];
	static int loader_count;
	static bool timestamp_on_load;

	static void *err_notify_ud;
	static ResourceLoadErrorNotify err_notify;
	static void *dep_err_notify_ud;
	static DependencyErrorNotify dep_err_notify;
	static bool abort_on_missing_resource;
	static bool create_missing_resources_if_class_unavailable;
	static HashMap<String, Vector<String>> translation_remaps;

	static String _path_remap(const String &in_path, bool *out_translation_remapped = nullptr);
	friend class Resource;

	static SelfList<Resource>::List remapped_list;

	friend class ResourceFormatImporter;

	static Ref<Resource> _load(const String &in_path, const String &in_original_path, const String &in_type_hint, CacheMode in_cache_mode, Error *out_error_arg, bool in_use_sub_threads, float *out_progress);

	static ResourceLoadedCallback _loaded_callback;

	static Ref<ResourceFormatLoader> _find_custom_resource_format_loader(const String &in_path);

	struct ThreadLoadTask {
		WorkerThreadPool::TaskID task_id = 0; // Used if run on a worker thread from the pool.
		Thread::ID thread_id = 0; // Used if running on an user thread (e.g., simple non-threaded load).
		int thread_index = -1;
		ConditionVariable *cond_var = nullptr; // In not in the worker pool or already awaiting, this is used as a secondary awaiting mechanism.
		uint32_t awaiters_count = 0;
		LoadToken *load_token = nullptr;
		String local_path;
		String type_hint;
		float progress = 0.0f;
		float max_reported_progress = 0.0f;
		uint64_t last_progress_check_main_thread_frame = UINT64_MAX;
		ThreadLoadStatus status = THREAD_LOAD_IN_PROGRESS;
		CacheMode cache_mode = CACHE_MODE_REUSE;
		Error error = OK;
		Ref<Resource> resource;
		LocalVector<Ref<Resource>> resource_dependencies; // We need to keep these alive for as long as the task is alive at least.
		ThreadLoadTask *parent_task = nullptr;
		HashSet<String> sub_tasks;

		bool awaited : 1; // If it's in the pool, this helps not awaiting from more than one dependent thread.
		bool need_wait : 1;
		bool in_progress_check : 1; // Measure against recursion cycles in progress reporting. Cycles are not expected, but can happen due to how it's currently implemented.
		bool use_sub_threads : 1;
		bool started_load : 1;
		bool finished_load : 1;
		bool connections_propagated : 1;

		struct ResourceChangedConnection {
			Resource *source = nullptr;
			Callable callable;
			uint32_t flags = 0;
		};
		LocalVector<ResourceChangedConnection> resource_changed_connections;

		ThreadLoadTask() :
				awaited(false),
				need_wait(true),
				in_progress_check(false),
				use_sub_threads(false),
				started_load(false),
				finished_load(false),
				connections_propagated(false) {}
	};
	static void _run_load_task(void *in_userdata);

	static thread_local bool import_thread;
	static thread_local int load_nesting;
	static thread_local HashMap<int, HashMap<String, Ref<Resource>>> res_ref_overrides; // Outermost key is nesting level.
	static thread_local ThreadLoadTask *curr_load_task;

	static SafeBinaryMutex<BINARY_MUTEX_TAG> thread_load_mutex;
	friend SafeBinaryMutex<BINARY_MUTEX_TAG> &_get_res_loader_mutex();

	static HashMap<String, ThreadLoadTask> thread_load_tasks;
	static HashMap<int, String> thread_waiting_on;
	static LocalVector<int> yielders;
	static bool cleaning_tasks;

	static HashMap<String, LoadToken *> user_load_tokens;

	static float _dependency_get_progress(const String &in_path);

	static bool _ensure_load_progress();

	static String _validate_local_path(const String &in_path);

public:
	static Error load_threaded_request(const String &in_path, const String &in_type_hint = "", bool in_use_sub_threads = false, CacheMode in_cache_mode = CACHE_MODE_REUSE);
	static ThreadLoadStatus load_threaded_get_status(const String &in_path, float *out_progress = nullptr);
	static Ref<Resource> load_threaded_get(const String &in_path, Error *out_error_arg = nullptr);

	static bool is_within_load() { return load_nesting > 0; }

	static void resource_changed_connect(Resource *in_source, const Callable &in_callable, uint32_t in_flags_arg);
	static void resource_changed_disconnect(Resource *in_source, const Callable &in_callable);
	static void resource_changed_emit(Resource *in_source);

	static Ref<Resource> load(const String &in_path, const String &in_type_hint = "", CacheMode in_cache_mode = CACHE_MODE_REUSE, Error *out_error_arg = nullptr);
	static bool exists(const String &in_path, const String &in_type_hint = "");

	static void get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions);
	static void add_resource_format_loader(Ref<ResourceFormatLoader> in_format_loader, bool in_at_front = false);
	static void remove_resource_format_loader(Ref<ResourceFormatLoader> in_format_loader);
	static void get_classes_used(const String &in_path, HashSet<StringName> *out_classes);
	static String get_resource_type(const String &in_path);
	static String get_resource_script_class(const String &in_path);
	static ResourceUID::ID get_resource_uid(const String &in_path);
	static bool should_create_uid_file(const String &in_path);
	static void get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types = false);
	static Error rename_dependencies(const String &in_path, const HashMap<String, String> &in_map);
	static bool is_import_valid(const String &in_path);
	static String get_import_group_file(const String &in_path);
	static bool is_imported(const String &in_path);

	static void set_is_import_thread(bool in_import_thread);

	static void set_timestamp_on_load(bool in_timestamp) { timestamp_on_load = in_timestamp; }
	static bool get_timestamp_on_load() { return timestamp_on_load; }

	// Loaders can safely use this regardless which thread they are running on.
	static void notify_load_error(const String &in_err);

	static void set_error_notify_func(ResourceLoadErrorNotify in_err_notify) {
		err_notify = in_err_notify;
	}

	// Loaders can safely use this regardless which thread they are running on.
	static void notify_dependency_error(const String &in_path, const String &in_dependency, const String &in_type_arg);

	static void set_dependency_error_notify_func(DependencyErrorNotify in_err_notify) {
		dep_err_notify = in_err_notify;
	}

	static void set_abort_on_missing_resources(bool in_abort) { abort_on_missing_resource = in_abort; }
	static bool get_abort_on_missing_resources() { return abort_on_missing_resource; }

	static String path_remap(const String &in_path);
	static String import_remap(const String &in_path);

	static void reload_translation_remaps();
	static void load_translation_remaps();
	static void clear_translation_remaps();

	static void clear_thread_load_tasks();

	static void set_load_callback(ResourceLoadedCallback in_callback);
	static ResourceLoaderImport import;

	static bool add_custom_resource_format_loader(const String &in_script_path);
	static void add_custom_loaders();
	static void remove_custom_loaders();

	static void set_create_missing_resources_if_class_unavailable(bool in_enable);
	_FORCE_INLINE_ static bool is_creating_missing_resources_if_class_unavailable_enabled() { return create_missing_resources_if_class_unavailable; }

	static Ref<Resource> ensure_resource_ref_override_for_outer_load(const String &in_path, const String &in_res_type);
	static Ref<Resource> get_resource_ref_override(const String &in_path);

	static bool is_cleaning_tasks();

	static Vector<String> list_directory(const String &in_directory);

	static void initialize();
	static void finalize();
};
