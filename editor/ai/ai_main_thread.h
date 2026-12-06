/**************************************************************************/
/*  ai_main_thread.h                                                      */

#pragma once

#include "core/containers/list.h"
#include "core/error/error_list.h"
#include "core/object/object.h"
#include "core/os/mutex.h"
#include "core/os/semaphore.h"

#include <functional>
#include <memory>

// Runs work on the main thread for a thread that must wait for the answer. The link serves its requests on a thread
// of its own, and a tool may only touch the scene on the main thread.
class AiMainThread : public Object {
	ORBLIT_SOFTCLASS(AiMainThread, Object);

	struct Job {
		std::function<String()> work;
		String answer;
		bool ran = false;
		Semaphore done;
	};

	Mutex mutex;
	// A job holds a std::function, which a Vector would move with memcpy and break, so a List holds them.
	List<std::shared_ptr<Job>> jobs;
	bool closed = false;

	void _run_pending();

public:
	~AiMainThread() override;

	// Blocks until the main thread has run the work, then gives its answer. Fails when the queue is closed, before
	// or while the caller waits.
	Error run(const std::function<String()> &in_work, String &out_answer);

	// Lets every waiting caller go with a failure, and refuses new work. The main thread must call it before it
	// waits for a thread that is in run(), because it would never get to run the work.
	void close();
};
