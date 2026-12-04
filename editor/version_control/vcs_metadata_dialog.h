/**************************************************************************/
/*  vcs_metadata_dialog.h                                                 */

#pragma once

#include "editor/version_control/editor_vcs_interface.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/option_button.h"

// Asks which version control system to write metadata files for.
class VCSMetadataDialog final : public ConfirmationDialog {
	ORBLIT_CLASS(VCSMetadataDialog, ConfirmationDialog)

	OptionButton *type_select = nullptr;

public:
	[[nodiscard]] EditorVCSInterface::VCSMetadata selected_type() const;

	VCSMetadataDialog();
};
