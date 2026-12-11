/**************************************************************************/
/*  script_editor_quick_open.cpp                                          */

#include "core/object/callable_mp.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/ui/tree.h"

void ScriptEditorQuickOpen::popup_dialog(const Vector<String> &in_functions, bool in_dontclear) {
	// The list is set first, so a clear() that fires text_changed already searches the new entries.
	functions = in_functions;
	popup_centered_ratio(0.6);
	if (in_dontclear) {
		search_box->select_all();
	} else {
		search_box->clear();
	}
	search_box->grab_focus();
	_update_search();
}

void ScriptEditorQuickOpen::_text_changed(const String &in_newtext) {
	_update_search();
}

void ScriptEditorQuickOpen::_update_search() {
	search_options->clear();
	TreeItem *root = search_options->create_item();

	const String query = search_box->get_text();
	bool any_match = false;
	for (const String &entry : functions) {
		if (!query.is_empty() && !entry.containsn(query)) {
			continue;
		}
		TreeItem *row = search_options->create_item(root);
		row->set_text(0, entry);
		if (!any_match) {
			row->select(0);
			any_match = true;
		}
	}

	get_ok_button()->set_disabled(!any_match);
}

void ScriptEditorQuickOpen::_confirmed() {
	TreeItem *picked = search_options->get_selected();
	if (!picked) {
		return;
	}
	// Entries look like "name:line", and the editor counts lines from zero.
	const int target_line = picked->get_text(0).get_slicec(':', 1).to_int() - 1;
	emit_signal(CACHED_NAME("goto_line"), target_line);
	hide();
}

void ScriptEditorQuickOpen::_notification(int in_what) {
	if (in_what != NOTIFICATION_ENTER_STAGE && in_what != NOTIFICATION_EXIT_STAGE) {
		return;
	}
	const Callable on_confirm = member_callable(this, &ScriptEditorQuickOpen::_confirmed);
	if (in_what == NOTIFICATION_ENTER_STAGE) {
		connect(SCENE_NAME(confirmed), on_confirm);
	} else {
		disconnect(SCENE_NAME(confirmed), on_confirm);
	}
}

void ScriptEditorQuickOpen::register_members() {
	ADD_SIGNAL(MethodInfo("goto_line", PropertyInfo(Variant::INT, "line")));
}

ScriptEditorQuickOpen::ScriptEditorQuickOpen() {
	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);

	set_hide_on_ok(false);
	set_ok_button_text(TTRC("Open"));
	get_ok_button()->set_disabled(true);

	search_box = heap_new(FilterLineEdit);
	column->add_margin_child(TTRC("Search:"), search_box);
	search_box->connect(SCENE_NAME(text_changed), member_callable(this, &ScriptEditorQuickOpen::_text_changed));
	register_text_enter(search_box);

	search_options = heap_new(Tree);
	search_box->set_forward_control(search_options);
	search_options->set_hide_root(true);
	search_options->set_hide_folding(true);
	search_options->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	search_options->add_theme_constant_override("draw_guides", 1);
	column->add_margin_child(TTRC("Matches:"), search_options, true);
	search_options->connect("item_activated", member_callable(this, &ScriptEditorQuickOpen::_confirmed));
}
