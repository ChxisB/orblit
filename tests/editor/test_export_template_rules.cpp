/**************************************************************************/
/*  test_export_template_rules.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_export_template_rules)

#ifdef TOOLS_ENABLED

#include "editor/export/export_template_rules.h"

namespace TestExportTemplateRules {

using namespace ExportTemplateRules;

TEST_CASE("[Editor][ExportTemplateRules] Only numbered releases have official templates") {
	CHECK(has_official_templates("stable"));
	CHECK(has_official_templates("alpha1"));
	CHECK_FALSE(has_official_templates("dev"));
	CHECK_FALSE(has_official_templates("beta"));
	CHECK_FALSE(has_official_templates("rc"));
}

TEST_CASE("[Editor][ExportTemplateRules] The version file and the macOS folder are recognized") {
	CHECK(is_version_file("templates/version.txt"));
	CHECK(is_version_file("version.txt"));
	CHECK_FALSE(is_version_file("templates/version.txt.bak"));
	CHECK(is_macos_junk("__MACOSX/templates/._version.txt"));
	CHECK_FALSE(is_macos_junk("templates/__MACOSX"));
}

TEST_CASE("[Editor][ExportTemplateRules] A version needs three parts") {
	CHECK(is_valid_version("2.2.stable"));
	CHECK(is_valid_version("2.2.4.stable.custom_build"));
	CHECK_FALSE(is_valid_version("2.2"));
	CHECK_FALSE(is_valid_version("stable"));
	CHECK_FALSE(is_valid_version(""));
	// The version names a folder, so it must not lead out of the templates folder.
	CHECK_FALSE(is_valid_version(".."));
	CHECK_FALSE(is_valid_version("../../escape"));
}

TEST_CASE("[Editor][ExportTemplateRules] The contents folder is the folder of the version file") {
	CHECK(get_contents_dir("templates/version.txt") == "templates");
	CHECK(get_contents_dir("version.txt").is_empty());
	CHECK(get_contents_dir("a/b/version.txt") == "a/b");
}

TEST_CASE("[Editor][ExportTemplateRules] A file in the contents folder goes right below the template folder") {
	String subdir = "stale";
	CHECK(get_install_path("templates/linux_debug.x86_64", "templates", subdir) == "linux_debug.x86_64");
	CHECK(subdir.is_empty());
}

TEST_CASE("[Editor][ExportTemplateRules] A file in a folder below the contents folder keeps the folder") {
	String subdir;
	CHECK(get_install_path("templates/ios/ios.zip", "templates", subdir) == "ios/ios.zip");
	CHECK(subdir == "ios");

	CHECK(get_install_path("templates/a/b/file.bin", "templates", subdir) == "a/b/file.bin");
	CHECK(subdir == "a/b");
}

TEST_CASE("[Editor][ExportTemplateRules] A file outside of the contents folder loses its folder") {
	String subdir = "stale";
	CHECK(get_install_path("other/file.bin", "templates", subdir) == "file.bin");
	CHECK(subdir.is_empty());
}

TEST_CASE("[Editor][ExportTemplateRules] A known file marks a folder as a template folder") {
	HashSet<String> known;
	known.insert("linux_debug.x86_64");
	known.insert("macos.zip");

	Vector<String> files;
	files.push_back("readme.txt");
	CHECK_FALSE(has_known_file(files, known));
	files.push_back("macos.zip");
	CHECK(has_known_file(files, known));
	CHECK_FALSE(has_known_file(Vector<String>(), known));
}

TEST_CASE("[Editor][ExportTemplateRules] The check state is remembered as 0, 1 or 2") {
	CHECK(get_check_cache_value(false, false) == 0);
	CHECK(get_check_cache_value(false, true) == 2);
	CHECK(get_check_cache_value(true, false) == 1);
	CHECK(get_check_cache_value(true, true) == 1);
}

TEST_CASE("[Editor][ExportTemplateRules] Progress values are averaged and summed") {
	Vector<float> progress;
	progress.push_back(1.0);
	progress.push_back(0.5);
	CHECK(get_average_progress(progress) == doctest::Approx(0.75));
	CHECK(Math::is_nan(get_average_progress(Vector<float>())));

	// Four files, two of them in the list: the other two count as finished.
	CHECK(get_overall_progress(4, progress) == doctest::Approx(0.875));
	CHECK(get_overall_progress(2, progress) == doctest::Approx(0.75));
	CHECK(get_overall_progress(3, Vector<float>()) == doctest::Approx(1.0));
}

TEST_CASE("[Editor][ExportTemplateRules] The Android build folder follows the preset") {
	CHECK(get_android_build_directory("").is_empty() == false);
	CHECK(get_android_build_directory("") == "res://android/build");
	CHECK(get_android_build_directory("res://custom") == "res://custom/build");
	CHECK(get_android_version_file("res://android/build") == "res://android/.build_version");
	CHECK(get_android_version_file("res://custom/build") == "res://custom/.build_version");
}

TEST_CASE("[Editor][ExportTemplateRules] A custom Android template is told apart by path and checksum") {
	CHECK(get_android_template_identifier("res://my.zip", "abc123") == "res://my.zip [abc123]");
}

} //namespace TestExportTemplateRules

#endif // TOOLS_ENABLED
