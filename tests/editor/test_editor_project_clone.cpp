/**************************************************************************/
/*  test_editor_project_clone.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_project_clone)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/object/message_queue.h"
#include "core/os/os.h"
#include "editor/project_manager/project_clone.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "tests/signal_watcher.h"
#include "tests/test_utils.h"

class TestProjectCloneAccessor {
public:
	static LineEdit *url(ProjectClone *p_clone) { return p_clone->url; }
	static LineEdit *folder(ProjectClone *p_clone) { return p_clone->folder; }
	static Label *message(ProjectClone *p_clone) { return p_clone->message; }
};

namespace TestEditorProjectClone {

static bool run_git(const List<String> &p_args) {
	String output;
	int exit_code = -1;
	return OS::get_singleton()->execute("git", p_args, &output, &exit_code) == OK && exit_code == 0;
}

static Vector<String> args_of_vector() {
	return { "clone", "--", "https://host/user/repo.git", "/tmp/repo" };
}

static List<String> args_of(const Vector<String> &p_args) {
	List<String> args;
	for (const String &arg : p_args) {
		args.push_back(arg);
	}
	return args;
}

TEST_CASE("[Editor][ProjectClone] The folder name comes from the last part of the address") {
	CHECK(ProjectClone::name_from_url("https://github.com/user/project.git") == "project");
	CHECK(ProjectClone::name_from_url("https://github.com/user/project/") == "project");
	CHECK(ProjectClone::name_from_url("git@github.com:user/project.git") == "project");
	CHECK(ProjectClone::name_from_url("/home/me/projects/harbour") == "harbour");
	CHECK(ProjectClone::name_from_url("project.git") == "project");
	CHECK(ProjectClone::name_from_url("C:\\Users\\me\\harbour") == "harbour");
	CHECK(ProjectClone::name_from_url("C:\\Users\\me\\harbour\\") == "harbour");
}

TEST_CASE("[Editor][ProjectClone] Only an address git can read is valid") {
	CHECK(ProjectClone::is_valid_url("https://github.com/user/project.git"));
	CHECK(ProjectClone::is_valid_url("git@github.com:user/project.git"));
	CHECK(ProjectClone::is_valid_url("/home/me/harbour"));
	CHECK_FALSE(ProjectClone::is_valid_url(""));
	CHECK_FALSE(ProjectClone::is_valid_url("project"));
	CHECK_FALSE(ProjectClone::is_valid_url("--upload-pack=sh/x"));
	CHECK_FALSE(ProjectClone::is_valid_url("https://github.com/user/my project"));
	CHECK_FALSE(ProjectClone::is_valid_url(" https://github.com/user/project"));
}

TEST_CASE("[Editor][ProjectClone] The address sits behind a separator, so it is never an option") {
	const List<String> args = ProjectClone::make_args("https://host/user/repo.git", "/tmp/repo");
	Vector<String> seen;
	for (const String &arg : args) {
		seen.push_back(arg);
	}
	CHECK(seen == args_of_vector());
}

TEST_CASE("[Editor][ProjectClone] The Clone button stays off until the address and folder are good") {
	const String parent = TestUtils::get_temp_path("project_clone_parent");
	DirAccess::make_dir_recursive_absolute(parent.path_join("taken"));

	ProjectClone *clone = memnew(ProjectClone);
	ERR_PRINT_OFF
	TestProjectCloneAccessor::folder(clone)->set_text(parent);
	TestProjectCloneAccessor::url(clone)->set_text("https://host/user/fresh.git");
	TestProjectCloneAccessor::url(clone)->emit_signal(SceneStringName(text_changed), "https://host/user/fresh.git");
	CHECK_FALSE(clone->get_ok_button()->is_disabled());

	TestProjectCloneAccessor::url(clone)->set_text("nonsense");
	TestProjectCloneAccessor::url(clone)->emit_signal(SceneStringName(text_changed), "nonsense");
	CHECK(clone->get_ok_button()->is_disabled());
	CHECK(TestProjectCloneAccessor::message(clone)->get_text() == "This does not look like a Git address.");

	TestProjectCloneAccessor::url(clone)->set_text("https://host/user/taken.git");
	TestProjectCloneAccessor::url(clone)->emit_signal(SceneStringName(text_changed), "https://host/user/taken.git");
	CHECK(clone->get_ok_button()->is_disabled());
	CHECK(TestProjectCloneAccessor::message(clone)->get_text() == "A folder named \"taken\" is already there.");

	TestProjectCloneAccessor::folder(clone)->set_text("/no/such/folder");
	TestProjectCloneAccessor::folder(clone)->emit_signal(SceneStringName(text_changed), "/no/such/folder");
	CHECK(TestProjectCloneAccessor::message(clone)->get_text() == "The folder does not exist.");
	ERR_PRINT_ON
	memdelete(clone);
}

TEST_CASE("[Editor][ProjectClone] A clone from a local repository lands in the folder and says so") {
	if (!run_git(args_of({ "--version" }))) {
		MESSAGE("Git is not installed, so this check does nothing.");
		return;
	}
	const String root = TestUtils::get_temp_path("project_clone_run");
	const String source = root.path_join("source");
	const String parent = root.path_join("into");
	DirAccess::make_dir_recursive_absolute(source);
	DirAccess::make_dir_recursive_absolute(parent);
	REQUIRE(run_git(args_of({ "init", "-q", source })));
	REQUIRE(run_git(args_of({ "-C", source, "-c", "user.name=Test", "-c", "user.email=test@example.com", "commit", "-q", "--allow-empty", "-m", "first" })));

	ProjectClone *clone = memnew(ProjectClone);
	SIGNAL_WATCH(clone, "project_cloned");
	TestProjectCloneAccessor::folder(clone)->set_text(parent);
	TestProjectCloneAccessor::url(clone)->set_text(source);
	TestProjectCloneAccessor::url(clone)->emit_signal(SceneStringName(text_changed), source);
	REQUIRE_FALSE(clone->get_ok_button()->is_disabled());

	clone->get_ok_button()->emit_signal(SceneStringName(pressed));
	for (int i = 0; i < 200 && !DirAccess::dir_exists_absolute(parent.path_join("source").path_join(".git")); i++) {
		OS::get_singleton()->delay_usec(50000);
	}
	// The thread has finished its work. Its deferred call tells the dialog.
	for (int i = 0; i < 100; i++) {
		MessageQueue::get_singleton()->flush();
		OS::get_singleton()->delay_usec(10000);
	}

	CHECK(DirAccess::dir_exists_absolute(parent.path_join("source").path_join(".git")));
	Array expected_args;
	expected_args.push_back(parent.path_join("source"));
	Array expected;
	expected.push_back(expected_args);
	SIGNAL_CHECK("project_cloned", expected);
	SIGNAL_UNWATCH(clone, "project_cloned");
	memdelete(clone);
}

TEST_CASE("[Editor][ProjectClone] A dialog closed mid-clone does not open the project") {
	if (!run_git(args_of({ "--version" }))) {
		MESSAGE("Git is not installed, so this check does nothing.");
		return;
	}
	const String root = TestUtils::get_temp_path("project_clone_abandon");
	const String source = root.path_join("source");
	const String parent = root.path_join("into");
	DirAccess::make_dir_recursive_absolute(source);
	DirAccess::make_dir_recursive_absolute(parent);
	REQUIRE(run_git(args_of({ "init", "-q", source })));
	REQUIRE(run_git(args_of({ "-C", source, "-c", "user.name=Test", "-c", "user.email=test@example.com", "commit", "-q", "--allow-empty", "-m", "first" })));

	ProjectClone *clone = memnew(ProjectClone);
	SIGNAL_WATCH(clone, "project_cloned");
	TestProjectCloneAccessor::folder(clone)->set_text(parent);
	TestProjectCloneAccessor::url(clone)->set_text(source);
	TestProjectCloneAccessor::url(clone)->emit_signal(SceneStringName(text_changed), source);
	REQUIRE_FALSE(clone->get_ok_button()->is_disabled());

	clone->get_ok_button()->emit_signal(SceneStringName(pressed));
	clone->get_cancel_button()->emit_signal(SceneStringName(pressed));
	for (int i = 0; i < 100; i++) {
		MessageQueue::get_singleton()->flush();
		OS::get_singleton()->delay_usec(50000);
	}

	SIGNAL_CHECK_FALSE("project_cloned");
	SIGNAL_UNWATCH(clone, "project_cloned");
	memdelete(clone);
}

TEST_CASE("[Editor][ProjectClone] A failed clone keeps git's message and lets the user try again") {
	if (!run_git(args_of({ "--version" }))) {
		MESSAGE("Git is not installed, so this check does nothing.");
		return;
	}
	const String root = TestUtils::get_temp_path("project_clone_fail");
	const String parent = root.path_join("into");
	DirAccess::make_dir_recursive_absolute(parent);
	const String missing = root.path_join("no_such_repo");

	ProjectClone *clone = memnew(ProjectClone);
	TestProjectCloneAccessor::folder(clone)->set_text(parent);
	TestProjectCloneAccessor::url(clone)->set_text(missing);
	TestProjectCloneAccessor::url(clone)->emit_signal(SceneStringName(text_changed), missing);
	REQUIRE_FALSE(clone->get_ok_button()->is_disabled());

	clone->get_ok_button()->emit_signal(SceneStringName(pressed));
	for (int i = 0; i < 100 && TestProjectCloneAccessor::message(clone)->get_text().begins_with("Cloning"); i++) {
		MessageQueue::get_singleton()->flush();
		OS::get_singleton()->delay_usec(50000);
	}

	CHECK(TestProjectCloneAccessor::message(clone)->get_text().begins_with("Git stopped"));
	CHECK_FALSE(clone->get_ok_button()->is_disabled());
	memdelete(clone);
}

} // namespace TestEditorProjectClone

#endif // TOOLS_ENABLED
