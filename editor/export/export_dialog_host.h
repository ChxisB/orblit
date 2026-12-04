/**************************************************************************/
/*  export_dialog_host.h                                                  */

#pragma once

#include "editor/export/editor_export_preset.h"

// What the parts of the export dialog ask of the dialog that holds them.
class ExportDialogHost {
public:
	// The preset selected in the list. Asking with none selected is an error.
	[[nodiscard]] virtual Ref<EditorExportPreset> get_current_preset() const = 0;
	// The same, but empty and silent with none selected.
	[[nodiscard]] virtual Ref<EditorExportPreset> find_current_preset() const = 0;
	[[nodiscard]] virtual int get_current_index() const = 0;
	// True while widgets are being filled from a preset, so that the signals
	// they send are not edits.
	[[nodiscard]] virtual bool is_filling() const = 0;

	virtual void reload_current_preset() = 0;
	virtual void reload_preset_list() = 0;
	virtual void edit_preset(int in_index) = 0;
	virtual void update_export_all() = 0;
	virtual void delete_current_preset() = 0;

protected:
	~ExportDialogHost() = default;
};

// Raises a flag for as long as the object lives, then puts back what it held.
class ExportScopedFlag final {
	bool &flag;
	const bool before;

public:
	explicit ExportScopedFlag(bool &in_flag) :
			flag(in_flag), before(in_flag) {
		flag = true;
	}
	ExportScopedFlag(const ExportScopedFlag &) = delete;
	ExportScopedFlag &operator=(const ExportScopedFlag &) = delete;
	~ExportScopedFlag() { flag = before; }
};
