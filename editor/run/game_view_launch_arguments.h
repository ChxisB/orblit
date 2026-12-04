/**************************************************************************/
/*  game_view_launch_arguments.h                                          */

#pragma once

#include "core/containers/list.h"
#include "core/math/rect2i.h"
#include "core/string/ustring.h"

// Rewrites the command line of a game so that it starts inside the editor.
namespace GameViewLaunch {

// Takes out whatever would fight the editor for the game window.
void strip_window_arguments(List<String> &r_arguments);
// Tells the game its parent window and place. Arguments for the game itself,
// after "--" or "++", stay last.
void insert_embed_arguments(List<String> &r_arguments, int64_t in_window_handle, const Rect2i &in_rect);

} // namespace GameViewLaunch
