/**************************************************************************/
/*  script_editor_debugger_step_page.cpp                                  */
/**************************************************************************/

#include "core/containers/pair.h"
#include "core/object/callable_mp.h"
#include "core/variant/typed_dictionary.h" // IWYU pragma: keep. A connected method takes one.
#include "editor/debugger/script_editor_debugger.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_property_name_processor.h"
#include "editor/log_digest.h"
#include "editor/run/editor_run_bar.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_board.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/tree.h"

namespace {

// A button of the idle state or the banner. The FlatButton type keeps it flat.
Button *make_button(const StringName &in_theme_type, const String &in_text, const Callable &in_pressed) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(in_theme_type);
	button->set_text(in_text);
	button->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
	button->connect(SCENE_NAME(pressed), in_pressed);
	return button;
}

Button *make_icon_button(const String &in_tooltip, const Callable &in_pressed) {
	Button *button = make_button(SCENE_NAME(FlatButton), String(), in_pressed);
	button->set_tooltip_text(in_tooltip);
	button->set_accessibility_name(in_tooltip);
	return button;
}

} // namespace

void ScriptEditorDebugger::_build_stack_tab() {
	VBoxContainer *page = heap_new(VBoxContainer);
	page->set_name(TTRC("Stack Trace"));
	stack_page = page;
	_build_idle_state(page);

	VBoxContainer *paused = heap_new(VBoxContainer);
	paused->set_v_size_flags(SIZE_EXPAND_FILL);
	stack.paused = paused;
	page->add_child(paused);
	_build_banner(paused);
	HSplitContainer *columns = heap_new(HSplitContainer);
	columns->set_v_size_flags(SIZE_EXPAND_FILL);
	paused->add_child(columns);
	_build_stack_panel(columns);
	_build_variables_panel(columns);

	_build_stop_places(page);
	tabs->add_child(page);
}

// What the page says while there is nothing to step through.
void ScriptEditorDebugger::_build_idle_state(Control *in_parent) {
	stack.idle = heap_new(EditorEmptyState("Pause", String(), String()));
	in_parent->add_child(stack.idle);

	stack.play = make_button("LauncherAccentButton", TTRC("Play"), member_callable(this, &ScriptEditorDebugger::_play_pressed));
	stack.idle->add_action(stack.play);
	stack.dobreak = make_button("LauncherOutlineButton", TTRC("Pause"), member_callable(this, &ScriptEditorDebugger::debug_break));
	stack.dobreak->set_shortcut(ED_GET_SHORTCUT("debugger/break"));
	stack.idle->add_action(stack.dobreak);
}

// Why the game stopped, where, and what to do next.
void ScriptEditorDebugger::_build_banner(Control *in_parent) {
	PanelContainer *banner = heap_new(PanelContainer);
	banner->set_theme_type_variation("BoardCard");
	in_parent->add_child(banner);
	HBoxContainer *row = heap_new(HBoxContainer);
	banner->add_child(row);

	VBoxContainer *words = heap_new(VBoxContainer);
	words->set_h_size_flags(SIZE_EXPAND_FILL);
	row->add_child(words);
	stack.title = heap_new(Label);
	stack.title->set_theme_type_variation("BoardCardTitle");
	words->add_child(stack.title);
	stack.place = heap_new(Label);
	stack.place->set_theme_type_variation("BoardNote");
	words->add_child(stack.place);
	stack.reason = heap_new(RichTextLabel);
	stack.reason->set_focus_mode(FOCUS_ACCESSIBILITY);
	stack.reason->set_selection_enabled(true);
	stack.reason->set_context_menu_enabled(true);
	stack.reason->connect(SCENE_NAME(resized), member_callable(this, &ScriptEditorDebugger::_update_reason_content_height), CONNECT_DEFERRED);
	words->add_child(stack.reason);

	stack.copy = make_icon_button(TTRC("Copy Error"), member_callable(this, &ScriptEditorDebugger::debug_copy));
	stack.docontinue = make_button("LauncherAccentButton", TTRC("Continue"), member_callable(this, &ScriptEditorDebugger::debug_continue));
	stack.next = make_button("LauncherOutlineButton", TTRC("Next step"), member_callable(this, &ScriptEditorDebugger::debug_next));
	stack.step = make_button("LauncherOutlineButton", TTRC("Go inside"), member_callable(this, &ScriptEditorDebugger::debug_step));
	stack.out = make_button("LauncherOutlineButton", TTRC("Go back out"), member_callable(this, &ScriptEditorDebugger::debug_out));
	stack.stop = make_icon_button(TTRC("Stop"), member_callable(this, &ScriptEditorDebugger::_stop_pressed));
	for (Button *button : { stack.copy, stack.docontinue, stack.next, stack.step, stack.out, stack.stop }) {
		row->add_child(button);
	}

	stack.docontinue->set_shortcut(ED_GET_SHORTCUT("debugger/continue"));
	stack.next->set_shortcut(ED_GET_SHORTCUT("debugger/step_over"));
	stack.step->set_shortcut(ED_GET_SHORTCUT("debugger/step_into"));
	stack.out->set_shortcut(ED_GET_SHORTCUT("debugger/step_out"));
}

// The thread picker above the call stack.
void ScriptEditorDebugger::_build_stack_panel(Control *in_parent) {
	EditorCard *card = heap_new(EditorCard(TTRC("How it got here")));
	card->set_h_size_flags(SIZE_EXPAND_FILL);
	in_parent->add_child(card);

	HBoxContainer *picker = heap_new(HBoxContainer);
	stack.thread_row = picker;
	card->get_body()->add_child(picker);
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
	frames->set_columns(2);
	frames->set_hide_root(true);
	frames->set_v_size_flags(SIZE_EXPAND_FILL);
	frames->set_theme_type_variation("TreeSecondary");
	frames->connect("cell_selected", member_callable(this, &ScriptEditorDebugger::_stack_dump_frame_selected));
	card->get_body()->add_child(frames);
}

// The variables of the selected frame, with a filter above them.
void ScriptEditorDebugger::_build_variables_panel(Control *in_parent) {
	EditorCard *card = heap_new(EditorCard(TTRC("Values right now")));
	card->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	card->set_h_size_flags(SIZE_EXPAND_FILL);
	in_parent->add_child(card);

	stack.filter = heap_new(LineEdit);
	stack.filter->set_placeholder(TTRC("Filter Stack Variables"));
	stack.filter->set_accessibility_name(TTRC("Filter Stack Variables"));
	stack.filter->set_clear_button_enabled(true);
	stack.filter->set_h_size_flags(SIZE_EXPAND_FILL);
	card->get_head()->add_child(stack.filter);

	inspector = heap_new(EditorDebuggerInspector);
	inspector->set_h_size_flags(SIZE_EXPAND_FILL);
	inspector->set_v_size_flags(SIZE_EXPAND_FILL);
	// A few values show without dragging the panel taller.
	inspector->set_custom_minimum_size(Size2(0, 96) * EDSCALE);
	inspector->set_property_name_style(EditorPropertyNameProcessor::STYLE_RAW);
	inspector->set_read_only(true);
	inspector->connect("object_selected", member_callable(this, &ScriptEditorDebugger::_remote_object_selected));
	inspector->connect("objects_edited", member_callable(this, &ScriptEditorDebugger::_remote_objects_edited));
	inspector->connect("object_property_updated", member_callable(this, &ScriptEditorDebugger::_remote_object_property_updated));
	inspector->connect("canvas_item_objects_changed", member_callable(this, &ScriptEditorDebugger::change_canvas_item_objects));
	inspector->register_text_enter(stack.filter);
	inspector->set_use_filter(true);
	card->get_body()->add_child(inspector);
}

// The list of places the game stops at, folded under a line that counts them.
void ScriptEditorDebugger::_build_stop_places(Control *in_parent) {
	VBoxContainer *places = heap_new(VBoxContainer);
	stack.stop_places = places;
	places->set_visible(false);
	in_parent->add_child(places);

	stack.stop_places_toggle = heap_new(Button);
	stack.stop_places_toggle->set_theme_type_variation(SCENE_NAME(FlatButton));
	stack.stop_places_toggle->set_toggle_mode(true);
	stack.stop_places_toggle->set_h_size_flags(SIZE_SHRINK_BEGIN);
	places->add_child(stack.stop_places_toggle);

	_build_breakpoints_tree(places);
	stack.breakpoints->hide();
	stack.stop_places_toggle->connect("toggled", member_callable(static_cast<CanvasItem *>(stack.breakpoints), &CanvasItem::set_visible));
}

void ScriptEditorDebugger::_theme_stack_tab() {
	const Pair<Button *, StringName> icons[] = {
		{ stack.play, "MainPlay" },
		{ stack.dobreak, "Pause" },
		{ stack.copy, "ActionCopy" },
		{ stack.docontinue, "DebugContinue" },
		{ stack.next, "DebugNext" },
		{ stack.step, "DebugStep" },
		{ stack.out, "DebugOut" },
		{ stack.stop, "Stop" },
	};
	for (const Pair<Button *, StringName> &entry : icons) {
		entry.first->set_button_icon(get_editor_theme_icon(entry.second));
	}
	stack.filter->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));

	stack.reason->add_theme_color_override(CACHED_NAME("default_color"), get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
	stack.reason->add_theme_style_override(CoreStringName(normal), get_theme_stylebox(CoreStringName(normal), CACHED_NAME("Label"))); // Empty stylebox.
}

// The page shows either what to do before a stop, or the stop.
void ScriptEditorDebugger::_update_step_page() {
	const bool active = is_session_active();
	const bool paused = active && is_breaked();
	stack.idle->set_visible(!paused);
	stack.paused->set_visible(paused);
	stack.play->set_visible(!active);
	stack.dobreak->set_visible(active);
	stack.idle->set_title(active ? TTRC("Your game is running") : TTRC("Play your game to watch it here"));
	stack.idle->set_note(active ? TTRC("It stops here at a place you set, or when you press Pause.") : TTRC("To stop on a line, click beside its number in your script."));
}

void ScriptEditorDebugger::_update_stop_places() {
	int count = 0;
	for (TreeItem *file = stack.breakpoints->get_root()->get_first_child(); file; file = file->get_next()) {
		count += file->get_child_count();
	}
	stack.stop_places->set_visible(count > 0);
	stack.stop_places_toggle->set_text(vformat(TTRN("%d place set to stop", "%d places set to stop", count), count));
}

// A graph script names its function in the path, and counts steps rather than lines.
void ScriptEditorDebugger::_show_paused_place(const ScriptLanguage::StackInfo &in_frame) {
	stack.title->set_text(vformat(TTR("Paused in %s"), in_frame.file.get_slice("#", 0).get_file()));
	const String format = problem_function(in_frame.file).is_empty() ? TTR("Line %d, in %s") : TTR("Step %d, in %s");
	stack.place->set_text(vformat(format, in_frame.line, in_frame.func));
}

void ScriptEditorDebugger::_play_pressed() {
	EditorRunBar::get_singleton()->play_main_scene();
}

void ScriptEditorDebugger::_stop_pressed() {
	emit_signal(CACHED_NAME("stop_requested"));
}
