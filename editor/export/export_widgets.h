/**************************************************************************/
/*  export_widgets.h                                                      */

#pragma once

#include "core/string/ustring.h"

class CheckButton;
class Label;
class LineEdit;
class ScrollContainer;
class VBoxContainer;

// The controls that the parts of the export dialog build in the same way.
namespace export_widgets {

// A label that screen readers can step to.
[[nodiscard]] Label *make_focusable_label();
[[nodiscard]] Label *make_header_label(const String &in_text);
// For an edit whose caption screen readers can't find on their own.
[[nodiscard]] LineEdit *make_named_line_edit(const String &in_accessibility_name);
[[nodiscard]] CheckButton *make_check_button(const String &in_text);
// Makes the page scroll vertically only and returns the column it holds.
[[nodiscard]] VBoxContainer *add_scroll_column(ScrollContainer *in_page);

} // namespace export_widgets
