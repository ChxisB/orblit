/**************************************************************************/
/*  resource_loader_threaded.cpp                                          */

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/message_queue.h"
#include "core/os/condition_variable.h"
#include "core/os/os.h"
#include "core/os/safe_binary_mutex.h"
#include "core/os/thread_safe.h"
#include "core/script_api.h"
#include "core/string/print_string.h"
#include "systems/rendering/rendering_system.h"

#ifdef DEBUG_LOAD_THREADED
#define print_lt(m_text) print_line(m_text)
#else
#define print_lt(m_text)
#endif

SafeBinaryMutex<ResourceLoader::BINARY_MUTEX_TAG> &_get_res_loader_mutex() {
	return ResourceLoader::thread_load_mutex;
}

template <>
thread_local SafeBinaryMutex<ResourceLoader::BINARY_MUTEX_TAG>::TLSData SafeBinaryMutex<ResourceLoader::BINARY_MUTEX_TAG>::tls_data(_get_res_loader_mutex());
SafeBinaryMutex<ResourceLoader::BINARY_MUTEX_TAG> ResourceLoader::thread_load_mutex;

HashMap<String, ResourceLoader::LoadToken *> ResourceLoader::user_load_tokens;
HashMap<int, String> ResourceLoader::thread_waiting_on;
LocalVector<int> ResourceLoader::yielders;
bool ResourceLoader::cleaning_tasks = false;

thread_local bool ResourceLoader::import_thread = false;
thread_local ResourceLoader::ThreadLoadTask *ResourceLoader::curr_load_task = nullptr;

// Waiting on the pool can run other loads on this thread. Those start from nesting level zero.
struct ResourceLoader::NestingPause {
	const int outer = load_nesting;

	NestingPause() { load_nesting = 0; }

	~NestingPause() {
		ASSERT_IN_DEV_BUILD(load_nesting == 0);
		load_nesting = outer;
	}

	// It restores one saved level, so there is only ever one owner of it.
	NestingPause(const NestingPause &) = delete;
	NestingPause &operator=(const NestingPause &) = delete;
};

namespace {

// A thread that is not the main one gets a message queue for its outermost load, if it has none.
class LoadThreadQueue {
	CallQueue *own = nullptr;

public:
	explicit LoadThreadQueue(bool in_outermost) {
		if (!in_outermost || Thread::is_main_thread()) {
			return;
		}
		if (MessageQueue::get_singleton() == MessageQueue::get_main_singleton()) {
			own = heap_new(CallQueue);
			MessageQueue::set_thread_singleton_override(own);
		}
		set_current_thread_safe_for_nodes(true);
	}

	~LoadThreadQueue() {
		if (own) {
			MessageQueue::set_thread_singleton_override(nullptr);
			heap_delete(own);
		}
	}

	LoadThreadQueue(const LoadThreadQueue &) = delete;
	LoadThreadQueue &operator=(const LoadThreadQueue &) = delete;
};

bool skips_cache(ResourceLoader::CacheMode in_mode) {
	return in_mode == ResourceLoader::CACHE_MODE_IGNORE || in_mode == ResourceLoader::CACHE_MODE_IGNORE_DEEP;
}

// Whoever drops the last reference deletes the token, including a worker finishing its task.
void release_token(ResourceLoader::LoadToken *in_token) {
	if (in_token->unreference()) {
		heap_delete(in_token);
	}
}

} // namespace

// One read of one file, with everything the threads interested in it need to know.
struct ResourceLoader::ThreadLoadTask {
	struct ResourceChangedConnection {
		Resource *source = nullptr;
		Callable callable;
		uint32_t flags = 0;
	};

	// What a thread that picked the task up has to do with it.
	enum class Claim {
		ABANDON, // The loader is shutting down.
		RUN,
		WAIT, // Another thread runs it.
	};

	// How waiting for that other thread ended.
	enum class Wait {
		FINISHED,
		SHUTTING_DOWN,
		TAKEN_OVER, // It could never finish, so this thread runs the task.
	};

	// The state of one thread's attempt at the task. It outlives the task itself.
	struct Attempt {
		int thread = 0;
		String waiting_backup; // What the thread already waited for in an outer frame.
		bool sub_threads = false;
		String path; // The file really read, after remaps.
		bool translated = false;
		Error error = OK;
		Ref<Resource> loaded;
	};

	// One look at a task another thread runs.
	struct WaitStep {
		ThreadLoadStatus status = THREAD_LOAD_IN_PROGRESS;
		bool keep_waiting = true;
		bool yield = false;
	};

	// Who waits on whom, starting from the thread that has the task.
	struct WaitChain {
		LocalVector<int> links;
		const ThreadLoadTask *last = nullptr;
		bool cycle = false;

		bool is_lowest(int in_thread) const {
			for (const int link : links) {
				if (link < in_thread) {
					return false;
				}
			}
			return true;
		}
	};

	WorkerThreadPool::TaskID task_id = 0; // Set when a pool task runs it.
	Thread::ID thread_id = 0; // Set when another kind of thread runs it.
	int thread_index = -1;
	ConditionVariable *cond_var = nullptr; // Wakes waiters that the pool cannot wait for.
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
	LocalVector<Ref<Resource>> resource_dependencies; // Kept alive as long as the task.
	ThreadLoadTask *parent_task = nullptr;
	HashSet<String> sub_tasks;
	LocalVector<ResourceChangedConnection> resource_changed_connections;

	bool awaited : 1; // The pool allows one wait per task.
	bool need_wait : 1;
	bool in_progress_check : 1; // Stops progress reporting from recursing round a cycle.
	bool use_sub_threads : 1;
	bool started_load : 1;
	bool finished_load : 1;
	bool connections_propagated : 1;

	ThreadLoadTask() :
			awaited(false),
			need_wait(true),
			in_progress_check(false),
			use_sub_threads(false),
			started_load(false),
			finished_load(false),
			connections_propagated(false) {}

	// Starting and running.
	void dispatch(LoadThreadMode in_mode);
	void run();
	[[nodiscard]] Claim claim(Attempt &in_attempt);
	void read(Attempt &in_attempt);
	[[nodiscard]] bool publish(Attempt &in_attempt);
	void leave_to_owner(Wait in_outcome, const Attempt &in_attempt);
	void store_outcome(const Attempt &in_attempt, LoadLock &in_lock);
	void settle_resource(const Attempt &in_attempt, bool in_other_run_finished);
	void cache_resource(bool in_other_run_finished);
	void adopt_cached_resource(LoadLock &in_lock);
	void release_waiters();

	// Waiting.
	[[nodiscard]] Wait wait_for_owner(int in_thread);
	WaitStep plan_wait(int in_thread);
	WaitChain follow_waits(int in_thread) const;
	static const ThreadLoadTask *find_waited_task(const String &in_path);
	ThreadLoadStatus yield_to_dependency() const;
	bool runs_on_this_thread() const;
	void await_completion(LoadLock &in_lock, const LoadToken &in_token);
	void await_in_pool(LoadLock &in_lock);
	void await_on_condition(LoadLock &in_lock, const LoadToken &in_token);
	void pump_main_thread(LoadLock &in_lock) const;

	// Afterwards.
	void hand_over_connections(LoadLock &in_lock);
	void pass_connections_to_parent();
	void connect_now() const;
	void connect_on_main_thread() const;

	bool note_main_thread_poll();
	float report_progress();
	int find_connection(const Resource *in_source, const Callable &in_callable) const;
};

HashMap<String, ResourceLoader::ThreadLoadTask> ResourceLoader::thread_load_tasks;

void ResourceLoader::ThreadLoadTask::dispatch(LoadThreadMode in_mode) {
	// Held until the load is over. Everyone else may let go of the token before it even starts.
	load_token->reference();
	if (in_mode != LOAD_THREAD_FROM_CURRENT) {
		task_id = WorkerThreadPool::get_singleton()->add_native_task(&ResourceLoader::_run_load_task, this);
		return;
	}
	// The current thread may itself belong to the pool.
	const WorkerThreadPool::TaskID caller = WorkerThreadPool::get_singleton()->get_caller_task_id();
	if (caller != WorkerThreadPool::INVALID_TASK_ID) {
		task_id = caller;
	} else {
		thread_id = Thread::get_caller_id();
	}
}

// Re-entrant: a thread awaiting the task runs it again from deeper in its stack. The caller adds
// a token reference for each run.
void ResourceLoader::ThreadLoadTask::run() {
	Attempt attempt;
	attempt.thread = WorkerThreadPool::get_singleton()->get_thread_index();
	const Claim claimed = claim(attempt);
	if (claimed == Claim::ABANDON) {
		return;
	}

	ThreadLoadTask *const outer_task = curr_load_task;
	curr_load_task = this;

	if (claimed == Claim::WAIT) {
		const Wait outcome = wait_for_owner(attempt.thread);
		if (outcome != Wait::TAKEN_OVER) {
			curr_load_task = outer_task;
			leave_to_owner(outcome, attempt);
			return;
		}
	}

	{
		const LoadThreadQueue queue(load_nesting == 0);
		read(attempt);
		if (!publish(attempt)) {
			curr_load_task = outer_task;
			return;
		}
	}
	curr_load_task = outer_task;

	print_verbose(vformat("Completed load for: '%s' remapped '%s' at thread %d", local_path, attempt.path, attempt.thread));
	// This may delete the token and the task with it, so it has to be the last thing done.
	release_token(load_token);
}

// Lets go of a task another thread saw through.
void ResourceLoader::ThreadLoadTask::leave_to_owner(Wait in_outcome, const Attempt &in_attempt) {
	if (in_outcome == Wait::SHUTTING_DOWN) {
		// Tasks are being torn down and the token may be gone, so it is left alone.
		status = THREAD_LOAD_FAILED;
		return;
	}
	release_token(load_token); // This can delete the task.

	MutexLock thread_load_lock(thread_load_mutex);
	if (in_attempt.waiting_backup.is_empty()) {
		thread_waiting_on.erase(in_attempt.thread);
	} else {
		thread_waiting_on[in_attempt.thread] = in_attempt.waiting_backup;
	}
}

ResourceLoader::ThreadLoadTask::Claim ResourceLoader::ThreadLoadTask::claim(Attempt &in_attempt) {
	MutexLock thread_load_lock(thread_load_mutex);
	if (cleaning_tasks) {
		status = THREAD_LOAD_FAILED;
		return Claim::ABANDON;
	}

	// The flags are bit-fields sharing a byte, so an unlocked read races with a locked write.
	in_attempt.sub_threads = use_sub_threads;

	if (!started_load || thread_index == in_attempt.thread) {
		started_load = true;
		thread_index = in_attempt.thread;
		return Claim::RUN;
	}
	// Keep a wait from an outer frame, to put it back afterwards.
	if (thread_waiting_on.has(in_attempt.thread)) {
		in_attempt.waiting_backup = thread_waiting_on[in_attempt.thread];
	}
	thread_waiting_on[in_attempt.thread] = local_path;
	return Claim::WAIT;
}

void ResourceLoader::ThreadLoadTask::read(Attempt &in_attempt) {
	in_attempt.path = _path_remap(local_path, &in_attempt.translated);
	const String original_path = in_attempt.path != local_path ? local_path : String();
	in_attempt.loaded = _load(in_attempt.path, original_path, type_hint, cache_mode, &in_attempt.error, in_attempt.sub_threads, &progress);
	if (MessageQueue::get_singleton() != MessageQueue::get_main_singleton()) {
		MessageQueue::get_singleton()->flush();
	}
}

// Hands the outcome to everyone waiting. Returns false when the loader is shutting down.
bool ResourceLoader::ThreadLoadTask::publish(Attempt &in_attempt) {
	MutexLock thread_load_lock(thread_load_mutex);
	store_outcome(in_attempt, thread_load_lock);

	if (cleaning_tasks) {
		// Yielders are not woken here, and the token goes down with the task.
		status = THREAD_LOAD_FAILED;
		return false;
	}

	status = error != OK ? THREAD_LOAD_FAILED : THREAD_LOAD_LOADED;
	release_waiters();
	if (!in_attempt.waiting_backup.is_empty()) {
		thread_waiting_on[in_attempt.thread] = in_attempt.waiting_backup;
	}
	// The pool is small, so waking every yielder costs little.
	for (const int yielder : yielders) {
		WorkerThreadPool::get_singleton()->notify_yield_over(yielder);
	}
	return true;
}

void ResourceLoader::ThreadLoadTask::store_outcome(const Attempt &in_attempt, LoadLock &in_lock) {
	// A task runs twice when a deadlock had to be broken. Note what an earlier run left.
	const bool other_run_finished = finished_load;
	if (resource.is_valid()) {
		finished_load = true;
	}
	resource = in_attempt.loaded;
	progress = 1.0f;
	error = in_attempt.error;

	if (resource.is_valid()) {
		// Nobody writes the task from here on. Setting the resource up may load others.
		in_lock.temp_unlock();
		settle_resource(in_attempt, other_run_finished);
		in_lock.temp_relock();
	} else if (!skips_cache(cache_mode)) {
		adopt_cached_resource(in_lock);
	}
}

void ResourceLoader::ThreadLoadTask::settle_resource(const Attempt &in_attempt, bool in_other_run_finished) {
	if (skips_cache(cache_mode)) {
		resource->set_path_cache(local_path);
	} else {
		cache_resource(in_other_run_finished);
	}
	if (in_attempt.translated) {
		resource->set_as_translation_remapped(true);
	}
#ifdef TOOLS_ENABLED
	resource->set_edited(false);
	if (timestamp_on_load) {
		resource->set_last_modified_time(FileAccess::get_modified_time(in_attempt.path));
	}
#endif
	if (_loaded_callback) {
		_loaded_callback(resource, local_path);
	}
}

// Registers the resource in the cache, or swaps it for the one already registered.
void ResourceLoader::ThreadLoadTask::cache_resource(bool in_other_run_finished) {
	ResourceCache::lock.lock(); // The check and the registration have to be atomic.
	Ref<Resource> cached = ResourceCache::get_ref(local_path);
	// The other run registers its instance after unlocking, so wait for it.
	while (in_other_run_finished && cached.is_null()) {
		ResourceCache::lock.unlock();
		OS::get_singleton()->delay_usec(1000);
		ResourceCache::lock.lock();
		cached = ResourceCache::get_ref(local_path);
	}
	if (cached.is_null()) {
		resource->set_path(local_path);
	}
	const bool keep_cached = cached.is_valid() && cached != resource;
	ResourceCache::lock.unlock();

	if (keep_cached) {
		// A replacing load, or two loads that raced. Either way the registered instance stays.
		if (cache_mode == CACHE_MODE_REPLACE || cache_mode == CACHE_MODE_REPLACE_DEEP) {
			cached->copy_from(resource);
		}
		resource = cached;
	}
}

// Hands out what the cache holds after a failed read. The error still marks the task failed.
void ResourceLoader::ThreadLoadTask::adopt_cached_resource(LoadLock &in_lock) {
	const Ref<Resource> cached = ResourceCache::get_ref(local_path);
	if (cached.is_null()) {
		return;
	}
	resource = cached;
	status = THREAD_LOAD_LOADED;
	progress = 1.0f;

	in_lock.temp_unlock();
	if (_loaded_callback) {
		_loaded_callback(resource, local_path);
	}
	in_lock.temp_relock();
}

void ResourceLoader::ThreadLoadTask::release_waiters() {
	if (cond_var && need_wait) {
		cond_var->notify_all();
	}
	need_wait = false;
}

// Several threads can reach one task: its pool task and threads that restarted it to await it.
ResourceLoader::ThreadLoadTask::Wait ResourceLoader::ThreadLoadTask::wait_for_owner(int in_thread) {
	WaitStep step;
	do {
		step = plan_wait(in_thread);
		if (step.yield) {
			step.status = yield_to_dependency();
		} else if (step.keep_waiting) {
			// Progress is being made, or the thread blocks later and can yield then.
			OS::get_singleton()->delay_usec(1000);
		}
	} while (step.keep_waiting && step.status == THREAD_LOAD_IN_PROGRESS && !cleaning_tasks);

	if (cleaning_tasks) {
		return Wait::SHUTTING_DOWN;
	}
	return step.status != THREAD_LOAD_IN_PROGRESS ? Wait::FINISHED : Wait::TAKEN_OVER;
}

// Looks at the task under the lock and decides what this thread does next. Breaks a deadlock if
// that falls to this thread.
ResourceLoader::ThreadLoadTask::WaitStep ResourceLoader::ThreadLoadTask::plan_wait(int in_thread) {
	MutexLock thread_load_lock(thread_load_mutex);

	const bool blocked = thread_waiting_on.has(thread_index);
	WaitChain chain;
	if (blocked && in_thread != -1) {
		chain = follow_waits(in_thread);
	}

	WaitStep step;
	step.status = status;
	step.keep_waiting = status == THREAD_LOAD_IN_PROGRESS;

	// Only the lowest thread of a cycle takes over, or the file would be read twice at once.
	if (step.keep_waiting && chain.cycle && chain.is_lowest(in_thread)) {
		print_verbose(vformat("CYCLE: Stealing on thread %d for resource '%s' originally on thread %d", in_thread, local_path, chain.last->thread_index));
		thread_index = in_thread;
		thread_waiting_on.erase(in_thread);
		step.keep_waiting = false;
	}

	step.yield = blocked && step.keep_waiting && chain.last && in_thread != -1;
	if (step.yield) {
		// The task this thread is running, not the one it waits for.
		yielders.push_back(WorkerThreadPool::get_singleton()->get_caller_task_id());
	}
	return step;
}

ResourceLoader::ThreadLoadTask::WaitChain ResourceLoader::ThreadLoadTask::follow_waits(int in_thread) const {
	WaitChain chain;
	int current = thread_index;
	while (const String *waited_path = thread_waiting_on.getptr(current)) {
		const ThreadLoadTask *blocker = find_waited_task(*waited_path);
		chain.last = blocker;
		if (!blocker) {
			break;
		}
		const int next = blocker->thread_index;
		chain.links.push_back(current);

		// Back to this thread, or round a loop further along.
		if (next == in_thread || chain.links.has(next)) {
			chain.cycle = true;
			break;
		}
		if (chain.links.size() > thread_load_tasks.size()) {
			PRINT_ERROR(vformat("chain.size() > thread_load_tasks.size() for '%s' on thread %d", local_path, in_thread));
			chain.cycle = true;
			break;
		}
		current = next;
	}
	return chain;
}

// A thread may wait on the remapped path of a task listed under the original one, or the reverse.
const ResourceLoader::ThreadLoadTask *ResourceLoader::ThreadLoadTask::find_waited_task(const String &in_path) {
	const ThreadLoadTask *task = thread_load_tasks.getptr(in_path);
	return task ? task : thread_load_tasks.getptr(_path_remap(in_path));
}

ResourceLoader::ThreadLoadStatus ResourceLoader::ThreadLoadTask::yield_to_dependency() const {
	{
		// Yielding gives the pool this thread for whatever is blocking the chain.
		const NestingPause pause;
		WorkerThreadPool::get_singleton()->yield();
	}
	MutexLock thread_load_lock(thread_load_mutex);
	yielders.erase(WorkerThreadPool::get_singleton()->get_caller_task_id());
	return status;
}

bool ResourceLoader::ThreadLoadTask::runs_on_this_thread() const {
	ASSERT_IN_DEV_BUILD((task_id == 0) != (thread_id == 0));
	return (task_id != 0 && task_id == WorkerThreadPool::get_singleton()->get_caller_task_id()) ||
			(thread_id != 0 && thread_id == Thread::get_caller_id());
}

void ResourceLoader::ThreadLoadTask::await_completion(LoadLock &in_lock, const LoadToken &in_token) {
	if (task_id != 0) {
		await_in_pool(in_lock);
	} else if (need_wait) {
		await_on_condition(in_lock, in_token);
	}
}

void ResourceLoader::ThreadLoadTask::await_in_pool(LoadLock &in_lock) {
	in_lock.temp_unlock();
	// The pool does not let a task wait for an older one. Running it here is safe instead,
	// because run() detects and breaks deadlocks.
	load_token->reference();
	run();
	in_lock.temp_relock();

	awaited = true;
	// Nested loads share the pool task, so it counts as awaited for them too.
	for (KeyValue<String, ThreadLoadTask> &entry : thread_load_tasks) {
		if (entry.value.task_id == task_id) {
			entry.value.awaited = true;
		}
	}
	ASSERT_IN_DEV_BUILD(status == THREAD_LOAD_FAILED || status == THREAD_LOAD_LOADED);
}

// Threads outside the pool sleep until the loading thread wakes them.
void ResourceLoader::ThreadLoadTask::await_on_condition(LoadLock &in_lock, const LoadToken &in_token) {
	if (!cond_var) {
		cond_var = heap_new(ConditionVariable);
	}
	awaiters_count++;
	do {
		cond_var->wait(in_lock);
		ASSERT_IN_DEV_BUILD(thread_load_tasks.has(in_token.local_path) && in_token.get_reference_count());
	} while (need_wait);

	// The last one out frees it.
	if (--awaiters_count == 0) {
		heap_delete(cond_var);
		cond_var = nullptr;
	}
	ASSERT_IN_DEV_BUILD(status == THREAD_LOAD_FAILED || status == THREAD_LOAD_LOADED);
}

// The load may need the main thread to move on, so do its jobs while waiting.
void ResourceLoader::ThreadLoadTask::pump_main_thread(LoadLock &in_lock) const {
	while (status == THREAD_LOAD_IN_PROGRESS) {
		in_lock.temp_unlock();
		const bool cannot_help = !_ensure_load_progress();
		OS::get_singleton()->delay_usec(1000);
		if (MessageQueue::get_singleton()) {
			MessageQueue::get_singleton()->flush();
		}
		in_lock.temp_relock();
		if (cannot_help) {
			break;
		}
	}
}

// Signals can only be connected on the main thread. A nested load passes its connections up,
// and the outermost one makes them.
void ResourceLoader::ThreadLoadTask::hand_over_connections(LoadLock &in_lock) {
	if (parent_task) {
		pass_connections_to_parent();
		return;
	}
	in_lock.temp_unlock();
	if (Thread::is_main_thread()) {
		connect_now();
	} else {
		connect_on_main_thread();
	}
	in_lock.temp_relock();
}

void ResourceLoader::ThreadLoadTask::pass_connections_to_parent() {
	if (connections_propagated) {
		return;
	}
	ASSERT_IN_DEV_BUILD(parent_task != this);
	for (const ResourceChangedConnection &connection : resource_changed_connections) {
		parent_task->resource_changed_connections.push_back(connection);
	}
	connections_propagated = true;
}

void ResourceLoader::ThreadLoadTask::connect_now() const {
	for (const ResourceChangedConnection &connection : resource_changed_connections) {
		if (connection.callable.is_valid()) {
			connection.source->connect_changed(connection.callable, connection.flags);
		}
	}
}

void ResourceLoader::ThreadLoadTask::connect_on_main_thread() const {
	if (resource_changed_connections.is_empty()) {
		return;
	}
	for (const ResourceChangedConnection &connection : resource_changed_connections) {
		if (connection.callable.is_valid()) {
			MessageQueue::get_main_singleton()->push_callable(member_callable(connection.source, &Resource::connect_changed).bind(connection.callable, connection.flags));
		}
	}
	// The main thread is blocked during the first import, so waiting for it would hang.
	if (!import_thread) {
		ScriptApi::Semaphore done;
		MessageQueue::get_main_singleton()->push_callable(member_callable(&done, &ScriptApi::Semaphore::post).bind(1));
		done.wait();
	}
}

// Returns whether the main thread already asked about this task during this frame.
bool ResourceLoader::ThreadLoadTask::note_main_thread_poll() {
	if (!Thread::is_main_thread() || status != THREAD_LOAD_IN_PROGRESS) {
		return false;
	}
	const uint64_t frame = Engine::get_singleton()->get_process_frames();
	const bool asked_before = frame == last_progress_check_main_thread_frame;
	last_progress_check_main_thread_frame = frame;
	return asked_before;
}

// Half from this file and half from the ones it loads. The figure never goes back.
float ResourceLoader::ThreadLoadTask::report_progress() {
	// Whatever loads while another load is on the stack counts as its dependency, so there can
	// be cycles here that the resources themselves do not have.
	if (in_progress_check) {
		return max_reported_progress;
	}
	in_progress_check = true;

	float current = progress;
	if (!sub_tasks.is_empty()) {
		float total = 0.0f;
		for (const String &path : sub_tasks) {
			total += _dependency_get_progress(path);
		}
		current = total / float(sub_tasks.size()) * 0.5f + progress * 0.5f;
	}

	max_reported_progress = MAX(max_reported_progress, current);
	in_progress_check = false;
	return max_reported_progress;
}

int ResourceLoader::ThreadLoadTask::find_connection(const Resource *in_source, const Callable &in_callable) const {
	for (uint32_t i = 0; i < resource_changed_connections.size(); ++i) {
		const ResourceChangedConnection &connection = resource_changed_connections[i];
		if (unlikely(connection.source == in_source && connection.callable == in_callable)) {
			return i;
		}
	}
	return -1;
}

void ResourceLoader::_run_load_task(void *in_userdata) {
	static_cast<ThreadLoadTask *>(in_userdata)->run();
}

void ResourceLoader::LoadToken::clear() {
	WorkerThreadPool::TaskID orphan = 0;
	{
		MutexLock thread_load_lock(thread_load_mutex);
		// A user request keeps its token alive until the result is collected.
		ASSERT_IN_DEV_BUILD(user_rc == 0 && user_path.is_empty());

		if (!local_path.is_empty()) {
			orphan = _drop_task();
			local_path.clear(); // Marks the token as cleared, so calling again does nothing.
		}
	}

	if (orphan) {
		// Waited for outside the lock, once the bookkeeping is consistent.
		const NestingPause pause;
		WorkerThreadPool::get_singleton()->wait_for_task_completion(orphan);
	}
}

// Forgets the task of this token. Returns a pool task that now has to be waited for, or 0.
WorkerThreadPool::TaskID ResourceLoader::LoadToken::_drop_task() {
	if (task_if_unregistered) {
		heap_delete(task_if_unregistered);
		task_if_unregistered = nullptr;
		return 0;
	}

	ASSERT_IN_DEV_BUILD(thread_load_tasks.has(local_path));
	const ThreadLoadTask &task = thread_load_tasks[local_path];
	// A token lives at least as long as its task runs, so the task cannot still be running.
	ASSERT_IN_DEV_BUILD(task.status == THREAD_LOAD_FAILED || task.status == THREAD_LOAD_LOADED);
	const WorkerThreadPool::TaskID pool_task = task.awaited ? 0 : task.task_id;
	thread_load_tasks.erase(local_path);
	if (!pool_task) {
		return 0;
	}

	for (const KeyValue<String, ThreadLoadTask> &entry : thread_load_tasks) {
		if (entry.value.task_id == pool_task) {
			return 0; // Nested loads share the pool task. The last of them waits.
		}
	}
	return pool_task;
}

ResourceLoader::LoadToken::~LoadToken() {
	clear();
}

Ref<Resource> ResourceLoader::load(const String &in_path, const String &in_type_hint, CacheMode in_cache_mode, Error *out_error_arg) {
	_store_error(out_error_arg, OK);

	// Inside a pool task the load gets a task of its own. That way pool loads are always started
	// by the engine, which keeps waiting and cycle detection simple.
	const bool in_pool_task = WorkerThreadPool::get_singleton()->get_caller_task_id() != WorkerThreadPool::INVALID_TASK_ID;
	const Ref<LoadToken> token = _load_start(in_path, in_type_hint, in_pool_task ? LOAD_THREAD_SPAWN_SINGLE : LOAD_THREAD_FROM_CURRENT, in_cache_mode);
	if (token.is_null()) {
		_store_error(out_error_arg, FAILED);
		return Ref<Resource>();
	}
	return _load_complete(*token.ptr(), out_error_arg);
}

Error ResourceLoader::load_threaded_request(const String &in_path, const String &in_type_hint, bool in_use_sub_threads, CacheMode in_cache_mode) {
	const LoadThreadMode mode = in_use_sub_threads ? LOAD_THREAD_DISTRIBUTE : LOAD_THREAD_SPAWN_SINGLE;
	return _load_start(in_path, in_type_hint, mode, in_cache_mode, true).is_valid() ? OK : FAILED;
}

Ref<ResourceLoader::LoadToken> ResourceLoader::_load_start(const String &in_path, const String &in_type_hint, LoadThreadMode in_thread_mode, CacheMode in_cache_mode, bool in_for_user) {
	const String local_path = _validate_local_path(in_path);
	RETURN_VALUE_IF(local_path.is_empty(), Ref<ResourceLoader::LoadToken>());

	Ref<LoadToken> token;
	ThreadLoadTask *task = nullptr;
	{
		MutexLock thread_load_lock(thread_load_mutex);

		token = _join_load(in_path, local_path, in_cache_mode, in_for_user);
		if (token.is_valid()) {
			return token;
		}
		token.instantiate();
		token->local_path = local_path;
		if (in_for_user) {
			_setup_user_token(token.ptr(), in_path);
		}

		task = _register_task(*token.ptr(), in_type_hint, in_thread_mode, in_cache_mode);
		if (!task) {
			return token;
		}
		task->dispatch(in_thread_mode);
	}

	if (in_thread_mode == LOAD_THREAD_FROM_CURRENT) {
		task->run();
	}
	return token;
}

// Attaches the caller to a load that is already known. Returns nothing if a new one is needed.
Ref<ResourceLoader::LoadToken> ResourceLoader::_join_load(const String &in_path, const String &in_local_path, CacheMode in_cache_mode, bool in_for_user) {
	if (in_for_user) {
		LoadToken *const *requested = user_load_tokens.getptr(in_path);
		if (requested) {
			print_verbose("load_threaded_request(): Another threaded load for resource path '" + in_path + "' has been initiated. Not an error.");
			(*requested)->user_rc++;
			return Ref<LoadToken>(*requested);
		}
	}

	if (skips_cache(in_cache_mode) || !thread_load_tasks.has(in_local_path)) {
		return Ref<LoadToken>();
	}
	const Ref<LoadToken> token(thread_load_tasks[in_local_path].load_token);
	if (token.is_null()) {
		// Another thread dropped the last reference. Clear the token now to free the path.
		thread_load_tasks[in_local_path].load_token->clear();
	} else if (in_for_user) {
		_setup_user_token(token.ptr(), in_path);
	}
	return token;
}

void ResourceLoader::_setup_user_token(LoadToken *in_token, const String &in_path) {
	in_token->user_path = in_path;
	in_token->reference(); // Held until every user request has been collected.
	in_token->user_rc = 1;
	user_load_tokens[in_path] = in_token;
	print_lt("REQUEST: user load tokens: " + itos(user_load_tokens.size()));
}

// Lists a task for the token. Returns null when the cache served the request and nothing runs.
ResourceLoader::ThreadLoadTask *ResourceLoader::_register_task(LoadToken &in_load_token, const String &in_type_hint, LoadThreadMode in_thread_mode, CacheMode in_cache_mode) {
	ThreadLoadTask task;
	task.load_token = &in_load_token;
	task.local_path = in_load_token.local_path;
	task.type_hint = in_type_hint;
	task.cache_mode = in_cache_mode;
	task.use_sub_threads = in_thread_mode == LOAD_THREAD_DISTRIBUTE;

	if (in_cache_mode == CACHE_MODE_REUSE) {
		const Ref<Resource> cached = ResourceCache::get_ref(task.local_path);
		if (cached.is_valid()) {
			task.resource = cached;
			task.status = THREAD_LOAD_LOADED;
			task.progress = 1.0f;
			ASSERT_IN_DEV_BUILD(!thread_load_tasks.has(task.local_path));
			thread_load_tasks[task.local_path] = task;
			return nullptr;
		}
	}

	if (curr_load_task) {
		task.parent_task = curr_load_task;
		curr_load_task->sub_tasks.insert(task.local_path);
	}

	// A load that skips the cache cannot be listed beside one in flight for the same path.
	if (skips_cache(in_cache_mode) && thread_load_tasks.has(task.local_path)) {
		in_load_token.task_if_unregistered = heap_new(ThreadLoadTask(task));
		return in_load_token.task_if_unregistered;
	}
	ASSERT_IN_DEV_BUILD(!thread_load_tasks.has(task.local_path));
	return &thread_load_tasks.insert(task.local_path, task)->value;
}

float ResourceLoader::_dependency_get_progress(const String &in_path) {
	ThreadLoadTask *task = thread_load_tasks.getptr(in_path);
	return task ? task->report_progress() : 1.0f; // A task that is gone has finished.
}

ResourceLoader::ThreadLoadStatus ResourceLoader::load_threaded_get_status(const String &in_path, float *out_progress) {
	bool polling = false;
	ThreadLoadStatus status = THREAD_LOAD_IN_PROGRESS;
	{
		MutexLock thread_load_lock(thread_load_mutex);

		LoadToken *const *token = user_load_tokens.getptr(in_path);
		if (!token) {
			print_verbose("load_threaded_get_status(): No threaded load for resource path '" + in_path + "' has been initiated or its result has already been collected.");
			return THREAD_LOAD_INVALID_RESOURCE;
		}

		const String local_path = _validate_local_path(in_path);
		ThreadLoadTask *task = (*token)->task_if_unregistered;
		if (!task) {
			RETURN_VALUE_IF_MSG(!thread_load_tasks.has(local_path), THREAD_LOAD_INVALID_RESOURCE, "Bug in ResourceLoader logic, please report.");
			task = &thread_load_tasks[local_path];
		}

		status = task->status;
		if (out_progress) {
			*out_progress = _dependency_get_progress(local_path);
		}
		polling = task->note_main_thread_poll();
	}

	// A script polling in a loop on the main thread would otherwise never let a frame pass.
	if (polling) {
		_ensure_load_progress();
	}
	return status;
}

Ref<Resource> ResourceLoader::load_threaded_get(const String &in_path, Error *out_error_arg) {
	_store_error(out_error_arg, OK);

	Ref<Resource> res;
	{
		MutexLock thread_load_lock(thread_load_mutex);

		LoadToken *const *requested = user_load_tokens.getptr(in_path);
		if (!requested) {
			print_verbose("load_threaded_get(): No threaded load for resource path '" + in_path + "' has been initiated or its result has already been collected.");
			_store_error(out_error_arg, ERR_INVALID_PARAMETER);
			return Ref<Resource>();
		}
		LoadToken *token = *requested;
		ASSERT_IN_DEV_BUILD(token->user_rc >= 1);

		// The main thread may ask before the load is reported done.
		if (Thread::is_main_thread() && !token->local_path.is_empty()) {
			const ThreadLoadTask *task = token->task_if_unregistered ? token->task_if_unregistered : thread_load_tasks.getptr(token->local_path);
			if (!task) {
				print_error("Bug in ResourceLoader logic, please report.");
				_store_error(out_error_arg, ERR_BUG);
				return Ref<Resource>();
			}
			task->pump_main_thread(thread_load_lock);
		}

		res = _load_complete_inner(*token, out_error_arg, thread_load_lock);

		if (--token->user_rc == 0) {
			token->user_path.clear();
			user_load_tokens.erase(in_path);
			release_token(token);
		}
	}

	print_lt("GET: user load tokens: " + itos(user_load_tokens.size()));
	return res;
}

Ref<Resource> ResourceLoader::_load_complete(LoadToken &in_load_token, Error *out_error_arg) {
	MutexLock thread_load_lock(thread_load_mutex);
	return _load_complete_inner(in_load_token, out_error_arg, thread_load_lock);
}

Ref<Resource> ResourceLoader::_load_complete_inner(LoadToken &in_load_token, Error *out_error_arg, LoadLock &in_thread_load_lock) {
	_store_error(out_error_arg, OK);

	ThreadLoadTask *task = in_load_token.task_if_unregistered;
	if (!task) {
		if (!thread_load_tasks.has(in_load_token.local_path)) {
			_store_error(out_error_arg, ERR_BUG);
			RETURN_VALUE_AFTER_ERROR_MSG(Ref<Resource>(), "Bug in ResourceLoader logic, please report.");
		}
		task = &thread_load_tasks[in_load_token.local_path];
	}

	// An unlisted task can still be running in the pool, so it is waited for as well.
	if (task->status == THREAD_LOAD_IN_PROGRESS) {
		if (task->runs_on_this_thread()) {
			// The thread that has to finish the load is asking for it, which is a cycle.
			_store_error(out_error_arg, ERR_BUSY);
			return Ref<Resource>();
		}
		task->await_completion(in_thread_load_lock, in_load_token);
	}

	if (cleaning_tasks) {
		task->resource = Ref<Resource>();
		task->error = FAILED;
	}

	const Ref<Resource> resource = task->resource;
	_store_error(out_error_arg, task->error);
	if (resource.is_valid()) {
		task->hand_over_connections(in_thread_load_lock);
	}
	return resource;
}

bool ResourceLoader::_ensure_load_progress() {
	// Only a renderer on the main thread needs that thread to move before a load can.
	const bool renders_here = !OS::get_singleton()->is_separate_thread_rendering_enabled();
	if (renders_here) {
		RenderingSystem::get_singleton()->sync();
	}
	return renders_here;
}

void ResourceLoader::resource_changed_connect(Resource *in_source, const Callable &in_callable, uint32_t in_flags_arg) {
	print_lt(vformat("%d\t%ud:%s\t" FUNCTION_STR "\t%d", Thread::get_caller_id(), in_source->get_instance_id(), in_source->get_class(), in_callable.get_object_id()));

	MutexLock lock(thread_load_mutex);
	if (curr_load_task->find_connection(in_source, in_callable) >= 0) {
		return;
	}
	curr_load_task->resource_changed_connections.push_back({ in_source, in_callable, in_flags_arg });
	curr_load_task->resource_dependencies.push_back(in_source);
}

void ResourceLoader::resource_changed_disconnect(Resource *in_source, const Callable &in_callable) {
	print_lt(vformat("%d\t%ud:%s\t" FUNCTION_STR "t%d", Thread::get_caller_id(), in_source->get_instance_id(), in_source->get_class(), in_callable.get_object_id()));

	MutexLock lock(thread_load_mutex);
	const int index = curr_load_task->find_connection(in_source, in_callable);
	if (index < 0) {
		return;
	}
	curr_load_task->resource_dependencies.erase(in_source);
	curr_load_task->resource_changed_connections.remove_at_unordered(index);
}

void ResourceLoader::resource_changed_emit(Resource *in_source) {
	print_lt(vformat("%d\t%ud:%s\t" FUNCTION_STR, Thread::get_caller_id(), in_source->get_instance_id(), in_source->get_class()));

	MutexLock lock(thread_load_mutex);
	for (const ThreadLoadTask::ResourceChangedConnection &connection : curr_load_task->resource_changed_connections) {
		if (unlikely(connection.source == in_source)) {
			connection.callable.call();
		}
	}
}

void ResourceLoader::set_is_import_thread(bool in_import_thread) {
	import_thread = in_import_thread;
}

bool ResourceLoader::is_cleaning_tasks() {
	MutexLock lock(thread_load_mutex);
	return cleaning_tasks;
}

// Stops every load as fast as it can without deadlocking or leaking.
void ResourceLoader::clear_thread_load_tasks() {
	MutexLock thread_load_lock(thread_load_mutex);
	cleaning_tasks = true;

	while (_wake_running_tasks()) {
		thread_load_lock.temp_unlock();
		if (MessageQueue::get_singleton()) {
			MessageQueue::get_singleton()->flush();
		}
		OS::get_singleton()->delay_usec(1000);
		thread_load_lock.temp_relock();
	}

	_forget_user_tokens();
	thread_load_tasks.clear();
	thread_waiting_on.clear(); // Yielders are empty by now.
	cleaning_tasks = false;
}

// Wakes whoever waits on a task still running. Returns whether there was one.
bool ResourceLoader::_wake_running_tasks() {
	for (const int yielder : yielders) {
		WorkerThreadPool::get_singleton()->notify_yield_over(yielder);
	}

	bool any_running = false;
	for (KeyValue<String, ThreadLoadTask> &entry : thread_load_tasks) {
		if (entry.value.status == THREAD_LOAD_IN_PROGRESS) {
			entry.value.release_waiters();
			any_running = true;
		}
	}
	return any_running;
}

void ResourceLoader::_forget_user_tokens() {
	for (const KeyValue<String, LoadToken *> &entry : user_load_tokens) {
		LoadToken *token = entry.value;
		ASSERT_IN_DEV_BUILD(token->user_rc > 0 && !token->user_path.is_empty());
		token->user_path.clear();
		token->user_rc = 0;
		token->unreference();
	}
	user_load_tokens.clear();
}
