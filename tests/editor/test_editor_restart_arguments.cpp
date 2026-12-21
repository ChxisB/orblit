/**************************************************************************/
/*  test_editor_restart_arguments.cpp                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_restart_arguments)

#ifdef TOOLS_ENABLED

#include "editor/editor_restart_arguments.h"

namespace TestEditorRestartArguments {

Vector<String> to_vector(const List<String> &in_list) {
	Vector<String> result;
	for (const String &item : in_list) {
		result.push_back(item);
	}
	return result;
}

TEST_CASE("[Editor] A project restart opens the editor on the project") {
	List<String> forwarded;
	forwarded.push_back("--verbose");
	EditorRestartArguments::Plan plan;
	plan.project_path = "/games/demo";
	plan.scene_to_reopen = "res://main.oscn";

	const Vector<String> result = to_vector(EditorRestartArguments::build(forwarded, plan));
	CHECK(result.size() == 5);
	CHECK(result[0] == "--verbose");
	CHECK(result[1] == "--path");
	CHECK(result[2] == "/games/demo");
	CHECK(result[3] == "-e");
	CHECK(result[4] == "res://main.oscn");
}

TEST_CASE("[Editor] The project manager starts in the executable folder without --verbose") {
	List<String> forwarded;
	forwarded.push_back("--verbose");
	forwarded.push_back("--headless");
	EditorRestartArguments::Plan plan;
	plan.to_project_manager = true;
	plan.executable_dir = "/apps/orblit";
	plan.project_path = "/games/demo";

	const Vector<String> result = to_vector(EditorRestartArguments::build(forwarded, plan));
	CHECK(result.size() == 4);
	CHECK(result[0] == "--headless");
	CHECK(result[1] == "--project-manager");
	CHECK(result[2] == "--path");
	CHECK(result[3] == "/apps/orblit");
}

TEST_CASE("[Editor] The project manager skips --path when the executable folder is unknown") {
	EditorRestartArguments::Plan plan;
	plan.to_project_manager = true;
	const Vector<String> result = to_vector(EditorRestartArguments::build(List<String>(), plan));
	CHECK(result.size() == 1);
	CHECK(result[0] == "--project-manager");
}

TEST_CASE("[Editor] Clearing the shader cache adds its flag before the scene") {
	EditorRestartArguments::Plan plan;
	plan.project_path = "/games/demo";
	plan.clear_shader_cache = true;
	plan.scene_to_reopen = "res://a.oscn";

	const Vector<String> result = to_vector(EditorRestartArguments::build(List<String>(), plan));
	CHECK(result.size() == 5);
	CHECK(result[3] == "--clear-shader-cache");
	CHECK(result[4] == "res://a.oscn");
}

} // namespace TestEditorRestartArguments

#endif // TOOLS_ENABLED
