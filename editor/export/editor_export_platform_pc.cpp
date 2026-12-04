/**************************************************************************/
/*  editor_export_platform_pc.cpp                                         */

#include "editor_export_platform_pc.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/zip_io.h"
#include "core/os/os.h"
#include "core/os/shared_object.h"
#include "scene/resources/image_texture.h" // IWYU pragma: keep. Misdetection of `logo`.

void EditorExportPlatformPC::get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const {
	if (in_preset->get("texture_format/s3tc_bptc")) {
		out_features->push_back("s3tc");
		out_features->push_back("bptc");
	}
	if (in_preset->get("texture_format/etc2_astc")) {
		out_features->push_back("etc2");
		out_features->push_back("astc");
	}
	if (!in_preset->is_dedicated_server() && in_preset->get("shader_baker/enabled")) {
		// Don't use the shader baker if exporting as a dedicated server, as no rendering is performed.
		out_features->push_back("shader_baker");
	}
	// PC platforms only have one architecture per export, since
	// we export a single executable instead of a bundle.
	out_features->push_back(in_preset->get("binary_format/architecture"));
}

void EditorExportPlatformPC::get_export_options(List<ExportOption> *out_options) const {
	String ext_filter = (get_os_name() == "Windows") ? "*.exe" : "";
	out_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "custom_template/debug", PROPERTY_HINT_GLOBAL_FILE, ext_filter), ""));
	out_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "custom_template/release", PROPERTY_HINT_GLOBAL_FILE, ext_filter), ""));

	out_options->push_back(ExportOption(PropertyInfo(Variant::INT, "debug/export_console_wrapper", PROPERTY_HINT_ENUM, "No,Debug Only,Debug and Release"), 1));
	out_options->push_back(ExportOption(PropertyInfo(Variant::INT, "debug/export_debug_symbols", PROPERTY_HINT_ENUM, "No,Debug Only,Debug and Release"), 1));

	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "binary_format/embed_pck"), false));

	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "texture_format/s3tc_bptc"), true));
	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "texture_format/etc2_astc"), false));

	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "shader_baker/enabled"), false));
}

String EditorExportPlatformPC::get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const {
	if (in_name_arg == "shader_baker/enabled" && bool(in_preset->get("shader_baker/enabled"))) {
		String export_renderer = GET_PROJECT_SETTING("rendering/renderer/rendering_method");
		if (OS::get_singleton()->get_current_rendering_method() == "gl_compatibility") {
			return TTR("\"Shader Baker\" is not supported when using the Compatibility renderer.");
		} else if (OS::get_singleton()->get_current_rendering_method() != export_renderer) {
			return vformat(TTR("The editor is currently using a different renderer than what the target platform will use. \"Shader Baker\" won't be able to include core shaders. Switch to the \"%s\" renderer temporarily to fix this."), export_renderer);
		}
	}

	return String();
}

String EditorExportPlatformPC::get_name() const {
	return name;
}

String EditorExportPlatformPC::get_os_name() const {
	return os_name;
}

Ref<Texture2D> EditorExportPlatformPC::get_logo() const {
	return logo;
}

bool EditorExportPlatformPC::has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug) const {
	String err;
	bool valid = false;

	// Look for export templates (first official, and if defined custom templates).
	String arch = in_preset->get("binary_format/architecture");
	bool dvalid = exists_export_template(get_template_file_name("debug", arch), &err);
	bool rvalid = exists_export_template(get_template_file_name("release", arch), &err);

	if (in_preset->get("custom_template/debug") != "") {
		dvalid = FileAccess::exists(in_preset->get("custom_template/debug"));
		if (!dvalid) {
			err += TTR("Custom debug template not found.") + "\n";
		}
	}
	if (in_preset->get("custom_template/release") != "") {
		rvalid = FileAccess::exists(in_preset->get("custom_template/release"));
		if (!rvalid) {
			err += TTR("Custom release template not found.") + "\n";
		}
	}

	valid = dvalid || rvalid;
	out_missing_templates = !valid;

	bool uses_s3tc_bptc = in_preset->get("texture_format/s3tc_bptc");
	bool uses_etc2_astc = in_preset->get("texture_format/etc2_astc");

	if (!uses_s3tc_bptc && !uses_etc2_astc) {
		valid = false;
		err += TTR("A texture format must be selected to export the project. Please select at least one texture format.");
	}

	if (!err.is_empty()) {
		out_error_arg = err;
	}
	return valid;
}

bool EditorExportPlatformPC::has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const {
	return true;
}

Error EditorExportPlatformPC::export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_notify) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg, in_notify);

	Error err = prepare_template(in_preset, in_debug, in_path, in_flags_arg);
	if (err == OK) {
		err = modify_template(in_preset, in_debug, in_path, in_flags_arg);
	}
	if (err == OK) {
		err = export_project_data(in_preset, in_debug, in_path, in_flags_arg);
	}

	return err;
}

Error EditorExportPlatformPC::_unzip_debugsymbols(Ref<DirAccess> &in_da, const String &in_path, const String &in_symbols_path, const String &in_zip_path) {
	PackedByteArray extracted_data;
	{
		Ref<FileAccess> zip_access;
		zlib_filefunc_def io = zipio_create_io(&zip_access);
		unzFile uzf = unzOpen2(in_zip_path.utf8().get_data(), &io);
		if (!uzf) {
			add_message(EXPORT_MESSAGE_WARNING, TTR("Prepare Templates"), vformat(TTR("Could not find debug symbols to export: \"%s\"."), in_zip_path));
			return ERR_FILE_NOT_FOUND;
		}

		int err = UNZ_OK;

		// Locate and open the file.
		err = orblit_unzip_locate_file(uzf, in_symbols_path, true);
		if (err != UNZ_OK) {
			unzClose(uzf);
			add_message(EXPORT_MESSAGE_WARNING, TTR("Prepare Templates"), vformat(TTR("Could not find debug symbols to export: \"%s\" \"%s\"."), in_symbols_path, in_zip_path));
			return ERR_FILE_NOT_FOUND;
		}

		err = unzOpenCurrentFile(uzf);
		if (err != UNZ_OK) {
			unzClose(uzf);
			add_message(EXPORT_MESSAGE_WARNING, TTR("Prepare Templates"), vformat(TTR("Could not open debug symbols to export: \"%s\" \"%s\"."), in_symbols_path, in_zip_path));
			return ERR_FILE_CANT_OPEN;
		}

		// Read the file info.
		unz_file_info info;
		err = unzGetCurrentFileInfo(uzf, &info, nullptr, 0, nullptr, 0, nullptr, 0);
		if (err != UNZ_OK) {
			unzCloseCurrentFile(uzf);
			unzClose(uzf);
			add_message(EXPORT_MESSAGE_WARNING, TTR("Prepare Templates"), vformat(TTR("Could not open debug symbols to export: \"%s\" \"%s\"."), in_symbols_path, in_zip_path));
			return ERR_FILE_CANT_OPEN;
		}

		// Read the file data.
		extracted_data.resize(info.uncompressed_size);
		uint8_t *buffer = extracted_data.ptrw();
		int to_read = extracted_data.size();
		while (to_read > 0) {
			int bytes_read_current = unzReadCurrentFile(uzf, buffer, to_read);
			if (bytes_read_current < 0 || (bytes_read_current == UNZ_EOF && to_read != 0)) {
				unzCloseCurrentFile(uzf);
				unzClose(uzf);
				add_message(EXPORT_MESSAGE_WARNING, TTR("Prepare Templates"), vformat(TTR("Could not open debug symbols to export: \"%s\" \"%s\"."), in_symbols_path, in_zip_path));
				return ERR_FILE_CANT_READ;
			}
			buffer += bytes_read_current;
			to_read -= bytes_read_current;
		}

		// Verify the data and return.
		err = unzCloseCurrentFile(uzf);
		if (err != UNZ_OK) {
			unzClose(uzf);
			add_message(EXPORT_MESSAGE_WARNING, TTR("Prepare Templates"), vformat(TTR("Could not open debug symbols to export: \"%s\" \"%s\"."), in_symbols_path, in_zip_path));
			return ERR_FILE_CANT_READ;
		}
		unzClose(uzf);
	}

	// Prepare target file.
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::WRITE);
	if (f.is_null()) {
		add_message(EXPORT_MESSAGE_WARNING, TTR("Prepare Templates"), vformat(TTR("Failed to copy file \"%s\"."), in_path));
		return ERR_CANT_CREATE;
	}
	f->store_buffer(extracted_data);

	return OK;
}

bool EditorExportPlatformPC::_copy_debugsymbols(Ref<DirAccess> &in_da, const String &in_path, const String &in_symbols_path, Error &out_err) {
	out_err = OK;

	// TODO: Consider other zip files as needed for official templates.

	if (FileAccess::exists(in_symbols_path)) {
		out_err = in_da->copy(in_symbols_path, in_path + ".debugsymbols");
	} else if (FileAccess::exists(in_symbols_path + ".zip")) {
		out_err = _unzip_debugsymbols(in_da, in_path + ".debugsymbols", in_symbols_path.get_file(), in_symbols_path + ".zip");
	} else {
		return false;
	}
	if (out_err == OK) {
		out_err = fixup_debug_symbol_link(in_path, in_path.get_file() + ".debugsymbols");
	}

	return out_err == OK;
}

Error EditorExportPlatformPC::prepare_template(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	if (!DirAccess::exists(in_path.get_base_dir())) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Template"), TTR("The given export path doesn't exist."));
		return ERR_FILE_BAD_PATH;
	}

	String custom_debug = in_preset->get("custom_template/debug");
	String custom_release = in_preset->get("custom_template/release");

	String template_path = in_debug ? custom_debug : custom_release;

	template_path = template_path.strip_edges();

	if (template_path.is_empty()) {
		template_path = find_export_template(get_template_file_name(in_debug ? "debug" : "release", in_preset->get("binary_format/architecture")));
	}

	if (!template_path.is_empty() && !FileAccess::exists(template_path)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Template"), vformat(TTR("Template file not found: \"%s\"."), template_path));
		return ERR_FILE_NOT_FOUND;
	}

	// Matching the extensions in platform/windows/console_wrapper_windows.cpp
	static const char *const wrapper_extensions[] = {
		".console.exe",
		"_console.exe",
		" console.exe",
		"console.exe",
		nullptr,
	};

	int con_wrapper_mode = in_preset->get("debug/export_console_wrapper");
	bool copy_wrapper = (con_wrapper_mode == 1 && in_debug) || (con_wrapper_mode == 2);

	int debug_symbols_mode = in_preset->get("debug/export_debug_symbols");
	bool copy_debug_symbols = (debug_symbols_mode == 1 && in_debug) || (debug_symbols_mode == 2);

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	da->make_dir_recursive(in_path.get_base_dir());
	Error err = da->copy(template_path, in_path, get_chmod_flags());
	if (err == OK && copy_wrapper) {
		for (int i = 0; wrapper_extensions[i]; ++i) {
			const String wrapper_path = template_path.get_basename() + wrapper_extensions[i];
			if (FileAccess::exists(wrapper_path)) {
				err = da->copy(wrapper_path, in_path.get_basename() + ".console.exe", get_chmod_flags());
				break;
			}
		}
	}
	if (err == OK && copy_debug_symbols) {
		// We don't copy symbols for the wrapper as they are trivial.
		_copy_debugsymbols(da, in_path, template_path + ".debugsymbols", err);
	}
	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Template"), TTR("Failed to copy export template."));
		return err;
	}

	return err;
}

Error EditorExportPlatformPC::export_project_data(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	String pck_path;
	if (in_preset->get("binary_format/embed_pck")) {
		pck_path = in_path;
	} else {
		pck_path = in_path.get_basename() + ".opack";
	}

	Vector<SharedObject> so_files;

	int64_t embedded_pos;
	int64_t embedded_size;
	Error err = save_pack(in_preset, in_debug, pck_path, &so_files, nullptr, nullptr, in_preset->get("binary_format/embed_pck"), &embedded_pos, &embedded_size);
	if (err == OK && in_preset->get("binary_format/embed_pck")) {
		if (embedded_size >= 0x100000000 && String(in_preset->get("binary_format/architecture")).contains("32")) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("PCK Embedding"), TTR("On 32-bit exports the embedded PCK cannot be bigger than 4 GiB."));
			return ERR_INVALID_PARAMETER;
		}

		err = fixup_embedded_pck(in_path, embedded_pos, embedded_size);
	}

	if (err == OK && !so_files.is_empty()) {
		// If shared object files, copy them.
		Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
		for (int i = 0; i < so_files.size() && err == OK; i++) {
			String src_path = ProjectSettings::get_singleton()->globalize_path(so_files[i].path);
			String target_path;
			if (so_files[i].target.is_empty()) {
				target_path = in_path.get_base_dir();
			} else {
				target_path = in_path.get_base_dir().path_join(so_files[i].target);
				da->make_dir_recursive(target_path);
			}
			target_path = target_path.path_join(src_path.get_file());

			if (da->dir_exists(src_path)) {
				err = da->make_dir_recursive(target_path);
				if (err == OK) {
					err = da->copy_dir(src_path, target_path, -1, true);
					if (err != OK) {
						add_message(EXPORT_MESSAGE_ERROR, TTR("NativeExtension"), vformat(TTR("Failed to copy shared object \"%s\"."), src_path));
					}
				}
			} else {
				err = da->copy(src_path, target_path);
				if (err != OK) {
					add_message(EXPORT_MESSAGE_ERROR, TTR("NativeExtension"), vformat(TTR("Failed to copy shared object \"%s\"."), src_path));
				}
				if (err == OK) {
					err = sign_shared_object(in_preset, in_debug, target_path);
				}
			}
		}
	}

	return err;
}

Error EditorExportPlatformPC::sign_shared_object(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path) {
	return OK;
}

void EditorExportPlatformPC::set_name(const String &in_name_arg) {
	name = in_name_arg;
}

void EditorExportPlatformPC::set_os_name(const String &in_name_arg) {
	os_name = in_name_arg;
}

void EditorExportPlatformPC::set_logo(const Ref<Texture2D> &in_logo) {
	logo = in_logo;
}

void EditorExportPlatformPC::get_platform_features(List<String> *out_features) const {
	out_features->push_back("pc"); // Identify PC platforms as such.
}

void EditorExportPlatformPC::resolve_platform_feature_priorities(const Ref<EditorExportPreset> &in_preset, HashSet<String> &in_features) {
}

int EditorExportPlatformPC::get_chmod_flags() const {
	return chmod_flags;
}

void EditorExportPlatformPC::set_chmod_flags(int in_flags_arg) {
	chmod_flags = in_flags_arg;
}
