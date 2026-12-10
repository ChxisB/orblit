/**************************************************************************/
/*  export_plugin.h                                                       */

#pragma once

#include "editor_http_server.h"

#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/editor_export_platform.h"
#include "startup/splash.gen.h"

class ImageTexture;

class EditorExportPlatformWeb : public EditorExportPlatform {
	ORBLIT_CLASS(EditorExportPlatformWeb, EditorExportPlatform);

	enum RemoteDebugState {
		REMOTE_DEBUG_STATE_UNAVAILABLE,
		REMOTE_DEBUG_STATE_AVAILABLE,
		REMOTE_DEBUG_STATE_SERVING,
	};

	Ref<ImageTexture> logo;
	Ref<ImageTexture> run_icon;
	Ref<ImageTexture> stop_icon;
	Ref<ImageTexture> restart_icon;
	RemoteDebugState remote_debug_state = REMOTE_DEBUG_STATE_UNAVAILABLE;

	Ref<EditorHTTPServer> server;

	String _get_template_name(bool in_extension, bool in_thread_support, bool in_debug) const {
		String name = "web";
		if (in_extension) {
			name += "_dlink";
		}
		if (!in_thread_support) {
			name += "_nothreads";
		}
		if (in_debug) {
			name += "_debug.zip";
		} else {
			name += "_release.zip";
		}
		return name;
	}

	Ref<Image> _get_project_icon(const Ref<EditorExportPreset> &in_preset) const {
		Error err = OK;
		Ref<Image> icon;
		icon.instantiate();
		const String icon_path = String(get_project_setting(in_preset, "application/config/icon")).strip_edges();
		if (!icon_path.is_empty()) {
			icon = _load_icon_or_splash_image(icon_path, &err);
		}
		if (icon_path.is_empty() || err != OK || icon.is_null() || icon->is_empty()) {
			return EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("DefaultProjectIcon"), EditorStringName(EditorIcons))->get_image();
		}
		return icon;
	}

	Ref<Image> _get_project_splash(const Ref<EditorExportPreset> &in_preset) const {
		Error err = OK;
		Ref<Image> splash;
		splash.instantiate();
		const String splash_path = String(get_project_setting(in_preset, "application/boot_splash/image")).strip_edges();
		if (!splash_path.is_empty()) {
			splash = _load_icon_or_splash_image(splash_path, &err);
		}
		if (splash_path.is_empty() || err != OK || splash.is_null() || splash->is_empty()) {
			return Ref<Image>(heap_new(Image(boot_splash_png)));
		}
		return splash;
	}

	Error _extract_template(const String &in_template, const String &in_dir_arg, const String &in_name_arg, bool pwa);
	void _replace_strings(const HashMap<String, String> &in_replaces, Vector<uint8_t> &out_template);
	void _fix_html(Vector<uint8_t> &in_html, const Ref<EditorExportPreset> &in_preset, const String &in_name_arg, bool in_debug, BitField<EditorExportPlatform::DebugFlags> in_flags_arg, const Vector<SharedObject> in_shared_objects, const Dictionary &in_file_sizes);
	Error _add_manifest_icon(const Ref<EditorExportPreset> &in_preset, const String &in_path, const String &in_icon, int in_size_arg, Array &out_arr);
	Error _build_pwa(const Ref<EditorExportPreset> &in_preset, const String in_path, const Vector<SharedObject> &in_shared_objects);
	Error _write_or_error(const uint8_t *in_content_arg, int in_len_arg, String in_path);
	Error _gzip_in_place(const String &in_path);

	Error _export_project(const Ref<EditorExportPreset> &in_preset, int in_debug_flags);
	Error _launch_browser(const String &in_bind_host, uint16_t in_bind_port, bool in_use_tls);
	Error _start_server(const String &in_bind_host, uint16_t in_bind_port, bool in_use_tls);
	Error _stop_server();

public:
	virtual void get_preset_features(const Ref<EditorExportPreset> &in_preset, List<String> *out_features) const override;

	virtual void get_export_options(List<ExportOption> *out_options) const override;
	virtual bool get_export_option_visibility(const EditorExportPreset *in_preset, const String &in_option) const override;
	virtual String get_export_option_warning(const EditorExportPreset *in_preset, const StringName &in_name_arg) const override;

	virtual String get_name() const override;
	virtual String get_os_name() const override;
	virtual Ref<Texture2D> get_logo() const override;

	virtual bool has_valid_export_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg, bool &out_missing_templates, bool in_debug = false) const override;
	virtual bool has_valid_project_configuration(const Ref<EditorExportPreset> &in_preset, String &out_error_arg) const override;
	virtual List<String> get_binary_extensions(const Ref<EditorExportPreset> &in_preset) const override;
	virtual Error export_project(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, BitField<EditorExportPlatform::DebugFlags> in_flags_arg = 0, bool in_notify = true) override;

	virtual bool poll_export() override;
	virtual int get_options_count() const override;
	virtual String get_option_label(int in_index) const override;
	virtual String get_option_tooltip(int in_index) const override;
	virtual Ref<Texture2D> get_option_icon(int in_index) const override;
	virtual Error run(const Ref<EditorExportPreset> &in_preset, int in_option, BitField<EditorExportPlatform::DebugFlags> in_debug_flags) override;
	virtual Ref<Texture2D> get_run_icon() const override;

	virtual void get_platform_features(List<String> *out_features) const override {
		out_features->push_back("web");
		out_features->push_back(get_os_name().to_lower());
	}

	virtual void resolve_platform_feature_priorities(const Ref<EditorExportPreset> &in_preset, HashSet<String> &in_features) override {
	}

	virtual String get_debug_protocol() const override;

	virtual void initialize() override;
	~EditorExportPlatformWeb();
};
