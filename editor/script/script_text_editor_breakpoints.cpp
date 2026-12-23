/**************************************************************************/
/*  script_text_editor_breakpoints.cpp                                    */

#include "editor/debugger/editor_debugger_node.h"
#include "editor/script/script_text_editor.h"

void ScriptTextEditor::_breakpoint_toggled(int in_row_arg) {
	const CodeEdit *edit = _edit();
	const bool is_set = in_row_arg < edit->get_line_count() && edit->is_line_breakpointed(in_row_arg);
	EditorDebuggerNode::get_singleton()->set_breakpoint(edited_res->get_path(), in_row_arg + 1, is_set);
}

PackedInt32Array ScriptTextEditor::get_breakpoints() {
	return _edit()->get_breakpointed_lines();
}

void ScriptTextEditor::clear_breakpoints() {
	_edit()->clear_breakpointed_lines();
}
