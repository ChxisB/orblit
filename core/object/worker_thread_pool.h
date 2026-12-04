/**************************************************************************/
/*  worker_thread_pool.h                                                  */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/paged_allocator.h"
#include "core/containers/safe_refcount.h"
#include "core/containers/self_list.h"
#include "core/object/object.h"
#include "core/os/condition_variable.h"
#include "core/os/memory.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "core/variant/callable.h"

class WorkerThreadPool : public Object {
	ORBLIT_CLASS(WorkerThreadPool, Object)
public:
	enum {
		INVALID_TASK_ID = -1
	};

	typedef int64_t TaskID;
	typedef int64_t GroupID;

private:
	struct Task;

	struct BaseTemplateUserdata {
		virtual void callback() {}
		virtual void callback_indexed(uint32_t in_index) {}
		virtual ~BaseTemplateUserdata() {}
	};

	struct Group {
		GroupID self = -1;
		SafeNumeric<uint32_t> index;
		SafeNumeric<uint32_t> completed_index;
		uint32_t max = 0;
		Semaphore done_semaphore;
		SafeFlag completed;
		SafeNumeric<uint32_t> finished;
		uint32_t tasks_used = 0;
	};

	struct Task {
		TaskID self = -1;
		Callable callable;
		void (*native_func)(void *) = nullptr;
		void (*native_group_func)(void *, uint32_t) = nullptr;
		void *native_func_userdata = nullptr;
		String description;
		Semaphore done_semaphore; // For user threads awaiting.
		bool completed : 1;
		bool pending_notify_yield_over : 1;
		bool is_pump_task : 1;
		Group *group = nullptr;
		SelfList<Task> task_elem;
		uint32_t waiting_pool = 0;
		uint32_t waiting_user = 0;
		bool low_priority = false;
		BaseTemplateUserdata *template_userdata = nullptr;
		int pool_thread_index = -1;

		void free_template_userdata();
		Task() :
				completed(false),
				pending_notify_yield_over(false),
				is_pump_task(false),
				task_elem(this) {}
	};

	static const uint32_t TASKS_PAGE_SIZE = 1024;
	static const uint32_t GROUPS_PAGE_SIZE = 256;

	PagedAllocator<Task, false, TASKS_PAGE_SIZE> task_allocator;
	PagedAllocator<Group, false, GROUPS_PAGE_SIZE> group_allocator;

	SelfList<Task>::List low_priority_task_queue;
	SelfList<Task>::List task_queue;

	BinaryMutex task_mutex;

	struct ThreadData {
		static Task *const YIELDING; // Too bad constexpr doesn't work here.

		uint32_t index = 0;
		Thread thread;
		bool signaled : 1;
		bool yield_is_over : 1;
		bool pre_exited_languages : 1;
		bool exited_languages : 1;
		bool has_pump_task : 1; // Threads can only have one pump task.
		Task *current_task = nullptr;
		Task *awaited_task = nullptr; // Null if not awaiting the condition variable, or special value (YIELDING).
		ConditionVariable cond_var;
		WorkerThreadPool *pool = nullptr;

		ThreadData() :
				signaled(false),
				yield_is_over(false),
				pre_exited_languages(false),
				exited_languages(false),
				has_pump_task(false) {}
	};

	TightLocalVector<ThreadData> threads;
	enum Runlevel {
		RUNLEVEL_NORMAL,
		RUNLEVEL_PRE_EXIT_LANGUAGES, // Block adding new tasks
		RUNLEVEL_EXIT_LANGUAGES, // All threads detach from scripting threads.
		RUNLEVEL_EXIT,
	} runlevel = RUNLEVEL_NORMAL;
	union { // Cleared on every runlevel change.
		struct {
			uint32_t num_idle_threads;
		} pre_exit_languages;
		struct {
			uint32_t num_exited_threads;
		} exit_languages;
	} runlevel_data;
	ConditionVariable control_cond_var;

	HashMap<Thread::ID, int> thread_ids;
	HashMap<
			TaskID,
			Task *,
			HashMapHasherDefault,
			HashMapComparatorDefault<TaskID>,
			PagedAllocator<HashMapElement<TaskID, Task *>, false, TASKS_PAGE_SIZE>>
			tasks;
	HashMap<
			GroupID,
			Group *,
			HashMapHasherDefault,
			HashMapComparatorDefault<GroupID>,
			PagedAllocator<HashMapElement<GroupID, Group *>, false, GROUPS_PAGE_SIZE>>
			groups;

	uint32_t max_low_priority_threads = 0;
	uint32_t low_priority_threads_used = 0;
	uint32_t notify_index = 0; // For rotating across threads, no help distributing load.

	uint64_t last_task = 1;
	int pump_task_count = 0;

	static HashMap<StringName, WorkerThreadPool *> named_pools;

	static void _thread_function(void *in_user);

	void _process_task(Task *in_task);

	void _post_tasks(Task **in_tasks, uint32_t in_count, bool in_high_priority, MutexLock<BinaryMutex> &in_lock, bool in_pump_task);
	void _notify_threads(const ThreadData *in_current_thread_data, uint32_t in_process_count, uint32_t in_promote_count);

	bool _try_promote_low_priority_task();

	static WorkerThreadPool *singleton;

#ifdef THREADS_ENABLED
	static const uint32_t MAX_UNLOCKABLE_LOCKS = 2;
	struct UnlockableLocks {
		THREADING_NAMESPACE::unique_lock<THREADING_NAMESPACE::mutex> *ulock = nullptr;
		uint32_t rc = 0;
	};
	static thread_local UnlockableLocks unlockable_locks[MAX_UNLOCKABLE_LOCKS];
#endif

	TaskID _add_task(const Callable &in_callable, void (*in_func_arg)(void *), void *in_userdata, BaseTemplateUserdata *in_template_userdata, bool in_high_priority, const String &in_description, bool in_pump_task = false);
	GroupID _add_group_task(const Callable &in_callable, void (*in_func_arg)(void *, uint32_t), void *in_userdata, BaseTemplateUserdata *in_template_userdata, int in_elements, int in_tasks, bool in_high_priority, const String &in_description);

	template <typename C, typename M, typename U>
	struct TaskUserData : public BaseTemplateUserdata {
		C *instance;
		M method;
		U userdata;
		virtual void callback() override {
			(instance->*method)(userdata);
		}
	};

	template <typename C, typename M, typename U>
	struct GroupUserData : public BaseTemplateUserdata {
		C *instance;
		M method;
		U userdata;
		virtual void callback_indexed(uint32_t in_index) override {
			(instance->*method)(in_index, userdata);
		}
	};

	void _wait_collaboratively(ThreadData *in_caller_pool_thread, Task *in_task);

	void _switch_runlevel(Runlevel in_runlevel);
	bool _handle_runlevel(ThreadData *in_thread_data, MutexLock<BinaryMutex> &in_lock);

#ifdef THREADS_ENABLED
	static uint32_t _thread_enter_unlock_allowance_zone(THREADING_NAMESPACE::unique_lock<THREADING_NAMESPACE::mutex> &in_ulock);
#endif

	void _lock_unlockable_mutexes();
	void _unlock_unlockable_mutexes();

protected:
	static void register_members();

public:
	template <typename C, typename M, typename U>
	TaskID add_template_task(C *in_instance, M in_method, U in_userdata, bool in_high_priority = false, const String &in_description = String()) {
		typedef TaskUserData<C, M, U> TUD;
		TUD *ud = heap_new(TUD);
		ud->instance = in_instance;
		ud->method = in_method;
		ud->userdata = in_userdata;
		return _add_task(Callable(), nullptr, nullptr, ud, in_high_priority, in_description);
	}
	TaskID add_native_task(void (*in_func_arg)(void *), void *in_userdata, bool in_high_priority = false, const String &in_description = String());
	TaskID add_task(const Callable &in_action_arg, bool in_high_priority = false, const String &in_description = String(), bool in_pump_task = false);
	TaskID add_task_bind(const Callable &in_action_arg, bool in_high_priority = false, const String &in_description = String());

	bool is_task_completed(TaskID in_task_id) const;
	Error wait_for_task_completion(TaskID in_task_id);

	void yield();
	void notify_yield_over(TaskID in_task_id);

	template <typename C, typename M, typename U>
	GroupID add_template_group_task(C *in_instance, M in_method, U in_userdata, int in_elements, int in_tasks = -1, bool in_high_priority = false, const String &in_description = String()) {
		typedef GroupUserData<C, M, U> GroupUD;
		GroupUD *ud = heap_new(GroupUD);
		ud->instance = in_instance;
		ud->method = in_method;
		ud->userdata = in_userdata;
		return _add_group_task(Callable(), nullptr, nullptr, ud, in_elements, in_tasks, in_high_priority, in_description);
	}
	GroupID add_native_group_task(void (*in_func_arg)(void *, uint32_t), void *in_userdata, int in_elements, int in_tasks = -1, bool in_high_priority = false, const String &in_description = String());
	GroupID add_group_task(const Callable &in_action_arg, int in_elements, int in_tasks = -1, bool in_high_priority = false, const String &in_description = String());
	uint32_t get_group_processed_element_count(GroupID in_group_arg) const;
	bool is_group_task_completed(GroupID in_group_arg) const;
	void wait_for_group_task_completion(GroupID in_group_arg);

	_FORCE_INLINE_ int get_thread_count() const {
#ifdef THREADS_ENABLED
		return threads.size();
#else
		return 1;
#endif
	}

	// Note: Do not use this unless you know what you are doing, and it is absolutely necessary. Main thread pool (`get_singleton()`) should be preferred instead.
	static WorkerThreadPool *get_named_pool(const StringName &in_name_arg);

	static WorkerThreadPool *get_singleton() { return singleton; }
	int get_thread_index() const;
	TaskID get_caller_task_id() const;
	GroupID get_caller_group_id() const;

#ifdef THREADS_ENABLED
	_ALWAYS_INLINE_ static uint32_t thread_enter_unlock_allowance_zone(const MutexLock<BinaryMutex> &in_lock) { return _thread_enter_unlock_allowance_zone(in_lock._get_lock()); }
	template <int Tag>
	_ALWAYS_INLINE_ static uint32_t thread_enter_unlock_allowance_zone(const SafeBinaryMutex<Tag> &in_mutex) { return _thread_enter_unlock_allowance_zone(in_mutex._get_lock()); }
	static void thread_exit_unlock_allowance_zone(uint32_t in_zone_id);
#else
	static uint32_t thread_enter_unlock_allowance_zone(const MutexLock<BinaryMutex> &in_lock) { return UINT32_MAX; }
	template <int Tag>
	static uint32_t thread_enter_unlock_allowance_zone(const SafeBinaryMutex<Tag> &in_mutex) { return UINT32_MAX; }
	static void thread_exit_unlock_allowance_zone(uint32_t in_zone_id) {}
#endif

	void init(int in_thread_count = -1, float in_low_priority_task_ratio = 0.3);
	void exit_languages_threads();
	void finish();
	WorkerThreadPool(bool in_singleton = true);
	~WorkerThreadPool();
};
