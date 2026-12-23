/**************************************************************************/
/*  export_templates_row.h                                                */

#pragma once

#include "editor/export/editor_export_preset.h"
#include "scene/ui/box_container.h"

class Button;
class ConfirmationDialog;
class ExportDialogHost;
class Label;
class LinkButton;
class PlatformTemplateDownload;
class ProgressBar;

// Says that the platform's export templates are missing and downloads them.
class ExportTemplatesRow final : public HBoxContainer {
	ORBLIT_CLASS(ExportTemplatesRow, HBoxContainer);

	ExportDialogHost *host = nullptr;
	Label *message = nullptr;
	Button *download_button = nullptr;
	ProgressBar *progress = nullptr;
	LinkButton *manage_button = nullptr;
	PlatformTemplateDownload *download = nullptr;
	ConfirmationDialog *go_online_confirm = nullptr;

	void _build_controls();
	void _build_download(Entity *in_popup_parent);

	void _download_pressed();
	void _go_online_and_download();
	void _end_download();
	void _download_failed(const String &in_reason);
	void _open_template_manager();

protected:
	void _notification(int in_what);

public:
	void show_for(const Ref<EditorExportPreset> &in_preset);
	void cancel_download();

	ExportTemplatesRow(ExportDialogHost *in_host, Entity *in_popup_parent);
};
