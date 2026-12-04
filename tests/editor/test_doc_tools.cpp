/**************************************************************************/
/*  test_doc_tools.cpp                                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_doc_tools)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/doc/doc_tools.h"
#include "tests/test_utils.h"

namespace TestDocTools {

// Saves one class under p_folder, as the doctool does for a class it maps to a doc folder.
// Returns the schema location written into the class file.
static String schema_written_under(const String &p_root, const String &p_folder) {
	DirAccess::make_dir_recursive_absolute(p_root.path_join(p_folder));

	DocTools docs;
	DocData::ClassDoc probe;
	probe.name = "SchemaProbe";
	docs.class_list["SchemaProbe"] = probe;

	const String doc_folder = p_root.path_join(p_folder);
	HashMap<String, String> class_paths;
	class_paths["SchemaProbe"] = doc_folder;
	CHECK(docs.save_classes(p_root, class_paths, true) == OK);

	const String xml = FileAccess::get_file_as_string(doc_folder.path_join("SchemaProbe.xml"));
	const String key = "xsi:noNamespaceSchemaLocation=\"";
	const int start = xml.find(key) + key.length();
	return xml.substr(start, xml.find_char('"', start) - start);
}

static void remove_tree(const String &p_root) {
	Ref<DirAccess> dir = DirAccess::open(p_root);
	if (dir.is_valid()) {
		dir->erase_contents_recursive();
	}
	DirAccess::remove_absolute(p_root);
}

TEST_CASE("[Editor][DocTools] A grouped module climbs once per folder to the schema") {
	const String root = TestUtils::get_temp_path("doc_schema_grouped");
	CHECK(schema_written_under(root, "engine/modules/xr/probe/doc_classes") == "../../../../../docs/class.xsd");
	remove_tree(root);
}

TEST_CASE("[Editor][DocTools] A module at the top of engine/modules climbs one folder less") {
	const String root = TestUtils::get_temp_path("doc_schema_top");
	CHECK(schema_written_under(root, "engine/modules/probe/doc_classes") == "../../../../docs/class.xsd");
	remove_tree(root);
}

TEST_CASE("[Editor][DocTools] A path with a leading ./ climbs the same as one without") {
	const String root = TestUtils::get_temp_path("doc_schema_dot");
	CHECK(schema_written_under(root, "./engine/modules/xr/probe/doc_classes") == "../../../../../docs/class.xsd");
	remove_tree(root);
}

TEST_CASE("[Editor][DocTools] A doc folder outside engine/modules uses the sibling schema") {
	const String root = TestUtils::get_temp_path("doc_schema_platform");
	CHECK(schema_written_under(root, "engine/platform/probe/doc_classes") == "../class.xsd");
	remove_tree(root);
}

} // namespace TestDocTools

#endif // TOOLS_ENABLED
