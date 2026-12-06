/**************************************************************************/
/*  ai_render_tools.h                                                     */

#pragma once

#include "engine/editor/ai/ai_tool.h"

#include "core/error/error_list.h"

class AiCatalogue;

// How an engine program ended.
struct AiEngineRun {
	// False when the program could not start.
	bool started = true;
	bool timed_out = false;
	int exit_code = 0;
};

// What the render tool needs from the editor: the open scene, the project's scenes and folder, and a way to run the
// engine program. The runner is a hook so a test can answer without a second engine.
struct AiRenderHooks {
	// The open scene file, or an empty string when none is open.
	std::function<String()> get_open_scene;
	// Every scene file under res://.
	std::function<Vector<String>()> find_scenes;
	// Whether the open scene has edits that no file holds.
	std::function<bool()> has_edits;
	std::function<Error()> save_scene;
	// The folder of the project, as a path on disk.
	std::function<String()> get_project_folder;
	// Runs the engine program with these arguments and waits for it. It stops the program when the seconds are up.
	std::function<AiEngineRun(const Vector<String> &p_arguments, int p_limit_seconds)> run_engine;
};

// The tool that draws a saved scene, 2D or 3D, so an assistant can look at what it built. The editor's own engine
// draws into its own window and a process holds one engine, so the scene is drawn by a second engine program.
class AiRenderTools {
	AiRenderHooks hooks;

	AiResult _render(const AiArgs &p_args) const;

public:
	explicit AiRenderTools(const AiRenderHooks &p_hooks) :
			hooks(p_hooks) {}

	void add_tools(AiCatalogue &p_catalogue);
};
