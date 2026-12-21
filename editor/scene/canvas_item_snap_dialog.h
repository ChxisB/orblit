/**************************************************************************/
/*  canvas_item_snap_dialog.h                                             */

#pragma once

#include "scene/ui/dialogs.h"

class SpinBox;

// Values the 2D editor snaps to. Angles are in radians, as the editor stores them.
struct SnapSettings {
	Point2 grid_offset;
	Point2 grid_step;
	Vector2i primary_grid_step;
	real_t rotation_offset = 0;
	real_t rotation_step = 0;
	real_t scale_step = 0;
};

class SnapDialog final : public ConfirmationDialog {
	ORBLIT_CLASS(SnapDialog, ConfirmationDialog);

	SpinBox *grid_offset_x = nullptr;
	SpinBox *grid_offset_y = nullptr;
	SpinBox *grid_step_x = nullptr;
	SpinBox *grid_step_y = nullptr;
	SpinBox *primary_grid_step_x = nullptr;
	SpinBox *primary_grid_step_y = nullptr;
	SpinBox *rotation_offset = nullptr;
	SpinBox *rotation_step = nullptr;
	SpinBox *scale_step = nullptr;

public:
	SnapDialog();

	void set_fields(const SnapSettings &in_settings);
	[[nodiscard]] SnapSettings get_fields() const;
};
