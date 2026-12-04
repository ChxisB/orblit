/**************************************************************************/
/*  add_metadata_dialog.h                                                 */

#pragma once

#include "scene/ui/dialogs.h"

class EditorValidationPanel;
class EditorVariantTypeOptionButton;
class LineEdit;

class AddMetadataDialog : public ConfirmationDialog {
	ORBLIT_CLASS(AddMetadataDialog, ConfirmationDialog);

public:
	AddMetadataDialog();
	void open(const StringName in_title, List<StringName> &in_existing_metas);

	StringName get_meta_name();
	Variant get_meta_defval();

private:
	List<StringName> _existing_metas;

	void _check_meta_name();
	void _complete_init(const StringName &in_label);

	LineEdit *add_meta_name = nullptr;
	EditorVariantTypeOptionButton *add_meta_type = nullptr;
	EditorValidationPanel *validation_panel = nullptr;
};
