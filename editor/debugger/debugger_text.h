/**************************************************************************/
/*  debugger_text.h                                                       */

#pragma once

#include "core/debugger/debugger_marshalls.h"
#include "core/object/script_language.h"

class TreeItem;

// The words the debugger builds from what a running game sends. Nothing here
// draws, so the tests check it directly.
namespace DebuggerText {

// "file.gd:12 @ function()", as shown for one frame of a call stack.
String stack_frame(const ScriptLanguage::StackInfo &in_frame);

// The place an error came from, then its message.
String error_title(const DebuggerMarshalls::OutputError &in_error);

// "file:line @ function()" for the row that names what raised an error.
String error_source(const DebuggerMarshalls::OutputError &in_error);

struct SourceReference {
	String file;
	int line = 0;
};

// Reads a source row back into a file and a line.
[[nodiscard]] bool parse_source_reference(const String &in_text, SourceReference &r_reference);

// The line on GitHub at the revision this build came from. A build without a
// commit hash falls back to the release tag.
String source_url(const SourceReference &in_reference, const String &in_hash, const String &in_version);

// One error row and the rows under it, laid out for the clipboard.
String error_report(const TreeItem *in_error);

// Where each monitor's export stands in its history.
using MonitorCursors = Vector<const List<float>::Element *>;

bool has_samples(const MonitorCursors &in_cursors);

// Fills one CSV row, newest sample first, and steps each cursor back. A monitor
// with a shorter history leaves its later cells empty.
void take_monitor_row(MonitorCursors &r_cursors, Vector<String> &r_row);

} // namespace DebuggerText
