/**************************************************************************/
/*  test_export_preset_rules.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_export_preset_rules)

#ifdef TOOLS_ENABLED

#include "editor/export/export_preset_rules.h"

namespace TestExportPresetRules {

static List<String> extensions(const Vector<String> &in_names) {
	List<String> listed;
	for (const String &name : in_names) {
		listed.push_back(name);
	}
	return listed;
}

TEST_CASE("[Editor][ExportPresetRules] A new preset takes the first free number") {
	CHECK(export_preset_rules::numbered_name("Web", {}) == "Web");
	CHECK(export_preset_rules::numbered_name("Web", { "Web" }) == "Web 2");
	CHECK(export_preset_rules::numbered_name("Web", { "Web", "Web 2", "Web 4" }) == "Web 3");
}

TEST_CASE("[Editor][ExportPresetRules] A copy says so until its name is free") {
	CHECK(export_preset_rules::copied_name("Web", { "Web" }) == "Web (copy)");
	CHECK(export_preset_rules::copied_name("Web", { "Web", "Web (copy)" }) == "Web (copy) (copy)");
}

TEST_CASE("[Editor][ExportPresetRules] Deleting selects the preset before") {
	CHECK(export_preset_rules::selection_after_delete(2, 3) == 1);
	CHECK(export_preset_rules::selection_after_delete(1, 3) == 0);
	CHECK(export_preset_rules::selection_after_delete(0, 1) == -1);
	CHECK(export_preset_rules::selection_after_delete(0, 3) == 0);
}

TEST_CASE("[Editor][ExportPresetRules] Moving down allows for the gap left behind") {
	CHECK(export_preset_rules::move_destination(0, 2) == 1);
	CHECK(export_preset_rules::move_destination(2, 0) == 0);
	CHECK(export_preset_rules::move_destination(1, 1) == 1);
}

TEST_CASE("[Editor][ExportPresetRules] Problems become a list") {
	CHECK(export_preset_rules::bulleted("One\n\nTwo\n") == " - One\n - Two");
	CHECK(export_preset_rules::bulleted("\n") == "");
}

TEST_CASE("[Editor][ExportPresetRules] An encryption key is 64 hex digits") {
	CHECK(export_preset_rules::is_valid_encryption_key(String("a1").repeat(32)));
	CHECK_FALSE(export_preset_rules::is_valid_encryption_key(String("a1").repeat(31)));
	CHECK_FALSE(export_preset_rules::is_valid_encryption_key(String("g1").repeat(32)));
}

TEST_CASE("[Editor][ExportPresetRules] A path gets an extension the platform writes") {
	CHECK(export_preset_rules::keep_listed_extension("out/game.zip", extensions({ "exe", "zip" })) == "out/game.zip");
	CHECK(export_preset_rules::keep_listed_extension("out/game.app", extensions({ "exe", "zip" })) == "out/game.exe");
	CHECK(export_preset_rules::keep_listed_extension("out/game.app", extensions({})) == "out/game.app");
	CHECK(export_preset_rules::default_file_name("game", extensions({ "exe" })) == "game.exe");
	CHECK(export_preset_rules::default_file_name("game", extensions({})) == "game");
}

TEST_CASE("[Editor][ExportPresetRules] Features are sorted, unique and include precision") {
	const RBSet<String> features = export_preset_rules::collect_features(extensions({ "web", "s3tc" }), " demo ,,web");
#ifdef REAL_T_IS_DOUBLE
	CHECK(export_preset_rules::joined_features(features) == "demo, double, s3tc, web");
#else
	CHECK(export_preset_rules::joined_features(features) == "demo, s3tc, single, web");
#endif
}

TEST_CASE("[Editor][ExportPresetRules] The tree lists scenes alone when asked for scenes") {
	CHECK(export_preset_rules::lists_resource_type("Prefab", true));
	CHECK_FALSE(export_preset_rules::lists_resource_type("Texture2D", true));
	CHECK(export_preset_rules::lists_resource_type("Texture2D", false));
	CHECK_FALSE(export_preset_rules::lists_resource_type("TextFile", false));
}

} // namespace TestExportPresetRules

#endif // TOOLS_ENABLED
