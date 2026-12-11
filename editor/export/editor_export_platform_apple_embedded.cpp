/**************************************************************************/
/*  editor_export_platform_apple_embedded.cpp                             */

#include "editor_export_platform_apple_embedded.h"

#include "core/io/file_access.h"
#include "core/io/zip_io.h"
#include "core/string/translation_system.h"
#include "editor/editor_node.h"
#include "editor/export/apple_embedded_template.h"
#include "editor/export/editor_export.h"
#include "editor/themes/editor_scale.h"
#include "startup/main.h"
#include "systems/display/display_system.h"

#include "modules/image_formats/svg/image_loader_svg.h"

#include <sys/stat.h>

#ifdef MACOS_ENABLED
#include "core/object/callable_mp.h"
#endif

// The export itself: clear the destination, save the pack, unpack the export
// template under the app's name, add what the preset asks for, then build.

struct EditorExportPlatformAppleEmbedded::AppleExport {
	const Ref<EditorExportPreset> &preset;
	bool debug = false;
	String path; // Of the .ipa or .xcodeproj that was asked for.
	bool oneclick = false; // Deploying to a device, which needs the build.

	bool project_only = false;
	String dest_dir; // With a trailing slash.
	String binary_name;
	String binary_dir;

	Ref<DirAccess> dir;
	String template_path;
	String engine_library; // The engine's library inside the template.
	Vector<String> module_libs;
	int found_libraries = 0;
	Vector<SharedObject> libraries;
	AppleProjectConfig config;
	Vector<AppleExportedAsset> assets;
	Vector<uint8_t> project_data; // project.pbxproj, until every asset is known.

	AppleExport(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, bool in_oneclick) :
			preset(in_preset), debug(in_debug), path(in_path), oneclick(in_oneclick) {
		project_only = !oneclick && preset->get("application/export_project_only").operator bool();
		dest_dir = path.get_base_dir() + "/";
		binary_name = path.get_file().get_basename();
		binary_dir = dest_dir + binary_name;
	}
};

namespace {

constexpr const char *APPLE_PROJECT_FILE = "orblit_apple_embedded.xcodeproj/project.pbxproj";

// The template files that hold placeholders.
constexpr const char *APPLE_TEMPLATE_TEXTS[] = {
	APPLE_PROJECT_FILE,
	"orblit_apple_embedded.xcodeproj/project.xcworkspace/contents.xcworkspacedata",
	"orblit_apple_embedded.xcodeproj/xcshareddata/xcschemes/orblit_apple_embedded.xcscheme",
	"orblit_apple_embedded/orblit_apple_embedded-Info.plist",
	"orblit_apple_embedded/orblit_apple_embedded.entitlements",
	"orblit_apple_embedded/export_options.plist",
	"orblit_apple_embedded/dummy.cpp",
	"orblit_apple_embedded/Launch Screen.storyboard",
	"PrivacyInfo.xcprivacy",
};

bool apple_is_template_text(const String &in_file) {
	for (const char *text : APPLE_TEMPLATE_TEXTS) {
		if (in_file == text) {
			return true;
		}
	}
	return false;
}

// Says whether an export writes an entry of this name into a directory.
using AppleEntryRule = bool (*)(const String &in_name, bool in_is_dir, const String &in_binary_name);

bool apple_is_xcodeproj_entry(const String &in_name, bool in_is_dir, const String &) {
	if (in_is_dir) {
		return in_name == "xcshareddata" || in_name == "project.xcworkspace";
	}
	return in_name == "project.pbxproj";
}

bool apple_is_app_entry(const String &in_name, bool in_is_dir, const String &in_binary_name) {
	if (in_is_dir) {
		return in_name == "dylibs" || in_name == "Images.xcassets" || in_name.ends_with(".lproj") || in_name.ends_with(".xcframework") || in_name.ends_with(".framework");
	}
	return in_name == in_binary_name + "-Info.plist" || in_name == in_binary_name + ".entitlements" || in_name == "Launch Screen.storyboard" || in_name == "export_options.plist" || in_name.begins_with("dummy.") || in_name.ends_with(".gdip");
}

// Emptying the directory must not cost anybody their own files. At least four in
// five of its visible entries have to be ones that an export writes.
bool apple_is_safe_to_empty(DirAccess &in_dir, const String &in_binary_name, AppleEntryRule in_rule) {
	int ours = 0;
	int total = 0;
	in_dir.list_dir_begin();
	for (String name = in_dir.get_next(); !name.is_empty(); name = in_dir.get_next()) {
		if (name.begins_with(".")) {
			continue;
		}
		ours += in_rule(name, in_dir.current_is_dir(), in_binary_name) ? 1 : 0;
		total++;
	}
	in_dir.list_dir_end();
	return total == 0 || ours >= Math::floor(total * 0.8);
}

// The export template, read entry by entry and closed with the scope.
class AppleTemplateZip final {
	Ref<FileAccess> io_access;
	unzFile zip = nullptr;
	unz_file_info info = {};
	String name;
	bool started = false;

public:
	explicit AppleTemplateZip(const String &in_path) {
		zlib_filefunc_def io = zipio_create_io(&io_access);
		zip = unzOpen2(in_path.utf8().get_data(), &io);
	}

	~AppleTemplateZip() {
		if (zip) {
			unzClose(zip);
		}
	}

	// The handle may only be closed once.
	AppleTemplateZip(const AppleTemplateZip &) = delete;
	AppleTemplateZip &operator=(const AppleTemplateZip &) = delete;

	[[nodiscard]] bool is_open() const { return zip != nullptr; }
	[[nodiscard]] const String &get_name() const { return name; }
	void rewind() { started = false; }

	// Steps to the next entry. False at the end, or at a damaged one.
	[[nodiscard]] bool next() {
		const int status = started ? unzGoToNextFile(zip) : unzGoToFirstFile(zip);
		started = true;
		char raw_name[16384];
		if (status != UNZ_OK || unzGetCurrentFileInfo(zip, &info, raw_name, sizeof(raw_name), nullptr, 0, nullptr, 0) != UNZ_OK) {
			return false;
		}
		name = String::utf8(raw_name);
		return true;
	}

	[[nodiscard]] Vector<uint8_t> read() const {
		Vector<uint8_t> data;
		data.resize(info.uncompressed_size);
		unzOpenCurrentFile(zip);
		unzReadCurrentFile(zip, data.ptrw(), data.size());
		unzCloseCurrentFile(zip);
		return data;
	}
};

// Not every template ships these, and the project must then not link them.
void apple_note_shipped_frameworks(AppleTemplateZip &in_zip, AppleProjectConfig &r_config) {
	while (!(r_config.has_accesskit && r_config.has_moltenvk) && in_zip.next()) {
		r_config.has_accesskit |= in_zip.get_name().begins_with("AccessKit.xcframework/");
		r_config.has_moltenvk |= in_zip.get_name().begins_with("MoltenVK.xcframework/");
	}
}

// The name carries the images' checksum, so that a device does not go on showing
// the launch screen of an earlier build.
String apple_launch_image_name(const Ref<EditorExportPreset> &in_preset) {
	// Only platforms with a launch storyboard have these options.
	const String custom_2x = in_preset->has("storyboard/custom_image@2x") ? String(in_preset->get("storyboard/custom_image@2x")) : String();
	const String custom_3x = in_preset->has("storyboard/custom_image@3x") ? String(in_preset->get("storyboard/custom_image@3x")) : String();
	if (custom_2x.is_empty() || custom_3x.is_empty()) {
		return "SplashImage";
	}
	return "SplashImage_" + FileAccess::get_multiple_md5({ custom_2x, custom_3x });
}

// Renames a library of the template after the app. The template holds one for
// every build type, so this returns false for those this export does not link.
bool apple_rename_library(String &r_file, const String &in_engine_library, const String &in_binary_name, const Vector<String> &in_module_libs) {
	String prefix = in_engine_library;
	String renamed = in_binary_name;
	if (!r_file.begins_with(prefix)) {
		const String suffix = in_engine_library.trim_prefix("liborblit");
		for (const String &lib_name : in_module_libs) {
			prefix = "liborblit_" + lib_name + suffix;
			renamed = in_binary_name + "_" + lib_name;
			if (r_file.begins_with(prefix)) {
				break;
			}
		}
	}
	if (!r_file.begins_with(prefix) || r_file.ends_with("/empty")) {
		return false;
	}
	r_file = r_file.replace(prefix, renamed + ".xcframework");
	return true;
}

// An InfoPlist.strings file in one language's folder.
class AppleStringsFile final {
	Ref<FileAccess> file;

	void line(const String &in_text) {
		if (file.is_valid()) {
			file->store_line(in_text);
		}
	}

public:
	AppleStringsFile(DirAccess &in_dir, const String &in_folder) {
		in_dir.make_dir_recursive(in_folder);
		file = FileAccess::open(in_folder + "/InfoPlist.strings", FileAccess::WRITE);
		if (file.is_null()) {
			print_error("Cannot write InfoPlist.strings in \"" + in_folder + "\".");
		}
		line("/* Localized versions of Info.plist keys */");
		line("");
	}

	void entry(const String &in_key, const String &in_value) {
		line(in_key + " = \"" + in_value.xml_escape(true) + "\";");
	}
};

Ref<ImageTexture> apple_editor_texture(const char *in_svg) {
	Ref<Image> image = heap_new(Image);
	// A fractional scale looks sharper when rasterized larger first.
	const bool upsample = !Math::is_equal_approx(Math::round(EDSCALE), EDSCALE);
	ImageLoaderSVG::create_image_from_string(image, in_svg, EDSCALE, upsample, HashMap<Color, Color>());
	return ImageTexture::create_from_image(image);
}

// Export plugins hand over plain text for the project's own files.
void apple_collect_exporter_text(AppleProjectConfig &r_config) {
	String linker_flags;
	for (const Ref<EditorExportPlugin> &exporter : EditorExport::get_singleton()->get_export_plugins()) {
		r_config.plist_content += exporter->get_apple_embedded_platform_plist_content();
		r_config.cpp_code += exporter->get_apple_embedded_platform_cpp_code();
		const String flags = exporter->get_apple_embedded_platform_linker_flags();
		if (flags.is_empty()) {
			continue;
		}
		if (!linker_flags.is_empty()) {
			linker_flags += ' ';
		}
		linker_flags += flags;
	}
	// The project file puts the flags inside quotes.
	r_config.linker_flags = linker_flags.replace("\"", "\\\"");
}

} // namespace

void EditorExportPlatformAppleEmbedded::_fix_config_file(const Ref<EditorExportPreset> &in_preset, Vector<uint8_t> &r_file, const AppleEmbeddedConfigData &in_config, bool in_debug) {
	const CodeSigningDetails code_signing(in_preset);
	const String text = String::utf8((const char *)r_file.ptr(), r_file.size());
	String filled;
	for (const String &line : text.split("\n")) {
		filled += _process_config_file_line(in_preset, line, in_config, in_debug, code_signing);
	}
	r_file = filled.to_utf8_buffer();
}

String EditorExportPlatformAppleEmbedded::_process_config_file_line(const Ref<EditorExportPreset> &in_preset, const String &in_line, const AppleEmbeddedConfigData &in_config, bool in_debug, const CodeSigningDetails &in_code_signing) {
	const ApplePlaceholder *placeholder = apple_find_placeholder(in_line);
	if (!placeholder) {
		return in_line + "\n";
	}
	AppleTemplateContext context = { in_preset, in_config, in_code_signing, in_debug, get_sdk_name() };
	if (placeholder->needs_capabilities) {
		context.capabilities = in_config.capabilities;
		get_required_device_capabilities(in_preset, context.capabilities);
	}
	return apple_expand_placeholder(*placeholder, in_line, context);
}

void EditorExportPlatformAppleEmbedded::_notification(int in_what) {
#ifdef MACOS_ENABLED
	if (in_what == NOTIFICATION_POSTINITIALIZE && EditorExport::get_singleton()) {
		EditorExport::get_singleton()->connect_presets_runnable_updated(member_callable(this, &EditorExportPlatformAppleEmbedded::_update_preset_status));
	}
#endif
}

Error EditorExportPlatformAppleEmbedded::export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_notify) {
	Error result = customize_exported_project(in_preset, in_debug, in_path, in_flags_arg);
	RETURN_VALUE_IF_MSG(result != OK, FAILED, "Error customizing export project");
	return _export_project_helper(in_preset, in_debug, in_path, in_flags_arg, in_notify, false);
}

Error EditorExportPlatformAppleEmbedded::_export_project_helper(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_notify, bool in_oneclick) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg, in_notify);
	AppleExport job(in_preset, in_debug, in_path, in_oneclick);

	if (!DirAccess::exists(job.dest_dir)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Target folder does not exist or is inaccessible: \"%s\""), job.dest_dir));
		return ERR_FILE_BAD_PATH;
	}

	EditorProgress progress("export", job.project_only ? TTR("Exporting for " + get_name() + " (Project Files Only)") : TTR("Exporting for " + get_name() + ""), job.project_only ? 2 : 5, true);

	String team_id = in_preset->get("application/app_store_team_id");
	RETURN_VALUE_IF_MSG(team_id.length() == 0, ERR_CANT_OPEN, "App Store Team ID not specified - cannot configure the project.");

	RETURN_IF_ERROR(_find_project_template(job));
	RETURN_IF_ERROR(_clear_previous_export(job));

	if (progress.step("Making .opack", 0)) {
		return ERR_SKIP;
	}
	RETURN_IF_ERROR(save_pack(in_preset, in_debug, job.binary_dir + ".opack", &job.libraries));

	if (progress.step("Extracting and configuring Xcode project", 1)) {
		return ERR_SKIP;
	}
	_configure_project(job);
	RETURN_IF_ERROR(_unpack_template(job));
	RETURN_IF_ERROR(_write_project(job));

#ifdef MACOS_ENABLED
	if (progress.step("Code-signing dylibs", 2)) {
		return ERR_SKIP;
	}
	Ref<DirAccess> dylibs_dir = DirAccess::open(job.binary_dir + "/dylibs");
	RETURN_VALUE_IF(dylibs_dir.is_null(), ERR_CANT_OPEN);
	const Error sign_err = apple_codesign_dylibs(dylibs_dir, in_preset, in_debug);
	if (sign_err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Code Signing"), TTR("Code signing failed, see editor log for details."));
		return sign_err;
	}
	for (const Ref<EditorExportPlugin> &exporter : EditorExport::get_singleton()->get_export_plugins()) {
		if (exporter->supports_platform(Ref<EditorExportPlatform>(this))) {
			exporter->end_generate_apple_embedded_project(in_path, job.project_only);
		}
	}
	if (!job.project_only) {
		return _build_with_xcode(job, progress);
	}
#else
	add_message(EXPORT_MESSAGE_WARNING, TTR("Xcode Build"), TTR(".ipa can only be built on macOS. Leaving Xcode project without building the package."));
#endif
	return OK;
}

Error EditorExportPlatformAppleEmbedded::_find_project_template(AppleExport &r_export) {
	r_export.template_path = r_export.preset->get(r_export.debug ? "custom_template/debug" : "custom_template/release");
	if (!r_export.template_path.is_empty()) {
		return OK;
	}
	String err;
	r_export.template_path = find_export_template(get_platform_name() + ".zip", &err);
	if (r_export.template_path.is_empty()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Templates"), TTR("Export template not found."));
		return ERR_FILE_NOT_FOUND;
	}
	return OK;
}

// Files of the last export would end up in this one, even those it no longer
// needs.
Error EditorExportPlatformAppleEmbedded::_clear_previous_export(const AppleExport &in_export) {
	const bool unconditionally = in_export.preset->get("application/delete_old_export_files_unconditionally");
	const Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (dir.is_null()) {
		return OK;
	}
	const String current_dir = dir->get_current_dir();

	if (dir->change_dir(in_export.binary_dir + ".xcodeproj") == OK) {
		if (!unconditionally && !apple_is_safe_to_empty(**dir, in_export.binary_name, apple_is_xcodeproj_entry)) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Unexpected files found in the export destination directory \"%s.xcodeproj\", delete it manually or select another destination."), in_export.binary_dir));
			return ERR_CANT_CREATE;
		}
		dir->erase_contents_recursive();
	}
	dir->change_dir(current_dir);

	if (dir->change_dir(in_export.binary_dir) == OK) {
		if (!unconditionally && !apple_is_safe_to_empty(**dir, in_export.binary_name, apple_is_app_entry)) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Unexpected files found in the export destination directory \"%s\", delete it manually or select another destination."), in_export.binary_dir));
			return ERR_CANT_CREATE;
		}
		dir->erase_contents_recursive();
	}
	dir->change_dir(current_dir);

	if (dir->dir_exists(in_export.binary_dir)) {
		return OK;
	}
	const Error err = dir->make_dir(in_export.binary_dir);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Failed to create the directory: \"%s\""), in_export.binary_dir));
	}
	return err;
}

void EditorExportPlatformAppleEmbedded::_configure_project(AppleExport &r_export) {
	const String build = get_platform_name() + "." + String(r_export.debug ? "debug" : "release");
	r_export.engine_library = "liborblit." + build + ".xcframework";
	if (r_export.preset->get("modules/camera").operator bool()) {
		r_export.module_libs.push_back("camera");
	}
	print_line("Static framework: " + r_export.engine_library);

	const String app_name = get_project_setting(r_export.preset, "application/config/name");
	AppleProjectConfig &config = r_export.config;
	config.binary_name = r_export.binary_name;
	config.pkg_name = app_name.is_empty() ? String("Unnamed") : app_name;
	config.architectures = String(" ").join(_get_preset_architectures(r_export.preset));
	apple_collect_exporter_text(config);
	config.plist_content += r_export.preset->get("application/additional_plist_content").operator String() + "\n";
}

Error EditorExportPlatformAppleEmbedded::_unpack_template(AppleExport &r_export) {
	r_export.dir = DirAccess::create_for_path(r_export.dest_dir);
	if (r_export.dir.is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Templates"), vformat(TTR("Could not create and open the directory: \"%s\""), r_export.dest_dir));
		return ERR_CANT_CREATE;
	}

	print_line("Unzipping...");
	AppleTemplateZip zip(r_export.template_path);
	if (!zip.is_open()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Templates"), TTR("Could not open export template (not a zip file?): \"%s\".", r_export.template_path));
		return ERR_CANT_OPEN;
	}
	apple_note_shipped_frameworks(zip, r_export.config);

	const AppleAssetSink sink = { r_export.preset, r_export.binary_dir, r_export.assets };
	const Error err = _export_apple_embedded_plugins(sink, r_export.config, r_export.module_libs, r_export.debug);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Apple Embedded Plugins"), vformat(TTR("Failed to export Apple Embedded plugins with code %d. Please check the output log."), err));
		return err;
	}

	launch_screen_image_file_name = apple_launch_image_name(r_export.preset);
	for (zip.rewind(); zip.next();) {
		print_line("READ: " + zip.get_name());
		RETURN_IF_ERROR(_unpack_template_entry(r_export, zip.get_name(), zip.read()));
	}

	if (r_export.found_libraries < r_export.module_libs.size() + 1) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Requested template library '%s' not found. It might be missing from your template archive."), r_export.engine_library));
		return ERR_FILE_NOT_FOUND;
	}
	return OK;
}

// Fills in, renames or leaves out one file of the template, then writes it.
Error EditorExportPlatformAppleEmbedded::_unpack_template_entry(AppleExport &r_export, const String &in_name, Vector<uint8_t> in_data) {
	RETURN_VALUE_IF_MSG(orblit_unzip_name_escapes(in_name), OK, vformat("Skipping \"%s\": the name leads outside the target folder.", in_name));
	String file = in_name.replace("Images.xcassets/SplashImage.imageset", "Images.xcassets/" + launch_screen_image_file_name + ".imageset");
	[[maybe_unused]] bool executable = false;

	if (apple_is_template_text(file)) {
		_fix_config_file(r_export.preset, in_data, r_export.config, r_export.debug);
	} else if (file.begins_with("liborblit") && file.contains(get_platform_name())) {
		if (!apple_rename_library(file, r_export.engine_library, r_export.binary_name, r_export.module_libs)) {
			return OK;
		}
		r_export.found_libraries += file.ends_with("Info.plist") ? 1 : 0;
		executable = true;
	}

	if (file == APPLE_PROJECT_FILE) {
		r_export.project_data = in_data;
	}
	if (in_data.is_empty()) {
		return OK;
	}
	file = file.replace("orblit_apple_embedded", r_export.binary_name);
	print_line("ADDING: " + file + " size: " + itos(in_data.size()));
	const String destination = r_export.dest_dir + file;
	RETURN_IF_ERROR(_write_template_file(**r_export.dir, destination, in_data));

#if defined(MACOS_ENABLED) || defined(LINUXBSD_ENABLED)
	if (executable) {
		chmod(destination.utf8().get_data(), 0755);
	}
#endif
	return OK;
}

Error EditorExportPlatformAppleEmbedded::_write_template_file(DirAccess &in_dir, const String &in_path, const Vector<uint8_t> &in_data) {
	const String dir_name = in_path.get_base_dir();
	if (!in_dir.dir_exists(dir_name)) {
		print_line("Creating " + dir_name);
		if (in_dir.make_dir_recursive(dir_name)) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not create a directory at path \"%s\"."), dir_name));
			return ERR_CANT_CREATE;
		}
	}

	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE);
	if (file.is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not write to a file at path \"%s\"."), in_path));
		return ERR_CANT_CREATE;
	}
	file->store_buffer(in_data.ptr(), in_data.size());
	return OK;
}

Error EditorExportPlatformAppleEmbedded::_write_project(AppleExport &r_export) {
	_write_info_plist_strings(r_export);
	RETURN_IF_ERROR(_copy_static_libs(r_export));
	RETURN_IF_ERROR(_write_icon_set(r_export));
	RETURN_IF_ERROR(_write_launch_screen(r_export));
	return _write_project_file(r_export);
}

// The app's name and privacy texts, for every language the project has.
void EditorExportPlatformAppleEmbedded::_write_info_plist_strings(const AppleExport &in_export) {
	const Ref<EditorExportPreset> &preset = in_export.preset;
	List<UsageDescription> usages;
	get_usage_descriptions(&usages);

	const String project_name = get_project_setting(preset, "application/config/name");
	const Dictionary app_names = get_project_setting(preset, "application/config/name_localized");
	const StringName domain_name = "orblit.project_name_localization";
	Ref<TranslationDomain> domain = TranslationSystem::get_singleton()->get_or_add_domain(domain_name);
	TranslationSystem::get_singleton()->load_project_translations(domain);
	const Vector<String> locales = domain->get_loaded_locales();
	if (locales.is_empty()) {
		return;
	}

	// English comes straight from the settings.
	AppleStringsFile english(**in_export.dir, in_export.binary_dir + "/en.lproj");
	english.entry("CFBundleDisplayName", project_name);
	for (const UsageDescription &usage : usages) {
		english.entry(usage.plist_key, preset->get(usage.preset_key).operator String());
	}

	for (const String &lang : locales) {
		if (lang == "en") {
			continue;
		}
		AppleStringsFile strings(**in_export.dir, in_export.binary_dir + "/" + lang + ".lproj");
		if (app_names.is_empty()) {
			domain->set_locale_override(lang);
			const String translated = domain->translate(project_name, String());
			if (translated != project_name) {
				strings.entry("CFBundleDisplayName", translated);
			}
		} else if (app_names.has(lang)) {
			strings.entry("CFBundleDisplayName", app_names[lang].operator String());
		}
		for (const UsageDescription &usage : usages) {
			const Dictionary localized = preset->get(usage.preset_key + "_localized");
			if (localized.has(lang)) {
				strings.entry(usage.plist_key, localized[lang].operator String());
			}
		}
	}
}

Error EditorExportPlatformAppleEmbedded::_copy_static_libs(const AppleExport &in_export) {
	for (const Ref<EditorExportPlugin> &exporter : EditorExport::get_singleton()->get_export_plugins()) {
		for (const String &source : exporter->get_apple_embedded_platform_project_static_libs()) {
			const String target = in_export.dest_dir + source.get_file();
			const Error err = in_export.dir->copy(source, target);
			if (err != OK) {
				add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not copy a file at path \"%s\" to \"%s\"."), source, target));
				return err;
			}
		}
	}
	return OK;
}

Error EditorExportPlatformAppleEmbedded::_write_icon_set(const AppleExport &in_export) {
	const String iconset_dir = in_export.binary_dir + "/Images.xcassets/" + _get_iconset_dir_name() + "/";
	if (!in_export.dir->dir_exists(iconset_dir)) {
		const Error err = in_export.dir->make_dir_recursive(iconset_dir);
		if (err != OK) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not create a directory at path \"%s\"."), iconset_dir));
			return err;
		}
	}
	// The icon export reports its own faults.
	return _export_icons(in_export.preset, iconset_dir);
}

Error EditorExportPlatformAppleEmbedded::_write_launch_screen(const AppleExport &in_export) {
	const String image_set = in_export.binary_dir + "/Images.xcassets/" + launch_screen_image_file_name + ".imageset/";
	const Ref<DirAccess> filesystem = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (filesystem.is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Could not access the filesystem."));
		return ERR_CANT_CREATE;
	}
	filesystem->make_dir_recursive(image_set);

	print_line("Exporting launch screen storyboard");
	const Error err = _export_loading_screen_file(in_export.preset, image_set);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Failed to create a file at path \"%s\" with code %d."), image_set, err));
	}
	return err;
}

Error EditorExportPlatformAppleEmbedded::_write_project_file(AppleExport &r_export) {
	print_line("Exporting additional assets");
	const AppleAssetSink sink = { r_export.preset, r_export.binary_dir, r_export.assets };
	// An asset that cannot be copied is left out, and the export goes on.
	_export_additional_assets(sink, r_export.libraries);
	_add_assets_to_project(r_export.dest_dir, r_export.project_data, r_export.assets);

	const String path = r_export.binary_dir + ".xcodeproj/project.pbxproj";
	const Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
	if (file.is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not write to a file at path \"%s\"."), path));
		return ERR_CANT_CREATE;
	}
	file->store_buffer(r_export.project_data.ptr(), r_export.project_data.size());
	return OK;
}

#ifdef MACOS_ENABLED
// Echoes xcodebuild's output and keeps the editor alive meanwhile. Success is
// what the output says, so that the caller can tell it from the exit code.
int EditorExportPlatformAppleEmbedded::_run_xcodebuild(const List<String> &in_arguments, const char *in_success_mark, bool &out_succeeded) {
	out_succeeded = false;
	return _execute("xcodebuild", in_arguments, [&out_succeeded, in_success_mark](const String &in_line) {
		print_line(in_line);
		DisplaySystem::get_singleton()->process_events();
		Main::iteration();
		out_succeeded = out_succeeded || in_line.contains(in_success_mark);
	});
}

Error EditorExportPlatformAppleEmbedded::_build_with_xcode(const AppleExport &in_export, EditorProgress &r_progress) {
	if (r_progress.step("Making .xcarchive", 3)) {
		return ERR_SKIP;
	}
	const String archive_path = in_export.path.get_basename() + ".xcarchive";
	const List<String> arguments = {
		"-project", in_export.binary_dir + ".xcodeproj",
		"-scheme", in_export.binary_name,
		"-sdk", get_sdk_name(),
		"-configuration", in_export.debug ? "Debug" : "Release",
		"-destination", "generic/platform=" + get_platform_name(),
		"archive", "-allowProvisioningUpdates",
		"-archivePath", archive_path
	};

	bool succeeded = false;
	const int exit_code = _run_xcodebuild(arguments, "** ARCHIVE SUCCEEDED **", succeeded);
	if (exit_code != 0) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Xcode Build"), vformat(TTR("Failed to run xcodebuild with code %d"), exit_code));
		return ERR_CANT_CREATE;
	}
	if (!succeeded) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Xcode Build"), TTR("Xcode project build failed, see editor log for details."));
		return FAILED;
	}
	// A deploy installs the archive, so it needs no .ipa.
	return in_export.oneclick ? Error(OK) : _export_ipa(in_export, archive_path, r_progress);
}

Error EditorExportPlatformAppleEmbedded::_export_ipa(const AppleExport &in_export, const String &in_archive_path, EditorProgress &r_progress) {
	if (r_progress.step("Making .ipa", 4)) {
		return ERR_SKIP;
	}
	const List<String> arguments = {
		"-exportArchive",
		"-archivePath", in_archive_path,
		"-exportOptionsPlist", in_export.binary_dir + "/export_options.plist",
		"-allowProvisioningUpdates",
		"-exportPath", in_export.dest_dir
	};

	bool succeeded = false;
	const int exit_code = _run_xcodebuild(arguments, "** EXPORT SUCCEEDED **", succeeded);
	if (exit_code != 0) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Xcode Build"), vformat(TTR("Failed to run xcodebuild with code %d"), exit_code));
		return ERR_CANT_CREATE;
	}
	if (!succeeded) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Xcode Build"), TTR(".ipa export failed, see editor log for details."));
		return FAILED;
	}
	return OK;
}
#endif // MACOS_ENABLED

void EditorExportPlatformAppleEmbedded::_initialize(const char *in_platform_logo_svg, const char *in_run_icon_svg) {
	logo = apple_editor_texture(in_platform_logo_svg);
	run_icon = apple_editor_texture(in_run_icon_svg);

	plugins_changed.set();
	devices_changed.set();
#ifdef MACOS_ENABLED
	_update_preset_status();
#endif
}

EditorExportPlatformAppleEmbedded::~EditorExportPlatformAppleEmbedded() {}
