/**************************************************************************/
/*  menu_accelerator.h                                                    */

#pragma once

#include "core/os/keyboard.h"
#include "core/string/ustring.h"

// The key shown beside a menu entry that runs an input action: the first key bound to it, or Key::NONE.
[[nodiscard]] Key get_action_menu_accelerator(const String &in_action);
