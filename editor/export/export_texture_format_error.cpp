/**************************************************************************/
/*  export_texture_format_error.cpp                                       */

#include "export_texture_format_error.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/export_widgets.h"
#include "editor/settings/project_settings_editor.h"
#include "scene/ui/label.h"
#include "scene/ui/link_button.h"

ProjectExportTextureFormatError::ProjectExportTextureFormatError() {
	message = export_widgets::make_focusable_label();
	add_child(message);

	LinkButton *fix = heap_new(LinkButton);
	fix->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	fix->set_text(TTRC("Show Project Setting"));
	fix->connect(SCENE_NAME(pressed), member_callable(this, &ProjectExportTextureFormatError::_show_project_setting));
	add_child(fix);
}

void ProjectExportTextureFormatError::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		message->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
	}
}

void ProjectExportTextureFormatError::_show_project_setting() {
	// The export dialog would cover the project settings.
	get_window()->hide();

	ProjectSettingsEditor *project_settings = EditorNode::get_singleton()->get_project_settings();
	project_settings->set_general_page("rendering/textures");
	project_settings->set_filter(setting_identifier);
	project_settings->popup_project_settings(false);
}

void ProjectExportTextureFormatError::show_for_texture_format(const String &in_friendly_name, const String &in_setting_identifier) {
	message->set_text(vformat(TTR("Target platform requires '%s' texture compression. Enable 'Import %s' to fix."), in_friendly_name, in_friendly_name.replace_char('/', ' ')));
	setting_identifier = in_setting_identifier;
	show();
}
