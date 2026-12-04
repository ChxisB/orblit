/**************************************************************************/
/*  game_view_session_setup.h                                             */

#pragma once

#include "core/variant/dictionary.h"

// What a game learns about the editor when its debug session starts.
namespace GameViewSessionSetup {

// The settings, shortcuts and colors the game needs to pick and move things.
[[nodiscard]] Dictionary runtime_select_settings(bool in_native);
// The toolbar shortcuts that must also work while the game has focus.
[[nodiscard]] Dictionary embedded_shortcuts(bool in_native);

} // namespace GameViewSessionSetup
