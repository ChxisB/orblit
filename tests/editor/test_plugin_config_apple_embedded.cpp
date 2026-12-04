/**************************************************************************/
/*  test_plugin_config_apple_embedded.cpp                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_plugin_config_apple_embedded)

#ifdef TOOLS_ENABLED

#include "core/io/file_access.h"
#include "editor/export/plugin_config_apple_embedded.h"
#include "tests/test_utils.h"

namespace TestPluginConfigAppleEmbedded {

static void write_file(const String &in_path, const String &in_text) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string(in_text);
}

TEST_CASE("[Editor][PluginConfigAppleEmbedded] A config with per target libraries loads") {
	const String path = TestUtils::get_temp_path("plugin.gdip");
	const String release = TestUtils::get_temp_path("plugin.release.a");
	const String debug = TestUtils::get_temp_path("plugin.debug.a");
	write_file(release, "x");
	write_file(debug, "x");
	write_file(path, "[config]\nname=\"Thing\"\nbinary=\"plugin.a\"\ninitialization=\"start\"\ndeinitialization=\"stop\"\n"
					 "[dependencies]\nsystem=[\"UIKit.framework\", \"\"]\n"
					 "[plist]\nA=\"text\"\n\"B:Integer\"=7\n\"C:boolean\"=false\n\"D:unknown\"=1\n");

	Ref<ConfigFile> file;
	file.instantiate();
	const PluginConfigAppleEmbedded plugin = PluginConfigAppleEmbedded::load_plugin_config(file, path);

	REQUIRE(plugin.valid_config);
	CHECK(plugin.supports_targets);
	CHECK(plugin.last_updated > 0);
	CHECK(PluginConfigAppleEmbedded::get_plugin_main_binary(plugin, true) == debug);
	CHECK(PluginConfigAppleEmbedded::get_plugin_main_binary(plugin, false) == release);
	CHECK(plugin.system_dependencies == Vector<String>{ "/System/Library/Frameworks/UIKit.framework" });
	REQUIRE(plugin.plist.size() == 3);
	CHECK(plugin.plist["A"].value == "<string>text</string>");
	CHECK(plugin.plist["B"].value == "<integer>7</integer>");
	CHECK(plugin.plist["C"].value == "<false/>");
}

} // namespace TestPluginConfigAppleEmbedded

#endif // TOOLS_ENABLED
