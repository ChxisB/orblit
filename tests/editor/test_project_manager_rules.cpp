/**************************************************************************/
/*  test_project_manager_rules.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_project_manager_rules);

#ifdef TOOLS_ENABLED

#include "editor/project_manager/project_manager_rules.h"

namespace TestProjectManagerRules {

TEST_CASE("[Editor][ProjectManagerRules] A tag name is refused for one reason at a time") {
	using ProjectManagerRules::get_tag_name_problem;
	CHECK(get_tag_name_problem("open world").is_empty());
	CHECK(get_tag_name_problem("open_world").is_empty());
	CHECK(get_tag_name_problem("   ") == "Tag name can't be empty.");
	CHECK(get_tag_name_problem("_open") == "Tag name can't begin or end with underscore.");
	CHECK(get_tag_name_problem("open_") == "Tag name can't begin or end with underscore.");
	CHECK(get_tag_name_problem("open __ world") == "Tag name can't contain consecutive underscores or spaces.");
	CHECK(get_tag_name_problem("open _world") == "Tag name can't contain consecutive underscores or spaces.");
	CHECK(get_tag_name_problem("a/b") == "These characters are not allowed in tags: / \\ -.");
	CHECK(get_tag_name_problem("a-b") == "These characters are not allowed in tags: / \\ -.");
}

TEST_CASE("[Editor][ProjectManagerRules] A typed tag is stored lowercase with underscores") {
	CHECK(ProjectManagerRules::to_tag("  Open World ") == "open_world");
}

TEST_CASE("[Editor][ProjectManagerRules] Features are warned about by kind") {
	const ProjectManagerRules::FeatureWarning plain = ProjectManagerRules::describe_features({ "Rocket Science", "Time Travel" });
	CHECK_FALSE(plain.offer_backup);
	CHECK_FALSE(plain.names_version);
	CHECK(plain.text.contains("Rocket Science, Time Travel"));
	CHECK(plain.text.ends_with("Open anyway? Project will be modified."));

	const ProjectManagerRules::FeatureWarning old = ProjectManagerRules::describe_features({ "0.1", "Double Precision" });
	CHECK(old.offer_backup);
	CHECK(old.names_version);
	CHECK(old.text.begins_with("Warning: This project was last edited in Orblit 0.1."));
	CHECK(old.text.contains("double precision floats"));
	CHECK_FALSE(old.text.contains("not supported by this build"));

	const ProjectManagerRules::FeatureWarning doubles = ProjectManagerRules::describe_features({ "Double Precision" });
	CHECK(doubles.offer_backup);
	CHECK_FALSE(doubles.names_version);
}

TEST_CASE("[Editor][ProjectManagerRules] The recovery question opens with the crash only after one") {
	const String after_crash = ProjectManagerRules::describe_recovery_mode(true);
	const String asked_for = ProjectManagerRules::describe_recovery_mode(false);
	CHECK(after_crash.begins_with("It looks like Orblit crashed"));
	CHECK(asked_for.begins_with("Recovery Mode is a special mode"));
	CHECK(after_crash.ends_with(asked_for));
	CHECK(asked_for.contains(String::utf8("features:\n\n•  Tool scripts\n•  Editor plugins\n")));
}

} // namespace TestProjectManagerRules

#endif // TOOLS_ENABLED
