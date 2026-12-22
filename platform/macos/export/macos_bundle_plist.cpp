/**************************************************************************/
/*  macos_bundle_plist.cpp                                                */

#include "macos_bundle_plist.h"

#include "core/math/math_funcs.h"
#include "core/variant/variant.h"

namespace {

struct MacOSPlistField {
	const char *placeholder;
	String value;
	bool ends_line = true; // False when the value brings its own line breaks.
	bool drops_empty_line = false;
};

bool macos_builds_arm64(const String &in_architecture) {
	return in_architecture == "universal" || in_architecture == "arm64";
}

bool macos_builds_x86_64(const String &in_architecture) {
	return in_architecture == "universal" || in_architecture == "x86_64";
}

// The oldest macOS that any built architecture can run on.
String macos_common_min_version(const MacOSInfoPlist &in_info) {
	const double arm64 = in_info.min_version_arm64.to_float();
	const double x86_64 = in_info.min_version_x86_64.to_float();
	if (in_info.architecture == "universal") {
		return rtos(MIN(arm64, x86_64));
	}
	if (in_info.architecture == "arm64") {
		return rtos(arm64);
	}
	return rtos(in_info.architecture == "x86_64" ? x86_64 : 0.0);
}

String macos_architecture_priority(const String &in_architecture) {
	String priority;
	if (macos_builds_arm64(in_architecture)) {
		priority += "\t\t<string>arm64</string>\n";
	}
	if (macos_builds_x86_64(in_architecture)) {
		priority += "\t\t<string>x86_64</string>\n";
	}
	return priority;
}

String macos_min_versions_by_architecture(const MacOSInfoPlist &in_info) {
	String versions;
	if (macos_builds_arm64(in_info.architecture)) {
		versions += "\t\t<key>arm64</key>\n\t\t<string>" + in_info.min_version_arm64 + "</string>\n";
	}
	if (macos_builds_x86_64(in_info.architecture)) {
		versions += "\t\t<key>x86_64</key>\n\t\t<string>" + in_info.min_version_x86_64 + "</string>\n";
	}
	return versions;
}

String macos_usage_descriptions_xml(const Vector<Pair<String, String>> &in_descriptions) {
	String xml;
	for (const Pair<String, String> &description : in_descriptions) {
		xml += "\t<key>" + description.first + "</key>\n";
		xml += "\t<string>" + description.second.xml_escape(true) + "</string>\n";
	}
	return xml;
}

// A line takes the first placeholder it contains, so a longer name has to come
// before one that starts it.
Vector<MacOSPlistField> macos_plist_fields(const MacOSInfoPlist &in_info) {
	const String liquid_glass = in_info.liquid_glass_exported ? "\t<key>CFBundleIconName</key>\n\t<string>" + in_info.liquid_glass_icon + "</string>\n" : String();
	return {
		{ "$binary", in_info.executable },
		{ "$name", in_info.project_name.xml_escape(true) },
		{ "$bundle_identifier", in_info.bundle_identifier },
		{ "$short_version", in_info.short_version },
		{ "$version", in_info.version },
		{ "$signature", in_info.signature },
		{ "$app_category", in_info.app_category.to_lower() },
		{ "$copyright", in_info.copyright.xml_escape(true) },
		{ "$arch_priority", macos_architecture_priority(in_info.architecture), false },
		{ "$min_version_common", macos_common_min_version(in_info) },
		{ "$min_version_info", macos_min_versions_by_architecture(in_info), false },
		// The last three come from older templates. They had one version for all.
		{ "$min_version_arm64", in_info.min_version_arm64 },
		{ "$min_version_x86_64", in_info.min_version_x86_64 },
		{ "$min_version", in_info.min_version_x86_64 },
		{ "$highres", in_info.high_res ? "\t<true/>" : "\t<false/>" },
		{ "$additional_plist_content", in_info.additional_content },
		{ "$platfbuild", in_info.platform_build },
		{ "$sdkver", in_info.sdk_version },
		{ "$sdkname", in_info.sdk_name },
		{ "$sdkbuild", in_info.sdk_build },
		{ "$xcodever", in_info.xcode_version },
		{ "$xcodebuild", in_info.xcode_build },
		{ "$liquid_glass_icon", liquid_glass, false },
		{ "$usage_descriptions", macos_usage_descriptions_xml(in_info.usage_descriptions), false, true },
	};
}

String macos_fill_line(const String &in_line, const Vector<MacOSPlistField> &in_fields) {
	for (const MacOSPlistField &field : in_fields) {
		if (!in_line.contains(field.placeholder)) {
			continue;
		}
		if (field.drops_empty_line && field.value.is_empty()) {
			return String();
		}
		const String filled = in_line.replace(field.placeholder, field.value);
		return field.ends_line ? filled + "\n" : filled;
	}
	return in_line + "\n";
}

// What every framework's plist says, as keys and XML values.
constexpr const char *MACOS_FRAMEWORK_ENTRIES[][2] = {
	{ "CFBundleExecutable", "<string>$name</string>" },
	{ "CFBundleIdentifier", "<string>$id.framework.$cl_name</string>" },
	{ "CFBundleInfoDictionaryVersion", "<string>6.0</string>" },
	{ "CFBundleName", "<string>$name</string>" },
	{ "CFBundlePackageType", "<string>FMWK</string>" },
	{ "CFBundleShortVersionString", "<string>1.0.0</string>" },
	{ "CFBundleSupportedPlatforms", "<array>\n      <string>MacOSX</string>\n    </array>" },
	{ "CFBundleVersion", "<string>1.0.0</string>" },
};

} // namespace

String macos_fill_info_plist(const String &in_template, const MacOSInfoPlist &in_info) {
	const Vector<MacOSPlistField> fields = macos_plist_fields(in_info);
	String filled;
	for (const String &line : in_template.split("\n")) {
		filled += macos_fill_line(line, fields);
	}
	return filled;
}

String macos_fill_privacy_manifest(const String &in_template, const String &in_collected_xml, const String &in_tracking_xml) {
	String filled;
	for (const String &line : in_template.split("\n")) {
		if (line.contains("$priv_collection")) {
			filled += in_collected_xml;
		} else if (line.contains("$priv_tracking")) {
			filled += in_tracking_xml;
		} else {
			filled += line + "\n";
		}
	}
	return filled;
}

String macos_info_plist_strings(const Vector<Pair<String, String>> &in_entries) {
	String strings = "/* Localized versions of Info.plist keys */\n\n";
	for (const Pair<String, String> &entry : in_entries) {
		strings += entry.first + " = \"" + entry.second.xml_escape(true) + "\";\n";
	}
	return strings;
}

String macos_framework_info_plist(const MacOSFrameworkPlist &in_framework) {
	String clean_name = in_framework.name;
	for (int i = 0; i < clean_name.length(); i++) {
		if (!is_ascii_alphanumeric_char(clean_name[i]) && clean_name[i] != '.' && clean_name[i] != '-') {
			clean_name[i] = '-';
		}
	}

	// The x86_64 key is indented one space less. Exported files keep it so.
	String min_versions;
	if (macos_builds_arm64(in_framework.architecture)) {
		min_versions += "      <key>arm64</key>\n      <string>" + in_framework.min_version_arm64 + "</string>\n";
	}
	if (macos_builds_x86_64(in_framework.architecture)) {
		min_versions += "     <key>x86_64</key>\n      <string>" + in_framework.min_version_x86_64 + "</string>\n";
	}

	String entries;
	for (const auto &entry : MACOS_FRAMEWORK_ENTRIES) {
		entries += vformat("    <key>%s</key>\n    %s\n", entry[0], entry[1]);
	}

	// The placeholders are filled after the versions are in, in this order.
	const String plist =
			"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
			"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
			"<plist version=\"1.0\">\n"
			"  <dict>\n" +
			entries +
			"    <key>LSMinimumSystemVersionByArchitecture</key>\n"
			"    <dict>\n" +
			min_versions +
			"    </dict>\n"
			"  </dict>\n"
			"</plist>";
	return plist.replace("$id", in_framework.bundle_identifier).replace("$name", in_framework.name).replace("$cl_name", clean_name);
}
