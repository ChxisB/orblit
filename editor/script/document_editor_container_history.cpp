/**************************************************************************/
/*  document_editor_container_history.cpp                                 */

#include "editor/doc/editor_help.h"
#include "editor/script/script_editor_navigation_marker.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/script_editor_rules.h"
#include "editor/script/text_editor.h"
#include "scene/ui/tab_container.h"

namespace {

constexpr int MAX_COMPRESS_PASSES = 100;

} // namespace

void DocumentEditorContainer::_update_history_arrows() {
	script_forward->set_disabled(history_pos >= history.size() - 1);
	script_back->set_disabled(history_pos <= 0);
}

void DocumentEditorContainer::_save_new_history(const Dictionary &in_state_arg, Control *in_control) {
	if (restoring_layout) {
		return;
	}

	const bool pos_valid = history_pos >= 0 && history_pos < history.size();
	if (pos_valid && history[history_pos].control == in_control) {
		// The same place again changes nothing, and the same row only refreshes the stored state.
		if (history[history_pos].state == in_state_arg) {
			return;
		}
		if (in_state_arg["row"] == history[history_pos].state["row"]) {
			_save_previous_state(in_state_arg, in_control);
			return;
		}
	}

	ScriptHistory entry;
	entry.control = in_control;
	entry.state = in_state_arg;
	// A new place ends the forward part of the history.
	history.resize(history_pos + 1);
	history.push_back(entry);
	_compress_history_patterns(true);

	const Control *showing = tab_container->get_current_tab_control();
	for (int at = history.size() - 1; at >= 0; at--) {
		if (history[at].control == showing) {
			history_pos = at;
			break;
		}
	}
	_update_history_arrows();
}

void DocumentEditorContainer::_save_previous_state(const Dictionary &in_state_arg, Control *in_control) {
	const bool pos_valid = history_pos >= 0 && history_pos < history.size();
	if (pos_valid && history[history_pos].control == in_control) {
		history.write[history_pos].state = in_state_arg;
	}
}

// Two entries are the same place when they show the same tab on the same row.
bool DocumentEditorContainer::_is_same_history_place(int in_earlier, int in_later) const {
	const ScriptHistory &earlier = history[in_earlier];
	const ScriptHistory &later = history[in_later];
	return earlier.control == later.control && earlier.state["row"] == later.state["row"];
}

bool DocumentEditorContainer::_find_history_repeat(int *out_first, int *out_length) const {
	ScriptEditorRules::HistoryRepeat repeat;
	const auto same_place = [this](int in_earlier, int in_later) { return _is_same_history_place(in_earlier, in_later); };
	if (!ScriptEditorRules::find_history_repeat(history.size(), same_place, &repeat)) {
		return false;
	}
	*out_first = repeat.first;
	*out_length = repeat.length;
	return true;
}

// Removes repeated runs, so ...ABAB... becomes ...AB... and ...ABCABC... becomes ...ABC...
void DocumentEditorContainer::_compress_history_patterns(bool in_once) {
	for (int pass = 0; pass < MAX_COMPRESS_PASSES && history.size() > 1; pass++) {
		int first = 0;
		int length = 0;
		if (!_find_history_repeat(&first, &length)) {
			break;
		}

		for (int removed = 0; removed < length; removed++) {
			history.remove_at(first);
		}
		history_pos = ScriptEditorRules::position_after_removal(history_pos, first, length);
		if (in_once) {
			break;
		}
	}

	history_pos = ScriptEditorRules::clamp_history_position(history_pos, history.size());
}

void DocumentEditorContainer::_arrive_at_script_tab(ScriptEditorBase *in_tab, bool in_save_history) {
	if (is_visible_in_stage() && !grab_focus_block) {
		in_tab->ensure_focus();
	}

	TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(in_tab);
	if (in_save_history && text_tab) {
		ScriptEditorNavigationMarker::get_singleton()->locate_begin();
		text_tab->trigger_history_save_on_navigate();
		ScriptEditorNavigationMarker::get_singleton()->locate_end();
	}

	const Ref<Script> script = in_tab->get_edited_resource();
	if (script.is_valid()) {
		ScriptEditor::get_singleton()->notify_script_changed(script);
	}
	in_tab->validate_script();
}

void DocumentEditorContainer::_arrive_at_help_tab(EditorHelp *in_tab, bool in_save_history) {
	if (is_visible_in_stage()) {
		in_tab->set_focused();
	}
	if (in_save_history) {
		ScriptEditorNavigationMarker::get_singleton()->locate_begin();
		in_tab->trigger_history_save_on_navigate();
		ScriptEditorNavigationMarker::get_singleton()->locate_end();
	}
}

void DocumentEditorContainer::_go_to_tab(int in_idx_arg, bool in_save_history) {
	if (restoring_layout) {
		return;
	}
	// Edits are applied when the user leaves a tab.
	ScriptEditorBase *leaving = _get_current_editor();
	if (leaving && leaving->is_unsaved()) {
		leaving->apply_code();
	}
	if (!tab_container->get_tab_control(in_idx_arg)) {
		return;
	}

	tab_container->set_current_tab(in_idx_arg);
	_follow_current_tab();

	Control *arrived = tab_container->get_current_tab_control();
	if (ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(arrived)) {
		_arrive_at_script_tab(script_tab, in_save_history);
	}
	if (EditorHelp *help_tab = Object::cast_to<EditorHelp>(arrived)) {
		_arrive_at_help_tab(help_tab, in_save_history);
	}

	arrived->set_meta("__editor_pass", ++edit_pass);
	_update_history_arrows();
}

void DocumentEditorContainer::_update_history_pos(int in_new_pos) {
	history_pos = in_new_pos;
	tab_container->set_current_tab(tab_container->get_tab_idx_from_control(history[history_pos].control));

	// The tab switch can send signals that edit the history, so the entry is read again each time.
	Control *page = history[history_pos].control;
	if (ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(page)) {
		if (TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(page)) {
			text_tab->set_edit_state(history[history_pos].state);
		}
		script_tab->ensure_focus();

		const Ref<Script> script = script_tab->get_edited_resource();
		if (script.is_valid()) {
			ScriptEditor::get_singleton()->notify_script_changed(script);
		}
		script_tab->validate_script();
	}

	if (EditorHelp *help_tab = Object::cast_to<EditorHelp>(page)) {
		help_tab->set_scroll(history[history_pos].state["row"]);
		help_tab->set_focused();
	}

	page->set_meta("__editor_pass", ++edit_pass);
	_update_history_arrows();
}

void DocumentEditorContainer::_traverse_history_to(int in_pos) {
	ScriptEditorNavigationMarker::get_singleton()->traverse_begin();
	_update_history_pos(in_pos);
	ScriptEditorNavigationMarker::get_singleton()->traverse_end();
}

void DocumentEditorContainer::_history_forward() {
	if (history_pos < history.size() - 1) {
		_traverse_history_to(history_pos + 1);
	}
}

void DocumentEditorContainer::_history_back() {
	if (history_pos > 0) {
		_traverse_history_to(history_pos - 1);
	}
}

void DocumentEditorContainer::_roll_back_to_pre_tab() {
	const Control *closing = tab_container->get_current_tab_control();
	if (history_pos == -1 || history[history_pos].control != closing) {
		return;
	}

	int earlier = history_pos - 1;
	while (earlier >= 0 && history[earlier].control == closing) {
		earlier--;
	}
	if (earlier < 0) {
		history_pos = -1;
		history.clear();
		return;
	}
	_update_history_pos(earlier);
	history.resize(history_pos + 1);
}
