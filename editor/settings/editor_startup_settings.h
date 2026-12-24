/**************************************************************************/
/*  editor_startup_settings.h                                             */

#pragma once

// The editor and the project manager both start from these editor settings.

// Custom scale for any choice outside the fixed list.
[[nodiscard]] float get_editor_display_scale();
void apply_editor_input_buffering();
// Covers file dialogs, the OK and Cancel order and the layout direction.
void apply_editor_dialog_defaults();
