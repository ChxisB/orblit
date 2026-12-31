/**************************************************************************/
/*  test_ai_editor_tools.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_ai_editor_tools)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/os/os.h"
#include "editor/ai/ai_build_tools.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_editor_host.h"
#include "editor/ai/ai_file_tools.h"
#include "editor/ai/ai_mcp_server.h"
#include "editor/ai/ai_path.h"
#include "editor/ai/ai_reference_tools.h"
#include "editor/ai/ai_run_tools.h"
#include "tests/test_utils.h"

namespace TestAiEditorTools {

// The file, run, build and reference tools over fakes. res:// points at a scratch folder.
class Fixture {
	AiUndo undo;
	AiFileTools files;
	AiRunTools game;
	AiBuildTools build;
	AiReferenceTools reference;
	String old_resource_path;

	AiFileHooks _make_file_hooks() {
		AiFileHooks hooks;
		hooks.get_project_folder = [this]() { return folder; };
		hooks.on_written = [this](const String &in_path) { written.push_back(in_path); };
		hooks.trash = [](const String &in_absolute) { return DirAccess::remove_absolute(in_absolute); };
		hooks.rescan = []() {};
		return hooks;
	}

	AiRunHooks _make_run_hooks() {
		AiRunHooks hooks;
		hooks.get_open_scene = []() { return String("res://open.oscn"); };
		hooks.get_main_scene = []() { return String(); };
		hooks.find_scenes = []() {
			Vector<String> scenes;
			scenes.push_back("res://open.oscn");
			return scenes;
		};
		hooks.play = [this](const String &in_scene) { playing = in_scene; };
		hooks.stop = [this]() { playing = String(); };
		hooks.get_playing_scene = [this]() { return playing; };
		hooks.is_connected = [this]() { return connected; };
		hooks.ask = [this](const String &, const Array &) { return answer; };
		hooks.list_log = [](int) { return Array(); };
		hooks.list_errors = [](int) { return Array(); };
		return hooks;
	}

	AiEngineRun _run_engine(const Vector<String> &in_arguments) {
		arguments = in_arguments;
		FileAccess::open(in_arguments[in_arguments.find("--log-file") + 1], FileAccess::WRITE)->store_string("2 passed");
		for (const String &argument : in_arguments) {
			if (argument.begins_with("--report=") && !results.is_empty()) {
				FileAccess::open(argument.trim_prefix("--report="), FileAccess::WRITE)->store_string(results);
			}
		}
		return run;
	}

	AiBuildHooks _make_build_hooks() {
		AiBuildHooks hooks;
		hooks.get_project_folder = [this]() { return folder; };
		hooks.list_presets = []() {
			Vector<String> presets;
			presets.push_back("Desktop");
			return presets;
		};
		hooks.run_engine = [this](const Vector<String> &in_arguments, int) { return _run_engine(in_arguments); };
		hooks.start_engine = [this](const Vector<String> &in_arguments) {
			arguments = in_arguments;
			return ProcessID(7);
		};
		hooks.is_running = [this](ProcessID) { return running; };
		hooks.get_exit_code = [](ProcessID) { return 0; };
		return hooks;
	}

	AiReferenceHooks _make_reference_hooks() {
		AiReferenceHooks hooks;
		hooks.find_class = [this](const String &in_class) { return in_class == lamp.name ? &lamp : nullptr; };
		return hooks;
	}

	// Members are built in the order they are declared, so this cannot run with the hooks.
	void _write_lamp_reference() {
		lamp.name = "Lamp";
		lamp.inherits = "Entity3D";
		DocData::MethodDoc method;
		method.name = "switch_on";
		method.return_type = "void";
		method.description = "Lights it.";
		lamp.methods.push_back(method);
	}

public:
	String folder = TestUtils::get_temp_path("ai_files");
	Vector<String> written;
	String playing;
	bool connected = true;
	Dictionary answer;
	AiEngineRun run;
	// The JUnit file the engine writes, or empty when it stopped before the tests.
	String results = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<testsuites tests=\"2\" failures=\"0\">\n</testsuites>\n";
	bool running = false;
	Vector<String> arguments;
	DocData::ClassDoc lamp;
	AiCatalogue catalog;

	Fixture() :
			undo([](const AiStep &) {}),
			files(_make_file_hooks()),
			game(_make_run_hooks()),
			build(_make_build_hooks()),
			reference(_make_reference_hooks()),
			catalog(undo) {
		files.add_tools(catalog);
		game.add_tools(catalog);
		build.add_tools(catalog);
		reference.add_tools(catalog);
		_write_lamp_reference();
		run.started = true;
		run.exit_code = 0;
		DirAccess::make_dir_recursive_absolute(folder);
		old_resource_path = TestProjectSettingsInternalsAccessor::resource_path();
		TestProjectSettingsInternalsAccessor::resource_path() = folder;
	}

	~Fixture() {
		TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
		const Ref<DirAccess> dir = DirAccess::open(folder);
		if (dir.is_valid()) {
			dir->erase_contents_recursive();
		}
	}

	AiResult call(const String &in_name_arg, const String &in_json = "{}") {
		return catalog.call(in_name_arg, JSON::parse_string(in_json));
	}

	Dictionary value_of(const String &in_name_arg, const String &in_json = "{}") {
		const AiResult result = call(in_name_arg, in_json);
		CHECK_MESSAGE(!result.is_error(), result.get_message());
		return result.get_value();
	}
};

TEST_CASE("[Editor][AiEditorTools] Only a plain path under res:// is a project path") {
	CHECK(AiPath::get_problem("res://art/wall.ores").is_empty());
	for (const char *bad : { "res://", "res://../up.txt", "res://a/../../up.txt", "res://.orblit/x", "res://a\\b", "res://c:/x", "/etc/passwd", "user://save.txt" }) {
		CHECK_FALSE_MESSAGE(AiPath::get_problem(bad).is_empty(), bad);
	}
}

TEST_CASE("[Editor][AiEditorTools] A file is written, read, listed and trashed") {
	Fixture fixture;
	REQUIRE_FALSE(fixture.call("file_write", "{\"path\": \"res://notes/a.txt\", \"content\": \"hello\"}").is_error());
	CHECK(String(fixture.value_of("file_read", "{\"path\": \"res://notes/a.txt\"}")["content"]) == "hello");
	CHECK(Array(fixture.value_of("file_list")["entries"]).has("notes/"));
	REQUIRE_FALSE(fixture.call("file_delete", "{\"path\": \"res://notes/a.txt\"}").is_error());
	CHECK(fixture.call("file_read", "{\"path\": \"res://notes/a.txt\"}").get_code() == "not_found");
	CHECK(fixture.written.size() == 2);
}

TEST_CASE("[Editor][AiEditorTools] A file tool does not touch what another tool owns") {
	Fixture fixture;
	for (const char *path : { "res://project.orblit", "res://a.oscn", "res://a.ograph", "res://../a.txt" }) {
		const AiResult result = fixture.call("file_write", vformat("{\"path\": \"%s\", \"content\": \"x\"}", path));
		CHECK_MESSAGE(result.is_error(), path);
	}
	CHECK(fixture.call("file_delete", "{\"path\": \"res://project.orblit\"}").get_code() == "refused");
	{
		const Ref<FileAccess> binary = FileAccess::open(fixture.folder.path_join("picture.png"), FileAccess::WRITE);
		binary->store_8(1);
		binary->store_8(0);
	}
	CHECK(fixture.call("file_write", "{\"path\": \"res://picture.png\", \"content\": \"x\"}").get_code() == "refused");
	CHECK(fixture.call("file_read", "{\"path\": \"res://picture.png\"}").get_code() == "refused");
	CHECK(fixture.written.is_empty());
}

TEST_CASE("[Editor][AiEditorTools] resource_save makes a resource and writes nothing for a wrong value") {
	Fixture fixture;
	CHECK(fixture.call("resource_save", "{\"path\": \"res://red.ores\", \"class\": \"Gradient\", \"values\": {\"offsets\": 5}}").get_code() == "bad_argument");
	CHECK_FALSE(FileAccess::exists("res://red.ores"));
	REQUIRE_FALSE(fixture.call("resource_save", "{\"path\": \"res://red.ores\", \"class\": \"Gradient\", \"values\": {}}").is_error());
	CHECK(String(fixture.value_of("resource_get", "{\"path\": \"res://red.ores\"}")["class"]) == "Gradient");
}

TEST_CASE("[Editor][AiEditorTools] A running game is asked, and nothing is asked without one") {
	Fixture fixture;
	CHECK(fixture.call("game_entity").get_code() == "refused");
	CHECK(fixture.call("game_run", "{\"scene\": \"res://nope.oscn\"}").get_code() == "not_found");
	CHECK(String(fixture.value_of("game_run")["scene"]) == "res://open.oscn");

	fixture.connected = false;
	CHECK(fixture.call("game_entity").get_code() == "refused");
	fixture.connected = true;
	CHECK(fixture.call("game_entity").get_code() == "refused");
	CHECK(fixture.call("game_input", "{\"action\": \"jump\", \"seconds\": 60}").get_code() == "bad_argument");

	Dictionary properties;
	properties["position"] = Vector3(1, 2, 3);
	fixture.answer["properties"] = properties;
	const Dictionary shown = fixture.value_of("game_entity")["properties"];
	CHECK(Array(shown["position"]).size() == 3);

	CHECK(bool(fixture.value_of("game_stop")["was_running"]));
	CHECK_FALSE(bool(fixture.value_of("game_output")["playing"]));
}

TEST_CASE("[Editor][AiEditorTools] game_screenshot reads and deletes only the game's own picture") {
	Fixture fixture;
	fixture.playing = "res://open.oscn";
	const String other = fixture.folder.path_join("keep.png");
	FileAccess::open(other, FileAccess::WRITE)->store_string("keep");
	fixture.answer["path"] = other;
	CHECK(fixture.call("game_screenshot").get_code() == "refused");
	CHECK(FileAccess::exists(other));

	const String picture = OS::get_singleton()->get_temp_path().path_join("scr-test.png");
	FileAccess::open(picture, FileAccess::WRITE)->store_string("png");
	fixture.answer["path"] = picture;
	const AiResult taken = fixture.call("game_screenshot");
	REQUIRE_FALSE(taken.is_error());
	CHECK(String(taken.get_picture()["mime_type"]) == "image/png");
	CHECK_FALSE(FileAccess::exists(picture));
}

TEST_CASE("[Editor][AiEditorTools] An export goes under res://build/ with a preset, one at a time") {
	Fixture fixture;
	CHECK(fixture.call("project_export", "{\"preset\": \"Phone\", \"path\": \"res://build/game\"}").get_code() == "not_found");
	CHECK(fixture.call("project_export", "{\"preset\": \"Desktop\", \"path\": \"res://main.oscn\"}").get_code() == "bad_argument");
	CHECK(fixture.call("project_export", "{\"preset\": \"Desktop\", \"path\": \"res://build/../main.oscn\"}").get_code() == "bad_argument");
	CHECK(fixture.arguments.is_empty());

	fixture.running = true;
	REQUIRE_FALSE(fixture.call("project_export", "{\"preset\": \"Desktop\", \"path\": \"res://build/game\"}").is_error());
	CHECK(fixture.arguments.has("--export-release"));
	CHECK(FileAccess::exists(fixture.folder.path_join("build/.oignore")));
	CHECK(fixture.call("project_export", "{\"preset\": \"Desktop\", \"path\": \"res://build/game\"}").get_code() == "refused");

	fixture.running = false;
	CHECK(int(fixture.value_of("export_state")["exit_code"]) == 0);
}

TEST_CASE("[Editor][AiEditorTools] tests_run answers the engine's report and whether it passed") {
	Fixture fixture;
	Dictionary passed = fixture.value_of("tests_run", "{\"filter\": \"jump\"}");
	CHECK(bool(passed["passed"]));
	CHECK(String(passed["report"]) == "2 passed");
	CHECK(int(passed["tests"]) == 2);
	CHECK(int(passed["failed"]) == 0);
	CHECK(fixture.arguments.has("--filter=jump"));
	fixture.run.exit_code = 1;
	CHECK_FALSE(bool(fixture.value_of("tests_run")["passed"]));
}

TEST_CASE("[Editor][AiEditorTools] tests_run fails when no test ran, whatever the exit code") {
	Fixture fixture;
	fixture.results = fixture.results.replace("tests=\"2\"", "tests=\"0\"");
	const AiResult none = fixture.call("tests_run");
	CHECK(none.get_code() == "not_found");
	CHECK(none.get_message().contains("TestCase"));
	CHECK(fixture.call("tests_run", "{\"filter\": \"jmup\"}").get_message().contains("jmup"));
	// The results of the run before must not be read again.
	fixture.results = String();
	const AiResult stopped = fixture.call("tests_run");
	CHECK(stopped.get_code() == "refused");
	CHECK(stopped.get_message().contains("2 passed"));
}

TEST_CASE("[Editor][AiEditorTools] class_reference lists signatures and describes the filtered ones") {
	Fixture fixture;
	CHECK(fixture.call("class_reference", "{\"class\": \"Nothing\"}").get_code() == "not_found");
	const Array all = fixture.value_of("class_reference", "{\"class\": \"Lamp\"}")["methods"];
	CHECK(String(all[0]) == "switch_on() -> void");
	const Array found = fixture.value_of("class_reference", "{\"class\": \"Lamp\", \"filter\": \"SWITCH\"}")["methods"];
	CHECK(String(Dictionary(found[0])["description"]) == "Lights it.");
}

TEST_CASE("[Editor][AiEditorTools] A client is told which tools only read and which destroy") {
	Fixture fixture;
	AiMcpServer server(fixture.catalog, "1");
	const Dictionary reply = JSON::parse_string(server.handle(R"json({"jsonrpc":"2.0","id":1,"method":"tools/list"})json"));
	HashMap<String, Dictionary> hints;
	for (const Variant &tool : Array(Dictionary(reply["result"])["tools"])) {
		hints[Dictionary(tool)["name"]] = Dictionary(tool)["annotations"];
	}
	CHECK(bool(hints["file_read"]["readOnlyHint"]));
	CHECK_FALSE(bool(hints["game_run"]["readOnlyHint"]));
	CHECK(bool(hints["game_run"]["destructiveHint"]));
	CHECK(bool(hints["file_write"]["destructiveHint"]));
}

// Only a scratch folder is touched. Editor tests load the person's own settings and save them.
TEST_CASE("[Editor][AiEditorTools] The API keys the chat saved are taken out of every version's settings file") {
	const String folder = TestUtils::get_temp_path("ai_chat_keys");
	DirAccess::make_dir_recursive_absolute(folder);
	const String older = folder.path_join("editor_settings-2.0.ores");
	const String newer = folder.path_join("editor_settings-2.3.ores");
	const String other = folder.path_join("notes.cfg");
	for (const String &path : { older, newer, other }) {
		FileAccess::open(path, FileAccess::WRITE)->store_string("[resource]\n_ai/key_openai = \"sk-1\"\n_ai/link_on = \"yes\"\n");
	}

	CHECK(AiEditorHost::drop_chat_keys(folder));

	CHECK(FileAccess::get_file_as_string(older) == "[resource]\n_ai/link_on = \"yes\"\n");
	CHECK(FileAccess::get_file_as_string(newer) == "[resource]\n_ai/link_on = \"yes\"\n");
	CHECK(FileAccess::get_file_as_string(other).contains("sk-1"));
}

} // namespace TestAiEditorTools

#endif // TOOLS_ENABLED
