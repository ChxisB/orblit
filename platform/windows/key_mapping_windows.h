/**************************************************************************/
/*  key_mapping_windows.h                                                 */

#pragma once

#include "core/os/keyboard.h"

#include <windows.h>

#include <winuser.h>

class KeyMappingWindows {
	KeyMappingWindows() {}

public:
	static void initialize();

	static Key get_keysym(unsigned int in_code_arg);
	static unsigned int get_scancode(Key in_keycode);
	static Key get_scansym(unsigned int in_code_arg, bool in_extended);
	static bool is_extended_key(unsigned int in_code_arg);
	static KeyLocation get_location(unsigned int in_code_arg, bool in_extended);
};
