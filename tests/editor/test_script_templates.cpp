/**************************************************************************/
/*  test_script_templates.cpp                                             */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_script_templates)

#ifdef TOOLS_ENABLED

#include "core/io/file_access.h"
#include "editor/script/script_templates.h"
#include "tests/test_utils.h"

namespace TestScriptTemplates {

static ScriptLanguage::ScriptTemplate read_text(const String &in_file_name, const String &in_text) {
	const String path = TestUtils::get_temp_path(in_file_name);
	{
		Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
		REQUIRE(file.is_valid());
		file->store_string(in_text);
	}
	return ScriptTemplates::read_file(path, "# meta-");
}

TEST_CASE("[Editor][ScriptTemplates] A line comment delimiter starts the meta lines") {
	CHECK(ScriptTemplates::meta_prefix({ "/* */", "//", "#" }) == "// meta-");
	CHECK(ScriptTemplates::meta_prefix({ "/* */" }) == " meta-");
}

TEST_CASE("[Editor][ScriptTemplates] A file gives its name, description and indented content") {
	const ScriptLanguage::ScriptTemplate read = read_text("named_template.txt", "# meta-name: Walker \n# meta-description: Walks\n\nrun\n    step\n\t  half\n  \tmixed");
	CHECK(read.name == "Walker");
	CHECK(read.description == "Walks");
	CHECK(read.content == "run\n_TS_step\n_TS_  half\n  _TS_mixed\n");
}

TEST_CASE("[Editor][ScriptTemplates] The indent width can be set, and a bad one is ignored") {
	CHECK(read_text("two_spaces.txt", "# meta-space-indent: 2\n    a").content == "_TS__TS_a\n");
	CHECK(read_text("no_width.txt", "# meta-space-indent: 0\n    a").content == "    a\n");

	MUTE_ERROR_PRINTING;
	CHECK(read_text("negative_width.txt", "# meta-space-indent: -2\n    a").content == "_TS_a\n");
	CHECK(read_text("word_width.txt", "# meta-space-indent: wide\n    a").content == "_TS_a\n");
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Editor][ScriptTemplates] A file without a name takes it from the file") {
	CHECK(read_text("quiet_walker.txt", "a").name == "Quiet Walker");
}

TEST_CASE("[Editor][ScriptTemplates] The last choice in the project wins, then the editor, then the nearest class") {
	ScriptTemplateChoice none("", "");
	CHECK(none.get_index() == -1);
	none.offer("a", 1, 1);
	none.offer("b", 2, 0);
	none.offer("c", 3, 0);
	CHECK(none.get_index() == 2);

	ScriptTemplateChoice remembered("c", "b");
	remembered.offer("a", 1, 0);
	remembered.offer("b", 2, 1);
	CHECK(remembered.get_index() == 2);
	remembered.offer("c", 3, 2);
	remembered.offer("b", 4, 2);
	CHECK(remembered.get_index() == 3);
}

TEST_CASE("[Editor][ScriptTemplates] The class hierarchy ends at Object") {
	const Vector<String> native = ScriptTemplates::class_hierarchy("Entity");
	REQUIRE(native.size() == 2);
	CHECK(native[0] == "Entity");
	CHECK(native[1] == "Object");

	const Vector<String> unknown = ScriptTemplates::class_hierarchy("NobodyKnowsThis");
	REQUIRE(unknown.size() == 2);
	CHECK(unknown[0] == "NobodyKnowsThis");

	CHECK(ScriptTemplates::class_hierarchy("not a name") == Vector<String>({ "Object" }));
}

} // namespace TestScriptTemplates

#endif // TOOLS_ENABLED
