/**************************************************************************/
/*  export_plugin.cpp                                                     */

#include "export_plugin.h"

#include "logo_svg.gen.h"
#include "run_icon_svg.gen.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/zip_io.h"
#include "core/os/os.h"
#include "editor/editor_string_names.h"
#include "editor/export/editor_export.h"
#include "editor/file_system/editor_paths.h"
#include "editor/import/resource_importer_texture_settings.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/image_texture.h"

#include "modules/image_formats/svg/image_loader_svg.h"

#include <zlib.h>

Error EditorExportPlatformWeb::_extract_template(const String &in_template, const String &in_dir_arg, const String &in_name_arg, bool pwa) {
	Ref<FileAccess> io_fa;
	zlib_filefunc_def io = zipio_create_io(&io_fa);
	unzFile pkg = unzOpen2(in_template.utf8().get_data(), &io);

	if (!pkg) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Templates"), vformat(TTR("Could not open template for export: \"%s\"."), in_template));
		return ERR_FILE_NOT_FOUND;
	}

	if (unzGoToFirstFile(pkg) != UNZ_OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Templates"), vformat(TTR("Invalid export template: \"%s\"."), in_template));
		unzClose(pkg);
		return ERR_FILE_CORRUPT;
	}

	do {
		//get filename
		unz_file_info info;
		char fname[16384];
		unzGetCurrentFileInfo(pkg, &info, fname, 16384, nullptr, 0, nullptr, 0);

		String file = String::utf8(fname);

		// Skip folders.
		if (file.ends_with("/")) {
			continue;
		}
		CONTINUE_IF_MSG(orblit_unzip_name_escapes(file), vformat("Skipping \"%s\": the name leads outside the target folder.", file));

		// Skip service worker and offline page if not exporting pwa.
		if (!pwa && (file == "orblit.service.worker.js" || file == "orblit.offline.html")) {
			continue;
		}
		Vector<uint8_t> data;
		data.resize(info.uncompressed_size);

		//read
		unzOpenCurrentFile(pkg);
		unzReadCurrentFile(pkg, data.ptrw(), data.size());
		unzCloseCurrentFile(pkg);

		//write
		String dst = in_dir_arg.path_join(file.replace("orblit", in_name_arg));
		Ref<FileAccess> f = FileAccess::open(dst, FileAccess::WRITE);
		if (f.is_null()) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Templates"), vformat(TTR("Could not write file: \"%s\"."), dst));
			unzClose(pkg);
			return ERR_FILE_CANT_WRITE;
		}
		f->store_buffer(data.ptr(), data.size());

	} while (unzGoToNextFile(pkg) == UNZ_OK);
	unzClose(pkg);
	return OK;
}

Error EditorExportPlatformWeb::_write_or_error(const uint8_t *in_content_arg, int in_size_arg, String in_path) {
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::WRITE);
	if (f.is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not write file: \"%s\"."), in_path));
		return ERR_FILE_CANT_WRITE;
	}
	f->store_buffer(in_content_arg, in_size_arg);
	return OK;
}

// One gzip member, because a browser's stream decoder reads one, and streamed so a large pack never sits in memory.
static Error _gzip_stream(FileAccess &in_src, FileAccess &in_dst) {
	constexpr int CHUNK = 1 << 20;
	z_stream strm = {};
	if (deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
		return FAILED;
	}
	Vector<uint8_t> in;
	Vector<uint8_t> out;
	in.resize(CHUNK);
	out.resize(CHUNK);
	int flush = Z_NO_FLUSH;
	int status = Z_OK;
	while (flush != Z_FINISH && status == Z_OK) {
		const uint64_t got = in_src.get_buffer(in.ptrw(), CHUNK);
		flush = got < static_cast<uint64_t>(CHUNK) ? Z_FINISH : Z_NO_FLUSH;
		strm.next_in = in.ptrw();
		strm.avail_in = static_cast<uInt>(got);
		do {
			strm.next_out = out.ptrw();
			strm.avail_out = CHUNK;
			status = deflate(&strm, flush);
			in_dst.store_buffer(out.ptr(), CHUNK - strm.avail_out);
		} while (status == Z_OK && strm.avail_out == 0);
	}
	deflateEnd(&strm);
	// Z_STREAM_END only comes with the last flush, so any other status left a truncated file.
	return status == Z_STREAM_END ? in_dst.get_error() : FAILED;
}

Error EditorExportPlatformWeb::_gzip_in_place(const String &in_path) {
	const String tmp_path = in_path + ".gz.tmp";
	Error err = OK;
	{
		Ref<FileAccess> src = FileAccess::open(in_path, FileAccess::READ, &err);
		Ref<FileAccess> dst = err == OK ? FileAccess::open(tmp_path, FileAccess::WRITE, &err) : Ref<FileAccess>();
		if (err == OK) {
			err = _gzip_stream(**src, **dst);
		}
	}
	if (err == OK) {
		err = DirAccess::rename_absolute(tmp_path, in_path);
	}
	if (err != OK) {
		DirAccess::remove_absolute(tmp_path);
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not compress file: \"%s\"."), in_path.get_file()));
	}
	return err;
}

void EditorExportPlatformWeb::_replace_strings(const HashMap<String, String> &in_replaces, Vector<uint8_t> &out_template) {
	String str_template = String::utf8(reinterpret_cast<const char *>(out_template.ptr()), out_template.size());
	String out;
	Vector<String> lines = str_template.split("\n");
	for (int i = 0; i < lines.size(); i++) {
		String current_line = lines[i];
		for (const KeyValue<String, String> &E : in_replaces) {
			current_line = current_line.replace(E.key, E.value);
		}
		out += current_line + "\n";
	}
	CharString cs = out.utf8();
	out_template.resize(cs.length());
	for (int i = 0; i < cs.length(); i++) {
		out_template.write[i] = cs[i];
	}
}

void EditorExportPlatformWeb::_fix_html(Vector<uint8_t> &in_html, const Ref<EditorExportPreset> &in_preset, const String &in_name_arg, bool in_debug, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, const Vector<SharedObject> in_shared_objects, const Dictionary &in_file_sizes) {
	// Engine.js config
	Dictionary config;
	Array libs;
	for (int i = 0; i < in_shared_objects.size(); i++) {
		libs.push_back(in_shared_objects[i].path.get_file());
	}
	Vector<String> flags = gen_export_flags(in_flags_arg & (~DEBUG_FLAG_DUMB_CLIENT));
	Array args;
	for (int i = 0; i < flags.size(); i++) {
		args.push_back(flags[i]);
	}
	config["canvasResizePolicy"] = in_preset->get("html/canvas_resize_policy");
	config["experimentalVK"] = in_preset->get("html/experimental_virtual_keyboard");
	config["focusCanvas"] = in_preset->get("html/focus_canvas_on_start");
	config["webgpu"] = String(get_project_setting(in_preset, "rendering/renderer/rendering_method")) == "mobile";
	config["nativeExtensionLibs"] = libs;
	config["executable"] = in_name_arg;
	config["args"] = args;
	config["fileSizes"] = in_file_sizes;
	config["ensureCrossOriginIsolationHeaders"] = (bool)in_preset->get("progressive_web_app/ensure_cross_origin_isolation_headers");

	config["orblitPoolSize"] = in_preset->get("threads/orblit_pool_size");
	config["emscriptenPoolSize"] = in_preset->get("threads/emscripten_pool_size");

	String head_include;
	if (in_preset->get("html/export_icon")) {
		head_include += "<link id=\"-gd-engine-icon\" rel=\"icon\" type=\"image/png\" href=\"" + in_name_arg + ".icon.png\" />\n";
		head_include += "<link rel=\"apple-touch-icon\" href=\"" + in_name_arg + ".apple-touch-icon.png\"/>\n";
	}
	if (in_preset->get("progressive_web_app/enabled")) {
		head_include += "<link rel=\"manifest\" href=\"" + in_name_arg + ".manifest.json\">\n";
		config["serviceWorker"] = in_name_arg + ".service.worker.js";
	}

	// Replaces HTML string
	const String str_config = Variant(config).to_json_string();
	const String custom_head_include = in_preset->get("html/head_include");
	HashMap<String, String> replaces;
	replaces["$ORBLIT_URL"] = in_name_arg + ".js";
	replaces["$ORBLIT_PROJECT_NAME"] = get_project_setting(in_preset, "application/config/name");
	replaces["$ORBLIT_HEAD_INCLUDE"] = head_include + custom_head_include;
	replaces["$ORBLIT_CONFIG"] = str_config;
	replaces["$ORBLIT_SPLASH_COLOR"] = "#" + Color(get_project_setting(in_preset, "application/boot_splash/bg_color")).to_html(false);

	Vector<String> orblit_splash_classes;
	orblit_splash_classes.push_back("show-image--" + String(get_project_setting(in_preset, "application/boot_splash/show_image")));
	RenderingSystemEnums::SplashStretchMode boot_splash_stretch_mode = get_project_setting(in_preset, "application/boot_splash/stretch_mode");
	orblit_splash_classes.push_back("fullsize--" + String(((boot_splash_stretch_mode != RenderingSystemEnums::SplashStretchMode::SPLASH_STRETCH_MODE_DISABLED) ? "true" : "false")));
	orblit_splash_classes.push_back("use-filter--" + String(get_project_setting(in_preset, "application/boot_splash/use_filter")));
	replaces["$ORBLIT_SPLASH_CLASSES"] = String(" ").join(orblit_splash_classes);
	replaces["$ORBLIT_SPLASH"] = in_name_arg + ".png";

	if (in_preset->get("variant/thread_support")) {
		replaces["$ORBLIT_THREADS_ENABLED"] = "true";
	} else {
		replaces["$ORBLIT_THREADS_ENABLED"] = "false";
	}

	_replace_strings(replaces, in_html);
}

Error EditorExportPlatformWeb::_add_manifest_icon(const Ref<EditorExportPreset> &in_preset, const String &in_path, const String &in_icon, int in_size_arg, Array &out_arr) {
	const String name = in_path.get_file().get_basename();
	const String icon_name = vformat("%s.%dx%d.png", name, in_size_arg, in_size_arg);
	const String icon_dest = in_path.get_base_dir().path_join(icon_name);

	Ref<Image> icon;
	if (!in_icon.is_empty()) {
		Error err = OK;
		icon = _load_icon_or_splash_image(in_icon, &err);
		if (err != OK || icon.is_null() || icon->is_empty()) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Icon Creation"), vformat(TTR("Could not read file: \"%s\"."), in_icon));
			return err;
		}
		if (icon->get_width() != in_size_arg || icon->get_height() != in_size_arg) {
			icon->resize(in_size_arg, in_size_arg);
		}
	} else {
		icon = _get_project_icon(in_preset);
		icon->resize(in_size_arg, in_size_arg);
	}
	const Error err = icon->save_png(icon_dest);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Icon Creation"), vformat(TTR("Could not write file: \"%s\"."), icon_dest));
		return err;
	}
	Dictionary icon_dict;
	icon_dict["sizes"] = vformat("%dx%d", in_size_arg, in_size_arg);
	icon_dict["type"] = "image/png";
	icon_dict["src"] = icon_name;
	out_arr.push_back(icon_dict);
	return err;
}

Error EditorExportPlatformWeb::_build_pwa(const Ref<EditorExportPreset> &in_preset, const String in_path, const Vector<SharedObject> &in_shared_objects) {
	String proj_name = get_project_setting(in_preset, "application/config/name");
	if (proj_name.is_empty()) {
		proj_name = "Orblit Game";
	}

	// Service worker
	const String dir = in_path.get_base_dir();
	const String name = in_path.get_file().get_basename();
	bool extensions = (bool)in_preset->get("variant/extensions_support");
	bool ensure_crossorigin_isolation_headers = (bool)in_preset->get("progressive_web_app/ensure_cross_origin_isolation_headers");
	HashMap<String, String> replaces;
	replaces["___ORBLIT_VERSION___"] = String::num_int64(OS::get_singleton()->get_unix_time()) + "|" + String::num_int64(OS::get_singleton()->get_ticks_usec());
	replaces["___ORBLIT_NAME___"] = proj_name.substr(0, 16);
	replaces["___ORBLIT_OFFLINE_PAGE___"] = name + ".offline.html";
	replaces["___ORBLIT_ENSURE_CROSSORIGIN_ISOLATION_HEADERS___"] = ensure_crossorigin_isolation_headers ? "true" : "false";

	// Files cached during worker install.
	Array cache_files = {
		name + ".html",
		name + ".js",
		name + ".offline.html"
	};
	if (in_preset->get("html/export_icon")) {
		cache_files.push_back(name + ".icon.png");
		cache_files.push_back(name + ".apple-touch-icon.png");
	}

	cache_files.push_back(name + ".audio.worklet.js");
	cache_files.push_back(name + ".audio.position.worklet.js");
	replaces["___ORBLIT_CACHE___"] = Variant(cache_files).to_json_string();

	// Heavy files that are cached on demand.
	Array opt_cache_files = {
		name + ".wasm",
		name + ".opack"
	};
	if (extensions) {
		opt_cache_files.push_back(name + ".side.wasm");
		for (int i = 0; i < in_shared_objects.size(); i++) {
			opt_cache_files.push_back(in_shared_objects[i].path.get_file());
		}
	}
	replaces["___ORBLIT_OPT_CACHE___"] = Variant(opt_cache_files).to_json_string();

	const String sw_path = dir.path_join(name + ".service.worker.js");
	Vector<uint8_t> sw;
	{
		Ref<FileAccess> f = FileAccess::open(sw_path, FileAccess::READ);
		if (f.is_null()) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("PWA"), vformat(TTR("Could not read file: \"%s\"."), sw_path));
			return ERR_FILE_CANT_READ;
		}
		sw.resize(f->get_length());
		f->get_buffer(sw.ptrw(), sw.size());
	}
	_replace_strings(replaces, sw);
	Error err = _write_or_error(sw.ptr(), sw.size(), dir.path_join(name + ".service.worker.js"));
	if (err != OK) {
		// Message is supplied by the subroutine method.
		return err;
	}

	// Custom offline page
	const String offline_page = in_preset->get("progressive_web_app/offline_page");
	if (!offline_page.is_empty()) {
		Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
		const String offline_dest = dir.path_join(name + ".offline.html");
		err = da->copy(ProjectSettings::get_singleton()->globalize_path(offline_page), offline_dest);
		if (err != OK) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("PWA"), vformat(TTR("Could not read file: \"%s\"."), offline_dest));
			return err;
		}
	}

	// Manifest
	const char *modes[4] = { "fullscreen", "standalone", "minimal-ui", "browser" };
	const char *orientations[3] = { "any", "landscape", "portrait" };
	const int display = CLAMP(int(in_preset->get("progressive_web_app/display")), 0, 4);
	const int orientation = CLAMP(int(in_preset->get("progressive_web_app/orientation")), 0, 3);

	Dictionary manifest;
	manifest["name"] = proj_name;
	manifest["start_url"] = "./" + name + ".html";
	manifest["display"] = String::utf8(modes[display]);
	manifest["orientation"] = String::utf8(orientations[orientation]);
	manifest["background_color"] = "#" + in_preset->get("progressive_web_app/background_color").operator Color().to_html(false);

	Array icons_arr;
	const String icon144_path = in_preset->get("progressive_web_app/icon_144x144");
	err = _add_manifest_icon(in_preset, in_path, icon144_path, 144, icons_arr);
	if (err != OK) {
		// Message is supplied by the subroutine method.
		return err;
	}
	const String icon180_path = in_preset->get("progressive_web_app/icon_180x180");
	err = _add_manifest_icon(in_preset, in_path, icon180_path, 180, icons_arr);
	if (err != OK) {
		// Message is supplied by the subroutine method.
		return err;
	}
	const String icon512_path = in_preset->get("progressive_web_app/icon_512x512");
	err = _add_manifest_icon(in_preset, in_path, icon512_path, 512, icons_arr);
	if (err != OK) {
		// Message is supplied by the subroutine method.
		return err;
	}
	manifest["icons"] = icons_arr;

	CharString cs = Variant(manifest).to_json_string().utf8();
	err = _write_or_error((const uint8_t *)cs.get_data(), cs.length(), dir.path_join(name + ".manifest.json"));
	if (err != OK) {
		// Message is supplied by the subroutine method.
		return err;
	}

	return OK;
}

void EditorExportPlatformWeb::get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const {
	if (in_preset->get("vram_texture_compression/for_desktop")) {
		out_features->push_back("s3tc");
		out_features->push_back("bptc");
	}
	if (in_preset->get("vram_texture_compression/for_mobile")) {
		out_features->push_back("etc2");
		out_features->push_back("astc");
	}
	if (!in_preset->is_dedicated_server() && in_preset->get("shader_baker/enabled")) {
		out_features->push_back("shader_baker");
	}
	if (in_preset->get("variant/thread_support").operator bool()) {
		out_features->push_back("threads");
	} else {
		out_features->push_back("nothreads");
	}
	if (in_preset->get("variant/extensions_support").operator bool()) {
		out_features->push_back("web_extensions");
	} else {
		out_features->push_back("web_noextensions");
	}
	out_features->push_back("wasm32");
}

void EditorExportPlatformWeb::get_export_options(List<ExportOption> *out_options) const {
	out_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "custom_template/debug", PROPERTY_HINT_GLOBAL_FILE, "*.zip"), ""));
	out_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "custom_template/release", PROPERTY_HINT_GLOBAL_FILE, "*.zip"), ""));

	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "variant/extensions_support"), false)); // NativeExtension support.
	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "variant/thread_support"), false, true)); // Thread support (i.e. run with or without COEP/COOP headers).
	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "vram_texture_compression/for_desktop"), true)); // S3TC
	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "vram_texture_compression/for_mobile"), false)); // ETC or ETC2, depending on renderer
	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "shader_baker/enabled"), false)); // Only the WebGPU template reads baked shaders.

	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "html/export_icon"), true));
	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "html/compress_download"), true)); // Needs the browser's DecompressionStream.
	out_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "html/custom_html_shell", PROPERTY_HINT_FILE, "*.html"), ""));
	out_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "html/head_include", PROPERTY_HINT_MULTILINE_TEXT, "monospace,no_wrap"), ""));
	out_options->push_back(ExportOption(PropertyInfo(Variant::INT, "html/canvas_resize_policy", PROPERTY_HINT_ENUM, "None,Project,Adaptive"), 2));
	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "html/focus_canvas_on_start"), true));
	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "html/experimental_virtual_keyboard"), false));
	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "progressive_web_app/enabled"), false));
	out_options->push_back(ExportOption(PropertyInfo(Variant::BOOL, "progressive_web_app/ensure_cross_origin_isolation_headers"), true));
	out_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "progressive_web_app/offline_page", PROPERTY_HINT_FILE, "*.html"), ""));
	out_options->push_back(ExportOption(PropertyInfo(Variant::INT, "progressive_web_app/display", PROPERTY_HINT_ENUM, "Fullscreen,Standalone,Minimal UI,Browser"), 1));
	out_options->push_back(ExportOption(PropertyInfo(Variant::INT, "progressive_web_app/orientation", PROPERTY_HINT_ENUM, "Any,Landscape,Portrait"), 0));
	out_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "progressive_web_app/icon_144x144", PROPERTY_HINT_FILE, "*.png,*.webp,*.svg"), ""));
	out_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "progressive_web_app/icon_180x180", PROPERTY_HINT_FILE, "*.png,*.webp,*.svg"), ""));
	out_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "progressive_web_app/icon_512x512", PROPERTY_HINT_FILE, "*.png,*.webp,*.svg"), ""));
	out_options->push_back(ExportOption(PropertyInfo(Variant::COLOR, "progressive_web_app/background_color", PROPERTY_HINT_COLOR_NO_ALPHA), Color()));

	out_options->push_back(ExportOption(PropertyInfo(Variant::INT, "threads/emscripten_pool_size"), 8));
	out_options->push_back(ExportOption(PropertyInfo(Variant::INT, "threads/orblit_pool_size"), 4));
}

bool EditorExportPlatformWeb::get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const {
	bool advanced_options_enabled = in_preset->are_advanced_options_enabled();
	if (in_option == "custom_template/debug" || in_option == "custom_template/release") {
		return advanced_options_enabled;
	}

	if (in_option == "threads/orblit_pool_size" || in_option == "threads/emscripten_pool_size") {
		return in_preset->get("variant/thread_support").operator bool();
	}

	return true;
}

String EditorExportPlatformWeb::get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const {
	if (in_name_arg != "shader_baker/enabled" || !bool(in_preset->get("shader_baker/enabled"))) {
		return String();
	}
	const String export_renderer = GET_PROJECT_SETTING("rendering/renderer/rendering_method.web");
	if (export_renderer == "gl_compatibility") {
		return TTR("\"Shader Baker\" bakes shaders for the WebGPU template. Set \"rendering/renderer/rendering_method.web\" to \"mobile\" first.");
	}
	if (OS::get_singleton()->get_current_rendering_method() != export_renderer) {
		return vformat(TTR("The editor is currently using a different renderer than what the web build will use. \"Shader Baker\" won't be able to include core shaders. Switch to the \"%s\" renderer temporarily to fix this."), export_renderer);
	}
	return String();
}

String EditorExportPlatformWeb::get_name() const {
	return "Web";
}

String EditorExportPlatformWeb::get_os_name() const {
	return "Web";
}

Ref<Texture2D> EditorExportPlatformWeb::get_logo() const {
	return logo;
}

bool EditorExportPlatformWeb::has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug) const {
	String err;
	bool valid = false;
	bool extensions = (bool)in_preset->get("variant/extensions_support");
	bool thread_support = (bool)in_preset->get("variant/thread_support");

	// Look for export templates (first official, and if defined custom templates).
	bool dvalid = exists_export_template(_get_template_name(extensions, thread_support, true), &err);
	bool rvalid = exists_export_template(_get_template_name(extensions, thread_support, false), &err);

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

	if (!err.is_empty()) {
		out_error_arg = err;
	}

	return valid;
}

bool EditorExportPlatformWeb::has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const {
	String err;
	bool valid = true;

	// Validate the project configuration.

	if (in_preset->get("vram_texture_compression/for_mobile")) {
		if (!ResourceImporterTextureSettings::should_import_etc2_astc()) {
			if (EditorNode::is_cmdline_mode()) {
				err += TTR("ETC2/ASTC texture compression is required for Web export. In the Project Settings, search for 'ETC2' in the search field, or enable 'Advanced Settings', and go to Rendering > Textures > VRAM Compression to enable 'Import ETC2 ASTC'.") + "\n";
			}
			valid = false;
		}
	}

	if (!err.is_empty()) {
		out_error_arg = err;
	}

	return valid;
}

List<String> EditorExportPlatformWeb::get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const {
	List<String> list;
	list.push_back("html");
	return list;
}

Error EditorExportPlatformWeb::export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, bool in_notify) {
	ExportNotifier notifier(*this, in_preset, in_debug, in_path, in_flags_arg, in_notify);

	const String custom_debug = in_preset->get("custom_template/debug");
	const String custom_release = in_preset->get("custom_template/release");
	const String custom_html = in_preset->get("html/custom_html_shell");
	const bool export_icon = in_preset->get("html/export_icon");
	const bool pwa = in_preset->get("progressive_web_app/enabled");

	const String base_dir = in_path.get_base_dir();
	const String base_path = in_path.get_basename();
	const String base_name = in_path.get_file().get_basename();

	if (!DirAccess::exists(base_dir)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Target folder does not exist or is inaccessible: \"%s\""), base_dir));
		return ERR_FILE_BAD_PATH;
	}

	// Find the correct template
	String template_path = in_debug ? custom_debug : custom_release;
	template_path = template_path.strip_edges();
	if (template_path.is_empty()) {
		bool extensions = (bool)in_preset->get("variant/extensions_support");
		bool thread_support = (bool)in_preset->get("variant/thread_support");
		template_path = find_export_template(_get_template_name(extensions, thread_support, in_debug));
	}

	if (!template_path.is_empty() && !FileAccess::exists(template_path)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Prepare Templates"), vformat(TTR("Template file not found: \"%s\"."), template_path));
		return ERR_FILE_NOT_FOUND;
	}

	// Export pck and shared objects
	Vector<SharedObject> shared_objects;
	String pck_path = base_path + ".opack";
	Error error = save_pack(in_preset, in_debug, pck_path, &shared_objects);
	if (error != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not write file: \"%s\"."), pck_path));
		return error;
	}

	{
		Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
		for (int i = 0; i < shared_objects.size(); i++) {
			String dst = base_dir.path_join(shared_objects[i].path.get_file());
			error = da->copy(shared_objects[i].path, dst);
			if (error != OK) {
				add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not write file: \"%s\"."), shared_objects[i].path.get_file()));
				return error;
			}
		}
	}

	// Extract templates.
	error = _extract_template(template_path, base_dir, base_name, pwa);
	if (error) {
		// Message is supplied by the subroutine method.
		return error;
	}

	// The loader decodes both files in the page, so the sizes below are the bytes that cross the network.
	if (in_preset->get("html/compress_download")) {
		error = _gzip_in_place(base_path + ".wasm");
		if (error == OK) {
			error = _gzip_in_place(pck_path);
		}
		if (error != OK) {
			return error;
		}
	}

	// Parse generated file sizes (pck and wasm, to help show a meaningful loading bar).
	Dictionary file_sizes;
	Ref<FileAccess> f = FileAccess::open(pck_path, FileAccess::READ);
	if (f.is_valid()) {
		file_sizes[pck_path.get_file()] = (uint64_t)f->get_length();
	}
	f = FileAccess::open(base_path + ".wasm", FileAccess::READ);
	if (f.is_valid()) {
		file_sizes[base_name + ".wasm"] = (uint64_t)f->get_length();
	}

	// Read the HTML shell file (custom or from template).
	const String html_path = custom_html.is_empty() ? base_path + ".html" : custom_html;
	Vector<uint8_t> html;
	f = FileAccess::open(html_path, FileAccess::READ);
	if (f.is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not read HTML shell: \"%s\"."), html_path));
		return ERR_FILE_CANT_READ;
	}
	html.resize(f->get_length());
	f->get_buffer(html.ptrw(), html.size());
	f.unref(); // close file.

	// Generate HTML file with replaced strings.
	_fix_html(html, in_preset, base_name, in_debug, in_flags_arg, shared_objects, file_sizes);
	Error err = _write_or_error(html.ptr(), html.size(), in_path);
	if (err != OK) {
		// Message is supplied by the subroutine method.
		return err;
	}
	html.resize(0);

	// Export splash (why?)
	Ref<Image> splash = _get_project_splash(in_preset);
	const String splash_png_path = base_path + ".png";
	if (splash->save_png(splash_png_path) != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not write file: \"%s\"."), splash_png_path));
		return ERR_FILE_CANT_WRITE;
	}

	// Save a favicon that can be accessed without waiting for the project to finish loading.
	// This way, the favicon can be displayed immediately when loading the page.
	if (export_icon) {
		Ref<Image> favicon = _get_project_icon(in_preset);
		const String favicon_png_path = base_path + ".icon.png";
		if (favicon->save_png(favicon_png_path) != OK) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not write file: \"%s\"."), favicon_png_path));
			return ERR_FILE_CANT_WRITE;
		}
		favicon->resize(180, 180);
		const String apple_icon_png_path = base_path + ".apple-touch-icon.png";
		if (favicon->save_png(apple_icon_png_path) != OK) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export"), vformat(TTR("Could not write file: \"%s\"."), apple_icon_png_path));
			return ERR_FILE_CANT_WRITE;
		}
	}

	// Generate the PWA worker and manifest
	if (pwa) {
		err = _build_pwa(in_preset, in_path, shared_objects);
		if (err != OK) {
			// Message is supplied by the subroutine method.
			return err;
		}
	}

	return OK;
}

bool EditorExportPlatformWeb::poll_export() {
	Ref<EditorExportPreset> preset = EditorExport::get_singleton()->get_runnable_preset_for_platform(this);

	RemoteDebugState prev_remote_debug_state = remote_debug_state;
	remote_debug_state = REMOTE_DEBUG_STATE_UNAVAILABLE;

	if (preset.is_valid()) {
		const bool debug = true;
		// Throwaway variables to pass to validation functions.
		String err;
		bool missing_templates;

		bool valid = has_valid_export_configuration(preset, err, missing_templates, debug) &&
				has_valid_project_configuration(preset, err);

		if (valid) {
			if (server->is_listening()) {
				remote_debug_state = REMOTE_DEBUG_STATE_SERVING;
			} else {
				remote_debug_state = REMOTE_DEBUG_STATE_AVAILABLE;
			}
		}
	}

	if (remote_debug_state != REMOTE_DEBUG_STATE_SERVING && server->is_listening()) {
		server->stop();
	}

	return remote_debug_state != prev_remote_debug_state;
}

Ref<Texture2D> EditorExportPlatformWeb::get_option_icon(int in_index) const {
	Ref<Texture2D> play_icon = EditorExportPlatform::get_option_icon(in_index);

	switch (remote_debug_state) {
		case REMOTE_DEBUG_STATE_UNAVAILABLE: {
			return nullptr;
		} break;

		case REMOTE_DEBUG_STATE_AVAILABLE: {
			switch (in_index) {
				case 0:
				case 1:
					return play_icon;
				default:
					RETURN_VALUE_AFTER_ERROR(nullptr);
			}
		} break;

		case REMOTE_DEBUG_STATE_SERVING: {
			switch (in_index) {
				case 0:
					return play_icon;
				case 1:
					return restart_icon;
				case 2:
					return stop_icon;
				default:
					RETURN_VALUE_AFTER_ERROR(nullptr);
			}
		} break;
	}

	return nullptr;
}

int EditorExportPlatformWeb::get_options_count() const {
	switch (remote_debug_state) {
		case REMOTE_DEBUG_STATE_UNAVAILABLE: {
			return 0;
		} break;

		case REMOTE_DEBUG_STATE_AVAILABLE: {
			return 2;
		} break;

		case REMOTE_DEBUG_STATE_SERVING: {
			return 3;
		} break;
	}

	return 0;
}

String EditorExportPlatformWeb::get_option_label(int in_index) const {
	String run_in_browser = TTR("Run in Browser");
	String start_http_server = TTR("Start HTTP Server");
	String reexport_project = TTR("Re-export Project");
	String stop_http_server = TTR("Stop HTTP Server");

	switch (remote_debug_state) {
		case REMOTE_DEBUG_STATE_UNAVAILABLE:
			return "";

		case REMOTE_DEBUG_STATE_AVAILABLE: {
			switch (in_index) {
				case 0:
					return run_in_browser;
				case 1:
					return start_http_server;
				default:
					RETURN_VALUE_AFTER_ERROR("");
			}
		} break;

		case REMOTE_DEBUG_STATE_SERVING: {
			switch (in_index) {
				case 0:
					return run_in_browser;
				case 1:
					return reexport_project;
				case 2:
					return stop_http_server;
				default:
					RETURN_VALUE_AFTER_ERROR("");
			}
		} break;
	}

	return "";
}

String EditorExportPlatformWeb::get_option_tooltip(int in_index) const {
	String run_in_browser = TTR("Run exported HTML in the system's default browser.");
	String start_http_server = TTR("Start the HTTP server.");
	String reexport_project = TTR("Export project again to account for updates.");
	String stop_http_server = TTR("Stop the HTTP server.");

	switch (remote_debug_state) {
		case REMOTE_DEBUG_STATE_UNAVAILABLE:
			return "";

		case REMOTE_DEBUG_STATE_AVAILABLE: {
			switch (in_index) {
				case 0:
					return run_in_browser;
				case 1:
					return start_http_server;
				default:
					RETURN_VALUE_AFTER_ERROR("");
			}
		} break;

		case REMOTE_DEBUG_STATE_SERVING: {
			switch (in_index) {
				case 0:
					return run_in_browser;
				case 1:
					return reexport_project;
				case 2:
					return stop_http_server;
				default:
					RETURN_VALUE_AFTER_ERROR("");
			}
		} break;
	}

	return "";
}

Error EditorExportPlatformWeb::run(const Ref<EditorExportPreset> &in_preset, int in_option, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) {
	const uint16_t bind_port = GET_EDITOR_SETTING("export/web/http_port");
	// Resolve host if needed.
	const String bind_host = GET_EDITOR_SETTING("export/web/http_host");
	const bool use_tls = GET_EDITOR_SETTING("export/web/use_tls");

	switch (remote_debug_state) {
		case REMOTE_DEBUG_STATE_UNAVAILABLE: {
			return FAILED;
		} break;

		case REMOTE_DEBUG_STATE_AVAILABLE: {
			switch (in_option) {
				// Run in Browser.
				case 0: {
					RETURN_IF_ERROR(_export_project(in_preset, in_debug_flags));
					RETURN_IF_ERROR(_start_server(bind_host, bind_port, use_tls));
					return _launch_browser(bind_host, bind_port, use_tls);
				} break;

				// Start HTTP Server.
				case 1: {
					RETURN_IF_ERROR(_export_project(in_preset, in_debug_flags));
					return _start_server(bind_host, bind_port, use_tls);
				} break;

				default: {
					RETURN_VALUE_AFTER_ERROR_MSG(FAILED, vformat(R"(Invalid option "%s" for the current state.)", in_option));
				}
			}
		} break;

		case REMOTE_DEBUG_STATE_SERVING: {
			switch (in_option) {
				// Run in Browser.
				case 0: {
					RETURN_IF_ERROR(_export_project(in_preset, in_debug_flags));
					return _launch_browser(bind_host, bind_port, use_tls);
				} break;

				// Re-export Project.
				case 1: {
					return _export_project(in_preset, in_debug_flags);
				} break;

				// Stop HTTP Server.
				case 2: {
					return _stop_server();
				} break;

				default: {
					RETURN_VALUE_AFTER_ERROR_MSG(FAILED, vformat(R"(Invalid option "%s" for the current state.)", in_option));
				}
			}
		} break;
	}

	return FAILED;
}

Error EditorExportPlatformWeb::_export_project(const Ref<EditorExportPreset> &in_preset, int in_debug_flags) {
	const String dest = EditorPaths::get_singleton()->get_temp_dir().path_join("web");
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (!da->dir_exists(dest)) {
		Error err = da->make_dir_recursive(dest);
		if (err != OK) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Run"), vformat(TTR("Could not create HTTP server directory: %s."), dest));
			return err;
		}
	}

	const String basepath = dest.path_join("tmp_js_export");
	Error err = export_project(in_preset, true, basepath + ".html", in_debug_flags);
	if (err != OK) {
		// Export generates several files, clean them up on failure.
		DirAccess::remove_file_or_error(basepath + ".html");
		DirAccess::remove_file_or_error(basepath + ".offline.html");
		DirAccess::remove_file_or_error(basepath + ".js");
		DirAccess::remove_file_or_error(basepath + ".audio.worklet.js");
		DirAccess::remove_file_or_error(basepath + ".audio.position.worklet.js");
		DirAccess::remove_file_or_error(basepath + ".service.worker.js");
		DirAccess::remove_file_or_error(basepath + ".opack");
		DirAccess::remove_file_or_error(basepath + ".png");
		DirAccess::remove_file_or_error(basepath + ".side.wasm");
		DirAccess::remove_file_or_error(basepath + ".wasm");
		DirAccess::remove_file_or_error(basepath + ".icon.png");
		DirAccess::remove_file_or_error(basepath + ".apple-touch-icon.png");
	}
	return err;
}

Error EditorExportPlatformWeb::_launch_browser(const String &in_bind_host, const uint16_t in_bind_port, const bool in_use_tls) {
	OS::get_singleton()->shell_open(String((in_use_tls ? "https://" : "http://") + in_bind_host + ":" + itos(in_bind_port) + "/tmp_js_export.html"));
	// FIXME: Find out how to clean up export files after running the successfully
	// exported game. Might not be trivial.
	return OK;
}

Error EditorExportPlatformWeb::_start_server(const String &in_bind_host, const uint16_t in_bind_port, const bool in_use_tls) {
	IPAddress bind_ip;
	if (in_bind_host.is_valid_ip_address()) {
		bind_ip = in_bind_host;
	} else {
		bind_ip = IP::get_singleton()->resolve_hostname(in_bind_host);
	}
	RETURN_VALUE_IF_MSG(!bind_ip.is_valid(), ERR_INVALID_PARAMETER, "Invalid editor setting 'export/web/http_host': '" + in_bind_host + "'. Try using '127.0.0.1'.");

	const String tls_key = GET_EDITOR_SETTING("export/web/tls_key");
	const String tls_cert = GET_EDITOR_SETTING("export/web/tls_certificate");

	// Restart server.
	server->stop();
	Error err = server->listen(in_bind_port, bind_ip, in_use_tls, tls_key, tls_cert);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Run"), vformat(TTR("Error starting HTTP server: %d."), err));
	}
	return err;
}

Error EditorExportPlatformWeb::_stop_server() {
	server->stop();
	return OK;
}

Ref<Texture2D> EditorExportPlatformWeb::get_run_icon() const {
	return run_icon;
}

String EditorExportPlatformWeb::get_debug_protocol() const {
#ifdef WEB_ENABLED
	return "messageport://";
#else
	return "ws://";
#endif
}

void EditorExportPlatformWeb::initialize() {
	if (EditorNode::get_singleton()) {
		server.instantiate();

		Ref<Image> img = heap_new(Image);
		const bool upsample = !Math::is_equal_approx(Math::round(EDSCALE), EDSCALE);

		ImageLoaderSVG::create_image_from_string(img, _web_logo_svg, EDSCALE, upsample, HashMap<Color, Color>());
		logo = ImageTexture::create_from_image(img);

		ImageLoaderSVG::create_image_from_string(img, _web_run_icon_svg, EDSCALE, upsample, HashMap<Color, Color>());
		run_icon = ImageTexture::create_from_image(img);

		Ref<Theme> theme = EditorNode::get_singleton()->get_editor_theme();
		if (theme.is_valid()) {
			stop_icon = theme->get_icon(CACHED_NAME("Stop"), EditorStringName(EditorIcons));
			restart_icon = theme->get_icon(CACHED_NAME("Reload"), EditorStringName(EditorIcons));
		} else {
			stop_icon.instantiate();
			restart_icon.instantiate();
		}
	}
}

EditorExportPlatformWeb::~EditorExportPlatformWeb() {
}
