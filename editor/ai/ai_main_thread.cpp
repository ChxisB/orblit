/**************************************************************************/
/*  ai_main_thread.cpp                                                    */

#include "ai_main_thread.h"

#include "core/object/callable_mp.h"
#include "core/object/message_queue.h"

AiMainThread::~AiMainThread() {
	close();
}

void AiMainThread::_run_pending() {
	while (true) {
		std::shared_ptr<Job> job;
		{
			MutexLock lock(mutex);
			if (jobs.is_empty()) {
				return;
			}
			job = jobs.front()->get();
			jobs.pop_front();
		}
		job->answer = job->work();
		job->ran = true;
		job->done.post();
	}
}

Error AiMainThread::run(const std::function<String()> &in_work, String &out_answer) {
	const std::shared_ptr<Job> job = std::make_shared<Job>();
	job->work = in_work;
	{
		MutexLock lock(mutex);
		if (closed) {
			return ERR_UNAVAILABLE;
		}
		jobs.push_back(job);
	}
	MessageQueue::get_singleton()->push_callable(member_callable(this, &AiMainThread::_run_pending));
	job->done.wait();
	out_answer = job->answer;
	return job->ran ? OK : ERR_UNAVAILABLE;
}

void AiMainThread::close() {
	MutexLock lock(mutex);
	closed = true;
	for (const std::shared_ptr<Job> &job : jobs) {
		job->done.post();
	}
	jobs.clear();
}
