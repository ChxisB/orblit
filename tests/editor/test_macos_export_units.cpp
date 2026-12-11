/**************************************************************************/
/*  test_macos_export_units.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_macos_export_units);

#ifdef TOOLS_ENABLED

#include "core/io/marshalls.h"
#include "editor/export/macho.h"

#include "platform/macos/export/macos_arch.h"
#include "platform/macos/export/macos_bundle_plist.h"
#include "platform/macos/export/macos_entitlements.h"
#include "platform/macos/export/macos_icons.h"
#include "platform/macos/export/macos_tool_args.h"

namespace TestMacOSExportUnits {

static Vector<uint8_t> grey_rgba(const Vector<uint8_t> &in_values) {
	Vector<uint8_t> rgba;
	for (const uint8_t value : in_values) {
		for (int channel = 0; channel < 4; channel++) {
			rgba.push_back(value);
		}
	}
	return rgba;
}

static Vector<uint8_t> packbits_decode(const Vector<uint8_t> &in_data) {
	Vector<uint8_t> values;
	for (int i = 0; i < in_data.size();) {
		const int code = in_data[i++];
		if (code < 0x80) {
			for (int left = code + 1; left > 0; left--) {
				values.push_back(in_data[i++]);
			}
			continue;
		}
		const uint8_t value = in_data[i++];
		for (int left = code - 0x80 + 3; left > 0; left--) {
			values.push_back(value);
		}
	}
	return values;
}

static String joined(const List<String> &in_args) {
	String text;
	for (const String &arg : in_args) {
		text += arg + " ";
	}
	return text.strip_edges();
}

TEST_CASE("[Editor][MacOSExport] Icon channels pack runs and literals") {
	// 256 pixels: a long run, then values that never repeat.
	Vector<uint8_t> values;
	for (int i = 0; i < 256; i++) {
		values.push_back(i < 200 ? 9 : i);
	}
	Vector<uint8_t> packed;
	macos_packbits_encode_channel(grey_rgba(values), 1, 16, packed);
	CHECK(packed[0] == 0xfd); // A repeat code holds 128 pixels at most.
	CHECK(packed[1] == 9);
	CHECK(packbits_decode(packed) == values);
}

TEST_CASE("[Editor][MacOSExport] A run of three ends the literals before it") {
	const Vector<uint8_t> values = { 1, 2, 3, 4, 5, 7, 7, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
	Vector<uint8_t> packed;
	macos_packbits_encode_channel(grey_rgba(values), 1, 4, packed);
	CHECK(packed[0] == 4); // Five literals.
	CHECK(packed[6] == 0x80); // Then three of a kind.
	CHECK(packed[7] == 7);
	CHECK(packbits_decode(packed) == values);
}

TEST_CASE("[Editor][MacOSExport] An icns file states its own length") {
	Ref<Image> icon = Image::create_empty(16, 16, false, Image::FORMAT_RGBA8);
	const Vector<uint8_t> icns = macos_build_icns(icon, Image::INTERPOLATE_NEAREST);
	REQUIRE(icns.size() > 8);
	CHECK(String::utf8((const char *)icns.ptr(), 4) == "icns");
	CHECK(int(BSWAP32(decode_uint32(icns.ptr() + 4))) == icns.size());
	// The chunks tile the rest of the file, smallest size last.
	Vector<String> types;
	for (int at = 8; at < icns.size(); at += int(BSWAP32(decode_uint32(icns.ptr() + at + 4)))) {
		types.push_back(String::utf8((const char *)icns.ptr() + at, 4));
	}
	CHECK(String(" ").join(types) == "ic10 ic09 ic14 ic08 ic13 ic07 ic12 ic11 il32 l8mk is32 s8mk");
}

TEST_CASE("[Editor][MacOSExport] Entitlements list only the rights the preset turns on") {
	MacOSEntitlements entitlements;
	CHECK(macos_entitlements_xml(entitlements).ends_with("<plist version=\"1.0\">\n<dict>\n</dict>\n</plist>\n"));
	CHECK(macos_entitlement_option_names().size() == 23);

	// Sandbox rights and folders count only inside a sandbox.
	entitlements.values["camera"] = true;
	entitlements.values["app_sandbox/files_music"] = 2;
	CHECK(macos_entitlements_xml(entitlements).contains("com.apple.security.device.camera</key>\n<true/>"));
	CHECK_FALSE(macos_entitlements_xml(entitlements).contains("files.music"));

	entitlements.values["app_sandbox/enabled"] = true;
	entitlements.values["app_sandbox/files_movies"] = 1;
	entitlements.team_id = "TEAM";
	entitlements.bundle_identifier = "com.example.app";
	const String xml = macos_entitlements_xml(entitlements);
	CHECK(xml.contains("files.music.read-write"));
	CHECK(xml.contains("files.movies.read-only"));
	CHECK(xml.contains("<string>TEAM.com.example.app</string>"));
	CHECK(macos_helper_entitlements_xml().contains("com.apple.security.inherit"));
}

TEST_CASE("[Editor][MacOSExport] Signing command lines") {
	MacOSSignRequest request;
	request.path = "App";
	CHECK(joined(macos_codesign_args(request, "-", {})) == "-s - -v -f App");

	request.entitlements_path = "e";
	request.override_identifier = true;
	request.bundle_identifier = "com.a";
	CHECK(joined(macos_codesign_args(request, "Dev", { " --deep ", "  " })) == "--timestamp --options runtime --entitlements e --deep -s Dev -i com.a -v -f App");
	// A certificate without its password is left out.
	CHECK(joined(macos_rcodesign_sign_args(request, "cert", "")) == "sign --entitlements-xml-path e --code-signature-flags runtime --binary-identifier com.a -v App");
}

TEST_CASE("[Editor][MacOSExport] Notary command lines need one kind of account") {
	MacOSNotaryCredentials credentials;
	CHECK_FALSE(macos_notarytool_command(credentials, "a.zip").error.is_empty());
	CHECK_FALSE(macos_rcodesign_notary_command(credentials, "a.zip").error.is_empty());

	credentials.apple_id = "me";
	credentials.apple_password = "pw";
	credentials.team_id = "T";
	CHECK(joined(macos_notarytool_command(credentials, "a.zip").args) == "notarytool submit a.zip --apple-id me --password pw --no-progress --team-id T");

	credentials.issuer_uuid = "issuer";
	CHECK_FALSE(macos_notarytool_command(credentials, "a.zip").error.is_empty());

	String id;
	CHECK(macos_find_notary_request_id("Submission\n  id: abc-1\nmore", "id:", &id));
	CHECK(id == "abc-1");
	CHECK_FALSE(macos_find_notary_request_id("nothing", "id:", &id));
}

TEST_CASE("[Editor][MacOSExport] Info.plist lines take their first placeholder") {
	MacOSInfoPlist info;
	info.architecture = "universal";
	info.project_name = "A & B";
	info.min_version_arm64 = "11.00";
	info.min_version_x86_64 = "10.12";
	const String filled = macos_fill_info_plist("$name\n$min_version_common\n$min_version\n$usage_descriptions\nplain", info);
	CHECK(filled == "A &amp; B\n10.12\n10.12\nplain\n");

	info.usage_descriptions.push_back(Pair<String, String>("NSCameraUsageDescription", "<why>"));
	CHECK(macos_fill_info_plist("$usage_descriptions", info) == "\t<key>NSCameraUsageDescription</key>\n\t<string>&lt;why&gt;</string>\n");
}

TEST_CASE("[Editor][MacOSExport] Privacy manifest, strings and framework plists") {
	CHECK(macos_fill_privacy_manifest("a\n$priv_collection\n$priv_tracking", "C\n", "T\n") == "a\nC\nT\n");
	CHECK(macos_info_plist_strings({ Pair<String, String>("CFBundleDisplayName", "\"q\"") }) == "/* Localized versions of Info.plist keys */\n\nCFBundleDisplayName = \"&quot;q&quot;\";\n");

	const String plist = macos_framework_info_plist({ "My Lib_1", "com.a", "universal", "11.00", "10.12" });
	CHECK(plist.contains("<string>com.a.framework.My-Lib-1</string>"));
	CHECK(plist.contains("<key>CFBundleName</key>\n    <string>My Lib_1</string>"));
	CHECK(plist.contains("      <key>arm64</key>\n      <string>11.00</string>\n     <key>x86_64</key>\n      <string>10.12</string>\n"));
}

TEST_CASE("[Editor][MacOSExport] Which binaries an architecture takes") {
	const uint32_t arm = MachO::CPU_TYPE_64BIT | MachO::CPU_TYPE_ARM;
	CHECK(macos_cputype_fits(arm, "arm64"));
	CHECK_FALSE(macos_cputype_fits(arm, "x86_64"));
	CHECK(macos_cputype_fits(arm, "universal"));

	CHECK(macos_template_binary_name(true, "arm64") == "orblit_macos_debug.arm64");
	CHECK(macos_is_wanted_template_binary("Contents/MacOS/orblit_macos_release.universal", false, "x86_64"));
	CHECK_FALSE(macos_is_wanted_template_binary("Contents/MacOS/orblit_macos_release.arm64", false, "x86_64"));
	CHECK(macos_is_wanted_template_binary("Contents/MacOS/orblit_macos_release.arm64", false, "universal"));
	CHECK_FALSE(macos_is_wanted_template_binary("Contents/MacOS/orblit_macos_debug.arm64", false, "universal"));

	CHECK(macos_is_signable_extension(""));
	CHECK(macos_is_signable_extension("framework"));
	CHECK_FALSE(macos_is_signable_extension("txt"));
}

} // namespace TestMacOSExportUnits

#endif // TOOLS_ENABLED
