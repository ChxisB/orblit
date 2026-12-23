/**************************************************************************/
/*  apple_embedded_assets.cpp                                             */

#include "core/io/file_access.h"
#include "core/io/plist.h"
#include "core/os/os.h"
#include "editor/export/apple_embedded_pbx.h"
#include "editor/export/apple_embedded_template.h"
#include "editor/export/editor_export.h"
#include "editor/export/editor_export_platform_apple_embedded.h"

// Copying frameworks, libraries and resources next to the exported project, and
// listing them in project.pbxproj. The store only accepts frameworks, so bare
// .dylib files are wrapped into them.

namespace {

// The library list of an .xcframework, or null when its Info.plist has none.
Ref<PListNode> apple_xcframework_libraries(const Ref<PList> &in_plist) {
	const Ref<PListNode> root_node = in_plist->get_root();
	if (root_node.is_null()) {
		return Ref<PListNode>();
	}
	const Dictionary root = root_node->get_value();
	return root.get("AvailableLibraries", Variant());
}

Ref<PList> apple_load_plist(const String &in_path) {
	Ref<PList> plist;
	plist.instantiate();
	plist->load_file(in_path);
	return plist;
}

void apple_write_text(const String &in_path, const String &in_text) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	if (file.is_valid()) {
		file->store_string(in_text);
	}
}

// Copies a bare library into a framework folder and renames it to match, so
// that the loader finds it inside the app bundle.
Error apple_wrap_library(const String &in_library, const String &in_framework_dir) {
	const String name = in_framework_dir.get_basename().get_file();
	const Ref<DirAccess> source = DirAccess::create_for_path(in_library);
	if (source.is_null()) {
		return ERR_CANT_OPEN;
	}
	const String binary = in_framework_dir.path_join(name);
	source->copy(in_library, binary);

	List<String> arguments;
	arguments.push_back("-id");
	arguments.push_back(String("@rpath").path_join(name + ".framework").path_join(name));
	arguments.push_back(binary);
	OS::get_singleton()->execute("install_name_tool", arguments);
	return OK;
}

// Assets contributed by one export plugin that are used the same way.
struct AppleAssetGroup {
	Vector<String> paths;
	AppleAssetRole role;
};

} // namespace

void EditorExportPlatformAppleEmbedded::_check_xcframework_content(const String &in_path, int &out_total_libs, int &out_static_libs, int &out_dylibs, int &out_frameworks) const {
	const Ref<PListNode> libraries_node = apple_xcframework_libraries(apple_load_plist(in_path.path_join("Info.plist")));
	if (libraries_node.is_null()) {
		return;
	}
	const Array libraries = libraries_node->get_value();
	out_total_libs = libraries.size();
	for (int i = 0; i < libraries.size(); i++) {
		const Ref<PListNode> library_node = libraries[i];
		if (library_node.is_null()) {
			return;
		}
		const Dictionary library = library_node->get_value();
		const Ref<PListNode> binary_node = library.get("BinaryPath", Variant());
		if (binary_node.is_null()) {
			continue;
		}
		const String binary = binary_node->get_value();
		out_static_libs += binary.ends_with(".a") ? 1 : 0;
		out_dylibs += binary.ends_with(".dylib") ? 1 : 0;
		out_frameworks += binary.ends_with(".framework") ? 1 : 0;
	}
}

Error EditorExportPlatformAppleEmbedded::_convert_to_framework(const String &in_source, const String &in_destination, const String &in_id_arg) const {
	print_line("Converting to .framework", in_source, " -> ", in_destination);

	const Ref<DirAccess> filesystem = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (filesystem.is_null()) {
		return ERR_CANT_OPEN;
	}
	if (!filesystem->dir_exists(in_destination)) {
		RETURN_IF_ERROR(filesystem->make_dir_recursive(in_destination));
	}

	if (in_source.trim_suffix("/").ends_with(".xcframework")) {
		return _convert_xcframework(in_source, in_destination, in_id_arg);
	}

	RETURN_IF_ERROR(apple_wrap_library(in_source, in_destination));
	const String info_plist = apple_framework_info_plist(in_id_arg, in_destination.get_basename().get_file(), get_sdk_name(), get_minimum_deployment_target());
	apple_write_text(in_destination.path_join("Info.plist"), info_plist);
	return OK;
}

Error EditorExportPlatformAppleEmbedded::_convert_xcframework(const String &in_source, const String &in_destination, const String &in_id_arg) const {
	const Ref<PList> plist = apple_load_plist(in_source.path_join("Info.plist"));
	const Ref<PListNode> libraries_node = apple_xcframework_libraries(plist);
	if (libraries_node.is_null()) {
		return ERR_CANT_OPEN;
	}
	const Array libraries = libraries_node->get_value();
	for (int i = 0; i < libraries.size(); i++) {
		const Ref<PListNode> library_node = libraries[i];
		if (library_node.is_null()) {
			return ERR_CANT_OPEN;
		}
		RETURN_IF_ERROR(_convert_xcframework_library(library_node->get_value(), in_source, in_destination, in_id_arg));
	}
	apple_write_text(in_destination.path_join("Info.plist"), plist->save_text());
	return OK;
}

// Wraps one platform's library and points its Info.plist entry at the result.
Error EditorExportPlatformAppleEmbedded::_convert_xcframework_library(const Dictionary &in_library, const String &in_source, const String &in_destination, const String &in_id_arg) const {
	const Ref<PListNode> binary_node = in_library.get("BinaryPath", Variant());
	const Ref<PListNode> library_path_node = in_library.get("LibraryPath", Variant());
	const Ref<PListNode> identifier_node = in_library.get("LibraryIdentifier", Variant());
	if (binary_node.is_null() || library_path_node.is_null() || identifier_node.is_null()) {
		return OK;
	}

	const String binary_path = binary_node->get_value();
	const String identifier = identifier_node->get_value();
	const String framework_name = binary_path.get_basename().get_file() + ".framework";
	binary_node->data_string = framework_name.utf8();
	library_path_node->data_string = framework_name.utf8();

	const String source_dir = in_source.path_join(identifier);
	const String target_dir = in_destination.path_join(identifier);
	const Ref<DirAccess> filesystem = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (!filesystem->dir_exists(target_dir)) {
		filesystem->make_dir_recursive(target_dir);
	}
	// A library that fails to convert does not stop the others.
	_convert_to_framework(source_dir.path_join(binary_path), target_dir.path_join(framework_name), in_id_arg);

	const Ref<PListNode> symbols_node = in_library.get("DebugSymbolsPath", Variant());
	if (symbols_node.is_null()) {
		return OK;
	}
	const Ref<DirAccess> source = DirAccess::create_for_path(in_source);
	if (source.is_null()) {
		return ERR_CANT_OPEN;
	}
	const String symbols_name = symbols_node->get_value();
	const String symbols_dir = source_dir.path_join(symbols_name);
	if (source->dir_exists(symbols_dir)) {
		source->copy_dir(symbols_dir, target_dir.path_join("dSYMs"));
	}
	return OK;
}

void EditorExportPlatformAppleEmbedded::_add_assets_to_project(const String &in_out_dir, Vector<uint8_t> &r_project_data, const Vector<AppleExportedAsset> &in_assets) {
	ApplePbxAssetList list;
	for (const AppleExportedAsset &asset : in_assets) {
		bool embed = asset.role.should_embed && asset.exported_path.ends_with(".framework");
		if (asset.exported_path.ends_with(".xcframework")) {
			int total_libs = 0;
			int static_libs = 0;
			int dylibs = 0;
			int frameworks = 0;
			_check_xcframework_content(in_out_dir.path_join(asset.exported_path), total_libs, static_libs, dylibs, frameworks);
			// Static libraries are linked into the binary, so an archive made
			// of nothing else has nothing to embed.
			embed = asset.role.should_embed && static_libs != total_libs;
		}
		list.add(asset, embed);
	}

	// Frameworks such as GameKit are in the template's project whatever the
	// preset's capabilities say.
	const String project = String::utf8((const char *)r_project_data.ptr(), r_project_data.size());
	r_project_data = list.fill(project).to_utf8_buffer();
}

Error EditorExportPlatformAppleEmbedded::_copy_asset(const AppleAssetSink &in_sink, const String &in_asset, AppleAssetRole in_role, const String *in_file_name) {
	const Ref<DirAccess> source = DirAccess::create_for_path(in_asset);
	if (source.is_null()) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_CANT_CREATE, "Can't open directory: " + in_asset + ".");
	}
	const bool is_folder = source->dir_exists(in_asset);
	if (!source->file_exists(in_asset) && !is_folder) {
		return ERR_FILE_NOT_FOUND;
	}
	const Ref<DirAccess> filesystem = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	RETURN_VALUE_IF_MSG(filesystem.is_null(), ERR_CANT_CREATE, "Cannot create DirAccess for path '" + in_sink.out_dir + "'.");

	const String trimmed = in_asset.trim_suffix("/");
	const bool is_bare_library = in_role.is_framework && trimmed.ends_with(".dylib");
	const bool is_xcframework = in_role.is_framework && trimmed.ends_with(".xcframework");
	const bool is_code = is_bare_library || is_xcframework || (in_role.is_framework && trimmed.ends_with(".framework"));

	bool convert = is_bare_library;
	if (is_xcframework) {
		int total_libs = 0;
		int static_libs = 0;
		int dylibs = 0;
		int frameworks = 0;
		_check_xcframework_content(in_asset, total_libs, static_libs, dylibs, frameworks);
		convert = dylibs > 0;
	}

	String file_name = in_asset.get_file();
	if (in_file_name) {
		file_name = *in_file_name;
	} else if (is_bare_library) {
		file_name = in_asset.get_basename().get_file();
	}
	if (is_bare_library) {
		file_name += ".framework";
	}

	// Code is gathered under dylibs/. Resources keep their place in the project.
	const String base_dir = in_asset.get_base_dir().replace("res://", "");
	const String relative_path = (is_code ? String("dylibs").path_join(base_dir) : base_dir).path_join(file_name);
	const String destination = in_sink.out_dir.path_join(relative_path);

	if (convert) {
		RETURN_IF_ERROR(_convert_to_framework(in_asset, destination, in_sink.preset->get("application/bundle_identifier")));
	} else {
		const String folder = is_code ? destination : in_sink.out_dir.path_join(base_dir);
		if (!filesystem->dir_exists(folder)) {
			RETURN_IF_ERROR(filesystem->make_dir_recursive(folder));
		}
		RETURN_IF_ERROR(is_folder ? source->copy_dir(in_asset, destination) : source->copy(in_asset, destination));
	}

	const String binary_name = in_sink.out_dir.get_file().get_basename();
	in_sink.assets.push_back({ binary_name.path_join(relative_path.trim_suffix("/")), in_role });
	return OK;
}

Error EditorExportPlatformAppleEmbedded::_export_additional_assets(const AppleAssetSink &in_sink, const Vector<String> &in_assets, AppleAssetRole in_role) {
	for (const String &asset : in_assets) {
		String project_path = asset;
		if (!project_path.begins_with("res://") && project_path.is_absolute_path()) {
			project_path = ProjectSettings::get_singleton()->localize_path(project_path);
		}
		if (!project_path.begins_with("res://")) {
			// Shipped by the SDK or already part of the export template.
			in_sink.assets.push_back({ asset, in_role });
			continue;
		}
		const Error err = _copy_asset(in_sink, project_path, in_role, nullptr);
		RETURN_VALUE_IF(err != OK, err);
	}
	return OK;
}

Error EditorExportPlatformAppleEmbedded::_export_additional_assets(const AppleAssetSink &in_sink, const Vector<SharedObject> &in_libraries) {
	for (const Ref<EditorExportPlugin> &exporter : EditorExport::get_singleton()->get_export_plugins()) {
		// Static libraries are copied next to the project, so the project
		// refers to them by file name alone.
		Vector<String> static_libs;
		for (const String &path : exporter->get_apple_embedded_platform_project_static_libs()) {
			static_libs.push_back(path.get_file());
		}

		const AppleAssetGroup groups[] = {
			{ exporter->get_apple_embedded_platform_frameworks(), APPLE_LINKED_FRAMEWORK },
			{ exporter->get_apple_embedded_platform_embedded_frameworks(), APPLE_EMBEDDED_FRAMEWORK },
			{ static_libs, APPLE_LINKED_FRAMEWORK },
			{ exporter->get_apple_embedded_platform_bundle_files(), APPLE_RESOURCE },
		};
		for (const AppleAssetGroup &group : groups) {
			const Error err = _export_additional_assets(in_sink, group.paths, group.role);
			RETURN_VALUE_IF(err, err);
		}
	}

	Vector<String> library_paths;
	for (const SharedObject &library : in_libraries) {
		library_paths.push_back(library.path);
	}
	const Error err = _export_additional_assets(in_sink, library_paths, APPLE_EMBEDDED_FRAMEWORK);
	RETURN_VALUE_IF(err, err);
	return OK;
}
