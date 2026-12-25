/**************************************************************************/
/*  script_editor_debugger_stack.cpp                                      */

#include "core/io/resource_loader.h"
#include "editor/debugger/editor_profiler.h"
#include "editor/debugger/editor_visual_profiler.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/log_digest.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/tree.h"
#include "systems/display/display_system.h"

namespace {

// The metadata of the selected stack frame, or an empty one.
Dictionary selected_frame(const Tree *in_frames) {
	const TreeItem *row = in_frames->get_selected();
	return row ? Dictionary(row->get_metadata(0)) : Dictionary();
}

} // namespace

void ScriptEditorDebugger::debug_copy() {
	const String reason = stack.reason->get_text();
	if (!reason.is_empty()) {
		DisplaySystem::get_singleton()->clipboard_set(reason);
	}
}

void ScriptEditorDebugger::debug_skip_breakpoints() {
	skip_breakpoints_value = !skip_breakpoints_value;
	_put_msg("set_skip_breakpoints", Array{ skip_breakpoints_value }, _debugging_or_main_thread());
}

uint64_t ScriptEditorDebugger::_debugging_or_main_thread() const {
	return debugging_thread_id == Thread::UNASSIGNED_ID ? uint64_t(Thread::MAIN_ID) : debugging_thread_id;
}

void ScriptEditorDebugger::debug_ignore_error_breaks() {
	ignore_error_breaks_value = !ignore_error_breaks_value;
	_put_msg("set_ignore_error_breaks", Array{ ignore_error_breaks_value });
}

void ScriptEditorDebugger::_resume_with(const String &in_command) {
	_put_msg(in_command, Array(), debugging_thread_id);
	_clear_execution();
}

void ScriptEditorDebugger::debug_out() {
	RETURN_IF(!is_breaked());
	_resume_with("out");
}

void ScriptEditorDebugger::debug_next() {
	RETURN_IF(!is_breaked());
	_resume_with("next");
}

void ScriptEditorDebugger::debug_step() {
	RETURN_IF(!is_breaked());
	_resume_with("step");
}

void ScriptEditorDebugger::debug_break() {
	RETURN_IF(is_breaked());
	_put_msg("break", Array());
	_mute_audio_on_break(true);
}

void ScriptEditorDebugger::debug_continue() {
	RETURN_IF(!is_breaked());

	// For security, only a game this editor started may take the focus.
	if (remote_pid && EditorNode::get_singleton()->has_child_process(remote_pid)) {
		DisplaySystem::get_singleton()->enable_for_stealing_focus(remote_pid);
	}

	_clear_execution();
	_put_msg("continue", Array(), debugging_thread_id);
	_put_msg("servers:foreground", Array());
	_mute_audio_on_break(false);
}

void ScriptEditorDebugger::_msg_debug_enter(uint64_t in_thread_id, const Array &in_data_arg) {
	RETURN_IF(in_data_arg.size() != 4);

	// Numbers each stop, so threads list in the order they paused.
	static uint32_t stops = 0;
	const Thread::ID caller = in_data_arg[3];
	ThreadDebugged paused;
	paused.thread_id = in_thread_id;
	paused.debug_order = stops++;
	paused.can_debug = in_data_arg[0];
	paused.error = in_data_arg[1];
	paused.has_stackdump = in_data_arg[2];
	paused.name = caller == Thread::get_main_id() ? TTR("Main Thread") : itos(caller);
	threads_debugged.insert(in_thread_id, paused);

	// Only the first thread to stop takes over the panel.
	if (threads_debugged.size() == 1) {
		debugging_thread_id = in_thread_id;
		_thread_debug_enter(in_thread_id);
		can_request_idle_draw = true;
		if (is_move_to_foreground()) {
			DisplaySystem::get_singleton()->window_move_to_foreground();
		}
		profiler->set_enabled(false, false);
		visual_profiler->set_enabled(false);
	}
	_update_buttons_state();
}

uint64_t ScriptEditorDebugger::_oldest_paused_thread() const {
	uint32_t oldest_order = 0xFFFFFFFF;
	uint64_t oldest = Thread::UNASSIGNED_ID;
	for (const KeyValue<uint64_t, ThreadDebugged> &entry : threads_debugged) {
		if (entry.value.debug_order < oldest_order) {
			oldest_order = entry.value.debug_order;
			oldest = entry.key;
		}
	}
	return oldest;
}

void ScriptEditorDebugger::_msg_debug_exit(uint64_t in_thread_id, const Array &in_data_arg) {
	threads_debugged.erase(in_thread_id);
	if (in_thread_id != debugging_thread_id) {
		_update_buttons_state();
		return;
	}

	_clear_execution();
	debugging_thread_id = _oldest_paused_thread();
	if (debugging_thread_id == Thread::UNASSIGNED_ID) {
		_leave_break();
	} else {
		_thread_debug_enter(debugging_thread_id);
	}
}

// No thread is paused any more.
void ScriptEditorDebugger::_leave_break() {
	profiler->set_enabled(true, false);
	profiler->disable_seeking();
	visual_profiler->set_enabled(true);

	_set_reason_text(TTRC("Execution resumed."), MESSAGE_SUCCESS);
	emit_signal(CACHED_NAME("breaked"), false, false, "", false);
	_mute_audio_on_break(false);
	_update_buttons_state();
}

void ScriptEditorDebugger::_thread_debug_enter(uint64_t in_thread_id) {
	RETURN_IF(!threads_debugged.has(in_thread_id));
	const ThreadDebugged &paused = threads_debugged[in_thread_id];
	_set_reason_text(paused.error, MESSAGE_ERROR);
	// The reason of a plain stop says nothing the banner does not.
	stack.reason->set_visible(!paused.error.is_empty() && paused.error != "Breakpoint" && paused.error != "Step");
	stack.title->set_text(TTRC("Paused"));
	stack.place->set_text("");
	emit_signal(CACHED_NAME("breaked"), true, paused.can_debug, paused.error, paused.has_stackdump);
	_mute_audio_on_break(true);
	if (!paused.error.is_empty() && GET_EDITOR_SETTING("debugger/auto_switch_to_stack_trace")) {
		tabs->set_current_tab(tabs->get_tab_idx_from_control(stack_page));
	}
	// Remote objects may have changed since the last stop, so read them again.
	inspector->clear_cache();
	_put_msg("get_stack_dump", Array(), in_thread_id);
}

void ScriptEditorDebugger::_select_thread(int in_index) {
	debugging_thread_id = stack.threads->get_item_metadata(stack.threads->get_selected());
	_thread_debug_enter(debugging_thread_id);
}

void ScriptEditorDebugger::_msg_stack_dump(uint64_t in_thread_id, const Array &in_data_arg) {
	DebuggerMarshalls::ScriptStackDump dump;
	dump.deserialize(in_data_arg);

	stack.frames->clear();
	inspector->clear_stack_variables();
	TreeItem *root = stack.frames->create_item();

	Array frames;
	for (const ScriptLanguage::StackInfo &info : dump.frames) {
		const int index = frames.size();
		Dictionary frame;
		frame["frame"] = index;
		frame["file"] = info.file;
		frame["function"] = info.func;
		frame["line"] = info.line;
		frames.push_back(frame);

		TreeItem *row = stack.frames->create_item(root);
		row->set_metadata(0, frame);
		row->set_text(0, info.func);
		LogProblem place;
		place.path = info.file;
		place.line = info.line;
		row->set_text(1, problem_place(place));
		row->set_text_alignment(1, HORIZONTAL_ALIGNMENT_RIGHT);
		row->set_custom_color(1, get_theme_color(CACHED_NAME("font_readonly_color"), EditorStringName(Editor)));
		row->set_tooltip_text(1, info.file);
		// Selecting asks for the variables, so do it as soon as the row exists.
		if (index == 0) {
			row->select(0);
			_show_paused_place(info);
		}
	}
	emit_signal(CACHED_NAME("stack_dump"), frames);
}

void ScriptEditorDebugger::_msg_stack_frame_vars(uint64_t in_thread_id, const Array &in_data_arg) {
	inspector->clear_stack_variables();
	RETURN_IF(in_data_arg.size() != 1);
	emit_signal(CACHED_NAME("stack_frame_vars"), in_data_arg[0]);
}

void ScriptEditorDebugger::_msg_stack_frame_var(uint64_t in_thread_id, const Array &in_data_arg) {
	inspector->add_stack_variable(in_data_arg);
	emit_signal(CACHED_NAME("stack_frame_var"), in_data_arg);
}

void ScriptEditorDebugger::_stack_dump_frame_selected() {
	emit_signal(CACHED_NAME("stack_frame_selected"));

	if (!request_stack_dump(get_stack_script_frame())) {
		inspector->edit(nullptr);
	}
}

bool ScriptEditorDebugger::request_stack_dump(int in_frame_arg) {
	RETURN_VALUE_IF(!is_session_active() || in_frame_arg < 0, false);

	_put_msg("get_stack_frame_vars", Array{ in_frame_arg }, debugging_thread_id);
	return true;
}

String ScriptEditorDebugger::get_stack_script_file() const {
	const Dictionary frame = selected_frame(stack.frames);
	return frame.is_empty() ? String() : String(frame["file"]);
}

int ScriptEditorDebugger::get_stack_script_line() const {
	const Dictionary frame = selected_frame(stack.frames);
	return frame.is_empty() ? -1 : int(frame["line"]);
}

int ScriptEditorDebugger::get_stack_script_frame() const {
	const Dictionary frame = selected_frame(stack.frames);
	return frame.is_empty() ? -1 : int(frame["frame"]);
}

String ScriptEditorDebugger::get_var_value(const String &in_var_arg) const {
	return is_breaked() ? inspector->get_stack_variable(in_var_arg) : String();
}

// Drops the call stack on screen and unmarks the line in the script editor.
void ScriptEditorDebugger::_clear_execution() {
	const TreeItem *row = stack.frames->get_selected();
	if (!row) {
		return;
	}

	const Dictionary frame = row->get_metadata(0);
	{
		const Ref<Script> script = ResourceLoader::load(frame["file"]);
		emit_signal(CACHED_NAME("clear_execution"), script);
	}
	stack.frames->clear();
	inspector->clear_stack_variables();
}

void ScriptEditorDebugger::_set_reason_text(const String &in_reason, MessageType in_type_arg) {
	StringName color = CACHED_NAME("success_color");
	if (in_type_arg == MESSAGE_ERROR) {
		color = CACHED_NAME("error_color");
	} else if (in_type_arg == MESSAGE_WARNING) {
		color = CACHED_NAME("warning_color");
	}
	stack.reason->add_theme_color_override(CACHED_NAME("default_color"), get_theme_color(color, EditorStringName(Editor)));
	stack.reason->set_text(in_reason);
	_update_reason_content_height();

	// The tooltip shows the whole reason, wrapped near 80 characters.
	const PackedInt32Array boundaries = TS->string_get_word_breaks(in_reason, "", 80);
	PackedStringArray lines;
	for (int i = 0; i < boundaries.size(); i += 2) {
		lines.append(in_reason.substr(boundaries[i], boundaries[i + 1] - boundaries[i]));
	}
	stack.reason->set_tooltip_text(String("\n").join(lines));
}

// The label grows with its text up to three lines, then scrolls.
void ScriptEditorDebugger::_update_reason_content_height() {
	float margins = 0;
	const Ref<StyleBox> style = stack.reason->get_theme_stylebox(CoreStringName(normal));
	if (style.is_valid()) {
		margins += style->get_content_margin(SIDE_TOP) + style->get_content_margin(SIDE_BOTTOM);
	}

	const float height = margins + stack.reason->get_content_height();
	float tallest = margins;
	for (int i = 0; i < MIN(3, stack.reason->get_line_count()); i++) {
		tallest += stack.reason->get_line_height(i);
	}
	stack.reason->set_custom_minimum_size(Size2(0, CLAMP(height, 0, tallest)));
}

bool ScriptEditorDebugger::is_skip_breakpoints() const {
	return skip_breakpoints_value;
}

bool ScriptEditorDebugger::is_ignore_error_breaks() const {
	return ignore_error_breaks_value;
}
