/**************************************************************************/
/*  game_view_widgets.h                                                   */

#pragma once

#include "scene/ui/button.h"
#include "scene/ui/menu_button.h"

// The button styles shared by the parts of the Game toolbar. Each one is added
// to its parent.
namespace GameViewWidgets {

Button *add_flat_button(Control *in_parent, const StringName &in_icon);
// One button of a set where exactly one stays down.
Button *add_tool_button(Control *in_parent, const StringName &in_icon, const Ref<ButtonGroup> &in_group);
MenuButton *add_dropdown(Control *in_parent, const String &in_tooltip);
// The shortcut only fires while the context has focus.
void bind_shortcut(Button *in_button, const String &in_shortcut, const Entity *in_context);

} // namespace GameViewWidgets
