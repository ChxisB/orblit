/**************************************************************************/
/*  apple_embedded_pbx.cpp                                                */

#include "apple_embedded_pbx.h"

#include "core/variant/variant.h"

namespace {

// The type Xcode records for a file, chosen by its extension.
String apple_pbx_file_type(const String &in_path) {
	if (in_path.ends_with(".framework")) {
		return "wrapper.framework";
	}
	if (in_path.ends_with(".xcframework")) {
		return "wrapper.xcframework";
	}
	if (in_path.ends_with(".dylib")) {
		return "compiled.mach-o.dylib";
	}
	return in_path.ends_with(".a") ? "archive.ar" : "file";
}

void apple_pbx_append(String &out_list, const String &in_id) {
	if (!out_list.is_empty()) {
		out_list += ",\n";
	}
	out_list += in_id;
}

} // namespace

String ApplePbxId::str() const {
	String digits;
	for (const uint32_t part : { high_bits, mid_bits, low_bits }) {
		digits += String::num_uint64(part, 16, true).lpad(8, "0");
	}
	return digits;
}

ApplePbxId &ApplePbxId::operator++() {
	if (++low_bits == 0 && ++mid_bits == 0) {
		++high_bits;
	}
	return *this;
}

void ApplePbxAssetList::add(const AppleExportedAsset &in_asset, bool in_embed) {
	Dictionary fields;
	const String build_id = (++last_id).str();
	const String ref_id = (++last_id).str();
	fields["build_id"] = build_id;
	fields["ref_id"] = ref_id;
	fields["name"] = in_asset.exported_path.get_file();
	fields["file_path"] = in_asset.exported_path;
	fields["file_type"] = apple_pbx_file_type(in_asset.exported_path);

	String entry = "$build_id = {isa = PBXBuildFile; fileRef = $ref_id; };\n"
				   "$ref_id = {isa = PBXFileReference; lastKnownFileType = $file_type; name = \"$name\"; path = \"$file_path\"; sourceTree = \"<group>\"; };\n";
	if (in_embed) {
		entry += "$framework_id = {isa = PBXBuildFile; fileRef = $ref_id; settings = {ATTRIBUTES = (CodeSignOnCopy, ); }; };\n";
		const String framework_id = (++last_id).str();
		fields["framework_id"] = framework_id;
		embedded_frameworks += framework_id + ",\n";
	}
	files += entry.format(fields, "$_");

	apple_pbx_append(in_asset.role.is_framework ? frameworks_build : resources_build, build_id);
	apple_pbx_append(in_asset.role.is_framework ? frameworks_refs : resources_refs, ref_id);
}

String ApplePbxAssetList::fill(const String &in_project) const {
	String project = in_project.replace("$additional_pbx_files", files);
	project = project.replace("$additional_pbx_frameworks_build", frameworks_build);
	project = project.replace("$additional_pbx_frameworks_refs", frameworks_refs);
	project = project.replace("$additional_pbx_resources_build", resources_build);
	project = project.replace("$additional_pbx_resources_refs", resources_refs);
	return project.replace("$pbx_embeded_frameworks", embedded_frameworks);
}
