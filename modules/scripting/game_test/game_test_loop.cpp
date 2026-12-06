/**************************************************************************/
/*  game_test_loop.cpp                                                    */

#include "game_test_loop.h"

#include "game_test_report.h"

#include "core/io/file_access.h"
#include "core/os/os.h"

namespace {

String user_argument(const String &p_prefix) {
	for (const String &argument : OS::get_singleton()->get_cmdline_user_args()) {
		if (argument.begins_with(p_prefix)) {
			return argument.trim_prefix(p_prefix);
		}
	}
	return String();
}

bool write_report(const String &p_path, const String &p_xml) {
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE);
	ERR_FAIL_COND_V_MSG(file.is_null(), false, vformat("The test report %s could not be written.", p_path));
	file->store_string(p_xml);
	return true;
}

} //namespace

void GameTestLoop::run_tests() {
	GameTestOptions options;
	options.filter = user_argument("--filter=");
	// The clock is read here, at the edge, so the runner stays repeatable.
	const String seed_text = user_argument("--seed=");
	options.seed = seed_text.is_empty() ? OS::get_singleton()->get_ticks_usec() : (uint64_t)seed_text.to_int();

	GameTestRunner runner(this, options);
	runner.discover();
	const Vector<GameTestResult> results = runner.run();
	print_line(GameTestReport::to_text(results, options.seed));

	bool ok = GameTestReport::count_failed(results) == 0;
	const String report_path = user_argument("--report=");
	if (!report_path.is_empty()) {
		ok = write_report(report_path, GameTestReport::to_junit(results)) && ok;
	}
	quit(ok ? EXIT_SUCCESS : EXIT_FAILURE);
}

bool GameTestLoop::process(double p_time) {
	if (!started) {
		started = true;
		run_tests();
	}
	return Stage::process(p_time);
}
