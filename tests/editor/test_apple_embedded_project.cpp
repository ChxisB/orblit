/**************************************************************************/
/*  test_apple_embedded_project.cpp                                       */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_apple_embedded_project)

#ifdef TOOLS_ENABLED

#include "editor/export/apple_embedded_devices.h"
#include "editor/export/apple_embedded_pbx.h"
#include "editor/export/apple_embedded_privacy.h"
#include "editor/export/apple_embedded_spm.h"
#include "editor/export/apple_embedded_template.h"
#include "systems/display/display_system_enums.h"

namespace TestAppleEmbeddedProject {

TEST_CASE("[Editor][AppleEmbedded] Object ids are 24 hex digits and carry upward") {
	ApplePbxId id = { 0x58938401, 0, 0xFFFFFFFF };
	CHECK(id.str() == "5893840100000000FFFFFFFF");
	CHECK((++id).str() == "589384010000000100000000");
}

TEST_CASE("[Editor][AppleEmbedded] An embedded framework is linked and copied") {
	ApplePbxAssetList list;
	list.add({ "game/dylibs/fx.xcframework", APPLE_EMBEDDED_FRAMEWORK }, true);
	list.add({ "game/data.bin", APPLE_RESOURCE }, false);

	const String files = list.fill("$additional_pbx_files");
	CHECK(files.contains("lastKnownFileType = wrapper.xcframework; name = \"fx.xcframework\""));
	CHECK(files.contains("CodeSignOnCopy"));
	CHECK(files.contains("lastKnownFileType = file; name = \"data.bin\""));
	CHECK(list.fill("$additional_pbx_frameworks_build") == "589384010000000000000001");
	CHECK(list.fill("$additional_pbx_frameworks_refs") == "589384010000000000000002");
	CHECK(list.fill("$pbx_embeded_frameworks") == "589384010000000000000003,\n");
	CHECK(list.fill("$additional_pbx_resources_build") == "589384010000000000000004");
	CHECK(list.fill("$additional_pbx_resources_refs") == "589384010000000000000005");
}

TEST_CASE("[Editor][AppleEmbedded] Swift packages are merged by URL and sorted") {
	AppleSwiftPackages packages;
	apple_want_swift_package(packages, "https://example.com/zeta.git", "2.0.0", { "Zeta" });
	apple_want_swift_package(packages, "https://example.com/alpha.git", "1.0.0", { "Alpha" });
	apple_want_swift_package(packages, "https://example.com/zeta.git", "9.0.0", { "Zeta", "ZetaUI" });

	REQUIRE(packages.size() == 2);
	CHECK(packages["https://example.com/zeta.git"].version == "2.0.0");
	CHECK(packages["https://example.com/zeta.git"].products.size() == 2);

	AppleProjectConfig config;
	apple_write_swift_packages(packages, config);
	CHECK(config.spm_packages.find("/* alpha */") < config.spm_packages.find("/* zeta */"));
	CHECK(config.spm_packages.begins_with("\t\t\t\tDEB000000000000000000001 /* alpha */,\n"));
	CHECK(config.spm_package_products.contains("productName = \"ZetaUI\";"));
}

TEST_CASE("[Editor][AppleEmbedded] The first placeholder in priority order wins") {
	CHECK(apple_find_placeholder("no tokens here") == nullptr);
	CHECK(apple_find_placeholder("$unknown") == nullptr);

	const ApplePlaceholder *longer = apple_find_placeholder("x = $provisioning_profile_specifier_debug;");
	REQUIRE(longer != nullptr);
	CHECK(String(longer->token) == "$provisioning_profile_specifier_debug");

	const ApplePlaceholder *first = apple_find_placeholder("$sdkroot $binary");
	REQUIRE(first != nullptr);
	CHECK(String(first->token) == "$binary");
}

TEST_CASE("[Editor][AppleEmbedded] A framework plist cleans the name in the identifier only") {
	const String plist = apple_framework_info_plist("org.acme", "my_lib", "iphoneos", "14.0");
	CHECK(plist.contains("<string>org.acme.framework.my-lib</string>"));
	CHECK(plist.contains("<key>CFBundleName</key>\n    <string>my_lib</string>"));
	CHECK(plist.contains("<key>MinimumOSVersion</key>\n    <string>14.0</string>"));
}

TEST_CASE("[Editor][AppleEmbedded] An icon entry leaves out the 1x scale") {
	const AppleIcon icon = { "key", "universal", "Icon.png", "1024", "1x", "1024x1024", false };
	CHECK(apple_icon_catalog_entry(icon, nullptr, "ios", "Icon.png") == "{\"idiom\":\"universal\",\"platform\":\"ios\",\"size\":\"1024x1024\",\"filename\":\"Icon.png\"}");
	CHECK(apple_icon_catalog_entry(icon, "dark", "ios", "Icon.png").begins_with("{\"appearances\":[{\"appearance\":\"luminosity\",\"value\":\"dark\"}],"));
}

TEST_CASE("[Editor][AppleEmbedded] A fixed landscape side is mirrored for the iPad") {
	const String left = "<string>UIInterfaceOrientationLandscapeLeft</string>\n";
	const String right = "<string>UIInterfaceOrientationLandscapeRight</string>\n";
	CHECK(apple_orientation_xml(DisplaySystemEnums::SCREEN_LANDSCAPE, false) == left);
	CHECK(apple_orientation_xml(DisplaySystemEnums::SCREEN_LANDSCAPE, true) == right);
	CHECK(apple_orientation_xml(DisplaySystemEnums::SCREEN_SENSOR_LANDSCAPE, true) == left + right);
	CHECK(apple_orientation_xml(99, false).is_empty());
}

TEST_CASE("[Editor][AppleEmbedded] Locale references pair up by id") {
	const Vector<String> languages = { "fr", "de" };
	CHECK(apple_locale_file_references(languages).contains("D0BCFE4518AEBDA2004A0001 /* de */ = {isa = PBXFileReference;"));
	CHECK(apple_locale_build_references(languages) == "D0BCFE4518AEBDA2004A0000 /* fr */,\nD0BCFE4518AEBDA2004A0001 /* de */,\n");
}

TEST_CASE("[Editor][AppleEmbedded] The privacy manifest states only what was picked") {
	CHECK(apple_privacy_collected_xml({}).is_empty());
	CHECK(apple_privacy_tracking_xml(false, {}) == "\t<key>NSPrivacyTracking</key>\n\t<false/>\n");
	CHECK(apple_privacy_tracking_xml(true, { "a.com" }).contains("\t\t<string>a.com</string>\n"));

	const Vector<AppleAccessedAPI> apis = { { "Skipped", { "X.1" }, 0 }, { "Kept", { "A.1", "B.1" }, 2 } };
	const String xml = apple_privacy_api_xml(apis);
	CHECK_FALSE(xml.contains("Skipped"));
	CHECK_FALSE(xml.contains("A.1"));
	CHECK(xml.contains("<string>B.1</string>"));

	const String collected = apple_privacy_collected_xml({ { "Name", true, false, 2 } });
	CHECK(collected.contains("NSPrivacyCollectedDataTypePurposeAppFunctionality"));
	CHECK_FALSE(collected.contains("NSPrivacyCollectedDataTypePurposeAnalytics"));
}

TEST_CASE("[Editor][AppleEmbedded] ios-deploy output lists detected devices") {
	const String output = "{\"Event\":\"DeviceDetected\",\"Interface\":\"WIFI\",\"Device\":{\"DeviceIdentifier\":\"abc\",\"DeviceName\":\"Pad\"}}{\"Event\":\"Other\"}";
	const Vector<AppleDevice> found = apple_devices_from_ios_deploy(output);
	REQUIRE(found.size() == 1);
	CHECK(found[0].id == "abc");
	CHECK(found[0].name == "Pad (ios_deploy, network)");
	CHECK(found[0].use_ios_deploy);
}

TEST_CASE("[Editor][AppleEmbedded] devicectl output keeps only devices ready for a run") {
	const String ready = "{\"identifier\":\"one\",\"connectionProperties\":{\"pairingState\":\"paired\",\"transportType\":\"wired\"},\"deviceProperties\":{\"name\":\"Phone\",\"developerModeStatus\":\"enabled\"}}";
	const String unpaired = ready.replace("\"paired\"", "\"unpaired\"").replace("one", "two");
	const Vector<AppleDevice> found = apple_devices_from_devicectl("{\"result\":{\"devices\":[" + ready + "," + unpaired + "]}}");
	REQUIRE(found.size() == 1);
	CHECK(found[0].name == "Phone (devicectl, wired)");
	CHECK_FALSE(found[0].use_ios_deploy);

	CHECK(apple_same_device_ids(found, found));
	CHECK_FALSE(apple_same_device_ids(found, {}));
}

TEST_CASE("[Editor][AppleEmbedded] Run arguments follow the debug flags") {
	AppleRemoteSettings settings;
	settings.host = "10.0.0.2";
	settings.debug_port = 6007;
	settings.debug_protocol = "tcp://";
	settings.breakpoints.push_back("res://a b.gd:3");

	BitField<EditorExportPlatform::DebugFlags> flags{};
	CHECK(apple_run_arguments(flags, settings).is_empty());

	flags.set_flag(EditorExportPlatform::DEBUG_FLAG_REMOTE_DEBUG);
	flags.set_flag(EditorExportPlatform::DEBUG_FLAG_REMOTE_DEBUG_LOCALHOST);
	const Vector<String> expected = { "--remote-debug", "tcp://localhost:6007", "--breakpoints", "res://a%20b.gd:3" };
	CHECK(apple_run_arguments(flags, settings) == expected);
}

} // namespace TestAppleEmbeddedProject

#endif // TOOLS_ENABLED
