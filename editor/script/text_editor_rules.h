/**************************************************************************/
/*  text_editor_rules.h                                                   */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"

class CodeEdit;

// Rules of the text editor that need no window around it.
namespace TextEditorRules {

// The command rows that the bookmark and breakpoint menus hold above their lines.
constexpr int LINE_MENU_COMMAND_COUNT = 4;

// A line as a menu row shows it. Menus cannot draw tabs, and long lines would widen them.
[[nodiscard]] String menu_line_preview(const String &in_line);

struct TextRange {
	int from_line = 0;
	int from_column = 0;
	int to_line = 0;
	int to_column = 0;
};

// Whether the position is in the range. Both ends count.
[[nodiscard]] bool range_holds(const TextRange &in_range, int in_line, int in_column);

// The next breakpoint below or above the line, wrapping around. The list is sorted and not empty.
[[nodiscard]] int breakpoint_after(const Vector<int32_t> &in_lines, int in_line);
[[nodiscard]] int breakpoint_before(const Vector<int32_t> &in_lines, int in_line);

// For each caret, lines that hold a breakpoint lose them all. Otherwise the caret line gets one.
void toggle_breakpoints_at_carets(CodeEdit *io_text);

} // namespace TextEditorRules
