/**************************************************************************/
/*  export_plugin_template.cpp                                            */

#include "android_apk_zip.h"
#include "export_plugin_job.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/zip_io.h"
#include "core/os/os.h"
#include "editor/export/editor_export.h"
#include "editor/export/editor_export_plugin.h"
#include "editor/file_system/editor_paths.h"

namespace {

constexpr int ZIP_NAME_CAPACITY = 16384;
constexpr int STORED = 0;

struct ZipEntry {
	String name;
	int method = STORED;
	Vector<uint8_t> data;
};

// Reads the entry the cursor is on. False when the cursor is past the last entry.
bool read_current_entry(unzFile in_zip, ZipEntry &out_entry) {
	unz_file_info info;
	char name[ZIP_NAME_CAPACITY];
	if (unzGetCurrentFileInfo(in_zip, &info, name, ZIP_NAME_CAPACITY, nullptr, 0, nullptr, 0) != UNZ_OK) {
		return false;
	}
	out_entry.name = String::utf8(name);
	out_entry.method = info.compression_method;
	out_entry.data.resize(info.uncompressed_size);
	unzOpenCurrentFile(in_zip);
	unzReadCurrentFile(in_zip, out_entry.data.ptrw(), out_entry.data.size());
	unzCloseCurrentFile(in_zip);
	return true;
}

void replace_with_webp(const Ref<Image> &in_image, Vector<uint8_t> &io_data) {
	if (android_image_usable(in_image)) {
		io_data = in_image->save_webp_to_buffer();
	}
}

} // namespace

class AndroidTemplateExport final {
	EditorExportPlatformAndroid &platform;
	EditorExportPlatformAndroid::ExportJob &job;
	AndroidTempFiles temporary_files;

	String template_path;
	String unaligned_path;
	Ref<FileAccess> template_file;
	Ref<FileAccess> unaligned_file;
	zlib_filefunc_def template_io;
	zlib_filefunc_def unaligned_io;
	unzFile template_zip = nullptr;
	zipFile unaligned_zip = nullptr;

	// The icon definition is written last, from the themed definition of the template.
	Vector<uint8_t> themed_icon_xml;
	int icon_xml_method = -1;
	Vector<EditorExportPlatformAndroid::ABI> missing_abis;

	Error find_template();
	Error open_files();
	bool transform_entry(const ZipEntry &in_entry, Vector<uint8_t> &io_data);
	void patch_manifest(Vector<uint8_t> &io_data) const;
	void replace_launcher_icon(const String &in_file, Vector<uint8_t> &io_data) const;
	bool keeps_library(const String &in_file);
	void copy_template_entries();
	void write_deferred_icon_xml();
	Error add_project_files();
	Error align_and_sign();

public:
	AndroidTemplateExport(EditorExportPlatformAndroid &in_platform, EditorExportPlatformAndroid::ExportJob &in_job) :
			platform(in_platform), job(in_job) {}
	AndroidTemplateExport(const AndroidTemplateExport &) = delete;
	AndroidTemplateExport &operator=(const AndroidTemplateExport &) = delete;
	~AndroidTemplateExport();

	Error run();
};

AndroidTemplateExport::~AndroidTemplateExport() {
	// Both zips are closed before the temporary file is removed.
	if (unaligned_zip) {
		zipClose(unaligned_zip, nullptr);
	}
	if (template_zip) {
		unzClose(template_zip);
	}
}

Error AndroidTemplateExport::find_template() {
	print_verbose("Starting legacy build system...");
	template_path = String(job.preset->get(job.debug ? "custom_template/debug" : "custom_template/release")).strip_edges();
	if (!template_path.is_empty()) {
		return OK;
	}
	const String template_name = job.debug ? "android_debug.apk" : "android_release.apk";
	template_path = platform.find_export_template(template_name);
	if (template_path.is_empty()) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(job.debug ? TTR("Debug export template not found: \"%s\".") : TTR("Release export template not found: \"%s\"."), template_name));
		return ERR_FILE_NOT_FOUND;
	}
	return OK;
}

Error AndroidTemplateExport::open_files() {
	template_io = zipio_create_io(&template_file);
	template_zip = unzOpen2(template_path.utf8().get_data(), &template_io);
	if (!template_zip) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not find template APK to export: \"%s\"."), template_path));
		return ERR_FILE_NOT_FOUND;
	}
	unaligned_path = EditorPaths::get_singleton()->get_temp_dir().path_join("tmpexport-unaligned." + uitos(OS::get_singleton()->get_unix_time()) + ".apk");
	temporary_files.add(unaligned_path);
	unaligned_io = zipio_create_io(&unaligned_file);
	unaligned_zip = zipOpen2(unaligned_path.utf8().get_data(), APPEND_STATUS_CREATE, nullptr, &unaligned_io);
	return OK;
}

void AndroidTemplateExport::patch_manifest(Vector<uint8_t> &io_data) const {
	platform._fix_manifest(job.preset, io_data, job.wants_internet());

	// Export plugins may change the prebuilt manifest as well.
	const Ref<EditorExportPlatform> self = Ref<EditorExportPlatform>(&platform);
	for (const Ref<EditorExportPlugin> &plugin : EditorExport::get_singleton()->get_export_plugins()) {
		if (!plugin->supports_platform(self)) {
			continue;
		}
		const PackedByteArray changed = plugin->update_android_prebuilt_manifest(self, io_data);
		if (!changed.is_empty()) {
			io_data = changed;
		}
	}
}

void AndroidTemplateExport::replace_launcher_icon(const String &in_file, Vector<uint8_t> &io_data) const {
	const struct {
		AndroidIconKind kind;
		const Ref<Image> &image;
	} layers[] = {
		{ AndroidIconKind::MAIN, job.images.main },
		{ AndroidIconKind::FOREGROUND, job.images.foreground },
		{ AndroidIconKind::BACKGROUND, job.images.background },
		{ AndroidIconKind::MONOCHROME, job.images.monochrome },
	};
	for (const auto &layer : layers) {
		if (!android_image_usable(layer.image)) {
			continue;
		}
		for (const AndroidIconSlot &slot : android_icon_slots(layer.kind)) {
			if (slot.path == in_file) {
				io_data = android_render_icon(layer.image, slot.dimensions);
			}
		}
	}
}

bool AndroidTemplateExport::keeps_library(const String &in_file) {
	for (const EditorExportPlatformAndroid::ABI &abi : job.abis) {
		if (in_file.begins_with("lib/" + abi.abi + "/")) {
			missing_abis.erase(abi);
			return true;
		}
	}
	return false;
}

// Changes the data of one entry of the template. The result tells whether the entry is left out.
bool AndroidTemplateExport::transform_entry(const ZipEntry &in_entry, Vector<uint8_t> &io_data) {
	const String &file = in_entry.name;
	if (file == "AndroidManifest.xml") {
		patch_manifest(io_data);
	} else if (file == "resources.arsc") {
		platform._fix_resources(job.preset, io_data);
	} else if (file == ANDROID_SPLASH_ICON_PATH) {
		replace_with_webp(job.images.splash_icon, io_data);
	} else if (file == ANDROID_SPLASH_BRANDING_PATH) {
		replace_with_webp(job.images.splash_branding, io_data);
	} else if (file == ANDROID_THEMED_ICON_XML_PATH) {
		themed_icon_xml = io_data;
		return true;
	} else if (file == ANDROID_ICON_XML_PATH && android_image_usable(job.images.monochrome)) {
		// Written after the loop, once the themed definition is known.
		icon_xml_method = in_entry.method;
		return true;
	} else if ((file.ends_with(".webp") || file.ends_with(".png")) && file.contains("mipmap")) {
		replace_launcher_icon(file, io_data);
	}

	if (file.ends_with(".so")) {
		return !keeps_library(file);
	}
	// The signature of the new package replaces the one of the template.
	return file.begins_with("META-INF") && job.sign;
}

void AndroidTemplateExport::copy_template_entries() {
	ZipEntry entry;
	for (int status = unzGoToFirstFile(template_zip); status == UNZ_OK; status = unzGoToNextFile(template_zip)) {
		if (!read_current_entry(template_zip, entry)) {
			break;
		}
		Vector<uint8_t> data = entry.data;
		if (transform_entry(entry, data)) {
			continue;
		}
		print_line("ADDING: " + entry.name);
		// The template decides whether an entry is compressed.
		android_zip_write(unaligned_zip, entry.name, data, entry.method == STORED ? STORED : Z_DEFLATED);
	}
}

void AndroidTemplateExport::write_deferred_icon_xml() {
	if (!android_image_usable(job.images.monochrome)) {
		return;
	}
	print_line("ADDING: " + String(ANDROID_ICON_XML_PATH) + " (replacing with themed_icon.xml data)");
	android_zip_write(unaligned_zip, ANDROID_ICON_XML_PATH, themed_icon_xml, icon_xml_method == STORED ? STORED : Z_DEFLATED);
}

Error AndroidTemplateExport::add_project_files() {
	EditorExportPlatformAndroid::APKExportData data;
	data.ep = job.progress;
	data.apk = unaligned_zip;
	if (job.flags.has_flag(EditorExportPlatform::DEBUG_FLAG_DUMB_CLIENT)) {
		const Error err = platform.export_project_files(job.preset, job.debug, EditorExportPlatformAndroid::ignore_apk_file, nullptr, &data, EditorExportPlatformAndroid::save_apk_so);
		if (err != OK) {
			platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Could not export project files."));
			return ERR_SKIP;
		}
		return OK;
	}

	data.pd.path = "assets.sparsepck";
	data.pd.use_sparse_pck = true;
	data.pd.salt = EditorExportPlatformAndroid::_make_sparse_pack_salt(job.preset);
	Error err = platform.export_project_files(job.preset, job.debug, EditorExportPlatformAndroid::save_apk_file, nullptr, &data, EditorExportPlatformAndroid::save_apk_so);
	if (err != OK) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Could not export project files."));
		return ERR_SKIP;
	}

	Vector<uint8_t> directory;
	err = platform._generate_sparse_pck_metadata(job.preset, data.pd, directory);
	if (err != OK) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("Could not generate sparse pck metadata!"));
		return err;
	}
	EditorExportPlatformAndroid::store_in_apk(&data, "assets/assets.sparsepck", directory, STORED);
	return OK;
}

Error AndroidTemplateExport::align_and_sign() {
	// The package is aligned before it is signed, because a change after signing breaks the signature.
	if (job.cancelled_at(TTR("Aligning APK..."), job.sign ? 103 : 105)) {
		return ERR_SKIP;
	}
	if (android_align_apk(unaligned_path, job.path) != OK) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), TTR("Could not unzip temporary unaligned APK."));
		return ERR_FILE_NOT_FOUND;
	}
	if (!job.sign) {
		return OK;
	}
	// A message comes from the signing code itself.
	return platform.sign_apk(job.preset, job.debug, job.path, *job.progress);
}

Error AndroidTemplateExport::run() {
	RETURN_IF_ERROR(find_template());
	if (job.cancelled_at(TTR("Creating APK..."), 0)) {
		return ERR_SKIP;
	}
	RETURN_IF_ERROR(open_files());

	missing_abis = job.abis;
	copy_template_entries();
	write_deferred_icon_xml();
	if (!missing_abis.is_empty()) {
		platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Missing libraries in the export template for the selected architectures: %s. Please build a template with all required libraries, or uncheck the missing architectures in the export preset."), EditorExportPlatformAndroid::join_abis(missing_abis, ", ", false)));
		return ERR_FILE_NOT_FOUND;
	}

	if (job.cancelled_at(TTR("Adding files..."), 1)) {
		return ERR_SKIP;
	}
	RETURN_IF_ERROR(add_project_files());
	// Command line flags stay uncompressed, as the gain is small and the startup could slow down.
	android_zip_write(unaligned_zip, "assets/_cl_", job.command_line, STORED);
	zipClose(unaligned_zip, nullptr);
	unaligned_zip = nullptr;
	unzClose(template_zip);
	template_zip = nullptr;
	return align_and_sign();
}

Error EditorExportPlatformAndroid::_export_template_apk(ExportJob &io_job) {
	return AndroidTemplateExport(*this, io_job).run();
}
