/**************************************************************************/
/*  test_project_list_rules.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_project_list_rules);

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/project_manager/project_list_rules.h"
#include "editor/project_manager/project_scan.h"
#include "tests/test_utils.h"

namespace TestProjectListRules {

static String _version_feature(int in_major, int in_minor) {
	return itos(in_major) + "." + itos(in_minor);
}

TEST_CASE("[Editor][ProjectListRules] A project version is compared to this build") {
	using ProjectListRules::compare_version;
	using ProjectListRules::VersionRelation;
	const int major = ORBLIT_VERSION_MAJOR;
	const int minor = ORBLIT_VERSION_MINOR;
	CHECK(compare_version(_version_feature(major, minor)) == VersionRelation::SAME);
	CHECK(compare_version(_version_feature(major + 1, minor)) == VersionRelation::NEWER_MAJOR);
	CHECK(compare_version(_version_feature(major - 1, minor + 1)) == VersionRelation::OLDER_MAJOR);
	CHECK(compare_version(_version_feature(major, minor + 1)) == VersionRelation::NEWER_MINOR);
	CHECK(compare_version(_version_feature(major, minor - 1)) == VersionRelation::OLDER_MINOR);
}

TEST_CASE("[Editor][ProjectListRules] A search takes tags out of its text") {
	const ProjectListRules::Search search = ProjectListRules::parse_search("my tag:a game tag:b");
	CHECK(search.text == "my game");
	CHECK(search.tags == PackedStringArray({ "a", "b" }));
	CHECK(search.matches("My Game", "/work/one", { "a", "b", "c" }));
	CHECK_FALSE(search.matches("My Game", "/work/one", { "a" }));

	// The folder name counts, and the parents only once the text holds a slash.
	CHECK(ProjectListRules::parse_search("one").matches("Game", "/work/one", {}));
	CHECK_FALSE(ProjectListRules::parse_search("work").matches("Game", "/work/one", {}));
	CHECK(ProjectListRules::parse_search("work/").matches("Game", "/work/one", {}));
}

TEST_CASE("[Editor][ProjectListRules] A tag is added to the search and taken out again") {
	using ProjectListRules::toggle_search_tag;
	CHECK(toggle_search_tag("", "a") == "tag:a");
	CHECK(toggle_search_tag("game", "a") == "game tag:a");
	CHECK(toggle_search_tag("game ", "a") == "game tag:a");
	CHECK(toggle_search_tag("tag:a tag:b", "a") == "tag:b");
}

TEST_CASE("[Editor][ProjectListRules] The user data folder of a project that is not loaded") {
	Ref<ConfigFile> project;
	project.instantiate();
	const String shared = OS::get_singleton()->get_orblit_dir_name().path_join("app_userdata");
	CHECK(ProjectListRules::get_user_dir(project, "") == shared.path_join("[unnamed project]"));
	CHECK(ProjectListRules::get_user_dir(project, "Game") == shared.path_join("Game"));

	project->set_value("application", "config/use_custom_user_dir", true);
	CHECK(ProjectListRules::get_user_dir(project, "Game") == "Game");
	project->set_value("application", "config/custom_user_dir_name", "Studio/Game");
	CHECK(ProjectListRules::get_user_dir(project, "Game") == "Studio/Game");
}

static void _make_project(const String &in_folder) {
	DirAccess::make_dir_recursive_absolute(in_folder);
	FileAccess::open(in_folder.path_join("project.orblit"), FileAccess::WRITE);
}

TEST_CASE("[Editor][ProjectListRules] A scan finds project folders and skips hidden ones") {
	const String root = TestUtils::get_temp_path("project_scan");
	_make_project(root.path_join("first"));
	_make_project(root.path_join("group/second"));
	_make_project(root.path_join(".hidden/third"));

	ProjectScan scan;
	scan.start({ root });
	CHECK(scan.is_pending());
	for (int i = 0; i < 5000 && scan.is_running(); i++) {
		OS::get_singleton()->delay_usec(1000);
	}
	CHECK_FALSE(scan.is_running());
	scan.stop();
	CHECK_FALSE(scan.is_pending());

	Vector<String> names;
	for (const String &folder : scan.get_found()) {
		names.push_back(folder.get_file());
	}
	names.sort();
	CHECK(names == Vector<String>({ "first", "second" }));
}

} // namespace TestProjectListRules

#endif // TOOLS_ENABLED
