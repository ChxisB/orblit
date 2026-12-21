/**************************************************************************/
/*  windows_version_text.h                                                */

#pragma once

#include "core/string/ustring.h"

// True for four whole numbers separated by dots, such as "1.2.3.4". A minus sign is not allowed.
[[nodiscard]] bool windows_is_four_part_version(const String &in_text);
