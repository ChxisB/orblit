/**************************************************************************/
/*  ai_build_tools.cpp                                                    */

#include "ai_build_tools.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_path.h"

namespace {

constexpr int TEST_LIMIT_SECONDS = 300;
constexpr int LOG_TAIL = 8000;
// Exports go here, and the project scan skips the folder, so an export cannot replace a source file.
const char *EXPORT_FOLDER = "res://build/";

String _get_log_file(const char *in_kind) {
	OS *os = OS::get_singleton();
	return os->get_temp_path().path_join(vformat("orblit-%s-%d.log", in_kind, os->get_process_id()));
}

Vector<String> _start_arguments(const String &in_folder, const String &in_log) {
	Vector<String> arguments;
	arguments.push_back("--headless");
	arguments.push_back("--path");
	arguments.push_back(in_folder);
	arguments.push_back("--log-file");
	arguments.push_back(in_log);
	return arguments;
}

} // namespace

AiResult AiBuildTools::_test(const AiArgs &in_args) const {
	const String log = _get_log_file("tests");
	Vector<String> arguments = _start_arguments(hooks.get_project_folder(), log);
	arguments.push_back("--main-loop");
	arguments.push_back("GameTestLoop");
	arguments.push_back("--");
	arguments.push_back("--filter=" + in_args.get_text("filter", String()));
	DirAccess::remove_absolute(log);
	const AiEngineRun run = hooks.run_engine(arguments, TEST_LIMIT_SECONDS);
	if (!run.started) {
		return AiResult::fail("refused", "The engine could not be started to run the tests.");
	}
	const String report = FileAccess::get_file_as_string(log).right(LOG_TAIL);
	if (run.timed_out) {
		return AiResult::fail("refused", vformat("The tests did not end in %d seconds and were stopped.\n%s", TEST_LIMIT_SECONDS, report));
	}
	Dictionary answer;
	answer["passed"] = run.exit_code == 0;
	answer["report"] = report;
	return AiResult::ok(answer);
}

AiResult AiBuildTools::_export(const AiArgs &in_args) {
	if (export_process != 0 && hooks.is_running(export_process)) {
		return AiResult::fail("refused", "An export is still running. export_state shows it.");
	}
	const String preset = in_args.get_text("preset");
	if (!hooks.list_presets().has(preset)) {
		return AiResult::fail("not_found", vformat("There is no export preset %s. export_state lists them. The person makes presets in Project, Export.", preset));
	}
	const String path = in_args.get_text("path");
	const String problem = AiPath::get_problem(path);
	if (!problem.is_empty() || !path.begins_with(EXPORT_FOLDER)) {
		return AiResult::fail("bad_argument", vformat("The path is a file under %s. %s", EXPORT_FOLDER, problem));
	}
	const String folder = hooks.get_project_folder();
	const String file = folder.path_join(path.trim_prefix("res://"));
	DirAccess::make_dir_recursive_absolute(file.get_base_dir());
	const String ignore = folder.path_join("build/.oignore");
	if (!FileAccess::exists(ignore) && FileAccess::open(ignore, FileAccess::WRITE).is_null()) {
		return AiResult::fail("io", "The build folder could not be made.");
	}
	Vector<String> arguments = _start_arguments(folder, _get_log_file("export"));
	arguments.push_back(in_args.get_flag("debug", false) ? "--export-debug" : "--export-release");
	arguments.push_back(preset);
	arguments.push_back(file);
	DirAccess::remove_absolute(_get_log_file("export"));
	export_process = hooks.start_engine(arguments);
	export_path = path;
	if (export_process == 0) {
		return AiResult::fail("refused", "The engine could not be started to export.");
	}
	Dictionary answer;
	answer["path"] = path;
	answer["note"] = "The export runs apart from the editor. export_state shows when it ends.";
	return AiResult::ok(answer);
}

AiResult AiBuildTools::_export_state() const {
	Array presets;
	for (const String &preset : hooks.list_presets()) {
		presets.push_back(preset);
	}
	Dictionary answer;
	answer["presets"] = presets;
	const bool running = export_process != 0 && hooks.is_running(export_process);
	answer["running"] = running;
	if (export_process == 0) {
		return AiResult::ok(answer);
	}
	answer["path"] = export_path;
	answer["log"] = FileAccess::get_file_as_string(_get_log_file("export")).right(LOG_TAIL);
	if (!running) {
		answer["exit_code"] = hooks.get_exit_code(export_process);
	}
	return AiResult::ok(answer);
}

void AiBuildTools::add_tools(AiCatalogue &in_catalogue) {
	AiTool test;
	test.name = "tests_run";
	test.description = vformat("Runs the project's TestCase classes in an engine of its own and answers whether they passed, with the report. It tests the files as saved. The editor waits, and stops it after %d seconds.", TEST_LIMIT_SECONDS);
	test.args.push_back(AiArg::text("filter", "Run only the tests with this in their name.").optional());
	test.kind = AiKind::RUN;
	test.slow = true;
	test.run = [this](const AiArgs &in_args) { return _test(in_args); };
	in_catalogue.add(test);

	in_catalogue.add({ "project_export", "Exports the project with a preset the person made, in an engine of its own, from the files as saved. It replaces what is at the path. The tool does not wait.", { AiArg::text("preset", "The preset's name. export_state lists them."), AiArg::text("path", "The file to write, under res://build/, with the ending the platform takes, such as res://build/game.exe."), AiArg::flag("debug", "Export a debug build. False when left out.").optional() }, AiKind::RUN, [this](const AiArgs &a) { return _export(a); } });
	in_catalogue.add({ "export_state", "Answers the export presets, and for the newest export whether it still runs, its exit code and the end of its log.", {}, AiKind::READ, [this](const AiArgs &) { return _export_state(); } });
}
