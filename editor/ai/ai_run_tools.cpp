/**************************************************************************/
/*  ai_run_tools.cpp                                                      */

#include "ai_run_tools.h"

#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_property_json.h"

namespace {

constexpr int DEFAULT_LINES = 100;
constexpr int MAX_LINES = 1000;
constexpr double DEFAULT_HOLD_SECONDS = 0.1;
constexpr double MAX_HOLD_SECONDS = 5.0;

// The game names the file, so only the kind of file it makes is read and deleted.
bool _is_game_picture(const String &in_path) {
	const String temp = OS::get_singleton()->get_temp_path().simplify_path();
	return in_path.simplify_path().get_base_dir() == temp && in_path.get_file().begins_with("scr-") && in_path.get_extension() == "png";
}

} // namespace

AiResult AiRunTools::_run(const AiArgs &in_args) const {
	String scene = in_args.get_text("scene", hooks.get_main_scene());
	if (scene.is_empty()) {
		scene = hooks.get_open_scene();
	}
	if (scene.is_empty()) {
		return AiResult::fail("no_scene", "The project has no main scene and none is open. Name a scene in the scene argument.");
	}
	if (!hooks.find_scenes().has(scene)) {
		return AiResult::fail("not_found", vformat("There is no scene %s. project_info lists the scenes.", scene));
	}
	hooks.play(scene);
	Dictionary answer;
	answer["scene"] = scene;
	answer["note"] = "The game takes a moment to start. game_output shows what it prints.";
	return AiResult::ok(answer);
}

AiResult AiRunTools::_stop() const {
	Dictionary answer;
	answer["was_running"] = !hooks.get_playing_scene().is_empty();
	hooks.stop();
	return AiResult::ok(answer);
}

AiResult AiRunTools::_output(const AiArgs &in_args) const {
	const int limit = CLAMP(in_args.get_whole("limit", DEFAULT_LINES), 1, MAX_LINES);
	const String scene = hooks.get_playing_scene();
	Dictionary answer;
	answer["playing"] = !scene.is_empty();
	answer["connected"] = !scene.is_empty() && hooks.is_connected();
	answer["scene"] = scene;
	answer["log"] = hooks.list_log(limit);
	answer["errors"] = hooks.list_errors(limit);
	return AiResult::ok(answer);
}

AiResult AiRunTools::_ask(const String &in_kind, const Array &in_args) const {
	if (hooks.get_playing_scene().is_empty()) {
		return AiResult::fail("refused", "No game is running. game_run starts one.");
	}
	if (!hooks.is_connected()) {
		return AiResult::fail("refused", "The game has not reached the editor yet. Try again in a moment.");
	}
	const Dictionary answer = hooks.ask(in_kind, in_args);
	if (answer.is_empty()) {
		return AiResult::fail("refused", "The running game did not answer. game_output shows whether it stopped on an error.");
	}
	if (answer.has("error")) {
		return AiResult::fail("not_found", answer["error"]);
	}
	return AiResult::ok(answer);
}

AiResult AiRunTools::_entity(const AiArgs &in_args) const {
	Array args;
	args.push_back(in_args.get_text("path", String()));
	const AiResult result = _ask("describe", args);
	if (result.is_error()) {
		return result;
	}
	Dictionary answer = Dictionary(result.get_value()).duplicate();
	const Dictionary values = answer.get("properties", Dictionary());
	Dictionary shown;
	for (const KeyValue<Variant, Variant> &entry : values) {
		shown[entry.key] = AiPropertyJson::to_json(entry.value);
	}
	answer["properties"] = shown;
	return AiResult::ok(answer);
}

AiResult AiRunTools::_screenshot() const {
	const AiResult result = _ask("screenshot", Array());
	if (result.is_error()) {
		return result;
	}
	const Dictionary taken = result.get_value();
	const String path = taken.get("path", String());
	if (!_is_game_picture(path)) {
		return AiResult::fail("refused", "The game named a file that is not its picture.");
	}
	const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(path);
	DirAccess::remove_absolute(path);
	if (bytes.is_empty()) {
		return AiResult::fail("io", "The picture of the game could not be read.");
	}
	Dictionary image;
	image["mime_type"] = "image/png";
	image["data"] = CryptoCore::b64_encode_str(bytes.ptr(), bytes.size());
	Dictionary answer;
	answer["width"] = taken.get("width", 0);
	answer["height"] = taken.get("height", 0);
	answer["image"] = image;
	return AiResult::ok(answer);
}

AiResult AiRunTools::_input(const AiArgs &in_args) const {
	const double seconds = in_args.get_number("seconds", DEFAULT_HOLD_SECONDS);
	if (seconds <= 0.0 || seconds > MAX_HOLD_SECONDS) {
		return AiResult::fail("bad_argument", vformat("The argument seconds is above 0 and at most %s.", String::num(MAX_HOLD_SECONDS)));
	}
	Array args;
	args.push_back(in_args.get_text("action"));
	args.push_back(seconds);
	return _ask("press", args);
}

void AiRunTools::add_tools(AiCatalogue &in_catalogue) {
	in_catalogue.add({ "game_run", "Runs the game from a scene: the one named, else the main scene, else the open one. The editor saves first, as its own Run button does. The tool does not wait for the game.", { AiArg::text("scene", "The scene file to start with.").optional() }, AiKind::RUN, [this](const AiArgs &a) { return _run(a); } });
	in_catalogue.add({ "game_stop", "Stops the running game.", {}, AiKind::RUN, [this](const AiArgs &) { return _stop(); } });
	in_catalogue.add({ "game_output", "Answers whether a game runs, the newest lines of the editor's Output panel, which holds what the game prints, and the game's errors and warnings.", { AiArg::whole("limit", vformat("How many of the newest lines and errors, up to %d. The default is %d.", MAX_LINES, DEFAULT_LINES)).optional() }, AiKind::READ, [this](const AiArgs &a) { return _output(a); } });
	in_catalogue.add({ "game_entity", "Reads an entity of the running game: its class, children and current property values. It changes nothing.", { AiArg::text("path", "The entity's path from the running scene's root, such as Player. A path starting /root/ reaches an autoload. The scene's root when left out.").optional() }, AiKind::READ, [this](const AiArgs &a) { return _entity(a); } });
	in_catalogue.add({ "game_screenshot", "Answers a picture of the running game's screen.", {}, AiKind::READ, [this](const AiArgs &) { return _screenshot(); } });
	in_catalogue.add({ "game_input", "Presses an input action in the running game and releases it after a time. input_map lists the actions. The tool does not wait for the release.", { AiArg::text("action", "The action's name."), AiArg::number("seconds", vformat("How long to hold it, up to %s. The default is %s.", String::num(MAX_HOLD_SECONDS), String::num(DEFAULT_HOLD_SECONDS))).optional() }, AiKind::RUN, [this](const AiArgs &a) { return _input(a); } });
}
