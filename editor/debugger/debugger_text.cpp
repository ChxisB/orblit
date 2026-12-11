/**************************************************************************/
/*  debugger_text.cpp                                                     */

#include "debugger_text.h"

#include "scene/ui/tree.h"

namespace {

bool is_in_project(const DebuggerMarshalls::OutputError &in_error) {
	return in_error.source_file.begins_with("res://");
}

String called_function(const String &in_function) {
	return " @ " + in_function + (in_function.ends_with(")") ? "" : "()");
}

String severity_prefix(const TreeItem *in_row) {
	if (in_row->has_meta("_is_warning")) {
		return "W ";
	}
	return in_row->has_meta("_is_error") ? "E " : "";
}

} // namespace

namespace DebuggerText {

String stack_frame(const ScriptLanguage::StackInfo &in_frame) {
	return in_frame.file.get_file() + ":" + itos(in_frame.line) + called_function(in_frame.func);
}

String error_title(const DebuggerMarshalls::OutputError &in_error) {
	const String message = in_error.error_descr.is_empty() ? in_error.error : in_error.error_descr;
	const bool has_function = !in_error.source_func.is_empty();
	// A script frame says more than the engine function that raised the error.
	if (!in_error.callstack.is_empty() && !(has_function && is_in_project(in_error))) {
		return stack_frame(in_error.callstack[0]) + ": " + message;
	}
	return has_function ? in_error.source_func + ": " + message : message;
}

String error_source(const DebuggerMarshalls::OutputError &in_error) {
	const String file = is_in_project(in_error) ? in_error.source_file.get_file() : in_error.source_file;
	const String place = file + ":" + itos(in_error.source_line);
	return in_error.source_func.is_empty() ? place : place + called_function(in_error.source_func);
}

bool parse_source_reference(const String &in_text, SourceReference &r_reference) {
	const Vector<String> parts = in_text.get_slicec('@', 0).strip_edges().split(":");
	if (parts.size() < 2) {
		return false;
	}
	r_reference.file = parts[0];
	r_reference.line = parts[1].to_int();
	return true;
}

String source_url(const SourceReference &in_reference, const String &in_hash, const String &in_version) {
	const String revision = in_hash.is_empty() ? in_version + "-stable" : in_hash;
	return vformat("https://github.com/ChxisB/orblit/blob/%s/%s#L%d", revision, in_reference.file, in_reference.line);
}

String error_report(const TreeItem *in_error) {
	// The rows below line up under the message, past the time and its gap.
	const String time = in_error->get_text(0) + "   ";
	const int column = time.length();
	String report = severity_prefix(in_error) + time + in_error->get_text(1) + "\n";
	for (const TreeItem *row = in_error->get_first_child(); row; row = row->get_next()) {
		report += "  " + row->get_text(0).rpad(column) + row->get_text(1) + "\n";
	}
	return report;
}

bool has_samples(const MonitorCursors &in_cursors) {
	for (const List<float>::Element *cursor : in_cursors) {
		if (cursor) {
			return true;
		}
	}
	return false;
}

void take_monitor_row(MonitorCursors &r_cursors, Vector<String> &r_row) {
	const List<float>::Element **cursors = r_cursors.ptrw();
	String *cells = r_row.ptrw();
	for (int i = 0; i < r_cursors.size(); i++) {
		cells[i] = String();
		if (cursors[i]) {
			cells[i] = String::num_real(cursors[i]->get());
			cursors[i] = cursors[i]->prev();
		}
	}
}

} // namespace DebuggerText
