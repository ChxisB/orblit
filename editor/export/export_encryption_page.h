/**************************************************************************/
/*  export_encryption_page.h                                              */

#pragma once

#include "editor/export/editor_export_preset.h"
#include "scene/ui/scroll_container.h"

class Button;
class CheckButton;
class ExportDialogHost;
class Label;
class LineEdit;
class VBoxContainer;

// The "Encryption" tab: what gets encrypted in the pack, and with which key.
class ExportEncryptionPage final : public ScrollContainer {
	ORBLIT_CLASS(ExportEncryptionPage, ScrollContainer);

	ExportDialogHost *host = nullptr;
	CheckButton *encrypt_pack = nullptr;
	CheckButton *encrypt_directory = nullptr;
	LineEdit *include_filters = nullptr;
	LineEdit *exclude_filters = nullptr;
	LineEdit *key_edit = nullptr;
	Button *show_key = nullptr;
	Label *key_error = nullptr;
	LineEdit *seed_edit = nullptr;
	// Each is set while the user types, so a reload leaves the caret alone.
	bool typing_filters = false;
	bool typing_key = false;
	bool typing_seed = false;

	void _build_toggles(VBoxContainer *in_column);
	void _build_filters(VBoxContainer *in_column);
	void _build_key(VBoxContainer *in_column);
	void _build_seed(VBoxContainer *in_column);
	void _build_note(VBoxContainer *in_column);

	void _show_values(const Ref<EditorExportPreset> &in_preset);
	void _show_availability(const Ref<EditorExportPreset> &in_preset);

	void _encrypt_pack_toggled(bool in_pressed);
	void _encrypt_directory_toggled(bool in_pressed);
	void _filters_changed(const String &in_text);
	void _key_changed(const String &in_key);
	void _seed_changed(const String &in_text);
	void _key_visibility_changed(bool in_visible);
	void _open_key_help();
	void _reload_keeping(bool &in_typing);

protected:
	void _notification(int in_what);

public:
	void show_preset(const Ref<EditorExportPreset> &in_preset);
	// Masks the key again.
	void hide_key();

	ExportEncryptionPage(ExportDialogHost *in_host);
};
