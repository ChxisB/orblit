/**************************************************************************/
/*  resource_loader.cpp                                                   */

#include "resource_loader.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/containers/rb_set.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/message_queue.h"
#include "core/object/script_language.h"
#include "core/os/condition_variable.h"
#include "core/os/os.h"
#include "core/os/safe_binary_mutex.h"
#include "core/script_api.h"
#include "core/string/print_string.h"
#include "core/string/translation_system.h"
#include "core/variant/variant_parser.h"
#include "systems/rendering/rendering_system.h"

#ifdef DEBUG_LOAD_THREADED
#define print_lt(m_text) print_line(m_text)
#else
#define print_lt(m_text)
#endif

Ref<ResourceFormatLoader> ResourceLoader::loader[ResourceLoader::MAX_LOADERS];

int ResourceLoader::loader_count = 0;

bool ResourceFormatLoader::recognize_path(const String &in_path, const String &in_for_type) const {
	bool ret = false;
	if (ORBLIT_VIRTUAL_CALL(_recognize_path, in_path, in_for_type, ret)) {
		return ret;
	}

	List<String> extensions;
	if (in_for_type.is_empty()) {
		get_recognized_extensions(&extensions);
	} else {
		get_recognized_extensions_for_type(in_for_type, &extensions);
	}

	for (const String &E : extensions) {
		const String ext = !E.begins_with(".") ? "." + E : E;
		if (in_path.right(ext.length()).nocasecmp_to(ext) == 0) {
			return true;
		}
	}

	return false;
}

bool ResourceFormatLoader::handles_type(const String &in_type_arg) const {
	bool success = false;
	ORBLIT_VIRTUAL_CALL(_handles_type, in_type_arg, success);
	return success;
}

void ResourceFormatLoader::get_classes_used(const String &in_path, HashSet<StringName> *out_classes) {
	Vector<String> ret;
	if (ORBLIT_VIRTUAL_CALL(_get_classes_used, in_path, ret)) {
		for (int i = 0; i < ret.size(); i++) {
			out_classes->insert(ret[i]);
		}
		return;
	}

	String res = get_resource_type(in_path);
	if (!res.is_empty()) {
		out_classes->insert(res);
	}
}

String ResourceFormatLoader::get_resource_type(const String &in_path) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_resource_type, in_path, ret);
	return ret;
}

String ResourceFormatLoader::get_resource_script_class(const String &in_path) const {
	String ret;
	ORBLIT_VIRTUAL_CALL(_get_resource_script_class, in_path, ret);
	return ret;
}

ResourceUID::ID ResourceFormatLoader::get_resource_uid(const String &in_path) const {
	int64_t uid = ResourceUID::INVALID_ID;
	if (has_custom_uid_support()) {
		ORBLIT_VIRTUAL_CALL(_get_resource_uid, in_path, uid);
	} else {
		Ref<FileAccess> file = FileAccess::open(in_path + ".uid", FileAccess::READ);
		if (file.is_valid()) {
			uid = ResourceUID::get_singleton()->text_to_id(file->get_line());
		}
	}
	return uid;
}

bool ResourceFormatLoader::has_custom_uid_support() const {
	return ORBLIT_VIRTUAL_IS_OVERRIDDEN(_get_resource_uid);
}

void ResourceFormatLoader::get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions) const {
	if (in_type_arg.is_empty() || handles_type(in_type_arg)) {
		get_recognized_extensions(in_extensions);
	}
}

void ResourceLoader::get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions) {
	for (int i = 0; i < loader_count; i++) {
		loader[i]->get_recognized_extensions_for_type(in_type_arg, in_extensions);
	}
}

bool ResourceFormatLoader::exists(const String &in_path) const {
	bool success = false;
	if (ORBLIT_VIRTUAL_CALL(_exists, in_path, success)) {
		return success;
	}
	return FileAccess::exists(in_path); // By default just check file.
}

void ResourceFormatLoader::get_recognized_extensions(List<String> *in_extensions) const {
	PackedStringArray exts;
	if (ORBLIT_VIRTUAL_CALL(_get_recognized_extensions, exts)) {
		const String *r = exts.ptr();
		for (int i = 0; i < exts.size(); ++i) {
			in_extensions->push_back(r[i]);
		}
	}
}

Ref<Resource> ResourceFormatLoader::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	Variant res;
	if (ORBLIT_VIRTUAL_CALL(_load, in_path, in_original_path, in_use_sub_threads, in_cache_mode, res)) {
		if (res.get_type() == Variant::INT) { // Error code, abort.
			if (out_error_arg) {
				*out_error_arg = (Error)res.operator int64_t();
			}
			return Ref<Resource>();
		} else { // Success, pass on result.
			if (out_error_arg) {
				*out_error_arg = OK;
			}
			return res;
		}
	}

	return Ref<Resource>();
}

void ResourceFormatLoader::get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types) {
	PackedStringArray deps;
	if (ORBLIT_VIRTUAL_CALL(_get_dependencies, in_path, in_add_types, deps)) {
		const String *r = deps.ptr();
		for (int i = 0; i < deps.size(); ++i) {
			in_dependencies->push_back(r[i]);
		}
	}
}

Error ResourceFormatLoader::rename_dependencies(const String &in_path, const HashMap<String, String> &in_map) {
	Dictionary deps_dict;
	for (KeyValue<String, String> E : in_map) {
		deps_dict[E.key] = E.value;
	}

	Error err = OK;
	ORBLIT_VIRTUAL_CALL(_rename_dependencies, in_path, deps_dict, err);
	return err;
}

void ResourceFormatLoader::register_members() {
	BIND_ENUM_VALUE(CACHE_MODE_IGNORE);
	BIND_ENUM_VALUE(CACHE_MODE_REUSE);
	BIND_ENUM_VALUE(CACHE_MODE_REPLACE);
	BIND_ENUM_VALUE(CACHE_MODE_IGNORE_DEEP);
	BIND_ENUM_VALUE(CACHE_MODE_REPLACE_DEEP);

	ORBLIT_VIRTUAL_BIND(_get_recognized_extensions);
	ORBLIT_VIRTUAL_BIND(_recognize_path, "path", "type");
	ORBLIT_VIRTUAL_BIND(_handles_type, "type");
	ORBLIT_VIRTUAL_BIND(_get_resource_type, "path");
	ORBLIT_VIRTUAL_BIND(_get_resource_script_class, "path");
	ORBLIT_VIRTUAL_BIND(_get_resource_uid, "path");
	ORBLIT_VIRTUAL_BIND(_get_dependencies, "path", "add_types");
	ORBLIT_VIRTUAL_BIND(_rename_dependencies, "path", "renames");
	ORBLIT_VIRTUAL_BIND(_exists, "path");
	ORBLIT_VIRTUAL_BIND(_get_classes_used, "path");
	ORBLIT_VIRTUAL_BIND(_load, "path", "original_path", "use_sub_threads", "cache_mode");
}

// Whoever drops the last reference deletes the token, including a worker thread finishing its task.
static void release_token(ResourceLoader::LoadToken *in_token) {
	if (in_token->unreference()) {
		heap_delete(in_token);
	}
}

// This should be robust enough to be called redundantly without issues.
void ResourceLoader::LoadToken::clear() {
	WorkerThreadPool::TaskID task_to_await = 0;

	{
		MutexLock thread_load_lock(thread_load_mutex);
		// User-facing tokens shouldn't be deleted until completely claimed.
		ASSERT_IN_DEV_BUILD(user_rc == 0 && user_path.is_empty());

		if (!local_path.is_empty()) {
			if (task_if_unregistered) {
				heap_delete(task_if_unregistered);
				task_if_unregistered = nullptr;
			} else {
				ASSERT_IN_DEV_BUILD(thread_load_tasks.has(local_path));
				ThreadLoadTask &load_task = thread_load_tasks[local_path];
				if (load_task.task_id && !load_task.awaited) {
					task_to_await = load_task.task_id;
				}
				// Removing a task which is still in progress would be catastrophic.
				// Tokens must be alive until the task thread function is done.
				ASSERT_IN_DEV_BUILD(load_task.status == THREAD_LOAD_FAILED || load_task.status == THREAD_LOAD_LOADED);
				thread_load_tasks.erase(local_path);
			}
			local_path.clear(); // Mark as already cleared.
			if (task_to_await) {
				for (KeyValue<String, ResourceLoader::ThreadLoadTask> &E : thread_load_tasks) {
					if (E.value.task_id == task_to_await) {
						task_to_await = 0;
						break; // Same task is reused by nested loads, do not wait for completion here.
					}
				}
			}
		}
	}

	// If task is unused, await it here, locally, now the token data is consistent.
	if (task_to_await) {
		int load_nesting_backup = load_nesting;
		load_nesting = 0;
		WorkerThreadPool::get_singleton()->wait_for_task_completion(task_to_await);
		ASSERT_IN_DEV_BUILD(load_nesting == 0);
		load_nesting = load_nesting_backup;
	}
}

ResourceLoader::LoadToken::~LoadToken() {
	clear();
}

Ref<Resource> ResourceLoader::_load(const String &in_path, const String &in_original_path, const String &in_type_hint, CacheMode in_cache_mode, Error *out_error_arg, bool in_use_sub_threads, float *out_progress) {
	const String &original_path = in_original_path.is_empty() ? in_path : in_original_path;
	load_nesting++;

	print_verbose(vformat("Loading resource: %s remapped: %s", in_path, _path_remap(in_path)));

	// Try all loaders and pick the first match for the type hint
	bool found = false;
	Ref<Resource> res;
	for (int i = 0; i < loader_count; i++) {
		if (!loader[i]->recognize_path(in_path, in_type_hint)) {
			continue;
		}
		found = true;
		res = loader[i]->load(in_path, original_path, out_error_arg, in_use_sub_threads, out_progress, in_cache_mode);
		if (res.is_valid()) {
			break;
		}
	}

	res_ref_overrides.erase(load_nesting);
	load_nesting--;

	if (res.is_valid()) {
		return res;
	} else {
		print_verbose(vformat("Failed loading resource: %s", in_path));
	}

#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		if (ResourceFormatImporter::get_singleton()->get_importer_by_file(in_path).is_valid()) {
			// The format is known to the editor, but the file hasn't been imported
			// (otherwise, ResourceFormatImporter would have been found as a suitable loader).
			found = true;
			if (out_error_arg) {
				*out_error_arg = ERR_FILE_NOT_FOUND;
			}
		}
	}
#endif

	RETURN_VALUE_IF_MSG(found, Ref<Resource>(), vformat("Failed loading resource: %s.", in_path));

#ifdef TOOLS_ENABLED
	Ref<FileAccess> file_check = FileAccess::create(FileAccess::ACCESS_RESOURCES);
	if (!file_check->file_exists(in_path)) {
		if (out_error_arg) {
			*out_error_arg = ERR_FILE_NOT_FOUND;
		}
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<Resource>(), vformat("Resource file not found: %s (expected type: %s)", in_path, !in_type_hint.is_empty() ? in_type_hint : "unknown"));
	}
#endif

	if (out_error_arg) {
		*out_error_arg = ERR_FILE_UNRECOGNIZED;
	}
	RETURN_VALUE_AFTER_ERROR_MSG(Ref<Resource>(), vformat("No loader found for resource: %s (expected type: %s)", in_path, !in_type_hint.is_empty() ? in_type_hint : "unknown"));
}

// This implementation must allow re-entrancy for a task that started awaiting in a deeper stack frame.
// The load task token must be manually re-referenced before this is called, which includes threaded runs.
void ResourceLoader::_run_load_task(void *in_userdata) {
	ThreadLoadTask &load_task = *(ThreadLoadTask *)in_userdata;
	int thread_index = WorkerThreadPool::get_singleton()->get_thread_index();
	String thread_waiting_on_backup;

	bool wait = false;
	bool use_sub_threads = false;
	{
		MutexLock thread_load_lock(thread_load_mutex);
		if (cleaning_tasks) {
			load_task.status = THREAD_LOAD_FAILED;
			return;
		}

		// The task flags are bit-fields in one byte, so an unlocked read of this one
		// races with a locked write of another, such as in_progress_check.
		use_sub_threads = load_task.use_sub_threads;

		if (load_task.started_load && load_task.thread_index != thread_index) {
			// If we were already waiting for task completion in a previous
			// step make sure we don't clobber the old wait.
			if (thread_waiting_on.has(thread_index)) {
				thread_waiting_on_backup = thread_waiting_on[thread_index];
			}

			thread_waiting_on[thread_index] = load_task.local_path;
			wait = true;
		} else {
			load_task.started_load = true;
			load_task.thread_index = thread_index;
		}
	}

	ThreadLoadTask *curr_load_task_backup = curr_load_task;
	curr_load_task = &load_task;

	if (wait) {
		// There are a couple of reasons why we got here:
		// 1) We re-started the task in _load_complete_inner but we also
		//    got started via the original task in the WorkerThreadPool
		// 2) There's a race between multiple threads in _load_complete_inner
		//    and more than one thread thought they had to restart

		ThreadLoadStatus status;
		LocalVector<int> chain;

		do {
			chain.clear();

			thread_load_mutex.lock();

			int waiting_on_thread = load_task.thread_index;
			int current_thread = waiting_on_thread;
			bool progress_blocked = thread_waiting_on.has(waiting_on_thread);

			ThreadLoadTask *waiting_on_task = nullptr;
			bool cycle_detected = false;

			// Try to figure out if we're in a dependency cycle, and what asset
			// we are ultimately waiting for.
			if (progress_blocked && thread_index != -1) {
				while (true) {
					String *waiting_on_path = thread_waiting_on.getptr(current_thread);
					if (!waiting_on_path) {
						break;
					}

					waiting_on_task = thread_load_tasks.getptr(*waiting_on_path);
					if (!waiting_on_task) {
						// Path might be remapped, and someone might be waiting on the
						// remapped path.
						waiting_on_task = thread_load_tasks.getptr(_path_remap(*waiting_on_path));
						if (!waiting_on_task) {
							break;
						}
					}

					// Record the cycle so we can determine whether we should be the one
					// to break it or not.
					int next_thread = waiting_on_task->thread_index;
					chain.push_back(current_thread);

					// We made it back to us, we're in a cycle.
					if (next_thread == thread_index || chain.has(next_thread)) {
						cycle_detected = true;
						break;
					}

					if (chain.size() > thread_load_tasks.size()) {
						PRINT_ERROR(vformat("chain.size() > thread_load_tasks.size() for '%s' on thread %d",
								load_task.local_path, thread_index));
						cycle_detected = true;
						break;
					}

					current_thread = next_thread;
				}
			}

			status = load_task.status;

			if (status == THREAD_LOAD_IN_PROGRESS) {
				if (cycle_detected) {
					// Only do something if we're the lowest thread ID waiting,
					// if we didn't we'd run the risk of concurrently running
					// the resource load again.
					int lowest_waiting = thread_index;
					for (const int &link : chain) {
						if (link < lowest_waiting) {
							lowest_waiting = link;
						}
					}

					if (lowest_waiting == thread_index) {
						print_verbose(
								vformat("CYCLE: Stealing on thread %d for resource '%s' originally on thread %d",
										thread_index, load_task.local_path, waiting_on_task->thread_index));
						// Take over the task. The original thread was definitely
						// not going to make progress.
						load_task.thread_index = thread_index;
						thread_waiting_on.erase(thread_index);
						wait = false;
					}
				}
			} else {
				wait = false;
			}

			// Only yield if we ultimately found a task that we are waiting on.
			bool should_yield = progress_blocked && wait && waiting_on_task && thread_index != -1;

			if (should_yield) {
				// We need to make sure we yield on our actual current task. If we are
				// waiting we are certainly not the the task being ran.
				yielders.push_back(WorkerThreadPool::get_singleton()->get_caller_task_id());
			}

			thread_load_mutex.unlock();

			if (should_yield) {
				// We are blocked on some upstream task in our dependency chain. We
				// don't know how long it will take or what is needed to unblock it.
				// If we yield we give the WTP a free thread to solve the problem.
				int load_nesting_backup = load_nesting;
				load_nesting = 0;
				WorkerThreadPool::get_singleton()->yield();
				ASSERT_IN_DEV_BUILD(load_nesting == 0);
				load_nesting = load_nesting_backup;

				thread_load_mutex.lock();
				yielders.erase(WorkerThreadPool::get_singleton()->get_caller_task_id());
				status = load_task.status;
				thread_load_mutex.unlock();
			} else if (wait) {
				// Forward progress is being made, just wait for task completion.
				// If we are not currently blocked more dependencies might block later,
				// so we cannot yield or wait on a task.
				// This is not the most optimal thing to do, but it is safe. Either the
				// dependency will complete soon, or will block soon when we can safely
				// yield.
				OS::get_singleton()->delay_usec(1000);
			}
		} while (wait && status == THREAD_LOAD_IN_PROGRESS && !cleaning_tasks);

		if (cleaning_tasks || status != THREAD_LOAD_IN_PROGRESS) {
			curr_load_task = curr_load_task_backup;
		}

		if (cleaning_tasks) {
			load_task.status = THREAD_LOAD_FAILED;
			// Do not attempt to unreference the load token. Many things are
			// tearing down concurrently and our task might be dead already. If it is
			// the load token is already released.
			return;
		}

		if (status != THREAD_LOAD_IN_PROGRESS) {
			release_token(load_task.load_token);
			thread_load_mutex.lock();
			if (thread_waiting_on_backup.is_empty()) {
				thread_waiting_on.erase(thread_index);
			} else {
				thread_waiting_on[thread_index] = thread_waiting_on_backup;
			}
			thread_load_mutex.unlock();
			return;
		}

		// do it ourselves anyway
	}

	// Thread-safe either if it's the current thread or a brand new one.
	CallQueue *own_mq_override = nullptr;
	if (load_nesting == 0) {
		if (!Thread::is_main_thread()) {
			// Let the caller thread use its own, for added flexibility. Provide one otherwise.
			if (MessageQueue::get_singleton() == MessageQueue::get_main_singleton()) {
				own_mq_override = heap_new(CallQueue);
				MessageQueue::set_thread_singleton_override(own_mq_override);
			}
			set_current_thread_safe_for_nodes(true);
		}
	}
	// --

	bool xl_remapped = false;
	const String &remapped_path = _path_remap(load_task.local_path, &xl_remapped);

	Error load_err = OK;
	Ref<Resource> res = _load(remapped_path, remapped_path != load_task.local_path ? load_task.local_path : String(), load_task.type_hint, load_task.cache_mode, &load_err, use_sub_threads, &load_task.progress);
	if (MessageQueue::get_singleton() != MessageQueue::get_main_singleton()) {
		MessageQueue::get_singleton()->flush();
	}

	thread_load_mutex.lock();
	bool thread_load_mutex_held = true;

	bool was_finished = load_task.finished_load;
	if (load_task.resource.is_valid()) {
		load_task.finished_load = true;
	}

	load_task.resource = res;

	load_task.progress = 1.0; // It was fully loaded at this point, so force progress to 1.0.
	load_task.error = load_err;

	bool ignoring = load_task.cache_mode == CACHE_MODE_IGNORE || load_task.cache_mode == CACHE_MODE_IGNORE_DEEP;
	bool replacing = load_task.cache_mode == CACHE_MODE_REPLACE || load_task.cache_mode == CACHE_MODE_REPLACE_DEEP;
	if (load_task.resource.is_valid()) {
		// From now on, no critical section needed as no one will write to the task anymore.
		// Moreover, the mutex being unlocked is a requirement if some of the calls below
		// that set the resource up invoke code that in turn requests resource loading.
		thread_load_mutex.unlock();
		thread_load_mutex_held = false;

		if (!ignoring) {
			ResourceCache::lock.lock(); // Check and operations must happen atomically.
			bool pending_unlock = true;
			Ref<Resource> old_res = ResourceCache::get_ref(load_task.local_path);
			if (was_finished) {
				// If another thread already finished the entire load wait for it to complete
				// cache registration, then use their instance.
				while (!old_res.is_valid()) {
					ResourceCache::lock.unlock();
					OS::get_singleton()->delay_usec(1000);
					ResourceCache::lock.lock();
					old_res = ResourceCache::get_ref(load_task.local_path);
				}
			}
			if (old_res.is_valid()) {
				if (old_res != load_task.resource) {
					// Resource can already exists at this point for two reasons:
					// a) The load uses replace mode.
					// b) There were more than one load in flight for the same path because of deadlock prevention.
					// Either case, we want to keep the resource that was already there.
					ResourceCache::lock.unlock();
					pending_unlock = false;
					if (replacing) {
						old_res->copy_from(load_task.resource);
					}
					load_task.resource = old_res;
				}
			} else {
				load_task.resource->set_path(load_task.local_path);
			}
			if (pending_unlock) {
				ResourceCache::lock.unlock();
			}
		} else {
			load_task.resource->set_path_cache(load_task.local_path);
		}

		if (xl_remapped) {
			load_task.resource->set_as_translation_remapped(true);
		}

#ifdef TOOLS_ENABLED
		load_task.resource->set_edited(false);
		if (timestamp_on_load) {
			uint64_t mt = FileAccess::get_modified_time(remapped_path);
			//printf("mt %s: %lli\n",remapped_path.utf8().get_data(),mt);
			load_task.resource->set_last_modified_time(mt);
		}
#endif

		if (_loaded_callback) {
			_loaded_callback(load_task.resource, load_task.local_path);
		}
	} else if (!ignoring) {
		Ref<Resource> existing = ResourceCache::get_ref(load_task.local_path);
		if (existing.is_valid()) {
			load_task.resource = existing;
			load_task.status = THREAD_LOAD_LOADED;
			load_task.progress = 1.0;

			thread_load_mutex.unlock();
			thread_load_mutex_held = false;

			if (_loaded_callback) {
				_loaded_callback(load_task.resource, load_task.local_path);
			}
		}
	}

	if (!thread_load_mutex_held) {
		thread_load_mutex.lock();
	}

	if (cleaning_tasks) {
		// If we are cleaning don't wake up yielders here.
		// And don't unreference the load token, it will get destroyed
		// with the task later.
		load_task.status = THREAD_LOAD_FAILED;
		thread_load_mutex.unlock();
		return;
	}

	if (load_task.error != OK) {
		load_task.status = THREAD_LOAD_FAILED;
	} else {
		load_task.status = THREAD_LOAD_LOADED;
	}

	if (load_task.cond_var && load_task.need_wait) {
		load_task.cond_var->notify_all();
	}
	load_task.need_wait = false;

	if (!thread_waiting_on_backup.is_empty()) {
		thread_waiting_on[thread_index] = thread_waiting_on_backup;
	}

	for (int tid : yielders) {
		// Thundering herd, but not really an issue in practice. The
		// number of threads in the WorkerThreadPool is bound and
		// low.
		WorkerThreadPool::get_singleton()->notify_yield_over(tid);
	}

	thread_load_mutex.unlock();

	if (load_nesting == 0) {
		if (own_mq_override) {
			MessageQueue::set_thread_singleton_override(nullptr);
			heap_delete(own_mq_override);
		}
	}

	curr_load_task = curr_load_task_backup;

	print_verbose(vformat("Completed load for: '%s' remapped '%s' at thread %d", load_task.local_path, remapped_path, thread_index));

	// It's safe now to let the task go in case no one else was grabbing the token.
	// This may delete the token and with it the task, so nothing may touch the task after this.
	release_token(load_task.load_token);
}

String ResourceLoader::_validate_local_path(const String &in_path) {
	ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(in_path);
	if (uid != ResourceUID::INVALID_ID) {
		return ResourceUID::get_singleton()->get_id_path(uid);
	} else if (in_path.is_relative_path()) {
		return ("res://" + in_path).simplify_path();
	} else {
		return ProjectSettings::get_singleton()->localize_path(in_path);
	}
}

Error ResourceLoader::load_threaded_request(const String &in_path, const String &in_type_hint, bool in_use_sub_threads, CacheMode in_cache_mode) {
	Ref<ResourceLoader::LoadToken> token = _load_start(in_path, in_type_hint, in_use_sub_threads ? LOAD_THREAD_DISTRIBUTE : LOAD_THREAD_SPAWN_SINGLE, in_cache_mode, true);
	return token.is_valid() ? OK : FAILED;
}

ResourceLoader::LoadToken *ResourceLoader::_load_threaded_request_reuse_user_token(const String &in_path) {
	HashMap<String, LoadToken *>::Iterator E = user_load_tokens.find(in_path);
	if (E) {
		print_verbose("load_threaded_request(): Another threaded load for resource path '" + in_path + "' has been initiated. Not an error.");
		LoadToken *token = E->value;
		token->user_rc++;
		return token;
	} else {
		return nullptr;
	}
}

void ResourceLoader::_load_threaded_request_setup_user_token(LoadToken *in_token, const String &in_path) {
	in_token->user_path = in_path;
	in_token->reference(); // Extra RC until all user requests have been gotten.
	in_token->user_rc = 1;
	user_load_tokens[in_path] = in_token;
	print_lt("REQUEST: user load tokens: " + itos(user_load_tokens.size()));
}

Ref<Resource> ResourceLoader::load(const String &in_path, const String &in_type_hint, CacheMode in_cache_mode, Error *out_error_arg) {
	if (out_error_arg) {
		*out_error_arg = OK;
	}

	LoadThreadMode thread_mode = LOAD_THREAD_FROM_CURRENT;
	if (WorkerThreadPool::get_singleton()->get_caller_task_id() != WorkerThreadPool::INVALID_TASK_ID) {
		// If user is initiating a single-threaded load from a WorkerThreadPool task,
		// we instead spawn a new task so there's a precondition that a load in a pool task
		// is always initiated by the engine. That makes certain aspects simpler, such as
		// cyclic load detection and awaiting.
		thread_mode = LOAD_THREAD_SPAWN_SINGLE;
	}
	Ref<LoadToken> load_token = _load_start(in_path, in_type_hint, thread_mode, in_cache_mode);
	if (load_token.is_null()) {
		if (out_error_arg) {
			*out_error_arg = FAILED;
		}
		return Ref<Resource>();
	}

	Ref<Resource> res = _load_complete(*load_token.ptr(), out_error_arg);
	return res;
}

Ref<ResourceLoader::LoadToken> ResourceLoader::_load_start(const String &in_path, const String &in_type_hint, LoadThreadMode in_thread_mode, CacheMode in_cache_mode, bool in_for_user) {
	String local_path = _validate_local_path(in_path);
	RETURN_VALUE_IF(local_path.is_empty(), Ref<ResourceLoader::LoadToken>());

	bool ignoring_cache = in_cache_mode == CACHE_MODE_IGNORE || in_cache_mode == CACHE_MODE_IGNORE_DEEP;

	Ref<LoadToken> load_token;
	bool must_not_register = false;
	ThreadLoadTask *load_task_ptr = nullptr;
	{
		MutexLock thread_load_lock(thread_load_mutex);

		if (in_for_user) {
			LoadToken *existing_token = _load_threaded_request_reuse_user_token(in_path);
			if (existing_token) {
				return Ref<LoadToken>(existing_token);
			}
		}

		if (!ignoring_cache && thread_load_tasks.has(local_path)) {
			load_token = Ref<LoadToken>(thread_load_tasks[local_path].load_token);
			if (load_token.is_valid()) {
				if (in_for_user) {
					// Load task exists, with no user tokens at the moment.
					// Let's "attach" to it.
					_load_threaded_request_setup_user_token(load_token.ptr(), in_path);
				}
				return load_token;
			} else {
				// The token is dying (reached 0 on another thread).
				// Ensure it's killed now so the path can be safely reused right away.
				thread_load_tasks[local_path].load_token->clear();
			}
		}

		load_token.instantiate();
		load_token->local_path = local_path;
		if (in_for_user) {
			_load_threaded_request_setup_user_token(load_token.ptr(), in_path);
		}

		//create load task
		{
			ThreadLoadTask load_task;

			load_task.load_token = load_token.ptr();
			load_task.local_path = local_path;
			load_task.type_hint = in_type_hint;
			load_task.cache_mode = in_cache_mode;
			load_task.use_sub_threads = in_thread_mode == LOAD_THREAD_DISTRIBUTE;
			if (in_cache_mode == CACHE_MODE_REUSE) {
				Ref<Resource> existing = ResourceCache::get_ref(local_path);
				if (existing.is_valid()) {
					//referencing is fine
					load_task.resource = existing;
					load_task.status = THREAD_LOAD_LOADED;
					load_task.progress = 1.0;
					ASSERT_IN_DEV_BUILD(!thread_load_tasks.has(local_path));
					thread_load_tasks[local_path] = load_task;
					return load_token;
				}
			}

			// Task hierarchy
			if (curr_load_task) {
				load_task.parent_task = curr_load_task;
				curr_load_task->sub_tasks.insert(load_task.local_path);
			}

			// If we want to ignore cache, but there's another task loading it, we can't add this one to the map.
			must_not_register = ignoring_cache && thread_load_tasks.has(local_path);
			if (must_not_register) {
				load_token->task_if_unregistered = heap_new(ThreadLoadTask(load_task));
				load_task_ptr = load_token->task_if_unregistered;
			} else {
				ASSERT_IN_DEV_BUILD(!thread_load_tasks.has(local_path));
				HashMap<String, ResourceLoader::ThreadLoadTask>::Iterator E = thread_load_tasks.insert(local_path, load_task);
				load_task_ptr = &E->value;
			}
		}

		// It's important to keep the token alive because until the load completes,
		// which includes before the thread start, it may happen that no one is grabbing
		// the token anymore so it's released.
		load_task_ptr->load_token->reference();

		if (in_thread_mode == LOAD_THREAD_FROM_CURRENT) {
			// The current thread may happen to be a thread from the pool.
			WorkerThreadPool::TaskID tid = WorkerThreadPool::get_singleton()->get_caller_task_id();
			if (tid != WorkerThreadPool::INVALID_TASK_ID) {
				load_task_ptr->task_id = tid;
			} else {
				load_task_ptr->thread_id = Thread::get_caller_id();
			}
		} else {
			load_task_ptr->task_id = WorkerThreadPool::get_singleton()->add_native_task(&ResourceLoader::_run_load_task, load_task_ptr);
		}
	} // MutexLock(thread_load_mutex).

	if (in_thread_mode == LOAD_THREAD_FROM_CURRENT) {
		_run_load_task(load_task_ptr);
	}

	return load_token;
}

float ResourceLoader::_dependency_get_progress(const String &in_path) {
	if (thread_load_tasks.has(in_path)) {
		ThreadLoadTask &load_task = thread_load_tasks[in_path];
		if (load_task.in_progress_check) {
			// Given the fact that any resource loaded when an outer stack frame is
			// loading another one is considered a dependency of it, for progress
			// tracking purposes, a cycle can happen if even if the original resource
			// graphs involved have none. For instance, preload() can cause this.
			return load_task.max_reported_progress;
		}
		load_task.in_progress_check = true;
		float current_progress = 0.0;
		int dep_count = load_task.sub_tasks.size();
		if (dep_count > 0) {
			for (const String &E : load_task.sub_tasks) {
				current_progress += _dependency_get_progress(E);
			}
			current_progress /= float(dep_count);
			current_progress *= 0.5;
			current_progress += load_task.progress * 0.5;
		} else {
			current_progress = load_task.progress;
		}
		load_task.max_reported_progress = MAX(load_task.max_reported_progress, current_progress);
		load_task.in_progress_check = false;
		return load_task.max_reported_progress;
	} else {
		return 1.0; //assume finished loading it so it no longer exists
	}
}

ResourceLoader::ThreadLoadStatus ResourceLoader::load_threaded_get_status(const String &in_path, float *out_progress) {
	bool ensure_progress = false;
	ThreadLoadStatus status = THREAD_LOAD_IN_PROGRESS;
	{
		MutexLock thread_load_lock(thread_load_mutex);

		if (!user_load_tokens.has(in_path)) {
			print_verbose("load_threaded_get_status(): No threaded load for resource path '" + in_path + "' has been initiated or its result has already been collected.");
			return THREAD_LOAD_INVALID_RESOURCE;
		}

		String local_path = _validate_local_path(in_path);
		LoadToken *load_token = user_load_tokens[in_path];
		ThreadLoadTask *load_task_ptr;

		if (load_token->task_if_unregistered) {
			load_task_ptr = load_token->task_if_unregistered;
		} else {
			RETURN_VALUE_IF_MSG(!thread_load_tasks.has(local_path), THREAD_LOAD_INVALID_RESOURCE, "Bug in ResourceLoader logic, please report.");
			load_task_ptr = &thread_load_tasks[local_path];
		}

		status = load_task_ptr->status;
		if (out_progress) {
			*out_progress = _dependency_get_progress(local_path);
		}

		// Support userland polling in a loop on the main thread.
		if (Thread::is_main_thread() && status == THREAD_LOAD_IN_PROGRESS) {
			uint64_t frame = Engine::get_singleton()->get_process_frames();
			if (frame == load_task_ptr->last_progress_check_main_thread_frame) {
				ensure_progress = true;
			} else {
				load_task_ptr->last_progress_check_main_thread_frame = frame;
			}
		}
	}

	if (ensure_progress) {
		_ensure_load_progress();
	}

	return status;
}

Ref<Resource> ResourceLoader::load_threaded_get(const String &in_path, Error *out_error_arg) {
	if (out_error_arg) {
		*out_error_arg = OK;
	}

	Ref<Resource> res;
	{
		MutexLock thread_load_lock(thread_load_mutex);

		if (!user_load_tokens.has(in_path)) {
			print_verbose("load_threaded_get(): No threaded load for resource path '" + in_path + "' has been initiated or its result has already been collected.");
			if (out_error_arg) {
				*out_error_arg = ERR_INVALID_PARAMETER;
			}
			return Ref<Resource>();
		}

		LoadToken *load_token = user_load_tokens[in_path];
		ASSERT_IN_DEV_BUILD(load_token->user_rc >= 1);

		// Support userland requesting on the main thread before the load is reported to be complete.
		if (Thread::is_main_thread() && !load_token->local_path.is_empty()) {
			ThreadLoadTask *load_task_ptr;

			if (load_token->task_if_unregistered) {
				load_task_ptr = load_token->task_if_unregistered;
			} else {
				if (!thread_load_tasks.has(load_token->local_path)) {
					print_error("Bug in ResourceLoader logic, please report.");
					if (out_error_arg) {
						*out_error_arg = ERR_BUG;
					}
					return Ref<Resource>();
				}

				load_task_ptr = &thread_load_tasks[load_token->local_path];
			}

			while (load_task_ptr->status == THREAD_LOAD_IN_PROGRESS) {
				thread_load_lock.temp_unlock();
				bool exit = !_ensure_load_progress();
				OS::get_singleton()->delay_usec(1000);
				if (MessageQueue::get_singleton()) {
					MessageQueue::get_singleton()->flush();
				}

				thread_load_lock.temp_relock();
				if (exit) {
					break;
				}
			}
		}

		res = _load_complete_inner(*load_token, out_error_arg, thread_load_lock);

		load_token->user_rc--;
		if (load_token->user_rc == 0) {
			load_token->user_path.clear();
			user_load_tokens.erase(in_path);
			release_token(load_token);
		}
	}

	print_lt("GET: user load tokens: " + itos(user_load_tokens.size()));

	return res;
}

Ref<Resource> ResourceLoader::_load_complete(LoadToken &in_load_token, Error *out_error_arg) {
	MutexLock thread_load_lock(thread_load_mutex);
	return _load_complete_inner(in_load_token, out_error_arg, thread_load_lock);
}

void ResourceLoader::set_is_import_thread(bool in_import_thread) {
	import_thread = in_import_thread;
}

void ResourceLoader::notify_load_error(const String &in_err) {
	if (err_notify) {
		MessageQueue::get_main_singleton()->push_callable(static_callable(err_notify).bind(in_err));
	}
}

void ResourceLoader::notify_dependency_error(const String &in_path, const String &in_dependency, const String &in_type_arg) {
	if (dep_err_notify) {
		if (Thread::get_caller_id() == Thread::get_main_id()) {
			dep_err_notify(in_path, in_dependency, in_type_arg);
		} else {
			MessageQueue::get_main_singleton()->push_callable(static_callable(dep_err_notify).bind(in_path, in_dependency, in_type_arg));
		}
	}
}

Ref<Resource> ResourceLoader::_load_complete_inner(LoadToken &in_load_token, Error *out_error_arg, MutexLock<SafeBinaryMutex<BINARY_MUTEX_TAG>> &in_thread_load_lock) {
	if (out_error_arg) {
		*out_error_arg = OK;
	}

	ThreadLoadTask *load_task_ptr = nullptr;
	if (in_load_token.task_if_unregistered) {
		load_task_ptr = in_load_token.task_if_unregistered;
	} else {
		if (!thread_load_tasks.has(in_load_token.local_path)) {
			if (out_error_arg) {
				*out_error_arg = ERR_BUG;
			}
			RETURN_VALUE_AFTER_ERROR_MSG(Ref<Resource>(), "Bug in ResourceLoader logic, please report.");
		}

		ThreadLoadTask &load_task = thread_load_tasks[in_load_token.local_path];

		if (load_task.status == THREAD_LOAD_IN_PROGRESS) {
			ASSERT_IN_DEV_BUILD((load_task.task_id == 0) != (load_task.thread_id == 0));

			if ((load_task.task_id != 0 && load_task.task_id == WorkerThreadPool::get_singleton()->get_caller_task_id()) ||
					(load_task.thread_id != 0 && load_task.thread_id == Thread::get_caller_id())) {
				// Load is in progress, but it's precisely this thread the one in charge.
				// That means this is a cyclic load.
				if (out_error_arg) {
					*out_error_arg = ERR_BUSY;
				}
				return Ref<Resource>();
			}

			bool loader_is_wtp = load_task.task_id != 0;
			if (loader_is_wtp) {
				// Loading thread is in the worker pool.
				in_thread_load_lock.temp_unlock();

				// The wtp won't let us wait on tasks that are older than us. But ResourceLoader has its own
				// deadlock detection and prevention in _run_load_task(), rely on that instead.
				load_task.load_token->reference();
				_run_load_task(&load_task);

				in_thread_load_lock.temp_relock();
				load_task.awaited = true;
				// Mark nested loads with the same task id as awaited.
				for (KeyValue<String, ResourceLoader::ThreadLoadTask> &E : thread_load_tasks) {
					if (E.value.task_id == load_task.task_id) {
						E.value.awaited = true;
					}
				}

				ASSERT_IN_DEV_BUILD(load_task.status == THREAD_LOAD_FAILED || load_task.status == THREAD_LOAD_LOADED);
			} else if (load_task.need_wait) {
				// Loading thread is main or user thread.
				if (!load_task.cond_var) {
					load_task.cond_var = heap_new(ConditionVariable);
				}
				load_task.awaiters_count++;
				do {
					load_task.cond_var->wait(in_thread_load_lock);
					ASSERT_IN_DEV_BUILD(thread_load_tasks.has(in_load_token.local_path) && in_load_token.get_reference_count());
				} while (load_task.need_wait);
				load_task.awaiters_count--;
				if (load_task.awaiters_count == 0) {
					heap_delete(load_task.cond_var);
					load_task.cond_var = nullptr;
				}

				ASSERT_IN_DEV_BUILD(load_task.status == THREAD_LOAD_FAILED || load_task.status == THREAD_LOAD_LOADED);
			}
		}

		if (cleaning_tasks) {
			load_task.resource = Ref<Resource>();
			load_task.error = FAILED;
		}

		load_task_ptr = &load_task;
	}

	Ref<Resource> resource = load_task_ptr->resource;
	if (out_error_arg) {
		*out_error_arg = load_task_ptr->error;
	}

	if (resource.is_valid()) {
		if (load_task_ptr->parent_task) {
			if (!load_task_ptr->connections_propagated) {
				// A task awaiting another => Let the awaiter accumulate the resource changed connections.
				ASSERT_IN_DEV_BUILD(load_task_ptr->parent_task != load_task_ptr);
				for (const ThreadLoadTask::ResourceChangedConnection &rcc : load_task_ptr->resource_changed_connections) {
					load_task_ptr->parent_task->resource_changed_connections.push_back(rcc);
				}
				load_task_ptr->connections_propagated = true;
			}
		} else {
			in_thread_load_lock.temp_unlock();

			// A leaf task being awaited => Propagate the resource changed connections.
			if (Thread::is_main_thread()) {
				// On the main thread it's safe to migrate the connections to the standard signal mechanism.
				for (const ThreadLoadTask::ResourceChangedConnection &rcc : load_task_ptr->resource_changed_connections) {
					if (rcc.callable.is_valid()) {
						rcc.source->connect_changed(rcc.callable, rcc.flags);
					}
				}
			} else {
				// On non-main threads, we have to queue and call it done when processed.
				if (!load_task_ptr->resource_changed_connections.is_empty()) {
					for (const ThreadLoadTask::ResourceChangedConnection &rcc : load_task_ptr->resource_changed_connections) {
						if (rcc.callable.is_valid()) {
							MessageQueue::get_main_singleton()->push_callable(member_callable(rcc.source, &Resource::connect_changed).bind(rcc.callable, rcc.flags));
						}
					}
					if (!import_thread) { // Main thread is blocked by initial resource reimport, do not wait.
						ScriptApi::Semaphore done;
						MessageQueue::get_main_singleton()->push_callable(member_callable(&done, &ScriptApi::Semaphore::post).bind(1));
						done.wait();
					}
				}
			}

			in_thread_load_lock.temp_relock();
		}
	}

	return resource;
}

bool ResourceLoader::_ensure_load_progress() {
	// Some servers may need a new engine iteration to allow the load to progress.
	// Since the only known one is the rendering server (in single thread mode), let's keep it simple and just sync it.
	// This may be refactored in the future to support other servers and have less coupling.
	if (OS::get_singleton()->is_separate_thread_rendering_enabled()) {
		return false; // Not needed.
	}
	RenderingSystem::get_singleton()->sync();
	return true;
}

void ResourceLoader::resource_changed_connect(Resource *in_source, const Callable &in_callable, uint32_t in_flags_arg) {
	print_lt(vformat("%d\t%ud:%s\t" FUNCTION_STR "\t%d", Thread::get_caller_id(), in_source->get_instance_id(), in_source->get_class(), in_callable.get_object_id()));

	MutexLock lock(thread_load_mutex);

	for (const ThreadLoadTask::ResourceChangedConnection &rcc : curr_load_task->resource_changed_connections) {
		if (unlikely(rcc.source == in_source && rcc.callable == in_callable)) {
			return;
		}
	}

	ThreadLoadTask::ResourceChangedConnection rcc;
	rcc.source = in_source;
	rcc.callable = in_callable;
	rcc.flags = in_flags_arg;
	curr_load_task->resource_changed_connections.push_back(rcc);
	curr_load_task->resource_dependencies.push_back(in_source);
}

void ResourceLoader::resource_changed_disconnect(Resource *in_source, const Callable &in_callable) {
	print_lt(vformat("%d\t%ud:%s\t" FUNCTION_STR "t%d", Thread::get_caller_id(), in_source->get_instance_id(), in_source->get_class(), in_callable.get_object_id()));

	MutexLock lock(thread_load_mutex);

	for (uint32_t i = 0; i < curr_load_task->resource_changed_connections.size(); ++i) {
		const ThreadLoadTask::ResourceChangedConnection &rcc = curr_load_task->resource_changed_connections[i];
		if (unlikely(rcc.source == in_source && rcc.callable == in_callable)) {
			curr_load_task->resource_dependencies.erase(in_source);
			curr_load_task->resource_changed_connections.remove_at_unordered(i);
			return;
		}
	}
}

void ResourceLoader::resource_changed_emit(Resource *in_source) {
	print_lt(vformat("%d\t%ud:%s\t" FUNCTION_STR, Thread::get_caller_id(), in_source->get_instance_id(), in_source->get_class()));

	MutexLock lock(thread_load_mutex);

	for (const ThreadLoadTask::ResourceChangedConnection &rcc : curr_load_task->resource_changed_connections) {
		if (unlikely(rcc.source == in_source)) {
			rcc.callable.call();
		}
	}
}

Ref<Resource> ResourceLoader::ensure_resource_ref_override_for_outer_load(const String &in_path, const String &in_res_type) {
	RETURN_VALUE_IF(load_nesting == 0, Ref<Resource>()); // It makes no sense to use this from nesting level 0.
	const String &local_path = _validate_local_path(in_path);
	HashMap<String, Ref<Resource>> &overrides = res_ref_overrides[load_nesting - 1];
	HashMap<String, Ref<Resource>>::Iterator E = overrides.find(local_path);
	if (E) {
		return E->value;
	} else {
		Object *obj = ClassRegistry::instantiate(in_res_type);
		RETURN_VALUE_IF_NULL(obj, Ref<Resource>());
		Ref<Resource> res(obj);
		if (res.is_null()) {
			heap_delete(obj);
			RETURN_VALUE_AFTER_ERROR(Ref<Resource>());
		}
		overrides[local_path] = res;
		return res;
	}
}

Ref<Resource> ResourceLoader::get_resource_ref_override(const String &in_path) {
	ASSERT_IN_DEV_BUILD(in_path == _validate_local_path(in_path));
	HashMap<int, HashMap<String, Ref<Resource>>>::Iterator E = res_ref_overrides.find(load_nesting);
	if (!E) {
		return nullptr;
	}
	HashMap<String, Ref<Resource>>::Iterator F = E->value.find(in_path);
	if (!F) {
		return nullptr;
	}

	return F->value;
}

bool ResourceLoader::exists(const String &in_path, const String &in_type_hint) {
	String local_path = _validate_local_path(in_path);

	if (ResourceCache::has(local_path)) {
		return true; // If cached, it probably exists
	}

	String path = _path_remap(local_path);

	// Try all loaders and pick the first match for the type hint
	for (int i = 0; i < loader_count; i++) {
		if (!loader[i]->recognize_path(path, in_type_hint)) {
			continue;
		}

		if (loader[i]->exists(path)) {
			return true;
		}
	}

	return false;
}

void ResourceLoader::add_resource_format_loader(Ref<ResourceFormatLoader> in_format_loader, bool in_at_front) {
	RETURN_IF(in_format_loader.is_null());
	RETURN_IF(loader_count >= MAX_LOADERS);

	if (in_at_front) {
		for (int i = loader_count; i > 0; i--) {
			loader[i] = loader[i - 1];
		}
		loader[0] = in_format_loader;
		loader_count++;
	} else {
		loader[loader_count++] = in_format_loader;
	}
}

void ResourceLoader::remove_resource_format_loader(Ref<ResourceFormatLoader> in_format_loader) {
	RETURN_IF(in_format_loader.is_null());

	// Find loader
	int i = 0;
	for (; i < loader_count; ++i) {
		if (loader[i] == in_format_loader) {
			break;
		}
	}

	RETURN_IF(i >= loader_count); // Not found

	// Shift next loaders up
	for (; i < loader_count - 1; ++i) {
		loader[i] = loader[i + 1];
	}
	loader[loader_count - 1].unref();
	--loader_count;
}

String ResourceLoader::get_import_group_file(const String &in_path) {
	String local_path = _path_remap(_validate_local_path(in_path));

	for (int i = 0; i < loader_count; i++) {
		if (!loader[i]->recognize_path(local_path)) {
			continue;
		}

		return loader[i]->get_import_group_file(in_path);
	}

	return String(); //not found
}

bool ResourceLoader::is_import_valid(const String &in_path) {
	String local_path = _path_remap(_validate_local_path(in_path));

	for (int i = 0; i < loader_count; i++) {
		if (!loader[i]->recognize_path(local_path)) {
			continue;
		}

		return loader[i]->is_import_valid(in_path);
	}

	return false; //not found
}

bool ResourceLoader::is_imported(const String &in_path) {
	String local_path = _path_remap(_validate_local_path(in_path));

	for (int i = 0; i < loader_count; i++) {
		if (!loader[i]->recognize_path(local_path)) {
			continue;
		}

		return loader[i]->is_imported(in_path);
	}

	return false; //not found
}

void ResourceLoader::get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types) {
	String local_path = _path_remap(_validate_local_path(in_path));

	for (int i = 0; i < loader_count; i++) {
		if (!loader[i]->recognize_path(local_path)) {
			continue;
		}

		loader[i]->get_dependencies(local_path, in_dependencies, in_add_types);
	}
}

Error ResourceLoader::rename_dependencies(const String &in_path, const HashMap<String, String> &in_map) {
	String local_path = _path_remap(_validate_local_path(in_path));

	for (int i = 0; i < loader_count; i++) {
		if (!loader[i]->recognize_path(local_path)) {
			continue;
		}

		return loader[i]->rename_dependencies(local_path, in_map);
	}

	return OK; // ??
}

void ResourceLoader::get_classes_used(const String &in_path, HashSet<StringName> *out_classes) {
	String local_path = _validate_local_path(in_path);

	for (int i = 0; i < loader_count; i++) {
		if (!loader[i]->recognize_path(local_path)) {
			continue;
		}

		return loader[i]->get_classes_used(in_path, out_classes);
	}
}

String ResourceLoader::get_resource_type(const String &in_path) {
	String local_path = _validate_local_path(in_path);

	for (int i = 0; i < loader_count; i++) {
		String result = loader[i]->get_resource_type(local_path);
		if (!result.is_empty()) {
			return result;
		}
	}

	return "";
}

String ResourceLoader::get_resource_script_class(const String &in_path) {
	String local_path = _validate_local_path(in_path);

	for (int i = 0; i < loader_count; i++) {
		String result = loader[i]->get_resource_script_class(local_path);
		if (!result.is_empty()) {
			return result;
		}
	}

	return "";
}

ResourceUID::ID ResourceLoader::get_resource_uid(const String &in_path) {
	const String local_path = _validate_local_path(in_path);
	if (!Engine::get_singleton()->is_editor_hint()) {
		return ResourceUID::get_singleton()->get_path_id(local_path);
	}

	bool recognized = false;
	for (int i = 0; i < loader_count; i++) {
		// Each loader without its own uid support opens a .uid file, so skipping strangers saves a file open each.
		if (!loader[i]->recognize_path(local_path)) {
			continue;
		}

		recognized = true;
		ResourceUID::ID id = loader[i]->get_resource_uid(local_path);
		if (id != ResourceUID::INVALID_ID) {
			return id;
		}
	}
	if (recognized) {
		return ResourceUID::INVALID_ID;
	}

	// A .uid file still names a resource no loader knows, as when its extension is off.
	Ref<FileAccess> file = FileAccess::open(local_path + ".uid", FileAccess::READ);
	if (file.is_null()) {
		return ResourceUID::INVALID_ID;
	}
	return ResourceUID::get_singleton()->text_to_id(file->get_line());
}

bool ResourceLoader::should_create_uid_file(const String &in_path) {
	const String local_path = _validate_local_path(in_path);
	if (FileAccess::exists(local_path + ".uid")) {
		return false;
	}

	for (int i = 0; i < loader_count; i++) {
		if (loader[i]->recognize_path(local_path)) {
			return !loader[i]->has_custom_uid_support();
		}
	}
	return false;
}

String ResourceLoader::_path_remap(const String &in_path, bool *out_translation_remapped) {
	String new_path = in_path;

	if (translation_remaps.has(in_path)) {
		// translation_remaps has the following format:
		//   { "res://path.png": PackedStringArray( "res://path-ru.png:ru", "res://path-de.png:de" ) }

		// To find the path of the remapped resource, we extract the locale name after
		// the last ':' to match the project locale.

		// An extra remap may still be necessary afterwards due to the text -> binary converter on export.

		String locale = TranslationSystem::get_singleton()->get_locale();
		RETURN_VALUE_IF_MSG(locale.length() < 2, in_path, vformat("Could not remap path '%s' for translation as configured locale '%s' is invalid.", in_path, locale));

		Vector<String> &res_remaps = *translation_remaps.getptr(new_path);

		int best_score = 0;
		for (int i = 0; i < res_remaps.size(); i++) {
			int split = res_remaps[i].rfind_char(':');
			if (split == -1) {
				continue;
			}
			String l = res_remaps[i].substr(split + 1).strip_edges();
			int score = TranslationSystem::get_singleton()->compare_locales(locale, l);
			if (score > 0 && score >= best_score) {
				new_path = res_remaps[i].left(split);
				best_score = score;
				if (score == 10) {
					break; // Exact match, skip the rest.
				}
			}
		}

		if (out_translation_remapped) {
			*out_translation_remapped = true;
		}

		// Fallback to in_path if new_path does not exist.
		if (!FileAccess::exists(new_path + ".import") &&
				!FileAccess::exists(new_path + ".remap") &&
				!FileAccess::exists(new_path)) {
			PRINT_WARNING(vformat("Translation remap '%s' does not exist. Falling back to '%s'.", new_path, in_path));
			new_path = in_path;
		}
	}

	// Usually, there's no remap file and FileAccess::exists() is faster than FileAccess::open().
	new_path = ResourceUID::ensure_path(new_path);
	if (FileAccess::exists(new_path + ".remap")) {
		Error err;
		Ref<FileAccess> f = FileAccess::open(new_path + ".remap", FileAccess::READ, &err);
		if (f.is_valid()) {
			VariantParser::StreamFile stream;
			stream.f = f;

			String assign;
			Variant value;
			VariantParser::Tag next_tag;

			int lines = 0;
			String error_text;
			while (true) {
				assign = Variant();
				next_tag.fields.clear();
				next_tag.name = String();

				err = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, assign, value, nullptr, true);
				if (err == ERR_FILE_EOF) {
					break;
				} else if (err != OK) {
					PRINT_ERROR(vformat("Parse error: %s.remap:%d error: %s.", in_path, lines, error_text));
					break;
				}

				if (assign == "path") {
					new_path = value;
					break;
				} else if (next_tag.name != "remap") {
					break;
				}
			}
		}
	}

	return new_path;
}

String ResourceLoader::import_remap(const String &in_path) {
	if (ResourceFormatImporter::get_singleton()->recognize_path(in_path)) {
		return ResourceFormatImporter::get_singleton()->get_internal_resource_path(in_path);
	}

	return in_path;
}

String ResourceLoader::path_remap(const String &in_path) {
	return _path_remap(in_path);
}

void ResourceLoader::reload_translation_remaps() {
	List<Resource *> to_reload;

	{
		MutexLock lock(ResourceCache::lock);
		for (Resource &remapped : remapped_list) {
			to_reload.push_back(&remapped);
		}
	}

	//now just make sure to not delete any of these resources while changing locale..
	while (to_reload.front()) {
		to_reload.front()->get()->reload_from_file();
		to_reload.pop_front();
	}
}

void ResourceLoader::load_translation_remaps() {
	if (!ProjectSettings::get_singleton()->has_setting("internationalization/locale/translation_remaps")) {
		return;
	}

	Dictionary remaps = GET_PROJECT_SETTING("internationalization/locale/translation_remaps");
	for (const KeyValue<Variant, Variant> &kv : remaps) {
		Array langs = kv.value;
		Vector<String> lang_remaps;
		lang_remaps.resize(langs.size());
		String *lang_remaps_ptrw = lang_remaps.ptrw();
		for (const Variant &lang : langs) {
			*lang_remaps_ptrw++ = lang;
		}

		translation_remaps[String(kv.key)] = lang_remaps;
	}
}

void ResourceLoader::clear_translation_remaps() {
	translation_remaps.clear();
	while (remapped_list.first() != nullptr) {
		remapped_list.remove(remapped_list.first());
	}
}

void ResourceLoader::clear_thread_load_tasks() {
	// Bring the thing down as quickly as possible without causing deadlocks or leaks.

	MutexLock thread_load_lock(thread_load_mutex);
	cleaning_tasks = true;

	while (true) {
		bool none_running = true;
		for (int tid : yielders) {
			WorkerThreadPool::get_singleton()->notify_yield_over(tid);
		}
		if (thread_load_tasks.size()) {
			for (KeyValue<String, ResourceLoader::ThreadLoadTask> &E : thread_load_tasks) {
				if (E.value.status == THREAD_LOAD_IN_PROGRESS) {
					if (E.value.cond_var && E.value.need_wait) {
						E.value.cond_var->notify_all();
					}
					E.value.need_wait = false;
					none_running = false;
				}
			}
		}
		if (none_running) {
			break;
		}

		thread_load_lock.temp_unlock();

		if (MessageQueue::get_singleton()) {
			MessageQueue::get_singleton()->flush();
		}

		OS::get_singleton()->delay_usec(1000);

		thread_load_lock.temp_relock();
	}

	while (user_load_tokens.begin()) {
		LoadToken *user_token = user_load_tokens.begin()->value;
		user_load_tokens.remove(user_load_tokens.begin());
		ASSERT_IN_DEV_BUILD(user_token->user_rc > 0 && !user_token->user_path.is_empty());
		user_token->user_path.clear();
		user_token->user_rc = 0;
		user_token->unreference();
	}

	thread_load_tasks.clear();
	thread_waiting_on.clear();
	// yielders is already guaranteed to be empty now

	cleaning_tasks = false;
}

void ResourceLoader::set_load_callback(ResourceLoadedCallback in_callback) {
	_loaded_callback = in_callback;
}

ResourceLoadedCallback ResourceLoader::_loaded_callback = nullptr;

Ref<ResourceFormatLoader> ResourceLoader::_find_custom_resource_format_loader(const String &in_path) {
	for (int i = 0; i < loader_count; ++i) {
		if (loader[i]->get_script_instance() && loader[i]->get_script_instance()->get_script()->get_path() == in_path) {
			return loader[i];
		}
	}
	return Ref<ResourceFormatLoader>();
}

bool ResourceLoader::add_custom_resource_format_loader(const String &in_script_path) {
	if (_find_custom_resource_format_loader(in_script_path).is_valid()) {
		return false;
	}

	Ref<Resource> res = ResourceLoader::load(in_script_path);
	RETURN_VALUE_IF(res.is_null(), false);
	RETURN_VALUE_IF(!res->is_class("Script"), false);

	Ref<Script> s = res;
	StringName ibt = s->get_instance_base_type();
	bool valid_type = ClassRegistry::is_parent_class(ibt, "ResourceFormatLoader");
	RETURN_VALUE_IF_MSG(!valid_type, false, vformat("Failed to add a custom resource loader, script '%s' does not inherit 'ResourceFormatLoader'.", in_script_path));

	Object *obj = ClassRegistry::instantiate(ibt);
	RETURN_VALUE_IF_NULL_MSG(obj, false, vformat("Failed to add a custom resource loader, cannot instantiate '%s'.", ibt));

	Ref<ResourceFormatLoader> crl = Object::cast_to<ResourceFormatLoader>(obj);
	crl->set_script(s);
	ResourceLoader::add_resource_format_loader(crl);

	return true;
}

void ResourceLoader::set_create_missing_resources_if_class_unavailable(bool in_enable) {
	create_missing_resources_if_class_unavailable = in_enable;
}

void ResourceLoader::add_custom_loaders() {
	// Custom loaders registration exploits global class names

	String custom_loader_base_class = ResourceFormatLoader::get_static_class_name();

	LocalVector<StringName> global_classes;
	ScriptSystem::get_global_class_list(global_classes);

	for (const StringName &class_name : global_classes) {
		StringName base_class = ScriptSystem::get_global_class_native_base(class_name);

		if (base_class == custom_loader_base_class) {
			String path = ScriptSystem::get_global_class_path(class_name);
			add_custom_resource_format_loader(path);
		}
	}
}

void ResourceLoader::remove_custom_loaders() {
	Vector<Ref<ResourceFormatLoader>> custom_loaders;
	for (int i = 0; i < loader_count; ++i) {
		if (loader[i]->get_script_instance()) {
			custom_loaders.push_back(loader[i]);
		}
	}

	for (int i = 0; i < custom_loaders.size(); ++i) {
		remove_resource_format_loader(custom_loaders[i]);
	}
}

bool ResourceLoader::is_cleaning_tasks() {
	MutexLock lock(thread_load_mutex);
	return cleaning_tasks;
}

Vector<String> ResourceLoader::list_directory(const String &in_directory) {
	RBSet<String> files_found;
	Ref<DirAccess> dir = DirAccess::open(in_directory);
	if (dir.is_null()) {
		return Vector<String>();
	}

	Error err = dir->list_dir_begin();
	if (err != OK) {
		return Vector<String>();
	}

	String d = dir->get_next();
	while (!d.is_empty()) {
		bool recognized = false;
		if (dir->current_is_dir()) {
			if (d != "." && d != "..") {
				d += "/";
				recognized = true;
			}
		} else {
			if (d.ends_with(".import") || d.ends_with(".remap") || d.ends_with(".uid")) {
				d = d.substr(0, d.rfind_char('.'));
			}

			const String full_path = in_directory.path_join(d);
			// Try all loaders and pick the first match for the type hint.
			for (int i = 0; i < loader_count; i++) {
				if (loader[i]->recognize_path(full_path)) {
					recognized = true;
					break;
				}
			}
		}

		if (recognized) {
			files_found.insert(d);
		}
		d = dir->get_next();
	}

	Vector<String> ret;
	for (const String &f : files_found) {
		ret.push_back(f);
	}

	return ret;
}

void ResourceLoader::initialize() {}

void ResourceLoader::finalize() {}

ResourceLoadErrorNotify ResourceLoader::err_notify = nullptr;
DependencyErrorNotify ResourceLoader::dep_err_notify = nullptr;

bool ResourceLoader::create_missing_resources_if_class_unavailable = false;
bool ResourceLoader::abort_on_missing_resource = true;
bool ResourceLoader::timestamp_on_load = false;

thread_local bool ResourceLoader::import_thread = false;
thread_local int ResourceLoader::load_nesting = 0;
thread_local HashMap<int, HashMap<String, Ref<Resource>>> ResourceLoader::res_ref_overrides;
thread_local ResourceLoader::ThreadLoadTask *ResourceLoader::curr_load_task = nullptr;

SafeBinaryMutex<ResourceLoader::BINARY_MUTEX_TAG> &_get_res_loader_mutex() {
	return ResourceLoader::thread_load_mutex;
}

template <>
thread_local SafeBinaryMutex<ResourceLoader::BINARY_MUTEX_TAG>::TLSData SafeBinaryMutex<ResourceLoader::BINARY_MUTEX_TAG>::tls_data(_get_res_loader_mutex());
SafeBinaryMutex<ResourceLoader::BINARY_MUTEX_TAG> ResourceLoader::thread_load_mutex;
HashMap<String, ResourceLoader::ThreadLoadTask> ResourceLoader::thread_load_tasks;
HashMap<int, String> ResourceLoader::thread_waiting_on;
LocalVector<int> ResourceLoader::yielders;

bool ResourceLoader::cleaning_tasks = false;

HashMap<String, ResourceLoader::LoadToken *> ResourceLoader::user_load_tokens;

SelfList<Resource>::List ResourceLoader::remapped_list;
HashMap<String, Vector<String>> ResourceLoader::translation_remaps;

ResourceLoaderImport ResourceLoader::import = nullptr;
