/**************************************************************************/
/*  main_early_settings.cpp                                               */

#include "startup/main_early_settings.h"

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "core/variant/variant_parser.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"

namespace {

// Settings in a settings file keep no references to other resources, so any such value is an error.
Error reject_resource_reference(void *, VariantParser::Stream *in_stream, Ref<Resource> &out_resource, int &io_line, String &out_error) {
	VariantParser::Token token;
	VariantParser::get_token(in_stream, token, io_line, out_error);
	if (token.type != VariantParser::TK_NUMBER && token.type != VariantParser::TK_STRING) {
		out_error = "Expected number (old style sub-resource index) or String (ext-resource ID)";
		return ERR_PARSE_ERROR;
	}

	out_resource.unref();

	VariantParser::get_token(in_stream, token, io_line, out_error);
	if (token.type != VariantParser::TK_PARENTHESIS_CLOSE) {
		out_error = "Expected ')'";
		return ERR_PARSE_ERROR;
	}
	return OK;
}

// One key to look for. Each is taken from the first assignment in the file.
struct WantedSetting {
	String key;
	bool found;
	void (*store)(EarlyEditorSettings &out_settings, const Variant &in_value);
};

class EarlySettingsScanner {
	EarlyEditorSettings &settings;
	const EarlySettingsRequest &request;
	Vector<WantedSetting> wanted;
	bool screen_found;
	String screen_key;

public:
	EarlySettingsScanner(const EarlySettingsRequest &in_request, EarlyEditorSettings &out_settings) :
			settings(out_settings), request(in_request) {
		// Only the editor and the project manager have a screen setting.
		screen_found = !(in_request.editor || in_request.project_manager);
		if (in_request.editor) {
			screen_key = "interface/editor/appearance/editor_screen";
		} else if (in_request.project_manager) {
			screen_key = "interface/editor/appearance/project_manager_screen";
		}
		wanted.push_back({ "interface/accessibility/accessibility_support", false, [](EarlyEditorSettings &s, const Variant &v) { s.accessibility_mode = v; } });
		wanted.push_back({ "interface/editor/appearance/expand_to_title", false, [](EarlyEditorSettings &s, const Variant &v) { s.expand_to_title = v; } });
		wanted.push_back({ "interface/editor/appearance/display_scale", false, [](EarlyEditorSettings &s, const Variant &v) { s.display_scale = v; } });
		wanted.push_back({ "interface/editor/appearance/custom_display_scale", false, [](EarlyEditorSettings &s, const Variant &v) { s.custom_scale = v; } });
		wanted.push_back({ "run/platforms/linuxbsd/prefer_wayland", in_request.display_driver_given, [](EarlyEditorSettings &s, const Variant &v) {
							  // Wayland is only worth asking for inside a Wayland session. On X11 it prints errors at start.
							  if (!OS::get_singleton()->get_environment("WAYLAND_DISPLAY").is_empty()) {
								  s.prefer_wayland = v;
							  }
						  } });
		wanted.push_back({ "interface/editor/input/tablet_driver", false, [](EarlyEditorSettings &s, const Variant &v) { s.tablet_driver = v; } });
	}

	bool is_complete() const {
		for (const WantedSetting &entry : wanted) {
			if (!entry.found) {
				return false;
			}
		}
		return screen_found;
	}

	void offer(const String &in_key, const Variant &in_value) {
		if (!screen_found && in_key == screen_key) {
			screen_found = true;
			settings.has_screen = true;
			settings.screen = in_value;
			if (request.editor) {
				settings.restore_window_layout = settings.screen == EditorSettings::InitialScreen::INITIAL_SCREEN_AUTO;
			}
			return;
		}
		for (WantedSetting &entry : wanted) {
			if (!entry.found && entry.key == in_key) {
				entry.found = true;
				entry.store(settings, in_value);
				return;
			}
		}
	}
};

void scan_settings_file(const Ref<FileAccess> &in_file, EarlySettingsScanner &io_scanner) {
	VariantParser::StreamFile stream;
	stream.f = in_file;

	VariantParser::ResourceParser resource_parser;
	resource_parser.ext_func = reject_resource_reference;
	resource_parser.sub_func = reject_resource_reference;

	int line = 0;
	String error_text;
	while (!io_scanner.is_complete()) {
		String key;
		Variant value;
		VariantParser::Tag tag;
		const Error err = VariantParser::parse_tag_assign_eof(&stream, line, error_text, tag, key, value, &resource_parser, true);
		if (err == ERR_FILE_EOF) {
			return;
		}
		if (err == OK && !key.is_empty()) {
			io_scanner.offer(key, value);
		}
	}
}

} // namespace

Error read_early_editor_settings(const EarlySettingsRequest &in_request, EarlyEditorSettings &out_settings) {
	RETURN_VALUE_IF(!DirAccess::dir_exists_absolute(EditorPaths::get_singleton()->get_config_dir()), FAILED);

	const String path = EditorSettings::get_existing_settings_path();
	if (!FileAccess::exists(path)) {
		return OK;
	}
	Error open_error;
	Ref<FileAccess> file = FileAccess::open(path, FileAccess::READ, &open_error);
	if (file.is_null()) {
		return OK;
	}

	EarlySettingsScanner scanner(in_request, out_settings);
	scan_settings_file(file, scanner);
	out_settings.file_read = true;
	return OK;
}

#endif // TOOLS_ENABLED
