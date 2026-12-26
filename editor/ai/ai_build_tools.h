/**************************************************************************/
/*  ai_build_tools.h                                                      */

#pragma once

#include "core/os/process_id.h"
#include "editor/ai/ai_render_tools.h"

class AiCatalogue;

// What the build tools need from the editor: the project folder, its export presets and the engine program.
struct AiBuildHooks {
	// The folder of the project, as a path on disk.
	std::function<String()> get_project_folder;
	std::function<Vector<String>()> list_presets;
	// Runs the engine program with these arguments and waits for it. It stops the program when the seconds are up.
	std::function<AiEngineRun(const Vector<String> &in_arguments, int in_limit_seconds)> run_engine;
	// Starts the engine program and does not wait. Answers its process, or 0 when it did not start.
	std::function<ProcessID(const Vector<String> &in_arguments)> start_engine;
	std::function<bool(ProcessID in_process)> is_running;
	std::function<int(ProcessID in_process)> get_exit_code;
};

// The tools that run the project's tests and export it, each in an engine of its own.
class AiBuildTools {
	AiBuildHooks hooks;
	// The export this editor started last, or 0.
	ProcessID export_process = 0;
	String export_path;

	AiResult _test(const AiArgs &in_args) const;
	AiResult _export(const AiArgs &in_args);
	AiResult _export_state() const;

public:
	explicit AiBuildTools(const AiBuildHooks &in_hooks) :
			hooks(in_hooks) {}

	void add_tools(AiCatalogue &in_catalogue);
};
