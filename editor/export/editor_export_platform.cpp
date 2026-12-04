/**************************************************************************/
/*  editor_export_platform.cpp                                            */

#include "editor_export_platform.h"

#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/io/delta_encoding.h"
#include "core/io/dir_access.h"
#include "core/io/file_access_encrypted.h"
#include "core/io/file_access_pack.h" // PACK_HEADER_MAGIC, PACK_FORMAT_VERSION
#include "core/io/image.h"
#include "core/io/image_loader.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/io/resource_uid.h"
#include "core/io/zip_io.h"
#include "core/math/random_pcg.h"
#include "core/native_extension/native_extension.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/os/shared_object.h"
#include "core/string/translation.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/editor_export.h"
#include "editor/export/editor_export_plugin.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_paths.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/prefab.h"
#include "scene/resources/texture.h"
#include "scene/stage/entity.h"
#include "scene/ui/rich_text_label.h"

class EditorExportSaveProxy {
	HashSet<String> saved_paths;
	EditorExportPlatform::SaveFileFunction save_func;
	bool tracking_saves = false;

public:
	bool has_saved(const String &in_path) const { return saved_paths.has(in_path); }

	Error save_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const EditorExportPlatform::SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
		if (tracking_saves) {
			saved_paths.insert(in_info.path.simplify_path().trim_prefix("res://"));
		}

		return save_func(in_preset, in_userdata, in_info, in_data_arg);
	}

	EditorExportSaveProxy(EditorExportPlatform::SaveFileFunction in_save_func, bool in_track_saves) :
			save_func(in_save_func), tracking_saves(in_track_saves) {}
};

static int _get_pad(int in_alignment, int in_n) {
	int rest = in_n % in_alignment;
	int pad = 0;
	if (rest > 0) {
		pad = in_alignment - rest;
	};

	return pad;
}

static constexpr int PCK_PADDING = 16;

Ref<Image> EditorExportPlatform::_load_icon_or_splash_image(const String &in_path, Error *out_error_arg) const {
	Ref<Image> image;

	if (!in_path.is_empty() && ResourceLoader::exists(in_path) && !ResourceLoader::get_resource_type(in_path).is_empty()) {
		Ref<Texture2D> texture = ResourceLoader::load(in_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE, out_error_arg);
		if (texture.is_valid()) {
			image = texture->get_image();
			if (image.is_valid() && image->is_compressed()) {
				image->decompress();
			}
		}
	}
	if (image.is_null()) {
		image.instantiate();
		Error err = ImageLoader::load_image(in_path, image);
		if (out_error_arg) {
			*out_error_arg = err;
		}
	}
	return image;
}

bool EditorExportPlatform::fill_log_messages(RichTextLabel *in_log, Error in_err) {
	bool has_messages = false;

	int msg_count = get_message_count();

	in_log->add_text(TTR("Project export for platform:") + " ");
	in_log->add_image(get_logo(), 16 * EDSCALE, 16 * EDSCALE, Color(1.0, 1.0, 1.0), INLINE_ALIGNMENT_CENTER);
	in_log->add_text(" ");
	in_log->add_text(get_name());
	in_log->add_text(" - ");
	if (in_err == OK && get_worst_message_type() < EditorExportPlatform::EXPORT_MESSAGE_ERROR) {
		if (get_worst_message_type() >= EditorExportPlatform::EXPORT_MESSAGE_WARNING) {
			in_log->add_image(in_log->get_editor_theme_icon(CACHED_NAME("StatusWarning")), 16 * EDSCALE, 16 * EDSCALE, Color(1.0, 1.0, 1.0), INLINE_ALIGNMENT_CENTER);
			in_log->add_text(" ");
			in_log->add_text(TTR("Completed with warnings."));
			has_messages = true;
		} else {
			in_log->add_image(in_log->get_editor_theme_icon(CACHED_NAME("StatusSuccess")), 16 * EDSCALE, 16 * EDSCALE, Color(1.0, 1.0, 1.0), INLINE_ALIGNMENT_CENTER);
			in_log->add_text(" ");
			in_log->add_text(TTR("Completed successfully."));
			if (msg_count > 0) {
				has_messages = true;
			}
		}
	} else {
		in_log->add_image(in_log->get_editor_theme_icon(CACHED_NAME("StatusError")), 16 * EDSCALE, 16 * EDSCALE, Color(1.0, 1.0, 1.0), INLINE_ALIGNMENT_CENTER);
		in_log->add_text(" ");
		in_log->add_text(TTR("Failed."));
		has_messages = true;
	}
	in_log->add_newline();

	if (msg_count > 0) {
		in_log->push_table(2);
		in_log->set_table_column_expand(0, false);
		in_log->set_table_column_expand(1, true);
		for (int m = 0; m < msg_count; m++) {
			EditorExportPlatform::ExportMessage msg = get_message(m);
			Color color = in_log->get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
			Ref<Texture> icon;

			switch (msg.msg_type) {
				case EditorExportPlatform::EXPORT_MESSAGE_INFO: {
					color = in_log->get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor)) * Color(1, 1, 1, 0.6);
				} break;
				case EditorExportPlatform::EXPORT_MESSAGE_WARNING: {
					icon = in_log->get_editor_theme_icon(CACHED_NAME("Warning"));
					color = in_log->get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor));
				} break;
				case EditorExportPlatform::EXPORT_MESSAGE_ERROR: {
					icon = in_log->get_editor_theme_icon(CACHED_NAME("Error"));
					color = in_log->get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
				} break;
				default:
					break;
			}

			in_log->push_cell();
			in_log->add_text("\t");
			if (icon.is_valid()) {
				in_log->add_image(icon);
			}
			in_log->pop();

			in_log->push_cell();
			in_log->push_color(color);
			in_log->add_text(vformat("[%s]: %s", msg.category, msg.text));
			in_log->pop();
			in_log->pop();
		}
		in_log->pop();
		in_log->add_newline();
	} else if (in_err != OK) {
		// We failed but don't show any user-facing messages. This is bad and should not
		// be allowed, but just in case this happens, let's give the user something at least.
		in_log->push_table(2);
		in_log->set_table_column_expand(0, false);
		in_log->set_table_column_expand(1, true);

		{
			Color color = in_log->get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
			Ref<Texture> icon = in_log->get_editor_theme_icon(CACHED_NAME("Error"));

			in_log->push_cell();
			in_log->add_text("\t");
			if (icon.is_valid()) {
				in_log->add_image(icon);
			}
			in_log->pop();

			in_log->push_cell();
			in_log->push_color(color);
			in_log->add_text(vformat("[%s]: %s", TTR("Unknown Error"), vformat(TTR("Export failed with error code %d."), in_err)));
			in_log->pop();
			in_log->pop();
		}

		in_log->pop();
		in_log->add_newline();
	}

	in_log->add_newline();

	return has_messages;
}

Error EditorExportPlatform::_extract_android_assets(const String &in_bundle_path, String &out_pck_path, String &out_temp_dir) {
	Error err = OK;

	Ref<FileAccess> io_fa;
	zlib_filefunc_def io = zipio_create_io(&io_fa);
	unzFile zip_file = unzOpen2(in_bundle_path.utf8().get_data(), &io);
	if (!zip_file) {
		return ERR_FILE_CANT_OPEN;
	}

	const char *pck_name = "assets.sparsepck";
	String pck_base_dir;

	int ret = unzGoToFirstFile(zip_file);
	while (ret == UNZ_OK) {
		unz_file_info64 file_info = {};
		char file_name_buf[16384];
		ret = unzGetCurrentFileInfo64(zip_file, &file_info, file_name_buf, sizeof(file_name_buf), nullptr, 0, nullptr, 0);
		if (ret != UNZ_OK) {
			break;
		}

		String file_name = String::utf8(file_name_buf);
		if (file_name.ends_with(pck_name)) {
			pck_base_dir = file_name.trim_suffix(pck_name);
			break;
		}

		ret = unzGoToNextFile(zip_file);
	}

	if (ret != UNZ_OK || pck_base_dir.is_empty()) {
		unzClose(zip_file);
		return ERR_FILE_UNRECOGNIZED;
	}

	Ref<DirAccess> temp_dir = DirAccess::create_temp("export_patch_base", true, &err);
	if (err != OK) {
		unzClose(zip_file);
		return err;
	}

	String temp_dir_path = temp_dir->get_current_dir();

	ret = unzGoToFirstFile(zip_file);
	while (ret == UNZ_OK) {
		unz_file_info64 zip_file_info = {};
		char file_name_buf[16384];
		if (unzGetCurrentFileInfo64(zip_file, &zip_file_info, file_name_buf, sizeof(file_name_buf), nullptr, 0, nullptr, 0) != UNZ_OK) {
			err = ERR_FILE_CORRUPT;
			break;
		}

		String file_name = String::utf8(file_name_buf);
		if (!file_name.begins_with(pck_base_dir)) {
			ret = unzGoToNextFile(zip_file);
			continue;
		}

		String file_path_relative = file_name.trim_prefix(pck_base_dir).simplify_path();
		if (file_path_relative.is_empty()) {
			ret = unzGoToNextFile(zip_file);
			continue;
		}

		String file_output_path = temp_dir_path.path_join(file_path_relative);
		err = DirAccess::make_dir_recursive_absolute(file_output_path.get_base_dir());
		if (err != OK) {
			break;
		}

		if (unzOpenCurrentFile(zip_file) != UNZ_OK) {
			err = ERR_FILE_CANT_OPEN;
			break;
		}

		LocalVector<uint8_t> uncomp_data;
		uncomp_data.resize(zip_file_info.uncompressed_size);
		int read_bytes = unzReadCurrentFile(zip_file, uncomp_data.ptr(), uncomp_data.size());
		unzCloseCurrentFile(zip_file);

		if (read_bytes < 0 || read_bytes != (int)uncomp_data.size()) {
			err = ERR_FILE_CANT_READ;
			break;
		}

		Ref<FileAccess> temp_file = FileAccess::open(file_output_path, FileAccess::WRITE, &err);
		if (err != OK) {
			break;
		}

		if (!temp_file->store_buffer(uncomp_data.ptr(), uncomp_data.size())) {
			err = ERR_FILE_CANT_WRITE;
			break;
		}

		ret = unzGoToNextFile(zip_file);
	}

	unzClose(zip_file);

	out_pck_path = temp_dir_path.path_join(pck_name);
	out_temp_dir = temp_dir_path;

	return err;
}

Error EditorExportPlatform::_load_patches(const Ref<EditorExportPreset> &in_preset, const Vector<String> &in_patches) {
	if (!in_patches.is_empty()) {
		for (const String &path : in_patches) {
			String pck_path = path;

			if (path.ends_with(".apk") || path.ends_with(".aab")) {
				String temp_dir;
				Error err = _extract_android_assets(path, pck_path, temp_dir);
				if (err != OK) {
					_unload_patches();
					add_message(EXPORT_MESSAGE_ERROR, TTR("Patch Creation"), vformat(TTR("Could not extract assets from Android bundle \"%s\", due to error \"%s\"."), path, error_names[err]));
					return err;
				}

				patch_temp_dirs.push_back(temp_dir);
			}

			Error err = PackedData::get_singleton()->add_pack(pck_path, true, 0, in_preset->resolve_script_encryption_key());
			if (err != OK) {
				_unload_patches();
				add_message(EXPORT_MESSAGE_ERROR, TTR("Patch Creation"), vformat(TTR("Could not load patch pack with path \"%s\"."), pck_path));
				return err;
			}
		}
	}

	return OK;
}

void EditorExportPlatform::_unload_patches() {
	PackedData::get_singleton()->clear();

	for (const String &temp_dir : patch_temp_dirs) {
		Ref<DirAccess> temp_dir_da = DirAccess::open(temp_dir);
		if (temp_dir_da.is_valid()) {
			temp_dir_da->erase_contents_recursive();
			temp_dir_da->remove(temp_dir);
		}
	}

	patch_temp_dirs.clear();
}

Error EditorExportPlatform::_encrypt_and_store_data(Ref<FileAccess> in_fd, const Ref<EditorExportPreset> &in_preset, const String &in_path, const Vector<uint8_t> &in_data_arg, bool &out_encrypt) {
	out_encrypt = false;

	if (in_preset->get_enc_pck()) {
		for (const String &filter : in_preset->get_enc_in_filters()) {
			if (in_path.matchn(filter) || in_path.trim_prefix("res://").matchn(filter)) {
				out_encrypt = true;
				break;
			}
		}

		for (const String &filter : in_preset->get_enc_ex_filters()) {
			if (in_path.matchn(filter) || in_path.trim_prefix("res://").matchn(filter)) {
				out_encrypt = false;
				break;
			}
		}
	}

	Ref<FileAccessEncrypted> fae;
	Ref<FileAccess> ftmp = in_fd;
	if (out_encrypt) {
		Vector<uint8_t> key = in_preset->resolve_script_encryption_key();
		Vector<uint8_t> iv;
		uint64_t seed = in_preset->get_seed();
		if (seed != 0) {
			const uint8_t *ptr = in_data_arg.ptr();
			int64_t len = in_data_arg.size();
			for (int64_t i = 0; i < len; i++) {
				seed = ((seed << 5) + seed) ^ ptr[i];
			}

			RandomPCG rng = RandomPCG(seed);
			iv.resize(16);
			for (int i = 0; i < 16; i++) {
				iv.write[i] = rng.rand() % 256;
			}
		}

		fae.instantiate();
		RETURN_VALUE_IF(fae.is_null(), ERR_FILE_CANT_OPEN);

		Error err = fae->open_and_parse(ftmp, key, FileAccessEncrypted::MODE_WRITE_AES256, false, iv);
		RETURN_VALUE_IF(err != OK, ERR_FILE_CANT_OPEN);
		ftmp = fae;
	}

	// Store file content.
	ftmp->store_buffer(in_data_arg.ptr(), in_data_arg.size());

	if (fae.is_valid()) {
		ftmp.unref();
		fae.unref();
	}
	return OK;
}

Error EditorExportPlatform::_save_pack_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	RETURN_VALUE_IF_MSG(in_info.file_count < 1, ERR_PARAMETER_RANGE_ERROR, "Must select at least one file to export.");

	PackData *pd = (PackData *)in_userdata;

	const String simplified_path = simplify_path(in_info.path);

	Ref<FileAccess> ftmp;
	if (pd->use_sparse_pck) {
		ftmp = FileAccess::open(pd->path.get_base_dir().path_join(simplified_path.trim_prefix("res://")), FileAccess::WRITE);
	} else {
		ftmp = pd->f;
	}

	SavedData sd;
	sd.path_utf8 = simplified_path.trim_prefix("res://").utf8();
	sd.ofs = (pd->use_sparse_pck) ? 0 : pd->f->get_position();
	sd.size = in_data_arg.size();
	sd.delta = in_info.delta;
	RETURN_IF_ERROR(_encrypt_and_store_data(ftmp, in_preset, simplified_path, in_data_arg, sd.encrypted));
	if (!pd->use_sparse_pck) {
		RETURN_VALUE_IF(pd->f->get_position() - sd.ofs < (uint64_t)in_data_arg.size(), ERR_FILE_CANT_WRITE);
	}

	if (!pd->use_sparse_pck) {
		int pad = _get_pad(PCK_PADDING, pd->f->get_position());
		for (int i = 0; i < pad; i++) {
			pd->f->store_8(0);
		}
	}

	// Store MD5 of original file.
	{
		unsigned char hash[16];
		CryptoCore::md5(in_data_arg.ptr(), in_data_arg.size(), hash);
		sd.md5.resize(16);
		for (int i = 0; i < 16; i++) {
			sd.md5.write[i] = hash[i];
		}
	}

	pd->file_ofs.push_back(sd);

	// TRANSLATORS: This is an editor progress label describing the storing of a file.
	if (pd->ep->step(vformat(TTR("Storing File: %s"), in_info.path), 2 + in_info.file_index * 100 / in_info.file_count, false)) {
		return ERR_SKIP;
	}

	return OK;
}

Error EditorExportPlatform::_save_pack_patch_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	Ref<FileAccess> old_file = PackedData::get_singleton()->try_open_path(in_info.path, in_preset->resolve_script_encryption_key());
	if (old_file.is_null()) {
		return _save_pack_file(in_preset, in_userdata, in_info, in_data_arg);
	}

	Vector<uint8_t> old_data = old_file->get_buffer(old_file->get_length());

	// We can't rely on the MD5 as stored in the PCKs, since delta patches could have made it stale.
	if (in_data_arg == old_data) {
		return OK; // Do nothing if the file hasn't changed.
	}

	if (!in_preset->is_patch_delta_encoding_enabled()) {
		return _save_pack_file(in_preset, in_userdata, in_info, in_data_arg);
	}

	bool delta = false;

	for (const String &filter : in_preset->get_patch_delta_include_filter().split(",", false)) {
		String filter_stripped = filter.strip_edges();
		if (in_info.path.matchn(filter_stripped) || in_info.path.trim_prefix("res://").matchn(filter_stripped)) {
			delta = true;
			break;
		}
	}

	for (const String &filter : in_preset->get_patch_delta_exclude_filter().split(",", false)) {
		String filter_stripped = filter.strip_edges();
		if (in_info.path.matchn(filter_stripped) || in_info.path.trim_prefix("res://").matchn(filter_stripped)) {
			delta = false;
			break;
		}
	}

	Vector<uint8_t> patch_data = in_data_arg;

	if (delta) {
		RETURN_IF_ERROR(DeltaEncoding::encode_delta(old_data, in_data_arg, patch_data, in_preset->get_patch_delta_zstd_level()));

		int64_t reduction_bytes = MAX(0, in_data_arg.size() - patch_data.size());
		double reduction_ratio = reduction_bytes / (double)in_data_arg.size();

		if (reduction_ratio >= in_preset->get_patch_delta_min_reduction()) {
			print_verbose(vformat("Used delta encoding for patch of \"%s\", resulting in a patch of %d bytes, which reduced the size by %.1f%% (%d bytes) compared to the actual file.", in_info.path, patch_data.size(), reduction_ratio * 100, reduction_bytes));
		} else {
			print_verbose(vformat("Skipped delta encoding for patch of \"%s\", as it resulted in a patch of %d bytes, which only reduced the size by %.1f%% (%d bytes) compared to the actual file.", in_info.path, patch_data.size(), reduction_ratio * 100, reduction_bytes));
			patch_data = in_data_arg;
			delta = false;
		}
	} else {
		print_verbose(vformat("Skipped delta encoding for patch of \"%s\", due to include/exclude filters.", in_info.path));
	}

	SaveFileInfo new_file_info = in_info;
	new_file_info.delta = delta;

	return _save_pack_file(in_preset, in_userdata, new_file_info, patch_data);
}

Error EditorExportPlatform::_save_zip_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	RETURN_VALUE_IF_MSG(in_info.file_count < 1, ERR_PARAMETER_RANGE_ERROR, "Must select at least one file to export.");

	const String path = simplify_path(in_info.path).trim_prefix("res://");

	ZipData *zd = (ZipData *)in_userdata;

	zipFile zip = (zipFile)zd->zip;

	zipOpenNewFileInZip(zip,
			path.utf8().get_data(),
			nullptr,
			nullptr,
			0,
			nullptr,
			0,
			nullptr,
			Z_DEFLATED,
			Z_DEFAULT_COMPRESSION);

	zipWriteInFileInZip(zip, in_data_arg.ptr(), in_data_arg.size());
	zipCloseFileInZip(zip);

	zd->file_count += 1;

	if (zd->ep->step(TTR("Storing File:") + " " + in_info.path, 2 + in_info.file_index * 100 / in_info.file_count, false)) {
		return ERR_SKIP;
	}

	return OK;
}

Error EditorExportPlatform::_save_zip_patch_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	Ref<FileAccess> old_file = PackedData::get_singleton()->try_open_path(in_info.path);
	if (old_file.is_valid()) {
		Vector<uint8_t> old_data = old_file->get_buffer(old_file->get_length());

		// We can't rely on the MD5 as stored in the PCKs, since delta patches could have made it stale.
		if (in_data_arg == old_data) {
			return OK; // Do nothing if the file hasn't changed.
		}
	}

	return _save_zip_file(in_preset, in_userdata, in_info, in_data_arg);
}

Ref<Texture2D> EditorExportPlatform::get_option_icon(int in_index) const {
	Ref<Theme> theme = EditorNode::get_singleton()->get_editor_theme();
	RETURN_VALUE_IF(theme.is_null(), Ref<Texture2D>());
	return theme->get_icon(CACHED_NAME("Play"), EditorStringName(EditorIcons));
}

String EditorExportPlatform::find_export_template(const String &template_file_name, String *err) const {
	String current_version = ORBLIT_VERSION_FULL_CONFIG;
	String template_path = EditorPaths::get_singleton()->get_export_templates_dir().path_join(current_version).path_join(template_file_name);

	if (FileAccess::exists(template_path)) {
		return template_path;
	}

	// Not found
	if (err) {
		*err += TTR("No export template found at the expected path:") + "\n" + template_path + "\n";
	}
	return String();
}

bool EditorExportPlatform::exists_export_template(const String &template_file_name, String *err) const {
	return find_export_template(template_file_name, err) != "";
}

Ref<EditorExportPreset> EditorExportPlatform::create_preset() {
	Ref<EditorExportPreset> preset;
	preset.instantiate();
	preset->platform = Ref<EditorExportPlatform>(this);

	List<ExportOption> options;
	get_export_options(&options);

	Vector<Ref<EditorExportPlugin>> export_plugins = EditorExport::get_singleton()->get_export_plugins();
	for (int i = 0; i < export_plugins.size(); i++) {
		export_plugins.write[i]->_get_export_options(Ref<EditorExportPlatform>(this), &options);
	}

	for (const ExportOption &E : options) {
		StringName option_name = E.option.name;
		preset->properties[option_name] = E.option;
		preset->values[option_name] = E.default_value;
		preset->update_visibility[option_name] = E.update_visibility;
	}

	return preset;
}

void EditorExportPlatform::_export_find_resources(EditorFileSystemDirectory *in_dir_arg, HashSet<String> &in_paths) {
	for (int i = 0; i < in_dir_arg->get_subdir_count(); i++) {
		_export_find_resources(in_dir_arg->get_subdir(i), in_paths);
	}

	for (int i = 0; i < in_dir_arg->get_file_count(); i++) {
		if (in_dir_arg->get_file_type(i) == "TextFile") {
			continue;
		}
		in_paths.insert(in_dir_arg->get_file_path(i));
	}
}

void EditorExportPlatform::_export_find_customized_resources(const Ref<EditorExportPreset> &in_preset, EditorFileSystemDirectory *in_dir_arg, EditorExportPreset::FileExportMode in_mode, HashSet<String> &in_paths) {
	for (int i = 0; i < in_dir_arg->get_subdir_count(); i++) {
		EditorFileSystemDirectory *subdir = in_dir_arg->get_subdir(i);
		_export_find_customized_resources(in_preset, subdir, in_preset->get_file_export_mode(subdir->get_path(), in_mode), in_paths);
	}

	for (int i = 0; i < in_dir_arg->get_file_count(); i++) {
		if (in_dir_arg->get_file_type(i) == "TextFile") {
			continue;
		}
		String path = in_dir_arg->get_file_path(i);
		EditorExportPreset::FileExportMode file_mode = in_preset->get_file_export_mode(path, in_mode);
		if (file_mode != EditorExportPreset::MODE_FILE_REMOVE) {
			in_paths.insert(path);
		}
	}
}

void EditorExportPlatform::_export_find_dependencies(const String &in_path, HashSet<String> &in_paths) {
	if (in_paths.has(in_path)) {
		return;
	}

	in_paths.insert(in_path);

	EditorFileSystemDirectory *dir;
	int file_idx;
	dir = EditorFileSystem::get_singleton()->find_file(in_path, &file_idx);
	if (!dir) {
		return;
	}

	Vector<String> deps = dir->get_file_deps(file_idx);

	for (int i = 0; i < deps.size(); i++) {
		_export_find_dependencies(deps[i], in_paths);
	}
}

void EditorExportPlatform::_edit_files_with_filter(Ref<DirAccess> &da, const Vector<String> &in_filters, HashSet<String> &out_list, bool exclude) {
	da->list_dir_begin();
	String cur_dir = da->get_current_dir().replace_char('\\', '/');
	if (!cur_dir.ends_with("/")) {
		cur_dir += "/";
	}
	String cur_dir_no_prefix = cur_dir.replace("res://", "");

	Vector<String> dirs;
	String f = da->get_next();
	while (!f.is_empty()) {
		if (da->current_is_dir()) {
			dirs.push_back(f);
		} else {
			String fullpath = cur_dir + f;
			// Test also against path without res:// so that filters like `file.txt` can work.
			String fullpath_no_prefix = cur_dir_no_prefix + f;
			for (int i = 0; i < in_filters.size(); ++i) {
				if (fullpath.matchn(in_filters[i]) || fullpath_no_prefix.matchn(in_filters[i])) {
					if (!exclude) {
						out_list.insert(fullpath);
					} else {
						out_list.erase(fullpath);
					}
				}
			}
		}
		f = da->get_next();
	}

	da->list_dir_end();

	for (int i = 0; i < dirs.size(); ++i) {
		const String &dir = dirs[i];
		if (dir.begins_with(".")) {
			continue;
		}

		if (EditorFileSystem::_should_skip_directory(cur_dir + dir)) {
			continue;
		}

		da->change_dir(dir);
		_edit_files_with_filter(da, in_filters, out_list, exclude);
		da->change_dir("..");
	}
}

void EditorExportPlatform::_edit_filter_list(HashSet<String> &out_list, const String &in_filter, bool exclude) {
	if (in_filter.is_empty()) {
		return;
	}
	Vector<String> split = in_filter.split(",");
	Vector<String> filters;
	for (int i = 0; i < split.size(); i++) {
		String f = split[i].strip_edges();
		if (f.is_empty()) {
			continue;
		}
		filters.push_back(f);
	}

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	RETURN_IF(da.is_null());
	_edit_files_with_filter(da, filters, out_list, exclude);
}

HashSet<String> EditorExportPlatform::get_features(const Ref<EditorExportPreset> &in_preset, bool in_debug) const {
	Ref<EditorExportPlatform> platform = in_preset->get_platform();
	List<String> feature_list;
	platform->get_platform_features(&feature_list);
	platform->get_preset_features(in_preset, &feature_list);

	HashSet<String> result;
	for (const String &E : feature_list) {
		result.insert(E);
	}

	result.insert("template");
	if (in_debug) {
		result.insert("debug");
		result.insert("template_debug");
	} else {
		result.insert("release");
		result.insert("template_release");
	}

#ifdef REAL_T_IS_DOUBLE
	result.insert("double");
#else
	result.insert("single");
#endif // REAL_T_IS_DOUBLE

	if (!in_preset->get_custom_features().is_empty()) {
		Vector<String> tmp_custom_list = in_preset->get_custom_features().split(",");

		for (int i = 0; i < tmp_custom_list.size(); i++) {
			String f = tmp_custom_list[i].strip_edges();
			if (!f.is_empty()) {
				result.insert(f);
			}
		}
	}

	return result;
}

EditorExportPlatform::ExportNotifier::ExportNotifier(EditorExportPlatform &in_platform, const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_enabled) {
	enabled = in_enabled;
	if (!enabled) {
		return;
	}
	HashSet<String> features = in_platform.get_features(in_preset, in_debug);
	Vector<Ref<EditorExportPlugin>> export_plugins = EditorExport::get_singleton()->get_export_plugins();
	//initial export plugin callback
	for (int i = 0; i < export_plugins.size(); i++) {
		export_plugins.write[i]->set_export_preset(in_preset);
		if (ORBLIT_VIRTUAL_IS_OVERRIDDEN_PTR(export_plugins[i], _export_begin)) {
			PackedStringArray features_psa;
			for (const String &feature : features) {
				features_psa.push_back(feature);
			}
			export_plugins.write[i]->_export_begin_script(features_psa, in_debug, in_path, in_flags_arg);
		} else {
			export_plugins.write[i]->_export_begin(features, in_debug, in_path, in_flags_arg);
		}
	}
}

EditorExportPlatform::ExportNotifier::~ExportNotifier() {
	if (!enabled) {
		return;
	}
	Vector<Ref<EditorExportPlugin>> export_plugins = EditorExport::get_singleton()->get_export_plugins();
	for (int i = 0; i < export_plugins.size(); i++) {
		if (ORBLIT_VIRTUAL_IS_OVERRIDDEN_PTR(export_plugins[i], _export_end)) {
			export_plugins.write[i]->_export_end_script();
		} else {
			export_plugins.write[i]->_export_end();
		}
		export_plugins.write[i]->_export_end_clear();
		export_plugins.write[i]->set_export_preset(Ref<EditorExportPreset>());
	}
}

bool EditorExportPlatform::_export_customize_dictionary(Dictionary &dict, LocalVector<Ref<EditorExportPlugin>> &customize_resources_plugins) {
	bool changed = false;

	for (const Variant &K : dict.get_key_list()) {
		Variant v = dict[K];
		switch (v.get_type()) {
			case Variant::OBJECT: {
				Ref<Resource> res = v;
				if (res.is_valid()) {
					for (Ref<EditorExportPlugin> &plugin : customize_resources_plugins) {
						Ref<Resource> new_res = plugin->_customize_resource(res, "");
						if (new_res.is_valid()) {
							changed = true;
							if (new_res != res) {
								dict[K] = new_res;
								res = new_res;
							}
							break;
						}
					}

					// If it was not replaced, go through and see if there is something to replace.
					if (res.is_valid() && !res->get_path().is_resource_file() && _export_customize_object(res.ptr(), customize_resources_plugins)) {
						changed = true;
					}
				}

			} break;
			case Variant::DICTIONARY: {
				Dictionary d = v;
				if (_export_customize_dictionary(d, customize_resources_plugins)) {
					changed = true;
				}
			} break;
			case Variant::ARRAY: {
				Array a = v;
				if (_export_customize_array(a, customize_resources_plugins)) {
					changed = true;
				}
			} break;
			default: {
			}
		}
	}
	return changed;
}

bool EditorExportPlatform::_export_customize_array(Array &arr, LocalVector<Ref<EditorExportPlugin>> &customize_resources_plugins) {
	bool changed = false;

	for (int i = 0; i < arr.size(); i++) {
		Variant v = arr.get(i);
		switch (v.get_type()) {
			case Variant::OBJECT: {
				Ref<Resource> res = v;
				if (res.is_valid()) {
					for (Ref<EditorExportPlugin> &plugin : customize_resources_plugins) {
						Ref<Resource> new_res = plugin->_customize_resource(res, "");
						if (new_res.is_valid()) {
							changed = true;
							if (new_res != res) {
								arr.set(i, new_res);
								res = new_res;
							}
							break;
						}
					}

					// If it was not replaced, go through and see if there is something to replace.
					if (res.is_valid() && !res->get_path().is_resource_file() && _export_customize_object(res.ptr(), customize_resources_plugins)) {
						changed = true;
					}
				}
			} break;
			case Variant::DICTIONARY: {
				Dictionary d = v;
				if (_export_customize_dictionary(d, customize_resources_plugins)) {
					changed = true;
				}
			} break;
			case Variant::ARRAY: {
				Array a = v;
				if (_export_customize_array(a, customize_resources_plugins)) {
					changed = true;
				}
			} break;
			default: {
			}
		}
	}
	return changed;
}

bool EditorExportPlatform::_export_customize_object(Object *in_object, LocalVector<Ref<EditorExportPlugin>> &customize_resources_plugins) {
	bool changed = false;

	List<PropertyInfo> props;
	in_object->get_property_list(&props);
	for (const PropertyInfo &E : props) {
		switch (E.type) {
			case Variant::OBJECT: {
				Ref<Resource> res = in_object->get(E.name);
				if (res.is_valid()) {
					for (Ref<EditorExportPlugin> &plugin : customize_resources_plugins) {
						Ref<Resource> new_res = plugin->_customize_resource(res, "");
						if (new_res.is_valid()) {
							changed = true;
							if (new_res != res) {
								in_object->set(E.name, new_res);
								res = new_res;
							}
							break;
						}
					}

					// If it was not replaced, go through and see if there is something to replace.
					if (res.is_valid() && !res->get_path().is_resource_file() && _export_customize_object(res.ptr(), customize_resources_plugins)) {
						changed = true;
					}
				}

			} break;
			case Variant::DICTIONARY: {
				Dictionary d = in_object->get(E.name);
				if (_export_customize_dictionary(d, customize_resources_plugins)) {
					if (in_object->get(E.name) != d) {
						in_object->set(E.name, d);
					}

					changed = true;
				}
			} break;
			case Variant::ARRAY: {
				Array a = in_object->get(E.name);
				if (_export_customize_array(a, customize_resources_plugins)) {
					if (in_object->get(E.name) != a) {
						in_object->set(E.name, a);
					}

					changed = true;
				}
			} break;
			default: {
			}
		}
	}
	return changed;
}

bool EditorExportPlatform::_is_editable_ancestor(Entity *in_root, Entity *in_node_arg) {
	while (in_node_arg != nullptr && in_node_arg != in_root) {
		if (in_root->is_editable_instance(in_node_arg)) {
			return true;
		}
		in_node_arg = in_node_arg->get_owner();
	}
	return false;
}

bool EditorExportPlatform::_export_customize_scene_resources(Entity *in_root, Entity *in_node_arg, LocalVector<Ref<EditorExportPlugin>> &customize_resources_plugins) {
	bool changed = false;

	if (in_root == in_node_arg || in_node_arg->get_owner() == in_root || _is_editable_ancestor(in_root, in_node_arg)) {
		if (_export_customize_object(in_node_arg, customize_resources_plugins)) {
			changed = true;
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		if (_export_customize_scene_resources(in_root, in_node_arg->get_child(i), customize_resources_plugins)) {
			changed = true;
		}
	}

	return changed;
}

String EditorExportPlatform::_export_customize(const String &in_path, LocalVector<Ref<EditorExportPlugin>> &customize_resources_plugins, LocalVector<Ref<EditorExportPlugin>> &customize_scenes_plugins, HashMap<String, FileExportCache> &export_cache, const String &export_base_path, bool in_force_save) {
	if (!in_force_save && customize_resources_plugins.is_empty() && customize_scenes_plugins.is_empty()) {
		return in_path; // do none
	}

	// Check if a cache exists
	if (export_cache.has(in_path)) {
		FileExportCache &fec = export_cache[in_path];

		if (fec.saved_path.is_empty() || FileAccess::exists(fec.saved_path)) {
			// Destination file exists (was not erased) or not needed

			uint64_t mod_time = FileAccess::get_modified_time(in_path);
			if (fec.source_modified_time == mod_time) {
				// Cached (modified time matches).
				fec.used = true;
				return fec.saved_path.is_empty() ? in_path : fec.saved_path;
			}

			String md5 = FileAccess::get_md5(in_path);
			if (FileAccess::exists(in_path + ".import")) {
				// Also consider the import file in the string
				md5 += FileAccess::get_md5(in_path + ".import");
			}
			if (fec.source_md5 == md5) {
				// Cached (md5 matches).
				fec.source_modified_time = mod_time;
				fec.used = true;
				return fec.saved_path.is_empty() ? in_path : fec.saved_path;
			}
		}
	}

	FileExportCache fec;
	fec.used = true;
	fec.source_modified_time = FileAccess::get_modified_time(in_path);

	String md5 = FileAccess::get_md5(in_path);
	if (FileAccess::exists(in_path + ".import")) {
		// Also consider the import file in the string
		md5 += FileAccess::get_md5(in_path + ".import");
	}

	fec.source_md5 = md5;

	// Check if it should convert

	String type = ResourceLoader::get_resource_type(in_path);

	bool modified = false;

	String save_path;

	if (type == "Prefab") { // Its a scene.
		Ref<Prefab> ps = ResourceLoader::load(in_path, "Prefab", ResourceFormatLoader::CACHE_MODE_IGNORE);
		RETURN_VALUE_IF(ps.is_null(), in_path);
		Entity *node = ps->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE); // Make sure the child scene root gets the correct inheritance chain.
		RETURN_VALUE_IF_NULL(node, in_path);
		if (!customize_scenes_plugins.is_empty()) {
			for (Ref<EditorExportPlugin> &plugin : customize_scenes_plugins) {
				Entity *customized = plugin->_customize_scene(node, in_path);
				if (customized != nullptr) {
					node = customized;
					modified = true;
				}
			}
		}
		if (!customize_resources_plugins.is_empty()) {
			if (_export_customize_scene_resources(node, node, customize_resources_plugins)) {
				modified = true;
			}
		}

		if (modified || in_force_save) {
			// If modified, save it again. This is also used for .oscn to .oscnb conversion on export.

			String base_file = in_path.get_file().get_basename() + ".oscnb"; // Binary form. Repack too, because the text Prefab form is inefficient.
			save_path = export_base_path.path_join("export-" + in_path.md5_text() + "-" + base_file);

			Ref<Prefab> s;
			s.instantiate();
			s->pack(node);
			Error err = ResourceSaver::save(s, save_path);
			RETURN_VALUE_IF_MSG(err != OK, in_path, "Unable to save export scene file to: " + save_path);
		}

		node->queue_destroy();
	} else {
		Ref<Resource> res = ResourceLoader::load(in_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
		RETURN_VALUE_IF(res.is_null(), in_path);

		if (!customize_resources_plugins.is_empty()) {
			for (Ref<EditorExportPlugin> &plugin : customize_resources_plugins) {
				Ref<Resource> new_res = plugin->_customize_resource(res, in_path);
				if (new_res.is_valid()) {
					modified = true;
					if (new_res != res) {
						res = new_res;
					}
					break;
				}
			}

			if (_export_customize_object(res.ptr(), customize_resources_plugins)) {
				modified = true;
			}
		}

		if (modified || in_force_save) {
			// If modified, save it again. This is also used for .ores to .oresb conversion on export.

			String base_file = in_path.get_file().get_basename() + ".oresb"; // Binary form.
			save_path = export_base_path.path_join("export-" + in_path.md5_text() + "-" + base_file);

			Error err = ResourceSaver::save(res, save_path);
			RETURN_VALUE_IF_MSG(err != OK, in_path, "Unable to save export resource file to: " + save_path);
		}
	}

	fec.saved_path = save_path;

	export_cache[in_path] = fec;

	return save_path.is_empty() ? in_path : save_path;
}

Dictionary EditorExportPlatform::get_internal_export_files(const Ref<EditorExportPreset> &in_preset, bool in_debug) {
	Dictionary files;

	// Text server support data.
	if (TS->has_feature(TextSystem::FEATURE_USE_SUPPORT_DATA)) {
		bool include_data = (bool)get_project_setting(in_preset, "internationalization/locale/include_text_system_data");
		if (!include_data) {
			Vector<String> translations = get_project_setting(in_preset, "internationalization/locale/translations");
			for (const String &t : translations) {
				Ref<Translation> tr = ResourceLoader::load(t);
				if (tr.is_valid() && TS->is_locale_using_support_data(tr->get_locale())) {
					include_data = true;
					break;
				}
			}
			if (TS->is_locale_using_support_data(get_project_setting(in_preset, "internationalization/locale/fallback"))) {
				include_data = true;
			}
		}
		if (include_data) {
			String ts_name = TS->get_support_data_filename();
			String ts_target = "res://" + ts_name;
			if (!ts_name.is_empty()) {
				bool export_ok = false;
				if (FileAccess::exists(ts_target)) { // Include user supplied data file.
					const PackedByteArray &ts_data = FileAccess::get_file_as_bytes(ts_target);
					if (!ts_data.is_empty()) {
						add_message(EXPORT_MESSAGE_INFO, TTR("Export"), TTR("Using user provided text server data, text display in the exported project might be broken if export template was built with different ICU version!"));
						files[ts_target] = ts_data;
						export_ok = true;
					}
				} else {
					String current_version = ORBLIT_VERSION_FULL_CONFIG;
					String template_path = EditorPaths::get_singleton()->get_export_templates_dir().path_join(current_version);
					if (in_debug && in_preset->has("custom_template/debug") && in_preset->get("custom_template/debug") != "") {
						template_path = in_preset->get("custom_template/debug").operator String().get_base_dir();
					} else if (!in_debug && in_preset->has("custom_template/release") && in_preset->get("custom_template/release") != "") {
						template_path = in_preset->get("custom_template/release").operator String().get_base_dir();
					}
					String data_file_name = template_path.path_join(ts_name);
					if (FileAccess::exists(data_file_name)) {
						const PackedByteArray &ts_data = FileAccess::get_file_as_bytes(data_file_name);
						if (!ts_data.is_empty()) {
							print_line("Using text server data from export templates.");
							files[ts_target] = ts_data;
							export_ok = true;
						}
					} else {
						const PackedByteArray &ts_data = TS->get_support_data();
						if (!ts_data.is_empty()) {
							add_message(EXPORT_MESSAGE_INFO, TTR("Export"), TTR("Using editor embedded text server data, text display in the exported project might be broken if export template was built with different ICU version!"));
							files[ts_target] = ts_data;
							export_ok = true;
						}
					}
				}
				if (!export_ok) {
					add_message(EXPORT_MESSAGE_WARNING, TTR("Export"), TTR("Missing text server data, text display in the exported project might be broken!"));
				}
			}
		}
	}

	return files;
}

Vector<String> EditorExportPlatform::get_forced_export_files(const Ref<EditorExportPreset> &in_preset) {
	Vector<String> files;

	files.push_back(ProjectSettings::get_singleton()->get_global_class_list_path());

	String icon = ResourceUID::ensure_path(get_project_setting(in_preset, "application/config/icon"));
	String splash = ResourceUID::ensure_path(get_project_setting(in_preset, "application/boot_splash/image"));
	if (!icon.is_empty() && FileAccess::exists(icon)) {
		files.push_back(icon);
	}
	if (!splash.is_empty() && FileAccess::exists(splash) && icon != splash) {
		files.push_back(splash);
	}

	String extension_list_config_file = NativeExtension::get_extension_list_config_file();
	if (FileAccess::exists(extension_list_config_file)) {
		files.push_back(extension_list_config_file);
	}

	return files;
}

Error EditorExportPlatform::_script_save_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	Callable cb = ((ScriptCallbackData *)in_userdata)->file_cb;
	RETURN_VALUE_IF(!cb.is_valid(), FAILED);

	Variant ret;

	{
		Dictionary info;
		info["path"] = simplify_path(in_info.path);
		info["source_path"] = simplify_path(in_info.source_path);
		info["file_index"] = in_info.file_index;
		info["file_count"] = in_info.file_count;

		Variant v_info = info;
		Variant v_data = in_data_arg;

		Callable::CallError ce;
		const Variant *args[2] = { &v_info, &v_data };
		cb.callp(args, 2, ret, ce);
		RETURN_VALUE_IF_MSG(ce.error != Callable::CallError::CALL_OK, FAILED, vformat("Failed to execute file save callback: %s.", Variant::get_callable_error_text(cb, args, 2, ce)));
	}

	return (Error)ret.operator int();
}

Error EditorExportPlatform::_script_add_shared_object(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so) {
	Callable cb = ((ScriptCallbackData *)in_userdata)->so_cb;
	if (!cb.is_valid()) {
		return OK; // Optional.
	}

	Variant path = in_so.path;
	Variant tags = in_so.tags;
	Variant target = in_so.target;

	Variant ret;
	Callable::CallError ce;
	const Variant *args[3] = { &path, &tags, &target };

	cb.callp(args, 3, ret, ce);
	RETURN_VALUE_IF_MSG(ce.error != Callable::CallError::CALL_OK, FAILED, vformat("Failed to execute shared object save callback: %s.", Variant::get_callable_error_text(cb, args, 3, ce)));

	return (Error)ret.operator int();
}

Error EditorExportPlatform::_export_project_files(const Ref<EditorExportPreset> &in_preset, bool in_debug, const Callable &in_save_func, const Callable &in_so_func) {
	ScriptCallbackData data;
	data.file_cb = in_save_func;
	data.so_cb = in_so_func;
	return export_project_files(in_preset, in_debug, _script_save_file, nullptr, &data, _script_add_shared_object);
}

Error EditorExportPlatform::export_project_files(const Ref<EditorExportPreset> &in_preset, bool in_debug, SaveFileFunction in_save_func, RemoveFileFunction in_remove_func, void *in_udata, SaveSharedObjectFunction in_so_func) {
	//figure out paths of files that will be exported
	HashSet<String> paths;
	Vector<String> path_remaps;

	if (in_preset->get_export_filter() == EditorExportPreset::EXPORT_ALL_RESOURCES) {
		//find stuff
		_export_find_resources(EditorFileSystem::get_singleton()->get_filesystem(), paths);
	} else if (in_preset->get_export_filter() == EditorExportPreset::EXCLUDE_SELECTED_RESOURCES) {
		_export_find_resources(EditorFileSystem::get_singleton()->get_filesystem(), paths);
		Vector<String> files = in_preset->get_files_to_export();
		for (int i = 0; i < files.size(); i++) {
			paths.erase(files[i]);
		}
	} else if (in_preset->get_export_filter() == EditorExportPreset::EXPORT_CUSTOMIZED) {
		_export_find_customized_resources(in_preset, EditorFileSystem::get_singleton()->get_filesystem(), in_preset->get_file_export_mode("res://"), paths);
	} else {
		bool scenes_only = in_preset->get_export_filter() == EditorExportPreset::EXPORT_SELECTED_SCENES;

		Vector<String> files = in_preset->get_files_to_export();
		for (int i = 0; i < files.size(); i++) {
			if (scenes_only && ResourceLoader::get_resource_type(files[i]) != "Prefab") {
				continue;
			}

			_export_find_dependencies(files[i], paths);
		}

		// Add autoload resources and their dependencies
		List<PropertyInfo> props;
		ProjectSettings::get_singleton()->get_property_list(&props);

		for (const PropertyInfo &pi : props) {
			if (!pi.name.begins_with("globals/")) {
				continue;
			}

			String autoload_path = get_project_setting(in_preset, pi.name);

			if (autoload_path.begins_with("*")) {
				autoload_path = autoload_path.substr(1);
			}

			// The setting can hold a UID. Plugins and the dependency lookup need the file path.
			autoload_path = ResourceUID::ensure_path(autoload_path);
			if (!autoload_path.is_empty()) {
				_export_find_dependencies(autoload_path, paths);
			}
		}
	}

	// The launch screens load these at start, so every export mode carries them.
	const PackedStringArray startup_screens = get_project_setting(in_preset, "application/boot_splash/startup_screens");
	for (const String &entry : startup_screens) {
		const String screen_path = ResourceUID::ensure_path(entry);
		if (FileAccess::exists(screen_path)) {
			_export_find_dependencies(screen_path, paths);
		} else {
			add_message(EXPORT_MESSAGE_WARNING, TTR("Export"), vformat(TTR("Startup screen \"%s\" was not found, so the game will not show it."), entry));
		}
	}

	//add native icons to non-resource include list
	_edit_filter_list(paths, String("*.icns"), false);
	_edit_filter_list(paths, String("*.ico"), false);

	_edit_filter_list(paths, in_preset->get_include_filter(), false);
	_edit_filter_list(paths, in_preset->get_exclude_filter(), true);

	// Ignore import files, since these are automatically added to the jar later with the resources
	_edit_filter_list(paths, String("*.import"), true);

	EditorExportSaveProxy save_proxy(in_save_func, in_remove_func != nullptr);

	Error err = OK;
	Vector<Ref<EditorExportPlugin>> export_plugins = EditorExport::get_singleton()->get_export_plugins();

	struct SortByName {
		bool operator()(const Ref<EditorExportPlugin> &left, const Ref<EditorExportPlugin> &right) const {
			return left->get_name() < right->get_name();
		}
	};

	auto add_shared_objects_and_extra_files_from_export_plugins = [&]() {
		for (int i = 0; i < export_plugins.size(); i++) {
			if (in_so_func) {
				for (int j = 0; j < export_plugins[i]->shared_objects.size(); j++) {
					err = in_so_func(in_preset, in_udata, export_plugins[i]->shared_objects[j]);
					if (err != OK) {
						return err;
					}
				}
			}
			for (int j = 0; j < export_plugins[i]->extra_files.size(); j++) {
				EditorExportPlatform::SaveFileInfo save_info;
				save_info.path = export_plugins[i]->extra_files[j].path;
				save_info.source_path = save_info.path;
				save_info.file_index = 0;
				save_info.file_count = paths.size();
				err = save_proxy.save_file(in_preset, in_udata, save_info, export_plugins[i]->extra_files[j].data);
				if (err != OK) {
					return err;
				}
			}

			export_plugins.write[i]->_clear();
		}

		return OK;
	};

	// Always sort by name, to so if for some reason they are re-arranged, it still works.
	export_plugins.sort_custom<SortByName>();

	HashSet<String> features = get_features(in_preset, in_debug);
	PackedStringArray features_psa;
	for (const String &feature : features) {
		features_psa.push_back(feature);
	}

	// Check if custom processing is needed
	uint32_t custom_resources_hash = HASH_MURMUR3_SEED;
	uint32_t custom_scene_hash = HASH_MURMUR3_SEED;

	LocalVector<Ref<EditorExportPlugin>> customize_resources_plugins;
	LocalVector<Ref<EditorExportPlugin>> customize_scenes_plugins;

	for (int i = 0; i < export_plugins.size(); i++) {
		if (export_plugins.write[i]->_begin_customize_resources(Ref<EditorExportPlatform>(this), features_psa)) {
			customize_resources_plugins.push_back(export_plugins[i]);

			custom_resources_hash = hash_murmur3_one_64(export_plugins[i]->get_name().hash64(), custom_resources_hash);
			uint64_t hash = export_plugins[i]->_get_customization_configuration_hash();
			custom_resources_hash = hash_murmur3_one_64(hash, custom_resources_hash);
		}
		if (export_plugins.write[i]->_begin_customize_scenes(Ref<EditorExportPlatform>(this), features_psa)) {
			customize_scenes_plugins.push_back(export_plugins[i]);

			custom_resources_hash = hash_murmur3_one_64(export_plugins[i]->get_name().hash64(), custom_resources_hash);
			uint64_t hash = export_plugins[i]->_get_customization_configuration_hash();
			custom_scene_hash = hash_murmur3_one_64(hash, custom_scene_hash);
		}
	}

	// Add any files that might've been defined during the initial steps of the export plugins.
	err = add_shared_objects_and_extra_files_from_export_plugins();
	if (err != OK) {
		return err;
	}

	HashMap<String, FileExportCache> export_cache;
	String export_base_path = ProjectSettings::get_singleton()->get_project_data_path().path_join("exported/") + itos(custom_resources_hash);

	bool convert_text_to_binary = get_project_setting(in_preset, "editor/export/convert_text_resources_to_binary");

	if (convert_text_to_binary || !customize_resources_plugins.is_empty() || !customize_scenes_plugins.is_empty()) {
		// See if we have something to open
		Ref<FileAccess> f = FileAccess::open(export_base_path.path_join("file_cache"), FileAccess::READ);
		if (f.is_valid()) {
			String l = f->get_line();
			while (l != String()) {
				Vector<String> fields = l.split("::");
				if (fields.size() == 4) {
					FileExportCache fec;
					const String &path = fields[0];
					fec.source_md5 = fields[1].strip_edges();
					fec.source_modified_time = fields[2].strip_edges().to_int();
					fec.saved_path = fields[3];
					fec.used = false; // Assume unused until used.
					export_cache[path] = fec;
				}
				l = f->get_line();
			}
		} else {
			// create the path
			Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_RESOURCES);
			d->change_dir(ProjectSettings::get_singleton()->get_project_data_path());
			d->make_dir_recursive("exported/" + itos(custom_resources_hash));
		}
	}

	for (int i = 0; i < export_plugins.size(); i++) {
		export_plugins.write[i]->set_export_base_path(export_base_path);
	}

	EditorExportPlatform::SaveFileInfo save_info;
	save_info.file_count = paths.size();
	// We initialize index to -1 to allow us to increment the index at the beginning of the loop instead.
	save_info.file_index = save_info.file_count > 0 ? -1 : 0;

	for (const String &path : paths) {
		save_info.source_path = path;
		save_info.file_index++;

		String type = ResourceLoader::get_resource_type(path);

		bool has_import_file = FileAccess::exists(path + ".import");
		Ref<ConfigFile> config;
		if (has_import_file) {
			config.instantiate();
			err = config->load(path + ".import");
			if (err != OK) {
				PRINT_ERROR("Could not parse: '" + path + "', not exported.");
				continue;
			}

			String importer_type = config->get_value("remap", "importer");

			if (importer_type == "skip") {
				// Skip file.
				continue;
			}
		}

		bool do_export = true;
		for (int i = 0; i < export_plugins.size(); i++) {
			if (ORBLIT_VIRTUAL_IS_OVERRIDDEN_PTR(export_plugins[i], _export_file)) {
				export_plugins.write[i]->_export_file_script(path, type, features_psa);
			} else {
				export_plugins.write[i]->_export_file(path, type, features);
			}
			if (in_so_func) {
				for (int j = 0; j < export_plugins[i]->shared_objects.size(); j++) {
					err = in_so_func(in_preset, in_udata, export_plugins[i]->shared_objects[j]);
					if (err != OK) {
						return err;
					}
				}
			}

			for (const EditorExportPlugin::ExtraFile &extra_file : export_plugins[i]->extra_files) {
				save_info.path = extra_file.path;
				save_info.source_path = extra_file.remap ? path : save_info.path;
				err = save_proxy.save_file(in_preset, in_udata, save_info, extra_file.data);
				if (err != OK) {
					return err;
				}
				if (extra_file.remap) {
					do_export = false; // If remap, do not.
					path_remaps.push_back(path);
					path_remaps.push_back(extra_file.path);
				}
			}

			if (export_plugins[i]->skipped) {
				do_export = false;
			}
			export_plugins.write[i]->_clear();

			if (!do_export) {
				break;
			}
		}
		if (!do_export) {
			continue;
		}

		save_info.source_path = path; // Set it again, in case a plugin extra file changed it.

		if (has_import_file) {
			String importer_type = config->get_value("remap", "importer");

			if (importer_type == "keep") {
				save_info.path = path;
				err = save_proxy.save_file(in_preset, in_udata, save_info, FileAccess::get_file_as_bytes(path));
				if (err != OK) {
					return err;
				}

				continue;
			}

			// Before doing this, try to see if it can be customized.
			String export_path = _export_customize(path, customize_resources_plugins, customize_scenes_plugins, export_cache, export_base_path, false);

			if (export_path != path) {
				// It was actually customized.
				// Since the original file is likely not recognized, just use the import system.

				config->set_value("remap", "type", ResourceLoader::get_resource_type(export_path));

				// Erase all Paths.
				Vector<String> keys = config->get_section_keys("remap");
				for (const String &K : keys) {
					if (K.begins_with("path")) {
						config->erase_section_key("remap", K);
					}
				}
				// Set actual converted path.
				config->set_value("remap", "path", export_path);

				// Erase useless sections.
				if (config->has_section("deps")) {
					config->erase_section("deps");
				}
				if (config->has_section("params")) {
					config->erase_section("params");
				}

				String import_text = config->encode_to_text();
				CharString cs = import_text.utf8();
				Vector<uint8_t> sarr;
				sarr.resize(cs.size());
				memcpy(sarr.ptrw(), cs.ptr(), sarr.size());

				save_info.path = path + ".import";
				err = save_proxy.save_file(in_preset, in_udata, save_info, sarr);
				if (err != OK) {
					return err;
				}
				// Now actual remapped file:
				save_info.path = export_path;
				err = save_proxy.save_file(in_preset, in_udata, save_info, FileAccess::get_file_as_bytes(export_path));
				if (err != OK) {
					return err;
				}
			} else {
				// File is imported and not customized, replace by what it imports.
				Vector<String> remaps = config->get_section_keys("remap");
				HashSet<String> remap_features;

				for (const String &F : remaps) {
					String remap = F;
					String feature = remap.get_slicec('.', 1);
					if (features.has(feature)) {
						remap_features.insert(feature);
					}
				}

				if (remap_features.size() > 1) {
					resolve_platform_feature_priorities(in_preset, remap_features);
				}

				err = OK;

				for (const String &F : remaps) {
					String remap = F;
					if (remap == "path") {
						save_info.path = config->get_value("remap", remap);
						err = save_proxy.save_file(in_preset, in_udata, save_info, FileAccess::get_file_as_bytes(save_info.path));
					} else if (remap.begins_with("path.")) {
						String feature = remap.get_slicec('.', 1);

						if (remap_features.has(feature)) {
							save_info.path = config->get_value("remap", remap);
							err = save_proxy.save_file(in_preset, in_udata, save_info, FileAccess::get_file_as_bytes(save_info.path));
						} else {
							// Remove paths if feature not enabled.
							config->erase_section_key("remap", remap);
						}
					}
				}

				if (err != OK) {
					return err;
				}

				// Erase useless sections.
				if (config->has_section("deps")) {
					config->erase_section("deps");
				}
				if (config->has_section("params")) {
					config->erase_section("params");
				}

				String import_text = config->encode_to_text();
				CharString cs = import_text.utf8();
				Vector<uint8_t> sarr;
				sarr.resize(cs.size());
				memcpy(sarr.ptrw(), cs.ptr(), sarr.size());

				save_info.path = path + ".import";
				err = save_proxy.save_file(in_preset, in_udata, save_info, sarr);

				if (err != OK) {
					return err;
				}
			}

		} else {
			// Just store it as it comes.

			String export_path;
			if (type.is_empty()) {
				export_path = path;
			} else {
				// Customization only happens if plugins did not take care of it before.
				bool force_binary = convert_text_to_binary && (path.has_extension("ores") || path.has_extension("oscn"));
				export_path = _export_customize(path, customize_resources_plugins, customize_scenes_plugins, export_cache, export_base_path, force_binary);

				if (export_path != path) {
					// Add a remap entry.
					path_remaps.push_back(path);
					path_remaps.push_back(export_path);
				}
			}

			save_info.path = export_path;
			err = save_proxy.save_file(in_preset, in_udata, save_info, FileAccess::get_file_as_bytes(export_path));
			if (err != OK) {
				return err;
			}
		}
	}

	if (convert_text_to_binary || !customize_resources_plugins.is_empty() || !customize_scenes_plugins.is_empty()) {
		// End scene customization

		String fcache = export_base_path.path_join("file_cache");
		Ref<FileAccess> f = FileAccess::open(fcache, FileAccess::WRITE);

		if (f.is_valid()) {
			for (const KeyValue<String, FileExportCache> &E : export_cache) {
				if (E.value.used) { // May be old, unused
					String l = E.key + "::" + E.value.source_md5 + "::" + itos(E.value.source_modified_time) + "::" + E.value.saved_path;
					f->store_line(l);
				}
			}
		} else {
			PRINT_ERROR("Error opening export file cache: " + fcache);
		}

		for (Ref<EditorExportPlugin> &plugin : customize_resources_plugins) {
			plugin->_end_customize_resources();
		}

		for (Ref<EditorExportPlugin> &plugin : customize_scenes_plugins) {
			plugin->_end_customize_scenes();
		}
	}

	// Add any files that might've been defined during the final steps of the export plugins.
	err = add_shared_objects_and_extra_files_from_export_plugins();
	if (err != OK) {
		return err;
	}

	//save config!

	Vector<String> custom_list;

	if (!in_preset->get_custom_features().is_empty()) {
		Vector<String> tmp_custom_list = in_preset->get_custom_features().split(",");

		for (int i = 0; i < tmp_custom_list.size(); i++) {
			String f = tmp_custom_list[i].strip_edges();
			if (!f.is_empty()) {
				custom_list.push_back(f);
			}
		}
	}
	for (int i = 0; i < export_plugins.size(); i++) {
		custom_list.append_array(export_plugins[i]->_get_export_features(Ref<EditorExportPlatform>(this), in_debug));
	}

	if (path_remaps.size()) {
		for (int i = 0; i < path_remaps.size(); i += 2) {
			const String &from = path_remaps[i];
			const String &to = path_remaps[i + 1];
			String remap_file = "[remap]\n\npath=\"" + to.c_escape() + "\"\n";
			CharString utf8 = remap_file.utf8();
			Vector<uint8_t> new_file;
			new_file.resize(utf8.length());
			for (int j = 0; j < utf8.length(); j++) {
				new_file.write[j] = utf8[j];
			}

			save_info.path = from + ".remap";
			save_info.source_path = from;
			err = save_proxy.save_file(in_preset, in_udata, save_info, new_file);
			if (err != OK) {
				return err;
			}
		}
	}

	const FilteredCache filtered_cache = _get_filtered_cache(paths);

	Vector<String> forced_export = get_forced_export_files(in_preset);
	for (const String &file : forced_export) {
		Vector<uint8_t> array;

		if (file == NativeExtension::get_extension_list_config_file()) {
			array = filtered_cache.extension_list;
		} else if (file == ProjectSettings::get_singleton()->get_global_class_list_path()) {
			array = filtered_cache.global_class_list;
		} else {
			array = FileAccess::get_file_as_bytes(file);
		}

		if (array.is_empty()) {
			continue;
		}

		save_info.path = file;
		save_info.source_path = file;
		err = save_proxy.save_file(in_preset, in_udata, save_info, array);
		if (err != OK) {
			return err;
		}
	}

	String uid_cache_file_path = ResourceUID::get_cache_file();
	save_info.path = uid_cache_file_path;
	save_info.source_path = uid_cache_file_path;
	err = save_proxy.save_file(in_preset, in_udata, save_info, filtered_cache.uids);
	if (err != OK) {
		return err;
	}

	Dictionary int_export = get_internal_export_files(in_preset, in_debug);
	for (const KeyValue<Variant, Variant> &int_export_kv : int_export) {
		save_info.path = int_export_kv.key;
		save_info.source_path = save_info.path;
		err = save_proxy.save_file(in_preset, in_udata, save_info, int_export_kv.value);
		if (err != OK) {
			return err;
		}
	}

	String config_file = "project.binary";
	String engine_cfb = EditorPaths::get_singleton()->get_temp_dir().path_join("tmp" + config_file);
	ProjectSettings::CustomMap custom_map = get_custom_project_settings(in_preset);
	ProjectSettings::get_singleton()->save_custom(engine_cfb, custom_map, custom_list);
	Vector<uint8_t> data = FileAccess::get_file_as_bytes(engine_cfb);
	DirAccess::remove_file_or_error(engine_cfb);

	save_info.path = "res://" + config_file;
	save_info.source_path = "res://project.orblit";
	err = save_proxy.save_file(in_preset, in_udata, save_info, data);
	if (err != OK) {
		return err;
	}

	if (in_remove_func) {
		for (const String &path : PackedData::get_singleton()->get_file_paths()) {
			if (!save_proxy.has_saved(path)) {
				err = in_remove_func(in_preset, in_udata, path);
				if (err != OK) {
					return err;
				}
			}
		}
	}

	return OK;
}

// Used by the main export function to filter excluded global classes, extensions
// and UIDs based on excluded resources configured in the export preset.
EditorExportPlatform::FilteredCache EditorExportPlatform::_get_filtered_cache(const HashSet<String> &in_paths) {
	FilteredCache result;

	HashSet<String> extension_list_lines;
	Ref<FileAccess> ext_file = FileAccess::open(NativeExtension::get_extension_list_config_file(), FileAccess::READ);
	if (ext_file.is_valid()) {
		while (!ext_file->eof_reached()) {
			String line = ext_file->get_line().strip_edges();
			extension_list_lines.insert(line);
		}
	}

	HashMap<String, Dictionary> class_by_path;
	Ref<ConfigFile> global_class_cf;
	global_class_cf.instantiate();
	if (global_class_cf->load(ProjectSettings::get_singleton()->get_global_class_list_path()) == OK) {
		Array original_list = global_class_cf->get_value("", "list", Array());
		class_by_path.reserve(original_list.size());
		for (const Variant &item : original_list) {
			const Dictionary &class_dict = item;
			CONTINUE_IF(!class_dict.has("path"));
			class_by_path[class_dict["path"]] = class_dict;
		}
	}

	Vector<String> extension_lines;
	Array global_class_list;
	Vector<Pair<ResourceUID::ID, String>> uid_entries;
	extension_lines.reserve(extension_list_lines.size());
	global_class_list.reserve(class_by_path.size());
	uid_entries.reserve(in_paths.size());

	for (const String &path : in_paths) {
		if (extension_list_lines.has(path)) {
			extension_lines.push_back(path);
		}
		if (class_by_path.has(path)) {
			global_class_list.push_back(class_by_path[path]);
		}
		ResourceUID::ID uid = EditorFileSystem::get_singleton()->get_file_uid(path);
		if (uid != ResourceUID::INVALID_ID) {
			uid_entries.push_back(Pair<ResourceUID::ID, String>(uid, path));
		}
	}

	// Encode extensions.
	for (const String &line : extension_lines) {
		result.extension_list.append_array(line.to_utf8_buffer());
		result.extension_list.append('\n');
	}

	// Encode global classes.
	global_class_cf->set_value("", "list", global_class_list);
	result.global_class_list = global_class_cf->encode_to_text().to_utf8_buffer();

	// Encode UIDs.
	result.uids = ResourceUID::encode_binary_cache(uid_entries);

	return result;
}

Error EditorExportPlatform::_pack_add_shared_object(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so) {
	PackData *pack_data = (PackData *)in_userdata;
	if (pack_data->so_files) {
		pack_data->so_files->push_back(in_so);
	}

	return OK;
}

Error EditorExportPlatform::_remove_pack_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const String &in_path) {
	PackData *pd = (PackData *)in_userdata;

	SavedData sd;
	sd.path_utf8 = in_path.utf8();
	sd.ofs = pd->f->get_position();
	sd.size = 0;
	sd.removal = true;

	// This padding will likely never be added, as we should already be aligned when removals are added.
	int pad = _get_pad(PCK_PADDING, pd->f->get_position());
	for (int i = 0; i < pad; i++) {
		pd->f->store_8(0);
	}

	sd.md5.resize_initialized(16);

	pd->file_ofs.push_back(sd);

	return OK;
}

Error EditorExportPlatform::_zip_add_shared_object(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so) {
	ZipData *zip_data = (ZipData *)in_userdata;
	if (zip_data->so_files) {
		zip_data->so_files->push_back(in_so);
	}

	return OK;
}

void EditorExportPlatform::zip_folder_recursive(zipFile &in_zip, const String &in_root_path, const String &in_folder, const String &in_pkg_name) {
	String dir = in_folder.is_empty() ? in_root_path : in_root_path.path_join(in_folder);

	Ref<DirAccess> da = DirAccess::open(dir);
	RETURN_IF(da.is_null());

	da->list_dir_begin();
	String f = da->get_next();
	while (!f.is_empty()) {
		if (f == "." || f == "..") {
			f = da->get_next();
			continue;
		}
		if (da->is_link(f)) {
			OS::DateTime dt = OS::get_singleton()->get_datetime();

			zip_fileinfo zipfi;
			zipfi.tmz_date.tm_year = dt.year;
			zipfi.tmz_date.tm_mon = dt.month - 1; // Note: "tm" month range - 0..11, Orblit month range - 1..12, https://www.cplusplus.com/reference/ctime/tm/
			zipfi.tmz_date.tm_mday = dt.day;
			zipfi.tmz_date.tm_hour = dt.hour;
			zipfi.tmz_date.tm_min = dt.minute;
			zipfi.tmz_date.tm_sec = dt.second;
			zipfi.dosDate = 0;
			// 0120000: symbolic link type
			// 0000755: permissions rwxr-xr-x
			// 0000644: permissions rw-r--r--
			uint32_t _mode = 0120644;
			zipfi.external_fa = (_mode << 16L) | ((_mode & 0200) ? 0 : 1); // UUUUUUUUUUUUUUUU0000000000ADVSHR: Unix permissions (U) + DOS read-only flag (R).
			zipfi.internal_fa = 0;

			zipOpenNewFileInZip4(in_zip,
					in_folder.path_join(f).utf8().get_data(),
					&zipfi,
					nullptr,
					0,
					nullptr,
					0,
					nullptr,
					Z_DEFLATED,
					Z_DEFAULT_COMPRESSION,
					0,
					-MAX_WBITS,
					DEF_MEM_LEVEL,
					Z_DEFAULT_STRATEGY,
					nullptr,
					0,
					0x0314, // "version made by", 0x03 - Unix, 0x14 - ZIP specification version 2.0, required to store Unix file permissions
					1 << 11); // Bit 11 is the language encoding flag. When set, filename and comment fields must be encoded using UTF-8.

			const CharString target_utf8 = da->read_link(f).utf8();
			zipWriteInFileInZip(in_zip, target_utf8.get_data(), target_utf8.size());
			zipCloseFileInZip(in_zip);
		} else if (da->current_is_dir()) {
			zip_folder_recursive(in_zip, in_root_path, in_folder.path_join(f), in_pkg_name);
		} else {
			bool _is_executable = is_executable(dir.path_join(f));

			OS::DateTime dt = OS::get_singleton()->get_datetime();

			zip_fileinfo zipfi;
			zipfi.tmz_date.tm_year = dt.year;
			zipfi.tmz_date.tm_mon = dt.month - 1; // Note: "tm" month range - 0..11, Orblit month range - 1..12, https://www.cplusplus.com/reference/ctime/tm/
			zipfi.tmz_date.tm_mday = dt.day;
			zipfi.tmz_date.tm_hour = dt.hour;
			zipfi.tmz_date.tm_min = dt.minute;
			zipfi.tmz_date.tm_sec = dt.second;
			zipfi.dosDate = 0;
			// 0100000: regular file type
			// 0000755: permissions rwxr-xr-x
			// 0000644: permissions rw-r--r--
			uint32_t _mode = (_is_executable ? 0100755 : 0100644);
			zipfi.external_fa = (_mode << 16L) | ((_mode & 0200) ? 0 : 1); // UUUUUUUUUUUUUUUU0000000000ADVSHR: Unix permissions (U) + DOS read-only flag (R).
			zipfi.internal_fa = 0;

			zipOpenNewFileInZip4(in_zip,
					in_folder.path_join(f).utf8().get_data(),
					&zipfi,
					nullptr,
					0,
					nullptr,
					0,
					nullptr,
					Z_DEFLATED,
					Z_DEFAULT_COMPRESSION,
					0,
					-MAX_WBITS,
					DEF_MEM_LEVEL,
					Z_DEFAULT_STRATEGY,
					nullptr,
					0,
					0x0314, // "version made by", 0x03 - Unix, 0x14 - ZIP specification version 2.0, required to store Unix file permissions
					1 << 11); // Bit 11 is the language encoding flag. When set, filename and comment fields must be encoded using UTF-8.

			Ref<FileAccess> fa = FileAccess::open(dir.path_join(f), FileAccess::READ);
			if (fa.is_null()) {
				add_message(EXPORT_MESSAGE_ERROR, TTR("ZIP Creation"), vformat(TTR("Could not open file to read from path \"%s\"."), dir.path_join(f)));
				return;
			}
			const int bufsize = 16384;
			uint8_t buf[bufsize];

			while (true) {
				uint64_t got = fa->get_buffer(buf, bufsize);
				if (got == 0) {
					break;
				}
				zipWriteInFileInZip(in_zip, buf, got);
			}

			zipCloseFileInZip(in_zip);
		}
		f = da->get_next();
	}
	da->list_dir_end();
}

Dictionary EditorExportPlatform::_save_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, bool in_embed) {
	Vector<SharedObject> so_files;
	int64_t embedded_start = 0;
	int64_t embedded_size = 0;
	Error err_code = save_pack(in_preset, in_debug, in_path, &so_files, nullptr, nullptr, in_embed, &embedded_start, &embedded_size);

	Dictionary ret;
	ret["result"] = err_code;
	if (err_code == OK) {
		Array arr;
		for (const SharedObject &E : so_files) {
			Dictionary so;
			so["path"] = E.path;
			so["tags"] = E.tags;
			so["target_folder"] = E.target;
			arr.push_back(so);
		}
		ret["so_files"] = arr;
		if (in_embed) {
			ret["embedded_start"] = embedded_start;
			ret["embedded_size"] = embedded_size;
		}
	}

	return ret;
}

Dictionary EditorExportPlatform::_save_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path) {
	Vector<SharedObject> so_files;
	Error err_code = save_zip(in_preset, in_debug, in_path, &so_files);

	Dictionary ret;
	ret["result"] = err_code;
	if (err_code == OK) {
		Array arr;
		for (const SharedObject &E : so_files) {
			Dictionary so;
			so["path"] = E.path;
			so["tags"] = E.tags;
			so["target_folder"] = E.target;
			arr.push_back(so);
		}
		ret["so_files"] = arr;
	}

	return ret;
}

Dictionary EditorExportPlatform::_save_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path) {
	Vector<SharedObject> so_files;
	Error err_code = save_pack_patch(in_preset, in_debug, in_path, &so_files);

	Dictionary ret;
	ret["result"] = err_code;
	if (err_code == OK) {
		Array arr;
		for (const SharedObject &E : so_files) {
			Dictionary so;
			so["path"] = E.path;
			so["tags"] = E.tags;
			so["target_folder"] = E.target;
			arr.push_back(so);
		}
		ret["so_files"] = arr;
	}

	return ret;
}

Dictionary EditorExportPlatform::_save_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path) {
	Vector<SharedObject> so_files;
	Error err_code = save_zip_patch(in_preset, in_debug, in_path, &so_files);

	Dictionary ret;
	ret["result"] = err_code;
	if (err_code == OK) {
		Array arr;
		for (const SharedObject &E : so_files) {
			Dictionary so;
			so["path"] = E.path;
			so["tags"] = E.tags;
			so["target_folder"] = E.target;
			arr.push_back(so);
		}
		ret["so_files"] = arr;
	}

	return ret;
}

bool EditorExportPlatform::_store_header(Ref<FileAccess> in_fd, bool in_enc, bool in_sparse_arg, uint64_t &out_file_base_ofs, uint64_t &out_dir_base_ofs, const String &in_salt) {
	in_fd->store_32(PACK_HEADER_MAGIC);
	in_fd->store_32(PACK_FORMAT_VERSION);
	in_fd->store_32(ORBLIT_VERSION_MAJOR);
	in_fd->store_32(ORBLIT_VERSION_MINOR);
	in_fd->store_32(ORBLIT_VERSION_PATCH);

	uint32_t pack_flags = PACK_REL_FILEBASE;
	if (in_enc) {
		pack_flags |= PACK_DIR_ENCRYPTED;
	}
	if (in_sparse_arg) {
		pack_flags |= PACK_SPARSE_BUNDLE;
	}
	in_fd->store_32(pack_flags); // Flags.

	out_file_base_ofs = in_fd->get_position();
	in_fd->store_64(0); // Files base offset.

	out_dir_base_ofs = in_fd->get_position();
	in_fd->store_64(0); // Directory offset.

	if (in_enc && in_sparse_arg && in_salt.length() == 32) {
		CharString cs = in_salt.latin1();
		in_fd->store_buffer((const uint8_t *)cs.ptr(), 32);
	} else {
		for (int i = 0; i < 8; i++) {
			// Reserved.
			in_fd->store_32(0);
		}
	}

	for (int i = 0; i < 8; i++) {
		// Reserved.
		in_fd->store_32(0);
	}
	return true;
}

bool EditorExportPlatform::_encrypt_and_store_directory(Ref<FileAccess> in_fd, PackData &in_pack_data, const Vector<uint8_t> &in_key, uint64_t in_seed, uint64_t in_file_base) {
	Ref<FileAccessEncrypted> fae;
	Ref<FileAccess> fhead = in_fd;

	fhead->store_32(in_pack_data.file_ofs.size()); //amount of files

	if (!in_key.is_empty()) {
		uint64_t seed = in_seed;
		fae.instantiate();
		if (fae.is_null()) {
			return false;
		}

		Vector<uint8_t> iv;
		if (seed != 0) {
			for (int i = 0; i < in_pack_data.file_ofs.size(); i++) {
				for (int64_t j = 0; j < in_pack_data.file_ofs[i].path_utf8.length(); j++) {
					seed = ((seed << 5) + seed) ^ in_pack_data.file_ofs[i].path_utf8.get_data()[j];
				}
				for (int64_t j = 0; j < in_pack_data.file_ofs[i].md5.size(); j++) {
					seed = ((seed << 5) + seed) ^ in_pack_data.file_ofs[i].md5[j];
				}
				seed = ((seed << 5) + seed) ^ (in_pack_data.file_ofs[i].ofs - in_file_base);
				seed = ((seed << 5) + seed) ^ in_pack_data.file_ofs[i].size;
			}

			RandomPCG rng = RandomPCG(seed);
			iv.resize(16);
			for (int i = 0; i < 16; i++) {
				iv.write[i] = rng.rand() % 256;
			}
		}

		Error err = fae->open_and_parse(fhead, in_key, FileAccessEncrypted::MODE_WRITE_AES256, false, iv);
		if (err != OK) {
			return false;
		}

		fhead = fae;
	}
	for (int i = 0; i < in_pack_data.file_ofs.size(); i++) {
		uint32_t string_len = in_pack_data.file_ofs[i].path_utf8.length();
		uint32_t pad = _get_pad(4, string_len);

		fhead->store_32(string_len + pad);
		fhead->store_buffer((const uint8_t *)in_pack_data.file_ofs[i].path_utf8.get_data(), string_len);
		for (uint32_t j = 0; j < pad; j++) {
			fhead->store_8(0);
		}

		fhead->store_64(in_pack_data.file_ofs[i].ofs - in_file_base);
		fhead->store_64(in_pack_data.file_ofs[i].size); // pay attention here, this is where file is
		fhead->store_buffer(in_pack_data.file_ofs[i].md5.ptr(), 16); //also save md5 for file
		uint32_t flags = 0;
		if (in_pack_data.file_ofs[i].encrypted) {
			flags |= PACK_FILE_ENCRYPTED;
		}
		if (in_pack_data.file_ofs[i].removal) {
			flags |= PACK_FILE_REMOVAL;
		}
		if (in_pack_data.file_ofs[i].delta) {
			flags |= PACK_FILE_DELTA;
		}
		fhead->store_32(flags);
	}

	if (fae.is_valid()) {
		fhead.unref();
		fae.unref();
	}
	return true;
}

Error EditorExportPlatform::save_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files, SaveFileFunction in_save_func, RemoveFileFunction in_remove_func, bool in_embed, int64_t *out_embedded_start, int64_t *out_embedded_size) {
	EditorProgress ep("savepack", TTR("Packing"), 102, true);

	if (in_save_func == nullptr) {
		in_save_func = _save_pack_file;
	}

	// Create the temporary export directory if it doesn't exist.
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	da->make_dir_recursive(EditorPaths::get_singleton()->get_temp_dir());

	Ref<FileAccess> f;
	int64_t embed_pos = 0;
	if (!in_embed) {
		// Regular output to separate PCK file.
		f = FileAccess::open(in_path, FileAccess::WRITE);
		if (f.is_null()) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), vformat(TTR("Can't open file for writing at path \"%s\"."), in_path));
			return ERR_CANT_CREATE;
		}
	} else {
		// Append to executable.
		f = FileAccess::open(in_path, FileAccess::READ_WRITE);
		if (f.is_null()) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), vformat(TTR("Can't open file for reading-writing at path \"%s\"."), in_path));
			return ERR_FILE_CANT_OPEN;
		}

		f->seek_end();
		embed_pos = f->get_position();

		if (out_embedded_start) {
			*out_embedded_start = embed_pos;
		}

		// Ensure embedded PCK starts at a 64-bit multiple
		int pad = _get_pad(8, f->get_position());
		for (int i = 0; i < pad; i++) {
			f->store_8(0);
		}
	}

	int64_t pck_start_pos = f->get_position();
	uint64_t file_base_ofs = 0;
	uint64_t dir_base_ofs = 0;

	_store_header(f, in_preset->get_enc_pck() && in_preset->get_enc_directory(), false, file_base_ofs, dir_base_ofs, String());

	// Align for first file.
	int file_padding = _get_pad(PCK_PADDING, f->get_position());
	for (int i = 0; i < file_padding; i++) {
		f->store_8(0);
	}

	uint64_t file_base = f->get_position();
	f->seek(file_base_ofs);
	f->store_64(file_base - pck_start_pos); // Update files base.
	f->seek(file_base);

	// Write files.
	PackData pd;
	pd.ep = &ep;
	pd.f = f;
	pd.so_files = in_so_files;
	pd.path = in_path;

	Error err = export_project_files(in_preset, in_debug, in_save_func, in_remove_func, &pd, _pack_add_shared_object);

	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("Failed to export project files."));
		return err;
	}

	if (pd.file_ofs.is_empty()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("No files or changes to export."));
		return FAILED;
	}

	pd.file_ofs.sort(); // Do sort, so we can do binary search later (where ?).

	int dir_padding = _get_pad(PCK_PADDING, f->get_position());
	for (int i = 0; i < dir_padding; i++) {
		f->store_8(0);
	}

	// Write directory.
	uint64_t dir_offset = f->get_position();
	f->seek(dir_base_ofs);
	f->store_64(dir_offset - pck_start_pos);
	f->seek(dir_offset);

	Vector<uint8_t> key;
	if (in_preset->get_enc_pck() && in_preset->get_enc_directory()) {
		key = in_preset->resolve_script_encryption_key();
	}

	if (!_encrypt_and_store_directory(f, pd, key, in_preset->get_seed(), file_base)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("Can't create encrypted file."));
		return ERR_CANT_CREATE;
	}

	if (in_embed) {
		// Ensure embedded data ends at a 64-bit multiple.
		uint64_t embed_end = f->get_position() - embed_pos + 12;
		uint64_t pad = _get_pad(8, embed_end);
		for (uint64_t i = 0; i < pad; i++) {
			f->store_8(0);
		}

		uint64_t pck_size = f->get_position() - pck_start_pos;
		f->store_64(pck_size);
		f->store_32(PACK_HEADER_MAGIC);

		if (out_embedded_size) {
			*out_embedded_size = f->get_position() - embed_pos;
		}
	}
	f->close();

	return OK;
}

Error EditorExportPlatform::save_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files, bool in_embed, int64_t *out_embedded_start, int64_t *out_embedded_size) {
	return save_pack(in_preset, in_debug, in_path, in_so_files, _save_pack_patch_file, _remove_pack_file, in_embed, out_embedded_start, out_embedded_size);
}

Error EditorExportPlatform::save_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files, SaveFileFunction in_save_func) {
	EditorProgress ep("savezip", TTR("Packing"), 102, true);

	if (in_save_func == nullptr) {
		in_save_func = _save_zip_file;
	}

	String tmppath = EditorPaths::get_singleton()->get_temp_dir().path_join("packtmp");

	Ref<FileAccess> io_fa;
	zlib_filefunc_def io = zipio_create_io(&io_fa);
	zipFile zip = zipOpen2(tmppath.utf8().get_data(), APPEND_STATUS_CREATE, nullptr, &io);

	ZipData zd;
	zd.ep = &ep;
	zd.zip = zip;
	zd.so_files = in_so_files;

	Error err = export_project_files(in_preset, in_debug, in_save_func, nullptr, &zd, _zip_add_shared_object);
	if (err != OK && err != ERR_SKIP) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save ZIP"), TTR("Failed to export project files."));
		zipClose(zip, nullptr);
		return err;
	}

	zipClose(zip, nullptr);

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);

	if (zd.file_count == 0) {
		da->remove(tmppath);
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("No files or changes to export."));
		return FAILED;
	}

	err = da->rename(tmppath, in_path);
	if (err != OK) {
		da->remove(tmppath);
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save ZIP"), vformat(TTR("Failed to move temporary file \"%s\" to \"%s\"."), tmppath, in_path));
		return err;
	}

	return OK;
}

Error EditorExportPlatform::save_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files) {
	return save_zip(in_preset, in_debug, in_path, in_so_files, _save_zip_patch_file);
}

Error EditorExportPlatform::export_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);
	return save_pack(in_preset, in_debug, in_path);
}

Error EditorExportPlatform::export_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);
	return save_zip(in_preset, in_debug, in_path);
}

Error EditorExportPlatform::export_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);
	RETURN_IF_ERROR(_load_patches(in_preset, in_patches.is_empty() ? in_preset->get_patches() : in_patches));
	Error err = save_pack_patch(in_preset, in_debug, in_path);
	_unload_patches();
	return err;
}

Error EditorExportPlatform::export_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, const Vector<String> &in_patches, BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg);
	RETURN_IF_ERROR(_load_patches(in_preset, in_patches.is_empty() ? in_preset->get_patches() : in_patches));
	Error err = save_zip_patch(in_preset, in_debug, in_path);
	_unload_patches();
	return err;
}

Vector<String> EditorExportPlatform::gen_export_flags(BitField<EditorExportPlatform::DebugFlags> in_flags_arg) {
	Vector<String> ret;
	String host = GET_EDITOR_SETTING("network/debug/remote_host");
	int remote_port = (int)GET_EDITOR_SETTING("network/debug/remote_port");

	if (get_name() == "Android" && EditorSettings::get_singleton()->has_setting("export/android/use_wifi_for_remote_debug") && GET_EDITOR_SETTING("export/android/use_wifi_for_remote_debug")) {
		host = GET_EDITOR_SETTING("export/android/wifi_remote_debug_host");
	} else if (in_flags_arg.has_flag(DEBUG_FLAG_REMOTE_DEBUG_LOCALHOST)) {
		host = "localhost";
	}

	if (in_flags_arg.has_flag(DEBUG_FLAG_DUMB_CLIENT)) {
		int port = GET_EDITOR_SETTING("filesystem/file_server/port");
		String passwd = GET_EDITOR_SETTING("filesystem/file_server/password");
		ret.push_back("--remote-fs");
		ret.push_back(host + ":" + itos(port));
		if (!passwd.is_empty()) {
			ret.push_back("--remote-fs-password");
			ret.push_back(passwd);
		}
	}

	if (in_flags_arg.has_flag(DEBUG_FLAG_REMOTE_DEBUG)) {
		ret.push_back("--remote-debug");

		ret.push_back(get_debug_protocol() + host + ":" + String::num_int64(remote_port));

		List<String> breakpoints;
		ScriptEditor::get_singleton()->get_breakpoints(&breakpoints);

		if (breakpoints.size()) {
			ret.push_back("--breakpoints");
			String bpoints;
			for (List<String>::Element *E = breakpoints.front(); E; E = E->next()) {
				bpoints += E->get().replace(" ", "%20");
				if (E->next()) {
					bpoints += ",";
				}
			}

			ret.push_back(bpoints);
		}
	}

	if (in_flags_arg.has_flag(DEBUG_FLAG_VIEW_COLLISIONS)) {
		ret.push_back("--debug-collisions");
	}

	if (in_flags_arg.has_flag(DEBUG_FLAG_VIEW_NAVIGATION)) {
		ret.push_back("--debug-navigation");
	}
	return ret;
}

bool EditorExportPlatform::can_export(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug) const {
	bool valid = true;

	String templates_error;
	valid = valid && has_valid_export_configuration(in_preset, templates_error, out_missing_templates, in_debug);

	if (!templates_error.is_empty()) {
		out_error_arg += templates_error;
	}

	String export_plugins_warning;
	Vector<Ref<EditorExportPlugin>> export_plugins = EditorExport::get_singleton()->get_export_plugins();
	for (int i = 0; i < export_plugins.size(); i++) {
		Ref<EditorExportPlatform> export_platform = Ref<EditorExportPlatform>(this);
		if (!export_plugins[i]->supports_platform(export_platform)) {
			continue;
		}

		String plugin_warning = export_plugins.write[i]->_has_valid_export_configuration(export_platform, in_preset);
		if (!plugin_warning.is_empty()) {
			export_plugins_warning += plugin_warning;
		}
	}

	if (!export_plugins_warning.is_empty()) {
		out_error_arg += export_plugins_warning;
	}

	String project_configuration_error;
	valid = valid && has_valid_project_configuration(in_preset, project_configuration_error);

	if (!project_configuration_error.is_empty()) {
		out_error_arg += project_configuration_error;
	}

	return valid;
}

Error EditorExportPlatform::ssh_run_on_remote(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, String *out_out, int in_port_fwd) const {
	String ssh_path = GET_EDITOR_SETTING("export/ssh/ssh");
	if (ssh_path.is_empty()) {
		ssh_path = "ssh";
	}

	List<String> args;
	args.push_back("-p");
	args.push_back(in_port_arg);
	args.push_back("-q");
	args.push_back("-o");
	args.push_back("LogLevel=error");
	args.push_back("-o");
	args.push_back("BatchMode=yes");
	args.push_back("-o");
	args.push_back("StrictHostKeyChecking=no");
	for (const String &E : in_ssh_args) {
		args.push_back(E);
	}
	if (in_port_fwd > 0) {
		args.push_back("-R");
		args.push_back(vformat("%d:localhost:%d", in_port_fwd, in_port_fwd));
	}
	args.push_back(in_host);
	args.push_back(in_cmd_args);

	String out;
	int exit_code = -1;

	if (OS::get_singleton()->is_stdout_verbose()) {
		OS::get_singleton()->print("Executing: %s", ssh_path.utf8().get_data());
		for (const String &arg : args) {
			OS::get_singleton()->print(" %s", arg.utf8().get_data());
		}
		OS::get_singleton()->print("\n");
	}

	Error err = OS::get_singleton()->execute(ssh_path, args, &out, &exit_code, true);
	if (out.is_empty()) {
		print_verbose(vformat("Exit code: %d", exit_code));
	} else {
		print_verbose(vformat("Exit code: %d, Output: %s", exit_code, out.replace("\r\n", "\n")));
	}
	if (out_out) {
		*out_out = out.replace("\r\n", "\n").get_slicec('\n', 0);
	}
	if (err != OK) {
		return err;
	} else if (exit_code != 0) {
		if (!out.is_empty()) {
			print_line(out);
		}
		return FAILED;
	}
	return OK;
}

Error EditorExportPlatform::ssh_run_on_remote_no_wait(const String &in_host, const String &in_port_arg, const Vector<String> &in_ssh_args, const String &in_cmd_args, ProcessID *out_pid, int in_port_fwd) const {
	String ssh_path = GET_EDITOR_SETTING("export/ssh/ssh");
	if (ssh_path.is_empty()) {
		ssh_path = "ssh";
	}

	List<String> args;
	args.push_back("-p");
	args.push_back(in_port_arg);
	args.push_back("-q");
	args.push_back("-o");
	args.push_back("LogLevel=error");
	args.push_back("-o");
	args.push_back("BatchMode=yes");
	args.push_back("-o");
	args.push_back("StrictHostKeyChecking=no");
	for (const String &E : in_ssh_args) {
		args.push_back(E);
	}
	if (in_port_fwd > 0) {
		args.push_back("-R");
		args.push_back(vformat("%d:localhost:%d", in_port_fwd, in_port_fwd));
	}
	args.push_back(in_host);
	args.push_back(in_cmd_args);

	if (OS::get_singleton()->is_stdout_verbose()) {
		OS::get_singleton()->print("Executing: %s", ssh_path.utf8().get_data());
		for (const String &arg : args) {
			OS::get_singleton()->print(" %s", arg.utf8().get_data());
		}
		OS::get_singleton()->print("\n");
	}

	return OS::get_singleton()->create_process(ssh_path, args, out_pid);
}

Error EditorExportPlatform::ssh_push_to_remote(const String &in_host, const String &in_port_arg, const Vector<String> &in_scp_args, const String &in_src_file, const String &in_dst_file) const {
	String scp_path = GET_EDITOR_SETTING("export/ssh/scp");
	if (scp_path.is_empty()) {
		scp_path = "scp";
	}

	List<String> args;
	args.push_back("-P");
	args.push_back(in_port_arg);
	args.push_back("-q");
	args.push_back("-o");
	args.push_back("LogLevel=error");
	args.push_back("-o");
	args.push_back("BatchMode=yes");
	args.push_back("-o");
	args.push_back("StrictHostKeyChecking=no");
	for (const String &E : in_scp_args) {
		args.push_back(E);
	}
	args.push_back(in_src_file);
	args.push_back(vformat("%s:%s", in_host, in_dst_file));

	String out;
	int exit_code = -1;

	if (OS::get_singleton()->is_stdout_verbose()) {
		OS::get_singleton()->print("Executing: %s", scp_path.utf8().get_data());
		for (const String &arg : args) {
			OS::get_singleton()->print(" %s", arg.utf8().get_data());
		}
		OS::get_singleton()->print("\n");
	}

	RETURN_IF_ERROR(OS::get_singleton()->execute(scp_path, args, &out, &exit_code, true));
	if (exit_code != 0) {
		if (!out.is_empty()) {
			print_line(out);
		}
		return FAILED;
	}
	return OK;
}

Array EditorExportPlatform::get_current_presets() const {
	Array ret;
	for (int i = 0; i < EditorExport::get_singleton()->get_export_preset_count(); i++) {
		Ref<EditorExportPreset> ep = EditorExport::get_singleton()->get_export_preset(i);
		if (ep->get_platform() == this) {
			ret.push_back(ep);
		}
	}
	return ret;
}

String EditorExportPlatform::simplify_path(const String &in_path) {
	if (in_path.begins_with("uid://")) {
		const String path = ResourceUID::uid_to_path(in_path);
		print_verbose(vformat(R"(UID-referenced exported file name "%s" was replaced with "%s".)", in_path, path));
		return path.simplify_path();
	} else {
		return in_path.simplify_path();
	}
}

Variant EditorExportPlatform::get_project_setting(const Ref<EditorExportPreset> &in_preset, const StringName &in_name_arg) {
	if (in_preset.is_valid()) {
		return in_preset->get_project_setting(in_name_arg);
	} else {
		return GET_PROJECT_SETTING(in_name_arg);
	}
}

void EditorExportPlatform::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_os_name"), &EditorExportPlatform::get_os_name);

	ClassRegistry::bind_method(D_METHOD("create_preset"), &EditorExportPlatform::create_preset);

	ClassRegistry::bind_method(D_METHOD("find_export_template", "template_file_name"), &EditorExportPlatform::_find_export_template);
	ClassRegistry::bind_method(D_METHOD("get_current_presets"), &EditorExportPlatform::get_current_presets);

	ClassRegistry::bind_method(D_METHOD("save_pack", "preset", "debug", "path", "embed"), &EditorExportPlatform::_save_pack, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("save_zip", "preset", "debug", "path"), &EditorExportPlatform::_save_zip);
	ClassRegistry::bind_method(D_METHOD("save_pack_patch", "preset", "debug", "path"), &EditorExportPlatform::_save_pack_patch);
	ClassRegistry::bind_method(D_METHOD("save_zip_patch", "preset", "debug", "path"), &EditorExportPlatform::_save_zip_patch);

	ClassRegistry::bind_method(D_METHOD("gen_export_flags", "flags"), &EditorExportPlatform::gen_export_flags);

	ClassRegistry::bind_method(D_METHOD("export_project_files", "preset", "debug", "save_cb", "shared_cb"), &EditorExportPlatform::_export_project_files, DEFVAL(Callable()));

	ClassRegistry::bind_method(D_METHOD("export_project", "preset", "debug", "path", "flags", "notify"), &EditorExportPlatform::export_project, DEFVAL(0), DEFVAL(true));
	ClassRegistry::bind_method(D_METHOD("export_pack", "preset", "debug", "path", "flags"), &EditorExportPlatform::export_pack, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("export_zip", "preset", "debug", "path", "flags"), &EditorExportPlatform::export_zip, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("export_pack_patch", "preset", "debug", "path", "patches", "flags"), &EditorExportPlatform::export_pack_patch, DEFVAL(PackedStringArray()), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("export_zip_patch", "preset", "debug", "path", "patches", "flags"), &EditorExportPlatform::export_zip_patch, DEFVAL(PackedStringArray()), DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("clear_messages"), &EditorExportPlatform::clear_messages);
	ClassRegistry::bind_method(D_METHOD("add_message", "type", "category", "message"), &EditorExportPlatform::add_message);
	ClassRegistry::bind_method(D_METHOD("get_message_count"), &EditorExportPlatform::get_message_count);

	ClassRegistry::bind_method(D_METHOD("get_message_type", "index"), &EditorExportPlatform::_get_message_type);
	ClassRegistry::bind_method(D_METHOD("get_message_category", "index"), &EditorExportPlatform::_get_message_category);
	ClassRegistry::bind_method(D_METHOD("get_message_text", "index"), &EditorExportPlatform::_get_message_text);
	ClassRegistry::bind_method(D_METHOD("get_worst_message_type"), &EditorExportPlatform::get_worst_message_type);

	ClassRegistry::bind_method(D_METHOD("ssh_run_on_remote", "host", "port", "ssh_arg", "cmd_args", "output", "port_fwd"), &EditorExportPlatform::_ssh_run_on_remote, DEFVAL(Array()), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("ssh_run_on_remote_no_wait", "host", "port", "ssh_args", "cmd_args", "port_fwd"), &EditorExportPlatform::_ssh_run_on_remote_no_wait, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("ssh_push_to_remote", "host", "port", "scp_args", "src_file", "dst_file"), &EditorExportPlatform::ssh_push_to_remote);

	ClassRegistry::bind_method(D_METHOD("get_internal_export_files", "preset", "debug"), &EditorExportPlatform::get_internal_export_files);

	ClassRegistry::bind_static_method("EditorExportPlatform", D_METHOD("get_forced_export_files", "preset"), &EditorExportPlatform::get_forced_export_files, DEFVAL(Ref<EditorExportPreset>()));

	BIND_ENUM_VALUE(EXPORT_MESSAGE_NONE);
	BIND_ENUM_VALUE(EXPORT_MESSAGE_INFO);
	BIND_ENUM_VALUE(EXPORT_MESSAGE_WARNING);
	BIND_ENUM_VALUE(EXPORT_MESSAGE_ERROR);

	BIND_FLAG_VALUE(DEBUG_FLAG_DUMB_CLIENT);
	BIND_FLAG_VALUE(DEBUG_FLAG_REMOTE_DEBUG);
	BIND_FLAG_VALUE(DEBUG_FLAG_REMOTE_DEBUG_LOCALHOST);
	BIND_FLAG_VALUE(DEBUG_FLAG_VIEW_COLLISIONS);
	BIND_FLAG_VALUE(DEBUG_FLAG_VIEW_NAVIGATION);
}
