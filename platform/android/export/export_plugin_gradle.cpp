/**************************************************************************/
/*  export_plugin_gradle.cpp                                              */

#include "android_gradle_args.h"
#include "android_keystore.h"
#include "export_plugin_job.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/math/random_pcg.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/export/android_sdk_manager.h"
#include "editor/export/editor_export.h"
#include "editor/export/editor_export_plugin.h"
#include "editor/export/export_template_manager.h"
#include "editor/settings/editor_settings.h"

#ifdef ANDROID_ENABLED
#include "android_editor_gradle_runner.h"
#endif

namespace {

constexpr const char *NATIVE_EXTENSION_LIBS_PATH = "libs/native_extension_libs.json";
constexpr const char *DEFAULT_ASSETS_DIRECTORY = "dataLib/src/main/assets";
constexpr const char *AAB_ASSETS_DIRECTORY = "assetPackInstallTime/src/main/assets";

// Folders of the Gradle project that hold the sources of one export. They are removed before each export.
constexpr const char *AAR_DEBUG_SRC_DIR = "dataLib/src/debug";
constexpr const char *AAR_RELEASE_SRC_DIR = "dataLib/src/release";
constexpr const char *APK_AAB_DEBUG_SRC_DIR = "src/debug";
constexpr const char *APK_AAB_RELEASE_SRC_DIR = "src/release";

// Empties and removes a folder of the build. False when the folder is there but cannot be opened.
bool remove_build_folder(const Ref<DirAccess> &in_resources, const String &in_path, const String &in_what) {
	if (!in_resources->dir_exists(in_path)) {
		return true;
	}
	print_verbose("Clearing " + in_what + "...");
	Ref<DirAccess> folder = DirAccess::open(in_path);
	RETURN_VALUE_IF(folder.is_null(), false);
	folder->erase_contents_recursive();
	in_resources->remove(in_path);
	return true;
}

void copy_library_for_aar(const String &in_library, const String &in_output_directory) {
	if (!DirAccess::exists(in_output_directory) && DirAccess::make_dir_recursive_absolute(in_output_directory) != OK) {
		PRINT_ERROR("Unable to create android libraries output directory: " + in_output_directory);
		return;
	}
	const String destination = in_output_directory.path_join(in_library.get_file());
	if (DirAccess::copy_absolute(in_library, destination) == OK) {
		print_verbose("Copied " + in_library + " to " + destination);
	} else {
		PRINT_ERROR("Unable to copy " + in_library + " to " + destination);
	}
}

String absolute_directory(const String &in_directory) {
	const String base = in_directory.is_relative_path() ? OS::get_singleton()->get_resource_dir().path_join(in_directory) : in_directory;
	return ProjectSettings::get_singleton()->globalize_path(base).simplify_path();
}

#ifdef ANDROID_ENABLED
// The app can read only the project folder, so a keystore from anywhere else is copied into it.
// Returns the new path, or an empty string when the copy fails.
String copy_keystore_to_build(const String &in_keystore_path, const String &in_build_path, const String &in_name) {
	Error err;
	const PackedByteArray data = FileAccess::get_file_as_bytes(in_keystore_path, &err);
	if (err != OK) {
		return String();
	}
	const String folder = in_build_path + "/.android";
	DirAccess::make_dir_recursive_absolute(folder);
	const Ref<FileAccess> target = FileAccess::open(folder + "/" + in_name, FileAccess::WRITE);
	if (target.is_null()) {
		return String();
	}
	target->store_buffer(data);
	return folder + "/" + in_name;
}
#endif // ANDROID_ENABLED

} // namespace

class AndroidGradleExport final {
	struct PluginDependencies {
		Vector<String> libraries;
		Vector<String> remote;
		Vector<String> repositories;
	};

	EditorExportPlatformAndroid &platform;
	EditorExportPlatformAndroid::ExportJob &job;
	String build_directory;
	String assets_directory;
#ifndef ANDROID_ENABLED
	String java_sdk_path;
	String android_sdk_path;
#endif

	Error check_build_directory();
	Error check_sdk_paths();
	void write_sources();
	Error export_assets(const String &in_native_libs_path);
	Error store_sparse_pack(CustomExportData &io_data);
	void set_sdk_environment() const;
	PluginDependencies collect_plugin_dependencies() const;
	AndroidGradleBuild make_build_request(const String &in_build_path, const PluginDependencies &in_plugins) const;
	Error add_signing_arguments(const String &in_build_path, List<String> &io_arguments) const;
	Error build();
	Error run_gradle(const String &in_command, const List<String> &in_build_args, const List<String> &in_copy_args) const;

public:
	AndroidGradleExport(EditorExportPlatformAndroid &in_platform, EditorExportPlatformAndroid::ExportJob &in_job) :
			platform(in_platform), job(in_job) {}

	Error run();
};

Error AndroidGradleExport::run() {
	if (job.cancelled_at(TTR("Starting gradle build..."), 0)) {
		return ERR_SKIP;
	}
	print_verbose("Starting gradle build...");
	build_directory = ExportTemplateManager::get_android_build_directory(job.preset);
	assets_directory = platform.get_assets_directory(job.preset, job.format);
	RETURN_IF_ERROR(check_build_directory());
	RETURN_IF_ERROR(check_sdk_paths());

	platform._clear_assets_directory(job.preset);
	platform._clear_tmp_src_dirs(job.preset);
	write_sources();
	const String native_libs_path = build_directory.path_join(NATIVE_EXTENSION_LIBS_PATH);
	platform._remove_copied_libs(native_libs_path);

	if (job.cancelled_at(TTR("Exporting project files..."), 20)) {
		return ERR_SKIP;
	}
	print_verbose("Exporting project files...");
	RETURN_IF_ERROR(export_assets(native_libs_path));

	if (job.cancelled_at(TTR("Storing command line flags..."), 30)) {
		return ERR_SKIP;
	}
	print_verbose("Storing command line flags...");
	store_file_at_path(assets_directory + "/_cl_", job.command_line);
	set_sdk_environment();
	return build();
}

Error AndroidGradleExport::check_build_directory() {
	if (job.cancelled_at(TTR("Checking build directory..."), 10)) {
		return ERR_SKIP;
	}
	print_verbose("Checking build directory...");
	if (EditorNode::get_singleton()->setup_android_build_template(job.preset, true) == OK) {
		return OK;
	}
	platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Unable to set up Android build directory. Please fix by manually deleting the \"%s\" directory and try again. Or enable automatic deletion in the Editor Settings (Export > Android > Build > Automatically Delete Build Directory)."), build_directory));
	return ERR_UNCONFIGURED;
}

Error AndroidGradleExport::check_sdk_paths() {
#ifndef ANDROID_ENABLED
	java_sdk_path = GET_EDITOR_SETTING("export/android/java_sdk_path");
	if (java_sdk_path.is_empty()) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Java SDK path must be configured in Editor Settings at 'export/android/java_sdk_path'."));
		return ERR_UNCONFIGURED;
	}
	print_verbose("Java sdk path: " + java_sdk_path);

	android_sdk_path = GET_EDITOR_SETTING("export/android/android_sdk_path");
	if (android_sdk_path.is_empty()) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Android SDK path must be configured in Editor Settings at 'export/android/android_sdk_path'."));
		return ERR_UNCONFIGURED;
	}
	print_verbose("Android sdk path: " + android_sdk_path);
#endif
	return OK;
}

void AndroidGradleExport::set_sdk_environment() const {
#ifndef ANDROID_ENABLED
	print_verbose("Updating JAVA_HOME environment to " + java_sdk_path);
	OS::get_singleton()->set_environment("JAVA_HOME", java_sdk_path);
	print_verbose("Updating ANDROID_HOME environment to " + android_sdk_path);
	OS::get_singleton()->set_environment("ANDROID_HOME", android_sdk_path);
#endif
}

void AndroidGradleExport::write_sources() {
	const bool is_aar = job.format == EXPORT_FORMAT_AAR;
	const char *folder = is_aar ? (job.debug ? AAR_DEBUG_SRC_DIR : AAR_RELEASE_SRC_DIR) : (job.debug ? APK_AAB_DEBUG_SRC_DIR : APK_AAB_RELEASE_SRC_DIR);
	const String source_directory = build_directory.path_join(folder);

	// The name in the preset wins over the name of the project.
	const String project_name = platform.get_project_name(job.preset, job.preset->get("package/name"));
	const Dictionary localized_names = EditorExportPlatform::get_project_setting(job.preset, "application/config/name_localized");
	if (_create_project_name_strings_files(job.preset, project_name, source_directory, localized_names) != OK) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Unable to overwrite res/*.xml files with project name."));
	}
	platform._copy_icons_to_gradle_project(source_directory, job.images);
	platform._write_tmp_manifest(job.preset, source_directory, job.wants_internet(), job.format, job.debug);
	platform._fix_themes_xml(job.preset, source_directory);
}

Error AndroidGradleExport::store_sparse_pack(CustomExportData &io_data) {
	Vector<uint8_t> metadata;
	Error err = platform._generate_sparse_pck_metadata(job.preset, io_data.pd, metadata);
	if (err != OK) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("Could not generate sparse pck metadata!"));
		return err;
	}
	err = store_file_at_path(io_data.assets_directory + "/assets.sparsepck", metadata);
	if (err != OK) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("Could not write PCK directory!"));
	}
	return err;
}

Error AndroidGradleExport::export_assets(const String &in_native_libs_path) {
	CustomExportData data;
	data.assets_directory = assets_directory;
	data.libs_directory = build_directory.path_join("libs");
	data.debug = job.debug;

	if (job.flags.has_flag(EditorExportPlatform::DEBUG_FLAG_DUMB_CLIENT)) {
		const Error err = platform.export_project_files(job.preset, job.debug, EditorExportPlatformAndroid::ignore_apk_file, nullptr, &data, EditorExportPlatformAndroid::copy_gradle_so);
		if (err != OK) {
			platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Could not export project files to gradle project."));
			return err;
		}
	} else {
		data.pd.path = "assets.sparsepck";
		data.pd.use_sparse_pck = true;
		data.pd.salt = EditorExportPlatformAndroid::_make_sparse_pack_salt(job.preset);
		const Error err = platform.export_project_files(job.preset, job.debug, rename_and_store_file_in_gradle_project, nullptr, &data, EditorExportPlatformAndroid::copy_gradle_so);
		if (err != OK) {
			platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Could not export project files to gradle project."));
			return err;
		}
		RETURN_IF_ERROR(store_sparse_pack(data));
	}

	if (!data.libs.is_empty()) {
		const Ref<FileAccess> list = FileAccess::open(in_native_libs_path, FileAccess::WRITE);
		list->store_string(JSON::stringify(data.libs, "\t"));
	}
	return OK;
}

AndroidGradleExport::PluginDependencies AndroidGradleExport::collect_plugin_dependencies() const {
	PluginDependencies found;
	const Ref<EditorExportPlatform> self = Ref<EditorExportPlatform>(&platform);
	const String library_directory = absolute_directory(job.path.get_base_dir().path_join("aar_deps"));
	for (const Ref<EditorExportPlugin> &plugin : EditorExport::get_singleton()->get_export_plugins()) {
		if (!plugin->supports_platform(self)) {
			continue;
		}
		for (const String &library : plugin->get_android_libraries(self, job.debug)) {
			const String resolved = platform._resolve_export_plugin_android_library_path(library);
			if (resolved.is_empty()) {
				continue;
			}
			found.libraries.push_back(resolved);
			if (job.format == EXPORT_FORMAT_AAR) {
				copy_library_for_aar(resolved, library_directory);
			}
		}
		found.remote.append_array(plugin->get_android_dependencies(self, job.debug));
		found.repositories.append_array(plugin->get_android_dependencies_maven_repos(self, job.debug));
	}
	return found;
}

Error AndroidGradleExport::add_signing_arguments(const String &in_build_path, List<String> &io_arguments) const {
	AndroidKeystore keystore = android_signing_keystore(job.preset, job.debug);
	if (keystore.path.is_relative_path()) {
		keystore.path = OS::get_singleton()->get_resource_dir().path_join(keystore.path).simplify_path();
	}
	if (!FileAccess::exists(keystore.path)) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Code Signing"), job.debug ? TTR("Could not find debug keystore, unable to export.") : TTR("Could not find release keystore, unable to export."));
		return ERR_FILE_CANT_OPEN;
	}
#ifdef ANDROID_ENABLED
	const String copied = copy_keystore_to_build(keystore.path, in_build_path, job.debug ? "debug.keystore" : "release.keystore");
	if (copied.is_empty()) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Code Signing"), job.debug ? TTR("Failed to copy debug keystore to temp directory.") : TTR("Failed to copy release keystore to temp directory."));
	} else {
		keystore.path = copied;
	}
#endif
	for (const String &argument : android_gradle_keystore_args(job.debug, keystore.path, keystore.user, keystore.password)) {
		io_arguments.push_back(argument);
	}
	return OK;
}

AndroidGradleBuild AndroidGradleExport::make_build_request([[maybe_unused]] const String &in_build_path, const PluginDependencies &in_plugins) const {
	AndroidGradleBuild request;
	request.export_format = job.format;
	request.debug = job.debug;
	request.sign = job.sign;
	request.clean = platform._is_clean_build_required(job.preset);
	request.compress_native_libraries = job.preset->get("gradle_build/compress_native_libraries");
	request.minify = !job.debug && bool(job.preset->get("gradle_build/minification"));
#ifndef ANDROID_ENABLED
	request.project_dir = in_build_path;
#endif
	request.addons_directory = ProjectSettings::get_singleton()->globalize_path("res://addons");
	request.package_name = platform.get_package_name(job.preset, job.preset->get("package/unique_name"));
	request.version_code = itos(job.preset->get("version/code"));
	request.version_name = job.preset->get_version("version/name");
	request.min_sdk = job.preset->get("gradle_build/min_sdk");
	if (!request.min_sdk.is_valid_int()) {
		request.min_sdk = itos(platform._uses_vulkan(job.preset) ? AndroidSDKManager::VULKAN_MIN_SDK_VERSION : AndroidSDKManager::DEFAULT_MIN_SDK_VERSION);
	}
	request.target_sdk = job.preset->get("gradle_build/target_sdk");
	if (!request.target_sdk.is_valid_int()) {
		request.target_sdk = itos(AndroidSDKManager::DEFAULT_TARGET_SDK_VERSION);
	}
	request.enabled_abis = EditorExportPlatformAndroid::join_abis(job.abis, "|", false);
	request.local_libraries = String("|").join(in_plugins.libraries);
	request.remote_dependencies = String("|").join(in_plugins.remote);
	request.maven_repositories = String("|").join(in_plugins.repositories);
	return request;
}

Error AndroidGradleExport::build() {
	const String build_path = ProjectSettings::get_singleton()->globalize_path(build_directory);
#ifdef WINDOWS_ENABLED
	const String gradle_command = build_path.path_join("gradlew.bat");
#else
	const String gradle_command = build_path.path_join("gradlew");
#endif

	const AndroidGradleBuild request = make_build_request(build_path, collect_plugin_dependencies());
	List<String> build_args = android_gradle_build_args(request);
	if (job.cancelled_at(TTR("Build Android project..."), 40)) {
		return ERR_SKIP;
	}
	// The keystore arguments come after this line, so no credentials reach a log that users share.
	print_verbose("Build Android project using gradle command: " + String("\n") + gradle_command + " " + EditorExportPlatformAndroid::join_list(build_args, " "));
	if (job.sign) {
		RETURN_IF_ERROR(add_signing_arguments(build_path, build_args));
	}

	AndroidGradleCopy copy;
	copy.export_format = job.format;
	copy.debug = job.debug;
#ifndef ANDROID_ENABLED
	copy.project_dir = build_path;
#endif
	copy.export_directory = absolute_directory(job.path.get_base_dir());
	copy.export_filename = job.path.get_file();
	return run_gradle(gradle_command, build_args, android_gradle_copy_args(copy));
}

Error AndroidGradleExport::run_gradle(const String &in_command, const List<String> &in_build_args, const List<String> &in_copy_args) const {
#ifdef ANDROID_ENABLED
	const String project_path = ProjectSettings::get_singleton()->globalize_path("res://");
	const String build_path = ProjectSettings::get_singleton()->globalize_path(build_directory);
	const String export_directory = absolute_directory(job.path.get_base_dir());
	platform.android_editor_gradle_runner->run_gradle(project_path, build_path.substr(project_path.length()), export_directory.path_join(job.path.get_file()), android_export_extension(job.format), in_build_args, in_copy_args);
#else
	String build_output;
	if (EditorNode::get_singleton()->execute_and_show_output(TTR("Building Android Project (gradle)"), in_command, in_build_args, true, false, &build_output) != 0) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Building of Android project failed, check output for the error:") + "\n\n" + build_output);
		return ERR_CANT_CREATE;
	}
	print_verbose(build_output);

	print_verbose("Copying Android binary using gradle command: " + String("\n") + in_command + " " + EditorExportPlatformAndroid::join_list(in_copy_args, " "));
	String copy_output;
	if (EditorNode::get_singleton()->execute_and_show_output(TTR("Moving output"), in_command, in_copy_args, true, false, &copy_output) != 0) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Unable to copy and rename export file:") + "\n\n" + copy_output);
		return ERR_CANT_CREATE;
	}
	print_verbose(copy_output);
	print_verbose("Successfully completed Android gradle build.");
#endif
	return job.cancelled_at(TTR("Build complete."), 105) ? ERR_SKIP : OK;
}

Error EditorExportPlatformAndroid::_export_gradle_project(ExportJob &io_job) {
	return AndroidGradleExport(*this, io_job).run();
}

String EditorExportPlatformAndroid::_make_sparse_pack_salt(const Ref<EditorExportPreset> &in_preset) {
	String salt;
	if (in_preset->get_enc_pck() && in_preset->get_enc_directory()) {
		RandomPCG generator = RandomPCG(in_preset->get_seed());
		for (int i = 0; i < 32; i++) {
			salt += String::chr(1 + generator.rand() % 254);
		}
	}
	return salt;
}

String EditorExportPlatformAndroid::get_assets_directory(const Ref<EditorExportPreset> &in_preset, int in_export_format) const {
	const char *folder = in_export_format == EXPORT_FORMAT_AAB ? AAB_ASSETS_DIRECTORY : DEFAULT_ASSETS_DIRECTORY;
	return ExportTemplateManager::get_android_build_directory(in_preset).path_join(folder);
}

void EditorExportPlatformAndroid::_clear_tmp_src_dirs(const Ref<EditorExportPreset> &in_preset) {
	const Ref<DirAccess> resources = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	const String build_root = ExportTemplateManager::get_android_build_directory(in_preset);
	const struct {
		const char *folder;
		const char *what;
	} temporary_folders[] = {
		{ AAR_DEBUG_SRC_DIR, "temporary aar debug source directory" },
		{ AAR_RELEASE_SRC_DIR, "temporary aar release source directory" },
		{ APK_AAB_DEBUG_SRC_DIR, "temporary apk / aab debug source directory" },
		{ APK_AAB_RELEASE_SRC_DIR, "temporary apk / aab release source directory" },
	};
	for (const auto &entry : temporary_folders) {
		// A folder that cannot be opened ends the clean up, as it always did.
		if (!remove_build_folder(resources, build_root.path_join(entry.folder), entry.what)) {
			return;
		}
	}
}

void EditorExportPlatformAndroid::_clear_assets_directory(const Ref<EditorExportPreset> &in_preset) {
	const Ref<DirAccess> resources = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	const String build_root = ExportTemplateManager::get_android_build_directory(in_preset);
	if (remove_build_folder(resources, build_root.path_join(DEFAULT_ASSETS_DIRECTORY), "default assets directory")) {
		remove_build_folder(resources, build_root.path_join(AAB_ASSETS_DIRECTORY), "AAB assets directory");
	}
}

void EditorExportPlatformAndroid::_remove_copied_libs(String in_native_extension_libs_path) {
	print_verbose("Removing previously installed libraries...");
	Error error;
	const String listing = FileAccess::get_file_as_string(in_native_extension_libs_path, &error);
	if (error || listing.is_empty()) {
		print_verbose("No previously installed libraries found");
		return;
	}

	JSON json;
	error = json.parse(listing);
	RETURN_IF_MSG(error, "Error parsing \"" + listing + "\" on line " + itos(json.get_error_line()) + ": " + json.get_error_message());

	const Vector<String> libraries = json.get_data();
	const Ref<DirAccess> resources = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	for (const String &library : libraries) {
		print_verbose("Removing previously installed library " + library);
		resources->remove(library);
	}
	resources->remove(in_native_extension_libs_path);
}

String EditorExportPlatformAndroid::_get_deprecated_plugins_names(const Ref<EditorExportPreset> &in_preset) const {
	return String();
}

String EditorExportPlatformAndroid::_get_plugins_names(const Ref<EditorExportPreset> &in_preset) const {
	Vector<String> names;
	const Ref<EditorExportPlatform> self = Ref<EditorExportPlatform>(this);
	for (const Ref<EditorExportPlugin> &plugin : EditorExport::get_singleton()->get_export_plugins()) {
		if (plugin->supports_platform(self)) {
			names.push_back(plugin->get_name());
		}
	}
	return String("|").join(names);
}

String EditorExportPlatformAndroid::_resolve_export_plugin_android_library_path(const String &in_android_library_path) const {
	if (in_android_library_path.is_empty()) {
		return String();
	}
	const String project_path = in_android_library_path.is_absolute_path() ? in_android_library_path : String("res://addons/").path_join(in_android_library_path);
	return ProjectSettings::get_singleton()->globalize_path(project_path);
}

bool EditorExportPlatformAndroid::_is_clean_build_required(const Ref<EditorExportPreset> &in_preset) {
	const String directory = ExportTemplateManager::get_android_build_directory(in_preset);
	const String plugins = _get_plugins_names(in_preset);
	const bool first_build = last_gradle_build_time == 0;
	const bool changed = first_build || directory != last_gradle_build_dir || plugins != last_plugin_names;

	last_gradle_build_time = OS::get_singleton()->get_unix_time();
	last_gradle_build_dir = directory;
	last_plugin_names = plugins;
	return changed;
}

Error EditorExportPlatformAndroid::_generate_sparse_pck_metadata(const Ref<EditorExportPreset> &in_preset, PackData &in_pack_data, Vector<uint8_t> &out_data_arg) {
	Error err;
	Ref<FileAccess> index = FileAccess::create_temp(FileAccess::WRITE_READ, "export_index", "tmp", false, &err);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("Could not create temporary file!"));
		return err;
	}
	const bool encrypted_directory = in_preset->get_enc_pck() && in_preset->get_enc_directory();
	const int64_t start = index->get_position();
	uint64_t file_base_ofs = 0;
	uint64_t dir_base_ofs = 0;
	EditorExportPlatform::_store_header(index, encrypted_directory, true, file_base_ofs, dir_base_ofs, in_pack_data.salt);

	// The directory follows the header, and the header gets its position.
	const uint64_t directory_start = index->get_position();
	index->seek(dir_base_ofs);
	index->store_64(directory_start - start);
	index->seek(directory_start);

	const Vector<uint8_t> key = encrypted_directory ? in_preset->resolve_script_encryption_key() : Vector<uint8_t>();
	if (!EditorExportPlatform::_encrypt_and_store_directory(index, in_pack_data, key, in_preset->get_seed(), 0)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("Can't create encrypted file."));
		return ERR_CANT_CREATE;
	}

	out_data_arg.resize(index->get_length());
	index->seek(0);
	index->get_buffer(out_data_arg.ptrw(), out_data_arg.size());
	return OK;
}
