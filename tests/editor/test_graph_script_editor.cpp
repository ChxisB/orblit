/**************************************************************************/
/*  test_graph_script_editor.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_graph_script_editor)

#ifdef TOOLS_ENABLED

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "editor/script/graph_script_editor.h"
#include "tests/test_utils.h"

namespace TestGraphScriptEditor {

// The editor does not link the graph script module, so a build without it has nothing to open.
static Ref<Resource> make_script() {
	if (!ClassRegistry::can_instantiate("GraphScript")) {
		return Ref<Resource>();
	}
	return Ref<Resource>(Object::cast_to<Resource>(ClassRegistry::instantiate("GraphScript")));
}

TEST_CASE("[Editor][GraphScript] A tab takes the file again when something else changed it on disk") {
	Ref<Resource> written = make_script();
	if (written.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	const String scratch = TestUtils::get_temp_path("graph_reload");
	DirAccess::make_dir_recursive_absolute(scratch);
	const String old_resource_path = TestProjectSettingsInternalsAccessor::resource_path();
	TestProjectSettingsInternalsAccessor::resource_path() = scratch;
	const String path = "res://reload.ograph";

	REQUIRE(int(written->call("add_function", "run")) == OK);
	REQUIRE(ResourceSaver::save(written, path) == OK);
	// The tab and a tool share this copy, because the loader hands out one per path.
	const Ref<Resource> open = ResourceLoader::load(path);
	REQUIRE(open.is_valid());
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(open);

	SUBCASE("a function added on disk shows in the open copy and the tab is not left unsaved") {
		REQUIRE(int(written->call("add_function", "stop")) == OK);
		REQUIRE(ResourceSaver::save(written, path) == OK);
		REQUIRE(String(open->call("get_snapshot")) != String(written->call("get_snapshot")));

		tab->reload_from_file();

		CHECK(String(open->call("get_snapshot")) == String(written->call("get_snapshot")));
		CHECK_FALSE(tab->is_unsaved());
	}

	SUBCASE("a tab with edits not saved is left saved once it takes the file") {
		REQUIRE(int(open->call("add_function", "mine")) == OK);
		tab->reload_from_file();

		CHECK(String(open->call("get_snapshot")) == String(written->call("get_snapshot")));
		CHECK_FALSE(tab->is_unsaved());
	}

	heap_delete(tab);
	TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
}

} // namespace TestGraphScriptEditor

#endif // TOOLS_ENABLED
