/**************************************************************************/
/*  shader_preview_source.h                                               */

#pragma once

#include "core/string/ustring.h"

// Cuts a shader off after the statement on one line of fragment() and writes out the value it assigned.
namespace ShaderPreviewSource {

struct Result {
	String code;
	String error; // Why the line cannot be previewed. The code is empty then.
};

[[nodiscard]] Result build(const String &source, int line, bool in_comment);

} // namespace ShaderPreviewSource
