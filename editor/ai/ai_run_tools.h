/**************************************************************************/
/*  ai_run_tools.h                                                        */

#pragma once

#include "editor/ai/ai_tool.h"

class AiCatalogue;

// What the run tools need from the editor and from a running game.
struct AiRunHooks {
	// The open scene file, or an empty string when none is open.
	std::function<String()> get_open_scene;
	// The project's main scene as a res:// path, or an empty string.
	std::function<String()> get_main_scene;
	std::function<Vector<String>()> find_scenes;
	std::function<void(const String &in_scene)> play;
	std::function<void()> stop;
	// The scene that runs, or an empty string when no game runs.
	std::function<String()> get_playing_scene;
	// Whether the running game has reached the editor.
	std::function<bool()> is_connected;
	// Puts a question to the running game. An empty Dictionary means no answer.
	std::function<Dictionary(const String &in_kind, const Array &in_args)> ask;
	std::function<Array(int in_limit)> list_log;
	std::function<Array(int in_limit)> list_errors;
};

// The tools that run the game, read what it prints and holds, look at its screen and press its input actions.
class AiRunTools {
	AiRunHooks hooks;

	AiResult _run(const AiArgs &in_args) const;
	AiResult _stop() const;
	AiResult _output(const AiArgs &in_args) const;
	AiResult _ask(const String &in_kind, const Array &in_args) const;
	AiResult _entity(const AiArgs &in_args) const;
	AiResult _screenshot() const;
	AiResult _input(const AiArgs &in_args) const;

public:
	explicit AiRunTools(const AiRunHooks &in_hooks) :
			hooks(in_hooks) {}

	void add_tools(AiCatalogue &in_catalogue);
};
