/**************************************************************************/
/*  android_command_line.h                                                */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

// Splits the text of "command_line/extra_args" on spaces and drops parts that are blank.
Vector<String> android_split_extra_args(const String &in_text);

// Encodes arguments for the "_cl_" file that the game reads at start: the argument
// count, then each argument as a length and its UTF-8 bytes. An empty argument is
// counted but not stored.
Vector<uint8_t> android_encode_command_line(const Vector<String> &in_arguments);
