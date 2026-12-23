/**************************************************************************/
/*  vcs_widgets.h                                                         */

#pragma once

#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"

// The small layout pieces that the version control docks and dialogs repeat.
// Each one is added to its parent.
namespace vcs_widgets {

// A label that takes the spare width of its row.
Label *add_caption(Entity *in_parent, const String &in_text);
HBoxContainer *add_row(Entity *in_parent);
// A row with a caption on the left and a line to type in on the right.
LineEdit *add_field(Entity *in_parent, const String &in_caption);

} // namespace vcs_widgets
