/**************************************************************************/
/*  test_command_queue.cpp                                                */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_command_queue)

#include "core/config/project_settings.h"
#include "core/containers/command_queue_mt.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"
#include "core/os/thread.h"

namespace TestCommandQueue {

// Passed as the message count to read every message that is queued.
constexpr int kFlushAll = -1;

// Passes control back and forth between the main thread and one helper thread. The helper works
// only between `send_start` and `send_finish`, so a test decides exactly when it runs. The
// semaphores also order the memory accesses of the two threads. Any call out of order is counted
// and reported when the handoff goes away.
class WorkHandoff {
	enum State {
		IDLE,
		START_SENT,
		RUNNING,
		FINISH_SENT,
	};

	Semaphore start_signal;
	Semaphore finish_signal;
	State state = IDLE;
	int out_of_order_calls = 0;

	void expect_state(State in_expected) {
		if (state != in_expected) {
			out_of_order_calls++;
		}
	}

public:
	~WorkHandoff() {
		CHECK_MESSAGE(out_of_order_calls == 0, "The threads did not hand over work in order.");
	}

	void send_start() {
		expect_state(IDLE);
		state = START_SENT;
		start_signal.post();
	}

	void wait_for_finish() {
		finish_signal.wait();
		expect_state(FINISH_SENT);
		state = IDLE;
	}

	void wait_for_start() {
		start_signal.wait();
		expect_state(START_SENT);
		state = RUNNING;
	}

	void send_finish() {
		expect_state(RUNNING);
		state = FINISH_SENT;
		finish_signal.post();
	}
};

// Counts how often an argument is copied and moved. Only the copy and move members are written,
// and they only count. There is nothing to copy and nothing to release, so the destructor is
// the implicit one.
struct CopyMoveProbe {
	inline static int copy_count = 0;
	inline static int move_count = 0;

	CopyMoveProbe() = default;
	CopyMoveProbe(const CopyMoveProbe &) { copy_count++; }
	CopyMoveProbe(CopyMoveProbe &&) { move_count++; }
	CopyMoveProbe &operator=(const CopyMoveProbe &) {
		copy_count++;
		return *this;
	}
	CopyMoveProbe &operator=(CopyMoveProbe &&) {
		move_count++;
		return *this;
	}
};

// Makes the command queue small, so a few messages fill it. The default size returns when this
// goes out of scope. It must be created before the queue. Copying it would restore the setting twice.
class SmallQueueSetting {
	static constexpr const char *kSettingName = "memory/limits/command_queue/multithreading_queue_size_kb";

public:
	SmallQueueSetting() {
		ProjectSettings::get_singleton()->set_setting(kSettingName, 1);
	}

	~SmallQueueSetting() {
		ProjectSettings::get_singleton()->set_setting(kSettingName, ProjectSettings::get_singleton()->property_get_revert(kSettingName));
	}

	SmallQueueSetting(const SmallQueueSetting &) = delete;
	SmallQueueSetting &operator=(const SmallQueueSetting &) = delete;
};

// A command queue with a writer thread that pushes the messages a test asks for, and a reader
// that runs them. A reader thread flushes everything that is queued. A reader that is a worker
// pool task handles exactly the number of messages a test asks for, and waits for each one.
class QueueFixture {
public:
	enum MessageType {
		PUSH_TRANSFORM,
		PUSH_TRANSFORM_AND_FLOAT,
		PUSH_SIX_TRANSFORMS,
	};

	CommandQueueMT command_queue;

	// How many messages the reader has run.
	int handled_count = 0;

private:
	WorkHandoff reader;
	WorkHandoff writer;
	Thread reader_thread;
	Thread writer_thread;
	WorkerThreadPool::TaskID reader_task_id = WorkerThreadPool::INVALID_TASK_ID;
	bool threads_running = false;
	bool exit_threads = false;

	Vector<MessageType> pending_messages;
	int messages_to_read = 0;

	void push_one(MessageType in_type) {
		const Transform3D transform;
		const float amount = 1;
		switch (in_type) {
			case PUSH_TRANSFORM:
				command_queue.push(this, &QueueFixture::on_transform, transform);
				break;
			case PUSH_TRANSFORM_AND_FLOAT:
				command_queue.push(this, &QueueFixture::on_transform_and_float, transform, amount);
				break;
			case PUSH_SIX_TRANSFORMS:
				command_queue.push(this, &QueueFixture::on_six_transforms, transform, transform, transform, transform, transform, transform);
				break;
		}
	}

	void writer_loop() {
		writer.wait_for_start();
		while (!exit_threads) {
			for (const MessageType type : pending_messages) {
				push_one(type);
			}
			pending_messages.clear();

			writer.send_finish();
			writer.wait_for_start();
		}
		writer.send_finish();
	}

	void read_requested_messages() {
		if (reader_task_id == WorkerThreadPool::INVALID_TASK_ID) {
			command_queue.flush_all();
			return;
		}
		if (messages_to_read < 0) {
			command_queue.flush_all();
		}
		for (int i = 0; i < messages_to_read; i++) {
			WorkerThreadPool::get_singleton()->yield();
			command_queue.wait_and_flush();
		}
	}

	void reader_loop() {
		reader.wait_for_start();
		while (!exit_threads) {
			read_requested_messages();
			messages_to_read = 0;

			reader.send_finish();
			reader.wait_for_start();
		}
		command_queue.flush_all();
		reader.send_finish();
	}

	static void run_reader_loop(void *in_fixture) {
		static_cast<QueueFixture *>(in_fixture)->reader_loop();
	}

	static void run_writer_loop(void *in_fixture) {
		static_cast<QueueFixture *>(in_fixture)->writer_loop();
	}

public:
	QueueFixture() = default;
	QueueFixture(const QueueFixture &) = delete;
	QueueFixture &operator=(const QueueFixture &) = delete;

	~QueueFixture() {
		stop_threads();
	}

	void on_transform(Transform3D) {
		handled_count++;
	}

	void on_transform_and_float(Transform3D, float) {
		handled_count++;
	}

	// Six parameters on purpose: this message has to be big.
	void on_six_transforms(Transform3D, Transform3D, Transform3D, Transform3D, Transform3D, Transform3D) {
		handled_count++;
	}

	void take_by_copy(CopyMoveProbe) {}
	void take_by_const_reference(const CopyMoveProbe &) {}
	void take_by_rvalue_reference(CopyMoveProbe &&) {}

	void start_with_reader_thread() {
		reader_thread.start(&QueueFixture::run_reader_loop, this);
		writer_thread.start(&QueueFixture::run_writer_loop, this);
		threads_running = true;
	}

	void start_with_reader_pool_task() {
		reader_task_id = WorkerThreadPool::get_singleton()->add_native_task(&QueueFixture::run_reader_loop, this, true);
		command_queue.set_pump_task_id(reader_task_id);
		writer_thread.start(&QueueFixture::run_writer_loop, this);
		threads_running = true;
	}

	// The reader flushes what is left in the queue before it ends.
	void stop_threads() {
		if (!threads_running) {
			return;
		}
		threads_running = false;
		exit_threads = true;
		reader.send_start();
		writer.send_start();

		if (reader_task_id != WorkerThreadPool::INVALID_TASK_ID) {
			WorkerThreadPool::get_singleton()->wait_for_task_completion(reader_task_id);
		} else {
			reader_thread.wait_to_finish();
		}
		writer_thread.wait_to_finish();
	}

	void start_writing(std::initializer_list<MessageType> in_messages) {
		for (const MessageType type : in_messages) {
			pending_messages.push_back(type);
		}
		writer.send_start();
	}

	void finish_writing() {
		writer.wait_for_finish();
	}

	void write(std::initializer_list<MessageType> in_messages) {
		start_writing(in_messages);
		finish_writing();
	}

	void start_reading(int in_message_count) {
		messages_to_read = in_message_count;
		reader.send_start();
	}

	void finish_reading() {
		reader.wait_for_finish();
	}

	void read(int in_message_count) {
		start_reading(in_message_count);
		finish_reading();
	}

	void read_all() {
		read(kFlushAll);
	}
};

struct CopyMoveCounts {
	int copies;
	int moves;
};

// Runs `in_push` on the main thread, lets the reader run the queued command, and returns
// how often the argument was copied and moved on the way.
template <typename PushCall>
CopyMoveCounts count_copies_and_moves(QueueFixture &io_fixture, PushCall in_push) {
	CopyMoveProbe::copy_count = 0;
	CopyMoveProbe::move_count = 0;
	in_push();
	io_fixture.read_all();
	return { CopyMoveProbe::copy_count, CopyMoveProbe::move_count };
}

void expect_counts(const CopyMoveCounts &in_actual, int in_copies, int in_moves, const char *in_what) {
	CHECK_MESSAGE(in_actual.copies == in_copies, vformat("%s: copied %d times, expected %d.", in_what, in_actual.copies, in_copies));
	CHECK_MESSAGE(in_actual.moves == in_moves, vformat("%s: moved %d times, expected %d.", in_what, in_actual.moves, in_moves));
}

void check_queue_basics(QueueFixture &io_fixture) {
	io_fixture.write({ QueueFixture::PUSH_TRANSFORM });
	CHECK_MESSAGE(io_fixture.handled_count == 0, "Nothing is handled before the reader runs.");

	io_fixture.read(1);
	CHECK_MESSAGE(io_fixture.handled_count == 1, "The reader handles the queued message.");

	io_fixture.read_all();
	CHECK_MESSAGE(io_fixture.handled_count == 1, "Flushing an empty queue handles nothing.");

	io_fixture.write({ QueueFixture::PUSH_TRANSFORM });
	io_fixture.read_all();
	CHECK_MESSAGE(io_fixture.handled_count == 2, "Flushing handles the message queued since.");

	io_fixture.stop_threads();
	CHECK_MESSAGE(io_fixture.handled_count == 2, "Stopping the threads handles nothing more.");
}

TEST_CASE("[CommandQueue] Basics with a reader thread") {
	const SmallQueueSetting small_queue;
	QueueFixture fixture;
	fixture.start_with_reader_thread();
	check_queue_basics(fixture);
}

TEST_CASE("[CommandQueue] Basics with a reader that is a worker pool task") {
	const SmallQueueSetting small_queue;
	QueueFixture fixture;
	fixture.start_with_reader_pool_task();
	check_queue_basics(fixture);
}

TEST_CASE("[CommandQueue] Messages wrap around the end of the queue") {
	const SmallQueueSetting small_queue;
	QueueFixture fixture;
	fixture.start_with_reader_thread();

	fixture.write({ QueueFixture::PUSH_SIX_TRANSFORMS, QueueFixture::PUSH_SIX_TRANSFORMS, QueueFixture::PUSH_TRANSFORM });
	fixture.read_all();
	CHECK_MESSAGE(fixture.handled_count == 3, "All three messages are handled.");

	// The writer and the reader now run at the same time on a queue that is nearly full.
	fixture.write({ QueueFixture::PUSH_SIX_TRANSFORMS });
	fixture.start_writing({ QueueFixture::PUSH_TRANSFORM, QueueFixture::PUSH_SIX_TRANSFORMS });
	OS::get_singleton()->delay_usec(1000);
	fixture.start_reading(kFlushAll);
	OS::get_singleton()->delay_usec(1000);
	fixture.finish_writing();
	fixture.finish_reading();
	CHECK_MESSAGE(fixture.handled_count >= 3, "The first set of messages stays handled.");
	CHECK_MESSAGE(fixture.handled_count <= 6, "No message is handled twice.");

	// A reader thread flushes whatever is queued, so the count only matters to a pool task.
	fixture.read(6 - fixture.handled_count);

	// Flush what is left instead of counting it.
	fixture.read_all();
	CHECK_MESSAGE(fixture.handled_count == 6, "The reader handles both sets of messages.");

	fixture.stop_threads();
	CHECK_MESSAGE(fixture.handled_count == 6, "Stopping the threads handles nothing more.");
}

TEST_CASE("[CommandQueue] A writer that laps the reader waits for it") {
	const SmallQueueSetting small_queue;
	QueueFixture fixture;
	fixture.start_with_reader_thread();

	fixture.write({ QueueFixture::PUSH_TRANSFORM, QueueFixture::PUSH_SIX_TRANSFORMS, QueueFixture::PUSH_SIX_TRANSFORMS });

	// A pool task reader takes exactly three messages. A reader thread flushes the queue.
	fixture.read(3);
	CHECK_MESSAGE(fixture.handled_count == 3, "The first set of messages is handled.");

	fixture.write({ QueueFixture::PUSH_SIX_TRANSFORMS, QueueFixture::PUSH_SIX_TRANSFORMS });
	fixture.start_writing({ QueueFixture::PUSH_TRANSFORM_AND_FLOAT });
	OS::get_singleton()->delay_usec(1000);
	fixture.read(3);
	fixture.finish_writing();
	fixture.read_all();
	CHECK_MESSAGE(fixture.handled_count == 6, "The messages written while lapping are all handled.");

	fixture.stop_threads();
	CHECK_MESSAGE(fixture.handled_count == 6, "Stopping the threads handles nothing more.");
}

TEST_CASE("[CommandQueue] Arguments are copied and moved as little as the handler allows") {
	QueueFixture fixture;
	fixture.start_with_reader_thread();
	CommandQueueMT &queue = fixture.command_queue;
	CopyMoveProbe lvalue;

	expect_counts(count_copies_and_moves(fixture, [&] { queue.push(&fixture, &QueueFixture::take_by_copy, lvalue); }), 1, 1, "lvalue taken by copy");
	expect_counts(count_copies_and_moves(fixture, [&] { queue.push(&fixture, &QueueFixture::take_by_const_reference, lvalue); }), 1, 0, "lvalue taken by reference");
	expect_counts(count_copies_and_moves(fixture, [&] { queue.push(&fixture, &QueueFixture::take_by_copy, CopyMoveProbe()); }), 0, 2, "rvalue taken by copy");
	expect_counts(count_copies_and_moves(fixture, [&] { queue.push(&fixture, &QueueFixture::take_by_const_reference, CopyMoveProbe()); }), 0, 1, "rvalue taken by reference");
	expect_counts(count_copies_and_moves(fixture, [&] { queue.push(&fixture, &QueueFixture::take_by_rvalue_reference, CopyMoveProbe()); }), 0, 1, "rvalue taken by rvalue reference");
}

} // namespace TestCommandQueue
