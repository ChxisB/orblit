/**************************************************************************/
/*  key_mapping_macos.h                                                   */

#pragma once

#include "core/os/keyboard.h"

class KeyMappingMacOS {
	KeyMappingMacOS() {}

	static bool is_numpad_key(unsigned int in_key);

public:
	static void initialize();

	// Mappings input.
	static Key translate_key(unsigned int in_key);
	static unsigned int unmap_key(Key in_key);
	static Key remap_key(unsigned int in_key, unsigned int in_state_arg, bool in_unicode);
	static KeyLocation translate_location(unsigned int in_key);

	// Mapping for menu shortcuts.
	static String keycode_get_native_string(Key in_keycode);
	static unsigned int keycode_get_native_mask(Key in_keycode);
};
