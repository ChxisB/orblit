/**************************************************************************/
/*  test_ai_render.cpp                                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_ai_render)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/json.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_mcp_server.h"
#include "editor/ai/ai_render_tools.h"

namespace TestAiRender {

// A PNG file starts with these bytes, which base64 writes as these letters.
const char *PICTURE_START = "iVBORw0KGgo";

// The render tool over a fake engine. The fake writes the frames a test asks for, where the arguments say to.
class Fixture {
	AiUndo undo;
	AiRenderTools tools;

	AiEngineRun _play(const Vector<String> &in_arguments, int in_limit) {
		arguments = in_arguments;
		limit = in_limit;
		folder = in_arguments[in_arguments.find("--write-movie") + 1].get_base_dir();
		for (int i = 0; i < frames.size(); i++) {
			Image::create_empty(frames[i].x, frames[i].y, false, Image::FORMAT_RGBA8)->save_png(folder.path_join(vformat("frame%08d.png", i)));
		}
		if (!not_a_picture.is_empty()) {
			FileAccess::open(folder.path_join("frame00000000.png"), FileAccess::WRITE)->store_string(not_a_picture);
		}
		if (!log.is_empty()) {
			FileAccess::open(folder.path_join("engine.log"), FileAccess::WRITE)->store_string(log);
		}
		return run;
	}

	AiRenderHooks _make_hooks() {
		AiRenderHooks hooks;
		hooks.get_open_scene = [this]() { return open; };
		hooks.find_scenes = []() {
			Vector<String> scenes;
			scenes.push_back("res://field.oscn");
			scenes.push_back("res://other.oscn");
			return scenes;
		};
		hooks.has_edits = [this]() { return edited; };
		hooks.save_scene = [this]() {
			saves++;
			return save_result;
		};
		hooks.get_project_folder = []() { return String("/projects/field"); };
		hooks.run_engine = [this](const Vector<String> &in_arguments, int in_limit) { return _play(in_arguments, in_limit); };
		return hooks;
	}

public:
	String open = "res://field.oscn";
	bool edited = false;
	int saves = 0;
	Error save_result = OK;
	// How the fake engine ends, and what it leaves behind.
	AiEngineRun run;
	Vector<Vector2i> frames;
	String not_a_picture;
	String log;
	// What the fake engine was asked.
	Vector<String> arguments;
	int limit = 0;
	String folder;
	AiCatalogue catalog;

	Fixture() :
			undo([](const AiStep &) {}),
			tools(_make_hooks()),
			catalog(undo) {
		tools.add_tools(catalog);
		frames.push_back(Vector2i(8, 4));
		frames.push_back(Vector2i(16, 8));
	}

	AiResult call(const String &in_json = "{}") {
		return catalog.call("render_scene", JSON::parse_string(in_json));
	}

	String get_argument_after(const String &in_name_arg) const { return arguments[arguments.find(in_name_arg) + 1]; }
};

TEST_CASE("[Editor][AiRender] The last frame the second engine wrote comes back as a picture") {
	Fixture fixture;
	const AiResult result = fixture.call("{\"frames\": 3}");
	REQUIRE_FALSE(result.is_error());
	const Dictionary value = result.get_value();
	CHECK(String(value["scene"]) == "res://field.oscn");
	CHECK(bool(value["saved"]));
	CHECK(int(value["width"]) == 16);
	CHECK(int(value["height"]) == 8);

	const Dictionary picture = result.get_picture();
	CHECK(String(picture["mime_type"]) == "image/png");
	CHECK(String(picture["data"]).begins_with(PICTURE_START));
	CHECK_FALSE(result.get_text().contains(String(picture["data"])));
	CHECK(result.get_text().contains("\"width\":16"));

	CHECK(fixture.get_argument_after("--path") == "/projects/field");
	CHECK(fixture.get_argument_after("--quit-after") == "3");
	CHECK(fixture.arguments[fixture.arguments.size() - 1] == "res://field.oscn");
	CHECK(fixture.limit == 30);
	CHECK_FALSE(DirAccess::exists(fixture.folder));
}

TEST_CASE("[Editor][AiRender] A call that cannot draw says what to change") {
	Fixture fixture;

	SUBCASE("no scene is open and none is named") {
		fixture.open = "";
		CHECK(fixture.call().get_code() == "no_scene");
		CHECK(fixture.arguments.is_empty());
	}

	SUBCASE("the scene is not in the project") {
		CHECK(fixture.call("{\"scene\": \"res://nope.oscn\"}").get_code() == "not_found");
		CHECK(fixture.arguments.is_empty());
	}

	SUBCASE("the frame count is out of range") {
		CHECK(fixture.call("{\"frames\": 0}").get_code() == "bad_argument");
		CHECK(fixture.call("{\"frames\": 121}").get_code() == "bad_argument");
		CHECK(fixture.arguments.is_empty());
	}

	SUBCASE("the engine program does not start") {
		fixture.run.started = false;
		const AiResult result = fixture.call();
		CHECK(result.get_code() == "refused");
		CHECK(result.get_message().contains("could not start"));
	}

	SUBCASE("the engine is stopped when the time is up") {
		fixture.run.timed_out = true;
		const AiResult result = fixture.call();
		CHECK(result.get_code() == "refused");
		CHECK(result.get_message().contains("30 seconds"));
	}

	SUBCASE("the engine fails and its last words are shown") {
		fixture.run.exit_code = 3;
		fixture.log = "starting\nERROR: shader failed\n";
		const AiResult result = fixture.call();
		CHECK(result.get_code() == "refused");
		CHECK(result.get_message().contains("code 3"));
		CHECK(result.get_message().contains("It printed: starting | ERROR: shader failed"));
	}

	SUBCASE("the engine ends and leaves no frame") {
		fixture.frames.clear();
		CHECK(fixture.call().get_message().contains("no picture"));
	}

	SUBCASE("the frame is not a PNG") {
		fixture.frames.clear();
		fixture.not_a_picture = "this is not a picture, though it is long enough to hold a header";
		CHECK(fixture.call().get_message().contains("not a PNG"));
	}
}

TEST_CASE("[Editor][AiRender] The answer says when the picture lacks the open scene's edits") {
	Fixture fixture;
	fixture.edited = true;

	SUBCASE("an edited open scene is drawn as saved") {
		CHECK_FALSE(bool(Dictionary(fixture.call().get_value())["saved"]));
		CHECK(fixture.saves == 0);
	}

	SUBCASE("save true writes the scene first") {
		CHECK(bool(Dictionary(fixture.call("{\"save\": true}").get_value())["saved"]));
		CHECK(fixture.saves == 1);
	}

	SUBCASE("a save that fails stops before the engine runs") {
		fixture.save_result = ERR_FILE_CANT_WRITE;
		CHECK(fixture.call("{\"save\": true}").get_code() == "io");
		CHECK(fixture.arguments.is_empty());
	}

	SUBCASE("another scene comes from its own file, so the open scene's edits do not matter") {
		CHECK(bool(Dictionary(fixture.call("{\"scene\": \"res://other.oscn\"}").get_value())["saved"]));
	}
}

TEST_CASE("[Editor][AiRender] A batch refuses the render tool") {
	Fixture fixture;
	const AiResult result = fixture.catalog.call("batch", JSON::parse_string("{\"calls\": [{\"tool\": \"render_scene\"}]}"));
	CHECK(result.get_code() == "refused");
	CHECK(result.get_message().contains("apart from the editor"));
	CHECK(fixture.arguments.is_empty());
}

TEST_CASE("[Editor][AiRender] The tool server answers the picture as an image next to the text") {
	Fixture fixture;
	AiMcpServer server(fixture.catalog, "1");
	const Dictionary reply = JSON::parse_string(server.handle(R"json({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"render_scene"}})json"));
	const Dictionary result = reply["result"];
	CHECK_FALSE(bool(result["isError"]));
	const Array content = result["content"];
	REQUIRE(content.size() == 2);
	CHECK(String(Dictionary(content[0])["type"]) == "text");
	CHECK(String(Dictionary(content[1])["type"]) == "image");
	CHECK(String(Dictionary(content[1])["mimeType"]) == "image/png");
	CHECK(String(Dictionary(content[1])["data"]).begins_with(PICTURE_START));
	CHECK_FALSE(String(Dictionary(content[0])["text"]).contains(PICTURE_START));
}

} // namespace TestAiRender

#endif // TOOLS_ENABLED
