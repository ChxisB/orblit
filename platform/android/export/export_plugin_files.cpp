/**************************************************************************/
/*  export_plugin_files.cpp                                               */

#include "android_apk_zip.h"
#include "export_plugin.h"

#include "core/io/file_access.h"
#include "core/os/shared_object.h"

namespace {

const char *const SHARED_OBJECT_PREFIX = "lib";

// Gradle projects keep one folder of libraries per build type.
String library_target(const CustomExportData &in_data, const String &in_abi, const String &in_file) {
	return in_data.libs_directory.path_join(in_data.debug ? "debug" : "release").path_join(in_abi).path_join(in_file);
}

} // namespace

Vector<EditorExportPlatformAndroid::ABI> EditorExportPlatformAndroid::get_abis() {
	// This order and size match get_archs.
	const char *const names[][2] = { { "armeabi-v7a", "arm32" }, { "arm64-v8a", "arm64" }, { "x86", "x86_32" }, { "x86_64", "x86_64" } };
	Vector<ABI> abis;
	for (const auto &name : names) {
		abis.push_back(ABI(name[0], name[1]));
	}
	return abis;
}

Vector<EditorExportPlatformAndroid::ABI> EditorExportPlatformAndroid::get_enabled_abis(const Ref<EditorExportPreset> &in_preset) {
	Vector<ABI> enabled;
	for (const ABI &abi : get_abis()) {
		if (bool(in_preset->get("architectures/" + abi.abi))) {
			enabled.push_back(abi);
		}
	}
	return enabled;
}

String EditorExportPlatformAndroid::join_abis(const Vector<ABI> &in_parts, const String &in_separator, bool in_use_arch) {
	Vector<String> names;
	for (const ABI &part : in_parts) {
		names.push_back(in_use_arch ? part.arch : part.abi);
	}
	return in_separator.join(names);
}

String EditorExportPlatformAndroid::join_list(const List<String> &in_parts, const String &in_separator) {
	String joined;
	bool first = true;
	for (const String &part : in_parts) {
		joined += first ? part : in_separator + part;
		first = false;
	}
	return joined;
}

Vector<String> EditorExportPlatformAndroid::_abis_of_shared_object(const SharedObject &in_so) {
	// A fat library carries several tags. Each tag names an ABI or its architecture.
	const Vector<ABI> abis = get_abis();
	Vector<String> found;
	for (const String &tag : in_so.tags) {
		for (const ABI &abi : abis) {
			if (abi.abi == tag || abi.arch == tag) {
				found.push_back(abi.abi);
				break;
			}
		}
	}
	return found;
}

Error EditorExportPlatformAndroid::store_in_apk(APKExportData *ed, const String &in_path, const Vector<uint8_t> &in_data_arg, int compression_method) {
	android_zip_write(ed->apk, in_path, in_data_arg, compression_method);
	return OK;
}

Error EditorExportPlatformAndroid::save_apk_so(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so) {
	if (!in_so.path.get_file().begins_with(SHARED_OBJECT_PREFIX)) {
		PRINT_ERROR("Android .so file names must start with \"lib\", but got: " + in_so.path);
		return FAILED;
	}
	APKExportData *ed = static_cast<APKExportData *>(in_userdata);
	const Vector<String> targets = _abis_of_shared_object(in_so);
	for (const String &abi : targets) {
		const String dst_path = String(SHARED_OBJECT_PREFIX).path_join(abi).path_join(in_so.path.get_file());
		const Error stored = store_in_apk(ed, dst_path, FileAccess::get_file_as_bytes(in_so.path), Z_NO_COMPRESSION);
		RETURN_VALUE_IF_MSG(stored, stored, "Cannot store in apk file '" + dst_path + "'.");
	}
	if (targets.is_empty()) {
		PRINT_ERROR("Cannot determine architecture for library \"" + in_so.path + "\". One of the supported architectures must be used as a tag: " + join_abis(get_abis(), " ", true));
		return FAILED;
	}
	return OK;
}

Error EditorExportPlatformAndroid::save_apk_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	APKExportData *ed = static_cast<APKExportData *>(in_userdata);
	const String simplified_path = EditorExportPlatform::simplify_path(in_info.path);

	Vector<uint8_t> stored_data;
	EditorExportPlatform::SavedData saved;
	RETURN_IF_ERROR(_store_temp_file(in_preset, simplified_path, in_data_arg, stored_data, saved));

	const bool hashed_names = ed->pd.salt.length() == 32;
	const String dst_path = "assets/" + (hashed_names ? (simplified_path + ed->pd.salt).sha256_text() : simplified_path.trim_prefix("res://"));
	print_verbose("Saving project files from " + simplified_path + " into " + dst_path);
	store_in_apk(ed, dst_path, stored_data, android_should_compress_asset(simplified_path, stored_data) ? Z_DEFLATED : 0);
	ed->pd.file_ofs.push_back(saved);
	return OK;
}

Error EditorExportPlatformAndroid::ignore_apk_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	return OK;
}

Error EditorExportPlatformAndroid::copy_gradle_so(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so) {
	RETURN_VALUE_IF_MSG(!in_so.path.get_file().begins_with(SHARED_OBJECT_PREFIX), FAILED, "Android .so file names must start with \"lib\", but got: " + in_so.path);
	CustomExportData *export_data = static_cast<CustomExportData *>(in_userdata);
	const Vector<String> targets = _abis_of_shared_object(in_so);
	for (const String &abi : targets) {
		const String dst_path = library_target(*export_data, abi, in_so.path.get_file());
		print_verbose("Copying .so file from " + in_so.path + " to " + dst_path);
		const Error copied = store_file_at_path(dst_path, FileAccess::get_file_as_bytes(in_so.path));
		RETURN_VALUE_IF_MSG(copied, copied, "Failed to copy .so file from " + in_so.path + " to " + dst_path);
		export_data->libs.push_back(dst_path);
	}
	RETURN_VALUE_IF_MSG(targets.is_empty(), FAILED, "Cannot determine architecture for library \"" + in_so.path + "\". One of the supported architectures must be used as a tag:" + join_abis(get_abis(), " ", true));
	return OK;
}
