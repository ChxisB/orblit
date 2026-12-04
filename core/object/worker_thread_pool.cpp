/**************************************************************************/
/*  worker_thread_pool.cpp                                                */

#include "worker_thread_pool.h"

#include "core/object/class_registry.h"
#include "core/object/message_queue.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/os/safe_binary_mutex.h"
#include "core/os/thread_safe.h"

WorkerThreadPool::Task *const WorkerThreadPool::ThreadData::YIELDING = (Task *)1;

HashMap<StringName, WorkerThreadPool *> WorkerThreadPool::named_pools;

void WorkerThreadPool::Task::free_template_userdata() {
	RETURN_IF_NULL(template_userdata);
	RETURN_IF_NULL(native_func_userdata);
	BaseTemplateUserdata *btu = (BaseTemplateUserdata *)native_func_userdata;
	heap_delete(btu);
}

WorkerThreadPool *WorkerThreadPool::singleton = nullptr;

#ifdef THREADS_ENABLED
thread_local WorkerThreadPool::UnlockableLocks WorkerThreadPool::unlockable_locks[MAX_UNLOCKABLE_LOCKS];
#endif

void WorkerThreadPool::_process_task(Task *in_task) {
#ifdef THREADS_ENABLED
	int pool_thread_index = thread_ids[Thread::get_caller_id()];
	ThreadData &curr_thread = threads[pool_thread_index];
	Task *prev_task = nullptr; // In case this is recursively called.

	bool safe_for_nodes_backup = is_current_thread_safe_for_nodes();
	CallQueue *call_queue_backup = MessageQueue::get_singleton() != MessageQueue::get_main_singleton() ? MessageQueue::get_singleton() : nullptr;

	{
		// Tasks must start with these at default values. They are free to set-and-forget otherwise.
		set_current_thread_safe_for_nodes(false);
		MessageQueue::set_thread_singleton_override(nullptr);

		// Since the WorkerThreadPool is started before the script server,
		// its pre-created threads can't have ScriptSystem::thread_enter() called on them early.
		// Therefore, we do it late at the first opportunity, so in case the task
		// about to be run uses scripting, guarantees are held.
		ScriptSystem::thread_enter();

		task_mutex.lock();
		in_task->pool_thread_index = pool_thread_index;
		prev_task = curr_thread.current_task;
		curr_thread.current_task = in_task;
		curr_thread.has_pump_task = in_task->is_pump_task;
		if (in_task->pending_notify_yield_over) {
			curr_thread.yield_is_over = true;
		}
		task_mutex.unlock();
	}
#endif

#ifdef THREADS_ENABLED
	bool low_priority = in_task->low_priority;
#endif

	if (in_task->group) {
		// Handling a group
		bool do_post = false;

		while (true) {
			uint32_t work_index = in_task->group->index.postincrement();

			if (work_index >= in_task->group->max) {
				break;
			}
			if (in_task->native_group_func) {
				in_task->native_group_func(in_task->native_func_userdata, work_index);
			} else if (in_task->template_userdata) {
				in_task->template_userdata->callback_indexed(work_index);
			} else {
				in_task->callable.call(work_index);
			}

			// This is the only way to ensure posting is done when all tasks are really complete.
			uint32_t completed_amount = in_task->group->completed_index.increment();

			if (completed_amount == in_task->group->max) {
				do_post = true;
			}
		}

		if (do_post && in_task->template_userdata) {
			heap_delete(in_task->template_userdata); // This is no longer needed at this point, so get rid of it.
		}

		if (do_post) {
			in_task->group->done_semaphore.post();
			in_task->group->completed.set_to(true);
		}
		uint32_t max_users = in_task->group->tasks_used + 1; // Add 1 because the thread waiting for it is also user. Read before to avoid another thread freeing task after increment.
		uint32_t finished_users = in_task->group->finished.increment();

		if (finished_users == max_users) {
			// Get rid of the group, because nobody else is using it.
			MutexLock task_lock(task_mutex);
			group_allocator.free(in_task->group);
		}

		// For groups, tasks get rid of themselves.

		task_mutex.lock();
		task_allocator.free(in_task);
	} else {
		if (in_task->native_func) {
			in_task->native_func(in_task->native_func_userdata);
		} else if (in_task->template_userdata) {
			in_task->template_userdata->callback();
			heap_delete(in_task->template_userdata);
		} else {
			in_task->callable.call();
		}

		task_mutex.lock();
		in_task->completed = true;
		in_task->pool_thread_index = -1;
		if (in_task->waiting_user) {
			in_task->done_semaphore.post(in_task->waiting_user);
		}
		// Let awaiters know.
		for (uint32_t i = 0; i < threads.size(); i++) {
			if (threads[i].awaited_task == in_task) {
				threads[i].cond_var.notify_one();
				threads[i].signaled = true;
			}
		}
	}

#ifdef THREADS_ENABLED
	{
		curr_thread.current_task = prev_task;
		if (low_priority) {
			low_priority_threads_used--;

			if (_try_promote_low_priority_task()) {
				if (prev_task) { // Otherwise, this thread will catch it.
					_notify_threads(&curr_thread, 1, 0);
				}
			}
		}

		task_mutex.unlock();
	}

	set_current_thread_safe_for_nodes(safe_for_nodes_backup);
	MessageQueue::set_thread_singleton_override(call_queue_backup);
#endif
}

void WorkerThreadPool::_thread_function(void *in_user) {
	ThreadData *thread_data = (ThreadData *)in_user;
	Thread::set_name(vformat("WorkerThread %d", thread_data->index));

	while (true) {
		Task *task_to_process = nullptr;
		{
			// Create the lock outside the inner loop so it isn't needlessly unlocked and relocked
			//  when no task was found to process, and the loop is re-entered.
			MutexLock lock(thread_data->pool->task_mutex);

			while (true) {
				bool exit = thread_data->pool->_handle_runlevel(thread_data, lock);
				if (unlikely(exit)) {
					return;
				}

				thread_data->signaled = false;

				if (!thread_data->pool->task_queue.first()) {
					// There wasn't a task available yet.
					// Let's wait for the next notification, then recheck.
					thread_data->cond_var.wait(lock);
					continue;
				}

				// Got a task to process! Remove it from the queue, then break into the task handling section.
				task_to_process = thread_data->pool->task_queue.first()->self();
				thread_data->pool->task_queue.remove(thread_data->pool->task_queue.first());
				break;
			}
		}

		ASSERT_IN_DEV_BUILD(task_to_process);
		thread_data->pool->_process_task(task_to_process);
	}
}

void WorkerThreadPool::_post_tasks(Task **in_tasks, uint32_t in_count, bool in_high_priority, MutexLock<BinaryMutex> &in_lock, bool in_pump_task) {
	// Fall back to processing on the calling thread if there are no worker threads.
	// Separated into its own variable to make it easier to extend this logic
	// in custom builds.

	// Avoid calling pump tasks or low priority tasks from the calling thread.
	bool process_on_calling_thread = threads.is_empty() && !in_pump_task;
	if (process_on_calling_thread) {
		in_lock.temp_unlock();
		for (uint32_t i = 0; i < in_count; i++) {
			_process_task(in_tasks[i]);
		}
		in_lock.temp_relock();
		return;
	}

	while (runlevel == RUNLEVEL_EXIT_LANGUAGES) {
		control_cond_var.wait(in_lock);
	}

	uint32_t to_process = 0;
	uint32_t to_promote = 0;

	ThreadData *caller_pool_thread = thread_ids.has(Thread::get_caller_id()) ? &threads[thread_ids[Thread::get_caller_id()]] : nullptr;

	for (uint32_t i = 0; i < in_count; i++) {
		in_tasks[i]->low_priority = !in_high_priority;
		if (in_high_priority || low_priority_threads_used < max_low_priority_threads) {
			task_queue.add_last(&in_tasks[i]->task_elem);
			if (!in_high_priority) {
				low_priority_threads_used++;
			}
			to_process++;
		} else {
			// Too many threads using low priority, must go to queue.
			low_priority_task_queue.add_last(&in_tasks[i]->task_elem);
			to_promote++;
		}
	}

	_notify_threads(caller_pool_thread, to_process, to_promote);
}

void WorkerThreadPool::_notify_threads(const ThreadData *in_current_thread_data, uint32_t in_process_count, uint32_t in_promote_count) {
	uint32_t to_process = in_process_count;
	uint32_t to_promote = in_promote_count;

	// This is where which threads are awaken is decided according to the workload.
	// Threads that will anyway have a chance to check the situation and process/promote tasks
	// are excluded from being notified. Others will be tried anyway to try to distribute load.
	// The current thread, if is a pool thread, is also excluded depending on the promoting/processing
	// needs because it will anyway loop again. However, it will contribute to decreasing the count,
	// which helps reducing sync traffic.

	uint32_t thread_count = threads.size();

	// First round:
	// 1. For processing: notify threads that are not running tasks, to keep the stacks as shallow as possible.
	// 2. For promoting: since it's exclusive with processing, we fin threads able to promote low-prio tasks now.
	for (uint32_t i = 0;
			i < thread_count && (to_process || to_promote);
			i++, notify_index = (notify_index + 1) % thread_count) {
		ThreadData &th = threads[notify_index];

		if (th.signaled) {
			continue;
		}
		if (th.current_task) {
			// Good thread for promoting low-prio?
			if (to_promote && th.awaited_task && th.current_task->low_priority) {
				if (likely(&th != in_current_thread_data)) {
					th.cond_var.notify_one();
				}
				th.signaled = true;
				to_promote--;
			}
		} else {
			if (to_process) {
				if (likely(&th != in_current_thread_data)) {
					th.cond_var.notify_one();
				}
				th.signaled = true;
				to_process--;
			}
		}
	}

	// Second round:
	// For processing: if the first round wasn't enough, let's try now with threads processing tasks but currently awaiting.
	for (uint32_t i = 0;
			i < thread_count && to_process;
			i++, notify_index = (notify_index + 1) % thread_count) {
		ThreadData &th = threads[notify_index];

		if (th.signaled) {
			continue;
		}
		if (th.awaited_task) {
			if (likely(&th != in_current_thread_data)) {
				th.cond_var.notify_one();
			}
			th.signaled = true;
			to_process--;
		}
	}
}

bool WorkerThreadPool::_try_promote_low_priority_task() {
	if (low_priority_task_queue.first()) {
		Task *low_prio_task = low_priority_task_queue.first()->self();
		low_priority_task_queue.remove(low_priority_task_queue.first());
		task_queue.add_last(&low_prio_task->task_elem);
		low_priority_threads_used++;
		return true;
	} else {
		return false;
	}
}

WorkerThreadPool::TaskID WorkerThreadPool::add_native_task(void (*in_func_arg)(void *), void *in_userdata, bool in_high_priority, const String &in_description) {
	return _add_task(Callable(), in_func_arg, in_userdata, nullptr, in_high_priority, in_description);
}

WorkerThreadPool::TaskID WorkerThreadPool::_add_task(const Callable &in_callable, void (*in_func_arg)(void *), void *in_userdata, BaseTemplateUserdata *in_template_userdata, bool in_high_priority, const String &in_description, bool in_pump_task) {
	MutexLock<BinaryMutex> lock(task_mutex);

	// Get a free task
	Task *task = task_allocator.alloc();
	TaskID id = last_task++;
	task->self = id;
	task->callable = in_callable;
	task->native_func = in_func_arg;
	task->native_func_userdata = in_userdata;
	task->description = in_description;
	task->template_userdata = in_template_userdata;
	task->is_pump_task = in_pump_task;
	tasks.insert(id, task);

#ifdef THREADS_ENABLED
	if (in_pump_task) {
		pump_task_count++;
		int thread_count = get_thread_count();
		if (pump_task_count >= thread_count) {
			print_verbose(vformat("A greater number of dedicated threads were requested (%d) than threads available (%d). Please increase the number of available worker task threads. Recovering this session by spawning more worker task threads.", pump_task_count + 1, thread_count)); // +1 because we want to keep a Thread without any pump tasks free.

			// Re-sizing implies relocation, which is not supported for this array.
			CRASH_IF_MSG(thread_count + 1 > (int)threads.get_capacity(), "Reserve trick for worker thread pool failed. Crashing.");
			threads.resize_initialized(thread_count + 1);
			threads[thread_count].index = thread_count;
			threads[thread_count].pool = this;
			threads[thread_count].thread.start(&WorkerThreadPool::_thread_function, &threads[thread_count]);
			thread_ids.insert(threads[thread_count].thread.get_id(), thread_count);
		}
	}
#endif

	_post_tasks(&task, 1, in_high_priority, lock, in_pump_task);

	return id;
}

WorkerThreadPool::TaskID WorkerThreadPool::add_task(const Callable &in_action_arg, bool in_high_priority, const String &in_description, bool in_pump_task) {
	return _add_task(in_action_arg, nullptr, nullptr, nullptr, in_high_priority, in_description, in_pump_task);
}

WorkerThreadPool::TaskID WorkerThreadPool::add_task_bind(const Callable &in_action_arg, bool in_high_priority, const String &in_description) {
	return _add_task(in_action_arg, nullptr, nullptr, nullptr, in_high_priority, in_description, false);
}

bool WorkerThreadPool::is_task_completed(TaskID in_task_id) const {
	MutexLock task_lock(task_mutex);
	const Task *const *taskp = tasks.getptr(in_task_id);
	if (!taskp) {
		RETURN_VALUE_AFTER_ERROR_MSG(false, "Invalid Task ID"); // Invalid task
	}

	return (*taskp)->completed;
}

Error WorkerThreadPool::wait_for_task_completion(TaskID in_task_id) {
	task_mutex.lock();
	Task **taskp = tasks.getptr(in_task_id);
	if (!taskp) {
		task_mutex.unlock();
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_INVALID_PARAMETER, "Invalid Task ID"); // Invalid task
	}
	Task *task = *taskp;

	if (task->completed) {
		if (task->waiting_pool == 0 && task->waiting_user == 0) {
			tasks.erase(in_task_id);
			task_allocator.free(task);
		}
		task_mutex.unlock();
		return OK;
	}

	ThreadData *caller_pool_thread = thread_ids.has(Thread::get_caller_id()) ? &threads[thread_ids[Thread::get_caller_id()]] : nullptr;
	if (caller_pool_thread && in_task_id <= caller_pool_thread->current_task->self) {
		// Deadlock prevention:
		// When a pool thread wants to wait for an older task, the following situations can happen:
		// 1. Awaited task is deep in the stack of the awaiter.
		// 2. A group of awaiter threads end up depending on some tasks buried in the stack
		//    of their worker threads in such a way that progress can't be made.
		// Both would entail a deadlock. Some may be handled here in the WorkerThreadPool
		// with some extra logic and bookkeeping. However, there would still be unavoidable
		// cases of deadlock because of the way waiting threads process outstanding tasks.
		// Taking into account there's no feasible solution for every possible case
		// with the current design, we just simply reject attempts to await on older tasks,
		// with a specific error code that signals the situation so the caller can handle it.
		task_mutex.unlock();
		return ERR_BUSY;
	}

	if (caller_pool_thread) {
		task->waiting_pool++;
	} else {
		task->waiting_user++;
	}

	if (caller_pool_thread) {
		task_mutex.unlock();
		_wait_collaboratively(caller_pool_thread, task);
		task_mutex.lock();
		task->waiting_pool--;
		if (task->waiting_pool == 0 && task->waiting_user == 0) {
			tasks.erase(in_task_id);
			task_allocator.free(task);
		}
	} else {
		task_mutex.unlock();
		task->done_semaphore.wait();
		task_mutex.lock();
		task->waiting_user--;
		if (task->waiting_pool == 0 && task->waiting_user == 0) {
			tasks.erase(in_task_id);
			task_allocator.free(task);
		}
	}

	task_mutex.unlock();
	return OK;
}

void WorkerThreadPool::_lock_unlockable_mutexes() {
#ifdef THREADS_ENABLED
	for (uint32_t i = 0; i < MAX_UNLOCKABLE_LOCKS; i++) {
		if (unlockable_locks[i].ulock) {
			unlockable_locks[i].ulock->lock();
		}
	}
#endif
}

void WorkerThreadPool::_unlock_unlockable_mutexes() {
#ifdef THREADS_ENABLED
	for (uint32_t i = 0; i < MAX_UNLOCKABLE_LOCKS; i++) {
		if (unlockable_locks[i].ulock) {
			unlockable_locks[i].ulock->unlock();
		}
	}
#endif
}

void WorkerThreadPool::_wait_collaboratively(ThreadData *in_caller_pool_thread, Task *in_task) {
	// Keep processing tasks until the condition to stop waiting is met.

	while (true) {
		Task *task_to_process = nullptr;
		bool relock_unlockables = false;
		{
			MutexLock lock(task_mutex);

			bool was_signaled = in_caller_pool_thread->signaled;
			in_caller_pool_thread->signaled = false;

			bool exit = _handle_runlevel(in_caller_pool_thread, lock);
			if (unlikely(exit)) {
				break;
			}

			bool wait_is_over = false;
			if (unlikely(in_task == ThreadData::YIELDING)) {
				if (in_caller_pool_thread->yield_is_over) {
					in_caller_pool_thread->yield_is_over = false;
					wait_is_over = true;
				}
			} else {
				if (in_task->completed) {
					wait_is_over = true;
				}
			}

			if (wait_is_over) {
				if (was_signaled) {
					// This thread was awaken for some additional reason, but it's about to exit.
					// Let's find out what may be pending and forward the requests.
					uint32_t to_process = task_queue.first() ? 1 : 0;
					uint32_t to_promote = in_caller_pool_thread->current_task->low_priority && low_priority_task_queue.first() ? 1 : 0;
					if (to_process || to_promote) {
						// This thread must be left alone since it won't loop again.
						in_caller_pool_thread->signaled = true;
						_notify_threads(in_caller_pool_thread, to_process, to_promote);
					}
				}

				break;
			}

			if (in_caller_pool_thread->current_task->low_priority && low_priority_task_queue.first()) {
				if (_try_promote_low_priority_task()) {
					_notify_threads(in_caller_pool_thread, 1, 0);
				}
			}

			if (in_caller_pool_thread->pool->task_queue.first()) {
				task_to_process = task_queue.first()->self();
				if ((in_task == ThreadData::YIELDING || in_caller_pool_thread->has_pump_task == true) && task_to_process->is_pump_task) {
					task_to_process = nullptr;
					_notify_threads(in_caller_pool_thread, 1, 0);
				} else {
					task_queue.remove(task_queue.first());
				}
			}

			if (!task_to_process) {
				in_caller_pool_thread->awaited_task = in_task;

				if (this == singleton) {
					_unlock_unlockable_mutexes();
				}
				relock_unlockables = true;

				in_caller_pool_thread->cond_var.wait(lock);

				in_caller_pool_thread->awaited_task = nullptr;
			}
		}

		if (relock_unlockables && this == singleton) {
			_lock_unlockable_mutexes();
		}

		if (task_to_process) {
			_process_task(task_to_process);
		}
	}
}

void WorkerThreadPool::_switch_runlevel(Runlevel in_runlevel) {
	ASSERT_IN_DEV_BUILD(in_runlevel > runlevel);
	runlevel = in_runlevel;
	memset(&runlevel_data, 0, sizeof(runlevel_data));
	for (uint32_t i = 0; i < threads.size(); i++) {
		threads[i].cond_var.notify_one();
		threads[i].signaled = true;
	}
	control_cond_var.notify_all();
}

// Returns whether threads have to exit. This may perform the check about handling needed.
bool WorkerThreadPool::_handle_runlevel(ThreadData *in_thread_data, MutexLock<BinaryMutex> &in_lock) {
	bool exit = false;
	switch (runlevel) {
		case RUNLEVEL_NORMAL: {
		} break;
		case RUNLEVEL_PRE_EXIT_LANGUAGES: {
			if (!in_thread_data->pre_exited_languages) {
				if (!task_queue.first() && !low_priority_task_queue.first()) {
					in_thread_data->pre_exited_languages = true;
					runlevel_data.pre_exit_languages.num_idle_threads++;
					control_cond_var.notify_all();
				}
			}
		} break;
		case RUNLEVEL_EXIT_LANGUAGES: {
			if (!in_thread_data->exited_languages) {
				in_lock.temp_unlock();
				ScriptSystem::thread_exit();
				in_lock.temp_relock();
				in_thread_data->exited_languages = true;
				runlevel_data.exit_languages.num_exited_threads++;
				control_cond_var.notify_all();
			}
		} break;
		case RUNLEVEL_EXIT: {
			exit = true;
		} break;
	}
	return exit;
}

void WorkerThreadPool::yield() {
	int th_index = get_thread_index();
	RETURN_IF_MSG(th_index == -1, "This function can only be called from a worker thread.");
	_wait_collaboratively(&threads[th_index], ThreadData::YIELDING);

	task_mutex.lock();
	if (runlevel < RUNLEVEL_EXIT_LANGUAGES) {
		// If this long-lived task started before the scripting server was initialized,
		// now is a good time to have scripting languages ready for the current thread.
		// Otherwise, such a piece of setup won't happen unless another task has been
		// run during the collaborative wait.
		task_mutex.unlock();
		ScriptSystem::thread_enter();
	} else {
		task_mutex.unlock();
	}
}

void WorkerThreadPool::notify_yield_over(TaskID in_task_id) {
	MutexLock task_lock(task_mutex);
	Task **taskp = tasks.getptr(in_task_id);
	if (!taskp) {
		RETURN_AFTER_ERROR_MSG("Invalid Task ID.");
	}
	Task *task = *taskp;
	if (task->pool_thread_index == -1) { // Completed or not started yet.
		if (!task->completed) {
			// This avoids a race condition where a task is created and yield-over called before it's processed.
			task->pending_notify_yield_over = true;
		}
		return;
	}

	ThreadData &td = threads[task->pool_thread_index];
	td.yield_is_over = true;
	td.signaled = true;
	td.cond_var.notify_one();
}

WorkerThreadPool::GroupID WorkerThreadPool::_add_group_task(const Callable &in_callable, void (*in_func_arg)(void *, uint32_t), void *in_userdata, BaseTemplateUserdata *in_template_userdata, int in_elements, int in_tasks, bool in_high_priority, const String &in_description) {
	RETURN_VALUE_IF(in_elements < 0, INVALID_TASK_ID);
	if (in_tasks < 0) {
		in_tasks = MAX(1u, threads.size());
	}

	MutexLock<BinaryMutex> lock(task_mutex);

	Group *group = group_allocator.alloc();
	GroupID id = last_task++;
	group->max = in_elements;
	group->self = id;

	Task **tasks_posted = nullptr;
	if (in_elements == 0) {
		// Should really not call it with zero Elements, but at least it should work.
		group->completed.set_to(true);
		group->done_semaphore.post();
		group->tasks_used = 0;
		in_tasks = 0;
		heap_delete(in_template_userdata);

	} else {
		group->tasks_used = in_tasks;
		tasks_posted = (Task **)alloca(sizeof(Task *) * in_tasks);
		for (int i = 0; i < in_tasks; i++) {
			Task *task = task_allocator.alloc();
			task->native_group_func = in_func_arg;
			task->native_func_userdata = in_userdata;
			task->description = in_description;
			task->group = group;
			task->callable = in_callable;
			task->template_userdata = in_template_userdata;
			tasks_posted[i] = task;
			// No task ID is used.
		}
	}

	groups[id] = group;

	_post_tasks(tasks_posted, in_tasks, in_high_priority, lock, false);

	return id;
}

WorkerThreadPool::GroupID WorkerThreadPool::add_native_group_task(void (*in_func_arg)(void *, uint32_t), void *in_userdata, int in_elements, int in_tasks, bool in_high_priority, const String &in_description) {
	return _add_group_task(Callable(), in_func_arg, in_userdata, nullptr, in_elements, in_tasks, in_high_priority, in_description);
}

WorkerThreadPool::GroupID WorkerThreadPool::add_group_task(const Callable &in_action_arg, int in_elements, int in_tasks, bool in_high_priority, const String &in_description) {
	return _add_group_task(in_action_arg, nullptr, nullptr, nullptr, in_elements, in_tasks, in_high_priority, in_description);
}

uint32_t WorkerThreadPool::get_group_processed_element_count(GroupID in_group_arg) const {
	MutexLock task_lock(task_mutex);
	const Group *const *groupp = groups.getptr(in_group_arg);
	if (!groupp) {
		RETURN_VALUE_AFTER_ERROR_MSG(0, "Invalid Group ID");
	}
	return (*groupp)->completed_index.get();
}
bool WorkerThreadPool::is_group_task_completed(GroupID in_group_arg) const {
	MutexLock task_lock(task_mutex);
	const Group *const *groupp = groups.getptr(in_group_arg);
	if (!groupp) {
		RETURN_VALUE_AFTER_ERROR_MSG(false, "Invalid Group ID");
	}
	return (*groupp)->completed.is_set();
}

void WorkerThreadPool::wait_for_group_task_completion(GroupID in_group_arg) {
#ifdef THREADS_ENABLED
	task_mutex.lock();
	Group **groupp = groups.getptr(in_group_arg);
	task_mutex.unlock();
	if (!groupp) {
		RETURN_AFTER_ERROR_MSG("Invalid Group ID.");
	}

	{
		Group *group = *groupp;

		if (this == singleton) {
			_unlock_unlockable_mutexes();
		}
		group->done_semaphore.wait();
		if (this == singleton) {
			_lock_unlockable_mutexes();
		}

		uint32_t max_users = group->tasks_used + 1; // Add 1 because the thread waiting for it is also user. Read before to avoid another thread freeing task after increment.
		uint32_t finished_users = group->finished.increment(); // fetch happens before inc, so increment later.

		if (finished_users == max_users) {
			// All tasks using this group are gone (finished before the group), so clear the group too.
			MutexLock task_lock(task_mutex);
			group_allocator.free(group);
		}
	}

	MutexLock task_lock(task_mutex); // This mutex is needed when Physics 2D and/or 3D is selected to run on a separate thread.
	groups.erase(in_group_arg);
#endif
}

int WorkerThreadPool::get_thread_index() const {
	Thread::ID tid = Thread::get_caller_id();
	return thread_ids.has(tid) ? thread_ids[tid] : -1;
}

WorkerThreadPool::TaskID WorkerThreadPool::get_caller_task_id() const {
	int th_index = get_thread_index();
	if (th_index != -1 && threads[th_index].current_task) {
		return threads[th_index].current_task->self;
	} else {
		return INVALID_TASK_ID;
	}
}

WorkerThreadPool::GroupID WorkerThreadPool::get_caller_group_id() const {
	int th_index = get_thread_index();
	if (th_index != -1 && threads[th_index].current_task && threads[th_index].current_task->group) {
		return threads[th_index].current_task->group->self;
	} else {
		return INVALID_TASK_ID;
	}
}

#ifdef THREADS_ENABLED
uint32_t WorkerThreadPool::_thread_enter_unlock_allowance_zone(THREADING_NAMESPACE::unique_lock<THREADING_NAMESPACE::mutex> &in_ulock) {
	for (uint32_t i = 0; i < MAX_UNLOCKABLE_LOCKS; i++) {
		ASSERT_IN_DEV_BUILD((bool)unlockable_locks[i].ulock == (bool)unlockable_locks[i].rc);
		if (unlockable_locks[i].ulock == &in_ulock) {
			// Already registered in the current thread.
			unlockable_locks[i].rc++;
			return i;
		} else if (!unlockable_locks[i].ulock) {
			unlockable_locks[i].ulock = &in_ulock;
			unlockable_locks[i].rc = 1;
			return i;
		}
	}
	RETURN_VALUE_AFTER_ERROR_MSG(UINT32_MAX, "No more unlockable lock slots available. Engine bug.");
}

void WorkerThreadPool::thread_exit_unlock_allowance_zone(uint32_t in_zone_id) {
	ASSERT_IN_DEV_BUILD(unlockable_locks[in_zone_id].ulock && unlockable_locks[in_zone_id].rc);
	unlockable_locks[in_zone_id].rc--;
	if (unlockable_locks[in_zone_id].rc == 0) {
		unlockable_locks[in_zone_id].ulock = nullptr;
	}
}
#endif

void WorkerThreadPool::init(int in_thread_count, float in_low_priority_task_ratio) {
	RETURN_IF(threads.size() > 0);

	runlevel = RUNLEVEL_NORMAL;

	if (in_thread_count < 0) {
		in_thread_count = OS::get_singleton()->get_default_thread_pool_size();
	}

	max_low_priority_threads = CLAMP(in_thread_count * in_low_priority_task_ratio, 1, in_thread_count - 1);

	print_verbose(vformat("WorkerThreadPool: %d threads, %d max low-priority.", in_thread_count, max_low_priority_threads));

#ifdef THREADS_ENABLED
	// Reserve 5 threads in case we need separate threads for 1) 2D physics 2) 3D physics 3) rendering 4) GPU texture compression, 5) all other tasks.
	// We cannot safely increase the Vector size at runtime, so reserve enough up front, but only launch those needed.
	threads.reserve(5);
#endif
	threads.resize(in_thread_count);

	for (uint32_t i = 0; i < threads.size(); i++) {
		threads[i].index = i;
		threads[i].pool = this;
		threads[i].thread.start(&WorkerThreadPool::_thread_function, &threads[i]);
		thread_ids.insert(threads[i].thread.get_id(), i);
	}
}

void WorkerThreadPool::exit_languages_threads() {
	if (threads.is_empty()) {
		return;
	}

	MutexLock lock(task_mutex);

	// Wait until all threads are idle.
	_switch_runlevel(RUNLEVEL_PRE_EXIT_LANGUAGES);
	while (runlevel_data.pre_exit_languages.num_idle_threads != threads.size()) {
		control_cond_var.wait(lock);
	}

	// Wait until all threads have detached from scripting languages.
	_switch_runlevel(RUNLEVEL_EXIT_LANGUAGES);
	while (runlevel_data.exit_languages.num_exited_threads != threads.size()) {
		control_cond_var.wait(lock);
	}
}

void WorkerThreadPool::finish() {
	if (threads.is_empty()) {
		return;
	}

	{
		MutexLock lock(task_mutex);
		for (const Task &task : low_priority_task_queue) {
			print_error("Task waiting was never re-claimed: " + task.description);
		}

		_switch_runlevel(RUNLEVEL_EXIT);
	}

	for (ThreadData &data : threads) {
		data.thread.wait_to_finish();
	}

	{
		MutexLock lock(task_mutex);
		for (KeyValue<TaskID, Task *> &E : tasks) {
			task_allocator.free(E.value);
		}
	}

	threads.clear();
}

void WorkerThreadPool::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_task", "action", "high_priority", "description"), &WorkerThreadPool::add_task_bind, DEFVAL(false), DEFVAL(String()));
	ClassRegistry::bind_method(D_METHOD("is_task_completed", "task_id"), &WorkerThreadPool::is_task_completed);
	ClassRegistry::bind_method(D_METHOD("wait_for_task_completion", "task_id"), &WorkerThreadPool::wait_for_task_completion);
	ClassRegistry::bind_method(D_METHOD("get_caller_task_id"), &WorkerThreadPool::get_caller_task_id);

	ClassRegistry::bind_method(D_METHOD("add_group_task", "action", "elements", "tasks_needed", "high_priority", "description"), &WorkerThreadPool::add_group_task, DEFVAL(-1), DEFVAL(false), DEFVAL(String()));
	ClassRegistry::bind_method(D_METHOD("is_group_task_completed", "group_id"), &WorkerThreadPool::is_group_task_completed);
	ClassRegistry::bind_method(D_METHOD("get_group_processed_element_count", "group_id"), &WorkerThreadPool::get_group_processed_element_count);
	ClassRegistry::bind_method(D_METHOD("wait_for_group_task_completion", "group_id"), &WorkerThreadPool::wait_for_group_task_completion);
	ClassRegistry::bind_method(D_METHOD("get_caller_group_id"), &WorkerThreadPool::get_caller_group_id);
}

WorkerThreadPool *WorkerThreadPool::get_named_pool(const StringName &in_name_arg) {
	WorkerThreadPool **pool_ptr = named_pools.getptr(in_name_arg);
	if (pool_ptr) {
		return *pool_ptr;
	} else {
		WorkerThreadPool *pool = heap_new(WorkerThreadPool(false));
		pool->init();
		named_pools[in_name_arg] = pool;
		return pool;
	}
}

WorkerThreadPool::WorkerThreadPool(bool in_singleton) {
	if (in_singleton) {
		singleton = this;
	}
}

WorkerThreadPool::~WorkerThreadPool() {
	finish();

	if (this == singleton) {
		singleton = nullptr;
		for (KeyValue<StringName, WorkerThreadPool *> &E : named_pools) {
			E.value->finish();
			heap_delete(E.value);
		}
		named_pools.clear();
	}
}
