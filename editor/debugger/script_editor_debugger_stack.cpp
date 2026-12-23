/**************************************************************************/
/*  script_editor_debugger_stack.cpp                                      */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/debugger/editor_performance_profiler.h"
#include "editor/debugger/editor_profiler.h"
#include "editor/debugger/editor_visual_profiler.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_property_name_processor.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/tree.h"
#include "systems/display/display_system.h"

namespace {

Button *add_bar_button(Control *in_bar, const String &in_tooltip, const Callable &in_pressed, const Ref<Shortcut> &in_shortcut = Ref<Shortcut>()) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_tooltip_text(in_tooltip);
	if (in_shortcut.is_valid()) {
		button->set_shortcut(in_shortcut);
	}
	button->connect(SCENE_NAME(pressed), in_pressed);
	in_bar->add_child(button);
	return button;
}

// The metadata of the selected stack frame, or an empty one.
Dictionary selected_frame(const Tree *in_frames) {
	const TreeItem *row = in_frames->get_selected();
	return row ? Dictionary(row->get_metadata(0)) : Dictionary();
}

} // namespace

void ScriptEditorDebugger::_build_stack_tab() {
	VBoxContainer *page = heap_new(VBoxContainer);
	page->set_name(TTRC("Stack Trace"));
	_build_execution_bar(page);

	HSplitContainer *columns = heap_new(HSplitContainer);
	columns->set_v_size_flags(SIZE_EXPAND_FILL);
	page->add_child(columns);
	_build_stack_panel(columns);
	_build_variables_panel(columns);
	_build_breakpoints_tree(columns);
	tabs->add_child(page);
}

// The stop reason, with the stepping buttons at its right.
void ScriptEditorDebugger::_build_execution_bar(Control *in_parent) {
	HBoxContainer *row = heap_new(HBoxContainer);
	in_parent->add_child(row);

	stack.reason = heap_new(RichTextLabel);
	stack.reason->set_focus_mode(FOCUS_ACCESSIBILITY);
	stack.reason->set_selection_enabled(true);
	stack.reason->set_context_menu_enabled(true);
	stack.reason->set_h_size_flags(SIZE_EXPAND_FILL);
	stack.reason->set_v_size_flags(SIZE_SHRINK_CENTER);
	stack.reason->connect(SCENE_NAME(resized), member_callable(this, &ScriptEditorDebugger::_update_reason_content_height), CONNECT_DEFERRED);
	row->add_child(stack.reason);

	HBoxContainer *bar = heap_new(HBoxContainer);
	bar->set_v_size_flags(SIZE_SHRINK_END);
	row->add_child(bar);

	bar->add_child(heap_new(VSeparator));
	stack.skip_breakpoints = add_bar_button(bar, TTRC("Skip Breakpoints"), member_callable(this, &ScriptEditorDebugger::debug_skip_breakpoints));
	stack.ignore_error_breaks = add_bar_button(bar, TTRC("Ignore Error Breaks"), member_callable(this, &ScriptEditorDebugger::debug_ignore_error_breaks));
	bar->add_child(heap_new(VSeparator));
	stack.copy = add_bar_button(bar, TTRC("Copy Error"), member_callable(this, &ScriptEditorDebugger::debug_copy));
	bar->add_child(heap_new(VSeparator));
	stack.step = add_bar_button(bar, TTRC("Step Into"), member_callable(this, &ScriptEditorDebugger::debug_step), ED_GET_SHORTCUT("debugger/step_into"));
	stack.next = add_bar_button(bar, TTRC("Step Over"), member_callable(this, &ScriptEditorDebugger::debug_next), ED_GET_SHORTCUT("debugger/step_over"));
	stack.out = add_bar_button(bar, TTRC("Step Out"), member_callable(this, &ScriptEditorDebugger::debug_out), ED_GET_SHORTCUT("debugger/step_out"));
	bar->add_child(heap_new(VSeparator));
	stack.dobreak = add_bar_button(bar, TTRC("Break"), member_callable(this, &ScriptEditorDebugger::debug_break), ED_GET_SHORTCUT("debugger/break"));
	stack.docontinue = add_bar_button(bar, TTRC("Continue"), member_callable(this, &ScriptEditorDebugger::debug_continue), ED_GET_SHORTCUT("debugger/continue"));
}

// The thread picker above the call stack.
void ScriptEditorDebugger::_build_stack_panel(Control *in_parent) {
	VBoxContainer *panel = heap_new(VBoxContainer);
	panel->set_h_size_flags(SIZE_EXPAND_FILL);
	in_parent->add_child(panel);

	HBoxContainer *picker = heap_new(HBoxContainer);
	panel->add_child(picker);
	picker->add_child(heap_new(Label(TTRC("Thread:"))));
	stack.threads = heap_new(OptionButton);
	// Thread names come from the game and are not translated.
	stack.threads->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	stack.threads->set_h_size_flags(SIZE_EXPAND_FILL);
	stack.threads->connect(SCENE_NAME(item_selected), member_callable(this, &ScriptEditorDebugger::_select_thread));
	picker->add_child(stack.threads);

	Tree *frames = heap_new(Tree);
	stack.frames = frames;
	frames->set_custom_minimum_size(Size2(150, 0) * EDSCALE);
	frames->set_allow_reselect(true);
	frames->set_columns(1);
	frames->set_column_titles_visible(true);
	frames->set_column_title(0, TTRC("Stack Frames"));
	frames->set_hide_root(true);
	frames->set_v_size_flags(SIZE_EXPAND_FILL);
	frames->set_theme_type_variation("TreeSecondary");
	frames->connect("cell_selected", member_callable(this, &ScriptEditorDebugger::_stack_dump_frame_selected));
	panel->add_child(frames);
}

// The variables of the selected frame, with a filter above them.
void ScriptEditorDebugger::_build_variables_panel(Control *in_parent) {
	VBoxContainer *panel = heap_new(VBoxContainer);
	panel->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	panel->set_h_size_flags(SIZE_EXPAND_FILL);
	in_parent->add_child(panel);

	HBoxContainer *tools = heap_new(HBoxContainer);
	panel->add_child(tools);
	stack.filter = heap_new(LineEdit);
	stack.filter->set_h_size_flags(SIZE_EXPAND_FILL);
	stack.filter->set_placeholder(TTRC("Filter Stack Variables"));
	stack.filter->set_accessibility_name(TTRC("Filter Stack Variables"));
	stack.filter->set_clear_button_enabled(true);
	tools->add_child(stack.filter);

	inspector = heap_new(EditorDebuggerInspector);
	inspector->set_h_size_flags(SIZE_EXPAND_FILL);
	inspector->set_v_size_flags(SIZE_EXPAND_FILL);
	inspector->set_property_name_style(EditorPropertyNameProcessor::STYLE_RAW);
	inspector->set_read_only(true);
	inspector->connect("object_selected", member_callable(this, &ScriptEditorDebugger::_remote_object_selected));
	inspector->connect("objects_edited", member_callable(this, &ScriptEditorDebugger::_remote_objects_edited));
	inspector->connect("object_property_updated", member_callable(this, &ScriptEditorDebugger::_remote_object_property_updated));
	inspector->connect("canvas_item_objects_changed", member_callable(this, &ScriptEditorDebugger::change_canvas_item_objects));
	inspector->register_text_enter(stack.filter);
	inspector->set_use_filter(true);
	panel->add_child(inspector);
}

void ScriptEditorDebugger::_theme_stack_tab() {
	stack.skip_breakpoints->set_button_icon(get_editor_theme_icon(skip_breakpoints_value ? CACHED_NAME("DebugSkipBreakpointsOn") : CACHED_NAME("DebugSkipBreakpointsOff")));
	stack.ignore_error_breaks->set_button_icon(get_editor_theme_icon(ignore_error_breaks_value ? CACHED_NAME("NotificationDisabled") : CACHED_NAME("Notification")));
	// The icon turns red while errors no longer pause the game.
	for (const char *color_name : { "icon_normal_color", "icon_hover_color", "icon_pressed_color", "icon_focus_color" }) {
		stack.ignore_error_breaks->add_theme_color_override(color_name, get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
	}
	stack.copy->set_button_icon(get_editor_theme_icon(CACHED_NAME("ActionCopy")));
	stack.step->set_button_icon(get_editor_theme_icon(CACHED_NAME("DebugStep")));
	stack.next->set_button_icon(get_editor_theme_icon(CACHED_NAME("DebugNext")));
	stack.out->set_button_icon(get_editor_theme_icon(CACHED_NAME("DebugOut")));
	stack.dobreak->set_button_icon(get_editor_theme_icon(CACHED_NAME("Pause")));
	stack.docontinue->set_button_icon(get_editor_theme_icon(CACHED_NAME("DebugContinue")));
	stack.filter->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));

	stack.reason->add_theme_color_override(CACHED_NAME("default_color"), get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
	stack.reason->add_theme_style_override(CoreStringName(normal), get_theme_stylebox(CoreStringName(normal), CACHED_NAME("Label"))); // Empty stylebox.
}

void ScriptEditorDebugger::debug_copy() {
	const String reason = stack.reason->get_text();
	if (!reason.is_empty()) {
		DisplaySystem::get_singleton()->clipboard_set(reason);
	}
}

void ScriptEditorDebugger::debug_skip_breakpoints() {
	skip_breakpoints_value = !skip_breakpoints_value;
	stack.skip_breakpoints->set_button_icon(get_editor_theme_icon(skip_breakpoints_value ? CACHED_NAME("DebugSkipBreakpointsOn") : CACHED_NAME("DebugSkipBreakpointsOff")));
	_put_msg("set_skip_breakpoints", Array{ skip_breakpoints_value }, _debugging_or_main_thread());
}

uint64_t ScriptEditorDebugger::_debugging_or_main_thread() const {
	return debugging_thread_id == Thread::UNASSIGNED_ID ? uint64_t(Thread::MAIN_ID) : debugging_thread_id;
}

void ScriptEditorDebugger::debug_ignore_error_breaks() {
	ignore_error_breaks_value = !ignore_error_breaks_value;
	stack.ignore_error_breaks->set_button_icon(get_editor_theme_icon(ignore_error_breaks_value ? CACHED_NAME("NotificationDisabled") : CACHED_NAME("Notification")));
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
	emit_signal(CACHED_NAME("breaked"), true, paused.can_debug, paused.error, paused.has_stackdump);
	_mute_audio_on_break(true);
	if (!paused.error.is_empty() && GET_EDITOR_SETTING("debugger/auto_switch_to_stack_trace")) {
		tabs->set_current_tab(0);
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
		row->set_text(0, itos(index) + " - " + info.file + ":" + itos(info.line) + " - at function: " + info.func);
		// Selecting asks for the variables, so do it as soon as the row exists.
		if (index == 0) {
			row->select(0);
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
