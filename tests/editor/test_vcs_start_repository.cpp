/**************************************************************************/
/*  test_vcs_start_repository.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_vcs_start_repository)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/os/os.h"
#include "editor/version_control/editor_vcs_interface.h"

namespace TestVCSStartRepository {

static bool git_is_installed() {
	List<String> args;
	args.push_back("--version");
	String output;
	int exit_code = -1;
	return OS::get_singleton()->execute("git", args, &output, &exit_code) == OK && exit_code == 0;
}

TEST_CASE("[Editor][VCS] Starting a Git repository makes a .git folder") {
	if (!git_is_installed()) {
		MESSAGE("Git is not installed, so this check does nothing.");
		return;
	}
	Error err = OK;
	Ref<DirAccess> dir = DirAccess::create_temp("orblit_git_start", false, &err);
	REQUIRE(err == OK);

	EditorVCSInterface::start_git_repository(dir->get_current_dir());

	CHECK(DirAccess::dir_exists_absolute(dir->get_current_dir().path_join(".git")));
}

TEST_CASE("[Editor][VCS] A folder that does not exist gets no repository") {
	if (!git_is_installed()) {
		MESSAGE("Git is not installed, so this check does nothing.");
		return;
	}
	const String missing = OS::get_singleton()->get_temp_path().path_join("orblit_git_missing_folder");

	MUTE_ERROR_PRINTING
	EditorVCSInterface::start_git_repository(missing);
	UNMUTE_ERROR_PRINTING

	CHECK_FALSE(DirAccess::dir_exists_absolute(missing.path_join(".git")));
}

} // namespace TestVCSStartRepository

#endif // TOOLS_ENABLED
