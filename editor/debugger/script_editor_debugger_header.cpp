/**************************************************************************/
/*  script_editor_debugger_header.cpp                                     */
/**************************************************************************/

#include "core/object/callable_mp.h"
#include "editor/debugger/editor_debugger_speed.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/widgets/editor_board.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tab_container.h"

namespace {

// What the menu calls a page whose tab has a harder name. Add-ons keep their own.
constexpr const char *PLAIN_NAMES[][2] = {
	{ "Evaluator", TTRC("Try an expression") },
	{ "Monitors", TTRC("Every counter") },
	{ "Video RAM", TTRC("Video memory") },
	{ "Network Profiler", TTRC("Network") },
	{ "ObjectDB Profiler", TTRC("Object list") },
	{ "Misc", TTRC("Other") },
	{ "Visual Profiler", TTRC("Visual profiler") },
};

// Menu ids past any tab index.
constexpr int MENU_SKIP_STOPS = 1000;
constexpr int MENU_IGNORE_ERRORS = 1001;

} // namespace

// The switch between the two everyday pages, with the menu for the rest at the far end.
void ScriptEditorDebugger::_build_header(Control *in_parent) {
	HBoxContainer *head = heap_new(HBoxContainer);
	in_parent->add_child(head);

	segments = heap_new(EditorSegments);
	int index = 0;
	for (const char *name : { TTRC("Step through"), TTRC("Speed") }) {
		segments->add_segment(name)->connect(SCENE_NAME(pressed), member_callable(this, &ScriptEditorDebugger::_show_segment).bind(index++));
	}
	head->add_child(segments);

	page_name = heap_new(Label);
	page_name->set_theme_type_variation("BoardCardTitle");
	page_name->set_h_size_flags(SIZE_EXPAND_FILL);
	page_name->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	head->add_child(page_name);

	more = heap_new(EditorMoreButton);
	more->connect("about_to_popup", member_callable(this, &ScriptEditorDebugger::_fill_more_menu));
	more->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &ScriptEditorDebugger::_more_menu_chosen));
	head->add_child(more);
}

String ScriptEditorDebugger::_plain_name(int in_tab) const {
	if (tabs->get_tab_control(in_tab) == errors.page) {
		const int count = errors.error_count + errors.warning_count;
		return count == 0 ? TTR("Every error") : vformat(TTR("Every error (%d)"), count);
	}
	const String title = tabs->get_tab_title(in_tab);
	for (const char *const *entry : PLAIN_NAMES) {
		if (title == entry[0]) {
			return TTR(entry[1]);
		}
	}
	return TTR(title);
}

void ScriptEditorDebugger::_fill_more_menu() {
	PopupMenu *menu = more->get_popup();
	menu->clear();
	for (int i = 0; i < tabs->get_tab_count(); i++) {
		const Control *page = tabs->get_tab_control(i);
		if (page != stack_page && page != speed && !tabs->is_tab_hidden(i)) {
			menu->add_item(_plain_name(i), i);
		}
	}
	menu->add_separator();
	menu->add_check_item(TTRC("Skip places set to stop"), MENU_SKIP_STOPS);
	menu->set_item_checked(-1, skip_breakpoints_value);
	menu->add_check_item(TTRC("Don't stop on errors"), MENU_IGNORE_ERRORS);
	menu->set_item_checked(-1, ignore_error_breaks_value);
}

void ScriptEditorDebugger::_more_menu_chosen(int in_id) {
	switch (in_id) {
		case MENU_SKIP_STOPS: {
			debug_skip_breakpoints();
		} break;
		case MENU_IGNORE_ERRORS: {
			debug_ignore_error_breaks();
		} break;
		default: {
			tabs->set_current_tab(in_id);
		} break;
	}
}

void ScriptEditorDebugger::_show_segment(int in_index) {
	Control *page = in_index == 0 ? stack_page : static_cast<Control *>(speed);
	tabs->set_current_tab(tabs->get_tab_idx_from_control(page));
}

// The switch and the page name follow whatever tab is open, however it was opened.
void ScriptEditorDebugger::_sync_header() {
	const Control *page = tabs->get_current_tab_control();
	int segment = -1;
	if (page == stack_page) {
		segment = 0;
	} else if (page == speed) {
		segment = 1;
	}
	segments->set_current(segment);
	page_name->set_text(segment < 0 && page ? _plain_name(tabs->get_current_tab()) : String());
}
