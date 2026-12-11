/**************************************************************************/
/*  test_vcs_rules.cpp                                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_vcs_rules)

#ifdef TOOLS_ENABLED

#include "editor/version_control/vcs_rules.h"

namespace TestVCSRules {

// A line of a diff. A side the line is not on has the number -1.
static EditorVCSInterface::DiffLine line(int in_old_no, int in_new_no, const String &in_content) {
	EditorVCSInterface::DiffLine made;
	made.old_line_no = in_old_no;
	made.new_line_no = in_new_no;
	made.content = in_content;
	return made;
}

TEST_CASE("[Editor][VCSRules] A commit message splits at its first line") {
	CHECK(vcs_rules::summary_of("Fix the door\n\nIt stuck.\n") == "Fix the door");
	CHECK(vcs_rules::body_of("Fix the door\n\nIt stuck.\n") == "It stuck.");
	CHECK(vcs_rules::summary_of("Fix the door") == "Fix the door");
	CHECK(vcs_rules::body_of("Fix the door") == "");
}

TEST_CASE("[Editor][VCSRules] A commit date is shown in its own time zone") {
	CHECK(vcs_rules::date_string(0, 0) == "1970-01-01 00:00:00 +00:00");
	CHECK(vcs_rules::date_string(0, 90) == "1970-01-01 01:30:00 +01:30");
}

TEST_CASE("[Editor][VCSRules] The tab title counts the changes") {
	CHECK(vcs_rules::commit_tab_title(0) == "Commit");
	CHECK(vcs_rules::commit_tab_title(3) == "Commit (3)");
}

TEST_CASE("[Editor][VCSRules] The split view pairs removed lines with added ones") {
	List<EditorVCSInterface::DiffLine> diff;
	diff.push_back(line(1, 1, "same\n"));
	diff.push_back(line(2, -1, "old a\n"));
	diff.push_back(line(3, -1, "old b\n"));
	diff.push_back(line(-1, 2, "new a\n"));
	diff.push_back(line(-1, 3, "new b\n"));
	diff.push_back(line(-1, 4, "new c\n"));

	const LocalVector<EditorVCSInterface::DiffLine> rows = vcs_rules::pair_diff_lines(diff);

	REQUIRE(rows.size() == 4);
	CHECK(rows[0].old_text == "same");
	CHECK(rows[0].new_text == "same");
	CHECK(rows[1].old_text == "old a");
	CHECK(rows[1].new_text == "new a");
	CHECK(rows[1].new_line_no == 2);
	CHECK(rows[2].old_text == "old b");
	CHECK(rows[2].new_text == "new b");
	CHECK(rows[3].old_line_no == -1);
	CHECK(rows[3].old_text == "");
	CHECK(rows[3].new_text == "new c");
}

TEST_CASE("[Editor][VCSRules] An unchanged line ends a run of removed lines") {
	List<EditorVCSInterface::DiffLine> diff;
	diff.push_back(line(1, -1, "gone"));
	diff.push_back(line(2, 1, "kept"));
	diff.push_back(line(-1, 2, "added"));

	const LocalVector<EditorVCSInterface::DiffLine> rows = vcs_rules::pair_diff_lines(diff);

	REQUIRE(rows.size() == 3);
	CHECK(rows[0].new_text == "");
	CHECK(rows[2].old_text == "");
	CHECK(rows[2].new_text == "added");
}

TEST_CASE("[Editor][VCSRules] Login settings are blank until one is filled in") {
	vcs_rules::Credentials login;
	CHECK(login.is_blank());
	login.username = "   ";
	CHECK(login.is_blank());
	login.password = "   ";
	CHECK_FALSE(login.is_blank());
}

} // namespace TestVCSRules

#endif // TOOLS_ENABLED
