/**************************************************************************/
/*  ai_render_tools.cpp                                                   */

#include "ai_render_tools.h"

#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/ai/ai_catalogue.h"

namespace {

constexpr int DEFAULT_FRAMES = 6;
constexpr int MAX_FRAMES = 120;
constexpr int FRAMES_PER_SECOND = 10;
// shortcut: the editor waits for the engine, so its window stays still this long at most. Run the engine off the main thread if a scene needs longer.
constexpr int LIMIT_SECONDS = 30;
constexpr int TAIL_LINES = 6;
// The signature, then the width and the height as the first two fields of the header chunk.
constexpr int PNG_HEADER = 24;
constexpr int PNG_WIDTH_AT = 16;
constexpr int PNG_HEIGHT_AT = 20;
const char *FRAME_STEM = "frame";
const uint8_t PNG_SIGNATURE[] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };

// The last lines the engine printed, for a message when it failed.
String _get_tail(const String &in_log) {
	// An engine that died before it opened its log leaves none.
	if (!FileAccess::exists(in_log)) {
		return String();
	}
	Vector<String> lines;
	for (const String &line : FileAccess::get_file_as_string(in_log).split("\n", false)) {
		if (!line.strip_edges().is_empty()) {
			lines.push_back(line.strip_edges());
		}
	}
	String tail;
	for (int i = MAX(0, lines.size() - TAIL_LINES); i < lines.size(); i++) {
		tail += (tail.is_empty() ? "" : " | ") + lines[i];
	}
	return tail.is_empty() ? String() : " It printed: " + tail;
}

// The frames are named with a number, which sorts in the order they were drawn.
String _find_last_frame(const String &in_folder) {
	Vector<String> frames;
	for (const String &file : DirAccess::get_files_at(in_folder)) {
		if (file.begins_with(FRAME_STEM) && file.get_extension() == "png") {
			frames.push_back(file);
		}
	}
	frames.sort();
	return frames.is_empty() ? String() : in_folder.path_join(frames[frames.size() - 1]);
}

int _read_int(const Vector<uint8_t> &in_bytes_arg, int in_at) {
	return (in_bytes_arg[in_at] << 24) | (in_bytes_arg[in_at + 1] << 16) | (in_bytes_arg[in_at + 2] << 8) | in_bytes_arg[in_at + 3];
}

bool _is_png(const Vector<uint8_t> &in_bytes_arg) {
	if (in_bytes_arg.size() < PNG_HEADER) {
		return false;
	}
	for (int i = 0; i < int(sizeof(PNG_SIGNATURE)); i++) {
		if (in_bytes_arg[i] != PNG_SIGNATURE[i]) {
			return false;
		}
	}
	return true;
}

Vector<String> _make_arguments(const String &in_project, const String &in_folder, const String &in_scene_arg, int in_frames) {
	Vector<String> arguments;
	// The movie path must be absolute, or the engine reads it as a path under res://. The engine adds the frame number to the name.
	for (const String &word : { String("--path"), in_project, String("--write-movie"), in_folder.path_join(String(FRAME_STEM) + ".png"), String("--fixed-fps"), itos(FRAMES_PER_SECOND), String("--quit-after"), itos(in_frames), String("--audio-driver"), String("Dummy"), String("--log-file"), in_folder.path_join("engine.log"), in_scene_arg }) {
		arguments.push_back(word);
	}
	return arguments;
}

// Why the run gave no picture, or an empty string when it ended well.
String _get_refusal(const AiEngineRun &in_run, const String &in_log) {
	if (!in_run.started) {
		return "The engine program could not start.";
	}
	if (in_run.timed_out) {
		return vformat("The engine did not finish in %d seconds and was stopped.%s", LIMIT_SECONDS, _get_tail(in_log));
	}
	if (in_run.exit_code != 0) {
		return vformat("The engine stopped with code %d. A machine with no display cannot draw.%s", in_run.exit_code, _get_tail(in_log));
	}
	return String();
}

} // namespace

AiResult AiRenderTools::_render(const AiArgs &in_args) const {
	const String open = hooks.get_open_scene();
	const String scene = in_args.get_text("scene", open);
	if (scene.is_empty()) {
		return AiResult::fail("no_scene", "No scene is open and none was named. Call scene_open, or name a scene in the scene argument.");
	}
	if (!hooks.find_scenes().has(scene)) {
		return AiResult::fail("not_found", vformat("There is no scene %s. project_info lists the scenes.", scene));
	}
	const int frames = in_args.get_whole("frames", DEFAULT_FRAMES);
	if (frames < 1 || frames > MAX_FRAMES) {
		return AiResult::fail("bad_argument", vformat("The argument frames must be from 1 to %d.", MAX_FRAMES));
	}
	// The picture comes from the file, so edits of the open scene that no file holds are missing from it.
	bool lacks_edits = scene == open && hooks.has_edits();
	if (lacks_edits && in_args.get_flag("save", false)) {
		if (hooks.save_scene() != OK) {
			return AiResult::fail("io", "The open scene could not be saved.");
		}
		lacks_edits = false;
	}

	Error made = OK;
	const Ref<DirAccess> temp = DirAccess::create_temp("orblit-render", false, &made);
	if (made != OK || temp.is_null()) {
		return AiResult::fail("io", "A folder for the picture could not be made.");
	}
	const String folder = temp->get_current_dir();
	const AiEngineRun run = hooks.run_engine(_make_arguments(hooks.get_project_folder(), folder, scene, frames), LIMIT_SECONDS);
	const String log = folder.path_join("engine.log");
	const String refusal = _get_refusal(run, log);
	if (!refusal.is_empty()) {
		return AiResult::fail("refused", refusal);
	}
	const String last = _find_last_frame(folder);
	if (last.is_empty()) {
		return AiResult::fail("refused", "The engine ended and left no picture.");
	}
	const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(last);
	if (!_is_png(bytes)) {
		return AiResult::fail("refused", "The engine wrote a file that is not a PNG picture." + _get_tail(log));
	}

	Dictionary image;
	image["mime_type"] = "image/png";
	image["data"] = CryptoCore::b64_encode_str(bytes.ptr(), bytes.size());
	Dictionary answer;
	answer["scene"] = scene;
	answer["saved"] = !lacks_edits;
	answer["width"] = _read_int(bytes, PNG_WIDTH_AT);
	answer["height"] = _read_int(bytes, PNG_HEIGHT_AT);
	answer["image"] = image;
	return AiResult::ok(answer);
}

void AiRenderTools::add_tools(AiCatalogue &in_catalogue) {
	AiTool render;
	render.name = "render_scene";
	render.description = vformat("Draws a scene in an engine of its own and answers a picture of the last frame. It draws the file as saved. The answer says saved false when the open scene has edits the picture lacks, so call scene_save, or pass save true. It plays the scene for a few frames, so a script runs in it. The picture has the size the project's window settings give, and the answer states it. A window shows for a moment. A machine with no display cannot draw. The editor waits for the picture and stops it after %d seconds.", LIMIT_SECONDS);
	render.args.push_back(AiArg::text("scene", "The scene file to draw. The open scene when left out.").optional());
	render.args.push_back(AiArg::whole("frames", vformat("How many frames to play before the picture, from 1 to %d. The default is %d. Raise it for a scene that moves into place.", MAX_FRAMES, DEFAULT_FRAMES)).optional());
	render.args.push_back(AiArg::flag("save", "Save the open scene first, when it has edits and is the scene drawn. False when left out.").optional());
	render.kind = AiKind::READ;
	render.slow = true;
	render.run = [this](const AiArgs &in_args) { return _render(in_args); };
	in_catalogue.add(render);
}
