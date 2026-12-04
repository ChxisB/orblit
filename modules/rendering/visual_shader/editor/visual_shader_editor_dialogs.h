/**************************************************************************/
/*  visual_shader_editor_dialogs.h                                        */

#pragma once

#include "core/math/rect2.h"
#include "scene/stage/window.h"

namespace VisualShaderEditorDialogs {

// A popup opens at the pointer and may reach past the border of the window. Moving it back
// by the overflow keeps all of it on screen.
inline void keep_inside(Window *in_dialog, const Rect2 &in_bounds) {
	const Rect2 dialog_rect(in_dialog->get_position(), in_dialog->get_size());
	const Vector2 overflow = (dialog_rect.get_end() - in_bounds.get_end()).maxf(0);
	in_dialog->set_position(in_dialog->get_position() - overflow);
}

} // namespace VisualShaderEditorDialogs
