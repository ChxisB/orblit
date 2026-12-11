/**************************************************************************/
/*  export_templates_row.cpp                                              */

#include "export_templates_row.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/export_dialog_host.h"
#include "editor/export/export_template_downloader.h"
#include "editor/export/export_template_manager.h"
#include "editor/export/export_widgets.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/label.h"
#include "scene/ui/link_button.h"
#include "scene/ui/progress_bar.h"

static PackedStringArray _preset_template_files(const Ref<EditorExportPreset> &in_preset) {
	return ExportTemplateManager::get_template_files(in_preset->get_platform()->get_name(), in_preset->get("binary_format/architecture"));
}

ExportTemplatesRow::ExportTemplatesRow(ExportDialogHost *in_host, Entity *in_popup_parent) {
	host = in_host;
	_build_controls();
	_build_download(in_popup_parent);
}

void ExportTemplatesRow::_build_controls() {
	message = export_widgets::make_focusable_label();
	message->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_WORD_ELLIPSIS);
	add_child(message);

	download_button = heap_new(Button);
	download_button->set_text(TTRC("Download"));
	download_button->set_tooltip_text(TTRC("Download the export templates for this platform."));
	download_button->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	download_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplatesRow::_download_pressed));
	add_child(download_button);

	progress = heap_new(ProgressBar);
	progress->set_accessibility_name(TTRC("Template Download Progress"));
	progress->set_custom_minimum_size(Size2(160, 0) * EDSCALE);
	progress->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	progress->hide();
	add_child(progress);

	manage_button = heap_new(LinkButton);
	manage_button->set_text(TTRC("Manage Export Templates"));
	manage_button->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	manage_button->connect(SCENE_NAME(pressed), member_callable(this, &ExportTemplatesRow::_open_template_manager));
	add_child(manage_button);
}

void ExportTemplatesRow::_build_download(Entity *in_popup_parent) {
	download = heap_new(PlatformTemplateDownload);
	add_child(download);
	download->connect("finished", member_callable(this, &ExportTemplatesRow::_end_download));
	download->connect("failed", member_callable(this, &ExportTemplatesRow::_download_failed));

	go_online_confirm = heap_new(ConfirmationDialog);
	go_online_confirm->set_text(TTRC("The editor is in offline mode. Go online to download the export templates?"));
	go_online_confirm->set_ok_button_text(TTRC("Go Online"));
	go_online_confirm->connect(SCENE_NAME(confirmed), member_callable(this, &ExportTemplatesRow::_go_online_and_download));
	in_popup_parent->add_child(go_online_confirm);
}

void ExportTemplatesRow::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_INTERNAL_FRAME: {
			progress->set_value(100.0 * download->get_progress());
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			message->add_theme_color_override(SCENE_NAME(font_color), EditorNode::get_singleton()->get_editor_theme()->get_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			message->set_text(String::utf8("•  ") + TTR("Export templates for this platform are missing:") + " ");
		} break;
	}
}

void ExportTemplatesRow::show_for(const Ref<EditorExportPreset> &in_preset) {
	download_button->set_visible(!_preset_template_files(in_preset).is_empty());
	show();
}

void ExportTemplatesRow::_download_pressed() {
	if ((int)GET_EDITOR_SETTING("network/connection/network_mode") == EditorSettings::NETWORK_OFFLINE) {
		go_online_confirm->popup_centered();
		return;
	}
	const Ref<EditorExportPreset> current = host->get_current_preset();
	RETURN_IF(current.is_null());
	const PackedStringArray files = _preset_template_files(current);
	RETURN_IF(files.is_empty());

	download_button->set_disabled(true);
	// The manager writes to the same folder, so it waits until this download ends.
	manage_button->set_disabled(true);
	progress->set_value(0);
	progress->show();
	set_internal_frame_enabled(true);
	download->start(files);
}

void ExportTemplatesRow::_go_online_and_download() {
	EditorSettings::get_singleton()->set_setting("network/connection/network_mode", EditorSettings::NETWORK_ONLINE);
	EditorSettings::get_singleton()->notify_changes();
	EditorSettings::get_singleton()->save();
	_download_pressed();
}

void ExportTemplatesRow::_end_download() {
	set_internal_frame_enabled(false);
	download_button->set_disabled(false);
	manage_button->set_disabled(false);
	progress->hide();
	host->reload_current_preset();
}

void ExportTemplatesRow::cancel_download() {
	if (download->is_downloading()) {
		download->cancel();
		_end_download();
	}
}

void ExportTemplatesRow::_download_failed(const String &in_reason) {
	_end_download();
	EditorNode::get_singleton()->show_warning(in_reason, TTR("Export Templates Not Downloaded"));
}

void ExportTemplatesRow::_open_template_manager() {
	// The export dialog would cover the manager.
	get_window()->hide();
	EditorNode::get_singleton()->open_export_template_manager();
}
