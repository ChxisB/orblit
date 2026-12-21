/**************************************************************************/
/*  editor_restart_arguments.cpp                                          */

#include "editor/editor_restart_arguments.h"

namespace EditorRestartArguments {

List<String> build(const List<String> &in_forwarded, const Plan &in_plan) {
	List<String> arguments(in_forwarded);

	if (in_plan.to_project_manager) {
		arguments.push_back("--project-manager");
		if (!in_plan.executable_dir.is_empty()) {
			arguments.push_back("--path");
			arguments.push_back(in_plan.executable_dir);
		}
		if (List<String>::Element *verbose = arguments.find("--verbose")) {
			arguments.erase(verbose);
		}
	} else {
		arguments.push_back("--path");
		arguments.push_back(in_plan.project_path);
		arguments.push_back("-e");
	}

	if (in_plan.clear_shader_cache) {
		arguments.push_back("--clear-shader-cache");
	}
	if (!in_plan.scene_to_reopen.is_empty()) {
		arguments.push_back(in_plan.scene_to_reopen);
	}
	return arguments;
}

} // namespace EditorRestartArguments
