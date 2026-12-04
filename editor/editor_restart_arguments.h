/**************************************************************************/
/*  editor_restart_arguments.h                                            */

#pragma once

#include "core/containers/list.h"
#include "core/string/ustring.h"

// Builds the command line for the editor process that starts when the editor restarts.
namespace EditorRestartArguments {

struct Plan {
	bool to_project_manager = false;
	// The project manager starts in the folder of the executable, unless that is unknown.
	String executable_dir;
	String project_path;
	bool clear_shader_cache = false;
	String scene_to_reopen;
};

// Arguments that the running editor forwards come first. The project manager does not repeat `--verbose`.
[[nodiscard]] List<String> build(const List<String> &in_forwarded, const Plan &in_plan);

} // namespace EditorRestartArguments
