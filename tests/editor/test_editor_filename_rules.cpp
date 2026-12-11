/**************************************************************************/
/*  test_editor_filename_rules.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_filename_rules)

#ifdef TOOLS_ENABLED

#include "editor/editor_filename_rules.h"

namespace TestEditorFilenameRules {

Vector<String> make_vector(const std::initializer_list<const char *> &in_items) {
	Vector<String> result;
	for (const char *item : in_items) {
		result.push_back(item);
	}
	return result;
}

TEST_CASE("[Editor] Unique file names stay as they are") {
	const Vector<String> paths = make_vector({ "res://a/one.oscn", "res://b/two.oscn" });
	Vector<String> names = make_vector({ "one.oscn", "two.oscn" });
	EditorFilenameRules::disambiguate(paths, names);
	CHECK(names[0] == "one.oscn");
	CHECK(names[1] == "two.oscn");
}

TEST_CASE("[Editor] A shared file name takes its parent folder") {
	const Vector<String> paths = make_vector({ "res://levels/forest/main.oscn", "res://levels/city/main.oscn", "res://other.oscn" });
	Vector<String> names = make_vector({ "main.oscn", "main.oscn", "other.oscn" });
	EditorFilenameRules::disambiguate(paths, names);
	CHECK(names[0] == "forest/main.oscn");
	CHECK(names[1] == "city/main.oscn");
	CHECK(names[2] == "other.oscn");
}

TEST_CASE("[Editor] Folders are added until the names differ") {
	const Vector<String> paths = make_vector({ "res://a/x/main.oscn", "res://b/x/main.oscn" });
	Vector<String> names = make_vector({ "main.oscn", "main.oscn" });
	EditorFilenameRules::disambiguate(paths, names);
	CHECK(names[0] == "a/x/main.oscn");
	CHECK(names[1] == "b/x/main.oscn");
}

TEST_CASE("[Editor] The same path twice cannot be told apart") {
	const Vector<String> paths = make_vector({ "res://a/main.oscn", "res://a/main.oscn" });
	Vector<String> names = make_vector({ "main.oscn", "main.oscn" });
	EditorFilenameRules::disambiguate(paths, names);
	CHECK(names[0] == names[1]);
}

TEST_CASE("[Editor] Mismatched lengths leave the names alone") {
	const Vector<String> paths = make_vector({ "res://a/main.oscn" });
	Vector<String> names = make_vector({ "main.oscn", "main.oscn" });
	MUTE_ERROR_PRINTING
	EditorFilenameRules::disambiguate(paths, names);
	UNMUTE_ERROR_PRINTING
	CHECK(names[0] == "main.oscn");
	CHECK(names[1] == "main.oscn");
}

} // namespace TestEditorFilenameRules

#endif // TOOLS_ENABLED
