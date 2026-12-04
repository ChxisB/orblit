/**************************************************************************/
/*  test_timer.cpp                                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_timer)

#include "scene/stage/stage.h"
#include "scene/stage/timer.h"
#include "scene/stage/window.h"
#include "tests/signal_watcher.h"

namespace TestTimer {

TEST_CASE("[Stage][Timer] Check Timer Setters and Getters") {
	Timer *test_timer = heap_new(Timer);

	SUBCASE("[Timer] Timer set and get wait time") {
		// check default
		CHECK(Math::is_equal_approx(test_timer->get_wait_time(), 1.0));

		test_timer->set_wait_time(50.0);
		CHECK(Math::is_equal_approx(test_timer->get_wait_time(), 50.0));

		test_timer->set_wait_time(42.0);
		CHECK(Math::is_equal_approx(test_timer->get_wait_time(), 42.0));

		// wait time remains unchanged if we attempt to set it negative or zero
		MUTE_ERROR_PRINTING;
		test_timer->set_wait_time(-22.0);
		UNMUTE_ERROR_PRINTING;
		CHECK(Math::is_equal_approx(test_timer->get_wait_time(), 42.0));

		MUTE_ERROR_PRINTING;
		test_timer->set_wait_time(0.0);
		UNMUTE_ERROR_PRINTING;
		CHECK(Math::is_equal_approx(test_timer->get_wait_time(), 42.0));
	}

	SUBCASE("[Timer] Timer set and get one shot") {
		// check default
		CHECK(test_timer->is_one_shot() == false);

		test_timer->set_one_shot(true);
		CHECK(test_timer->is_one_shot() == true);

		test_timer->set_one_shot(false);
		CHECK(test_timer->is_one_shot() == false);
	}

	SUBCASE("[Timer] Timer set and get autostart") {
		// check default
		CHECK(test_timer->has_autostart() == false);

		test_timer->set_autostart(true);
		CHECK(test_timer->has_autostart() == true);

		test_timer->set_autostart(false);
		CHECK(test_timer->has_autostart() == false);
	}

	SUBCASE("[Timer] Timer start and stop") {
		test_timer->set_autostart(false);
	}

	SUBCASE("[Timer] Timer set and get paused") {
		// check default
		CHECK(test_timer->is_paused() == false);

		test_timer->set_paused(true);
		CHECK(test_timer->is_paused() == true);

		test_timer->set_paused(false);
		CHECK(test_timer->is_paused() == false);
	}

	heap_delete(test_timer);
}

TEST_CASE("[Stage][Timer] Check Timer Start and Stop") {
	Timer *test_timer = heap_new(Timer);

	SUBCASE("[Timer] Timer start and stop") {
		Stage::get_singleton()->get_root()->add_child(test_timer);

		test_timer->start(5.0);

		CHECK(Math::is_equal_approx(test_timer->get_wait_time(), 5.0));
		CHECK(Math::is_equal_approx(test_timer->get_time_left(), 5.0));

		test_timer->start(-2.0);

		// the wait time and time left remains unchanged when started with a negative start time
		CHECK(Math::is_equal_approx(test_timer->get_wait_time(), 5.0));
		CHECK(Math::is_equal_approx(test_timer->get_time_left(), 5.0));

		test_timer->stop();
		CHECK(test_timer->is_frame_enabled() == false);
		CHECK(test_timer->has_autostart() == false);
	}

	heap_delete(test_timer);
}

TEST_CASE("[Stage][Timer] Check Timer process callback") {
	Timer *test_timer = heap_new(Timer);

	SUBCASE("[Timer] Timer process callback") {
		// check default
		CHECK(test_timer->get_timer_process_callback() == Timer::TimerProcessCallback::TIMER_PROCESS_IDLE);

		test_timer->set_timer_process_callback(Timer::TimerProcessCallback::TIMER_PROCESS_PHYSICS);
		CHECK(test_timer->get_timer_process_callback() == Timer::TimerProcessCallback::TIMER_PROCESS_PHYSICS);

		test_timer->set_timer_process_callback(Timer::TimerProcessCallback::TIMER_PROCESS_IDLE);
		CHECK(test_timer->get_timer_process_callback() == Timer::TimerProcessCallback::TIMER_PROCESS_IDLE);
	}

	heap_delete(test_timer);
}

TEST_CASE("[Stage][Timer] Check Timer timeout signal") {
	Timer *test_timer = heap_new(Timer);
	Stage::get_singleton()->get_root()->add_child(test_timer);

	test_timer->set_frame_enabled(true);
	test_timer->set_step_enabled(true);

	SUBCASE("[Timer] Timer process timeout signal must be emitted") {
		SIGNAL_WATCH(test_timer, CACHED_NAME("timeout"));
		test_timer->start(0.1);

		Stage::get_singleton()->process(0.2);

		Array signal_args = { {} };
		SIGNAL_CHECK(CACHED_NAME("timeout"), signal_args);

		SIGNAL_UNWATCH(test_timer, CACHED_NAME("timeout"));
	}

	SUBCASE("[Timer] Timer process timeout signal must not be emitted") {
		SIGNAL_WATCH(test_timer, CACHED_NAME("timeout"));
		test_timer->start(0.1);

		Stage::get_singleton()->process(0.05);

		SIGNAL_CHECK_FALSE(CACHED_NAME("timeout"));

		SIGNAL_UNWATCH(test_timer, CACHED_NAME("timeout"));
	}

	test_timer->set_timer_process_callback(Timer::TimerProcessCallback::TIMER_PROCESS_PHYSICS);

	SUBCASE("[Timer] Timer physics process timeout signal must be emitted") {
		SIGNAL_WATCH(test_timer, CACHED_NAME("timeout"));
		test_timer->start(0.1);

		Stage::get_singleton()->physics_process(0.2);

		Array signal_args = { {} };
		SIGNAL_CHECK(CACHED_NAME("timeout"), signal_args);

		SIGNAL_UNWATCH(test_timer, CACHED_NAME("timeout"));
	}

	SUBCASE("[Timer] Timer physics process timeout signal must not be emitted") {
		SIGNAL_WATCH(test_timer, CACHED_NAME("timeout"));
		test_timer->start(0.1);

		Stage::get_singleton()->physics_process(0.05);

		SIGNAL_CHECK_FALSE(CACHED_NAME("timeout"));

		SIGNAL_UNWATCH(test_timer, CACHED_NAME("timeout"));
	}

	heap_delete(test_timer);
}

} // namespace TestTimer
