/**************************************************************************/
/*  script_editor_debugger_breakpoints.cpp                                */

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tree.h"

namespace {

String line_label(int in_line) {
	return vformat(TTR("Line %d"), in_line);
}

// Adds or removes one breakpoint in the list. A file holds its lines in rising
// order, and goes when its last line does.
void list_breakpoint(Tree *in_tree, const String &in_path, int in_line, bool in_enabled) {
	TreeItem *file = in_tree->search_item_text(in_path);
	if (!file) {
		if (!in_enabled) {
			return;
		}
		file = in_tree->create_item();
		file->set_text(0, in_path);
	}

	int index = 0;
	TreeItem *listed = file->get_first_child();
	for (; listed; listed = listed->get_next()) {
		const int line = listed->get_meta("line");
		if (line == in_line) {
			break;
		}
		if (line < in_line) {
			index++;
		}
	}

	if (!listed) {
		if (in_enabled) {
			listed = in_tree->create_item(file, index);
			listed->set_meta("line", in_line);
			listed->set_text(0, line_label(in_line));
		}
		return;
	}
	if (!in_enabled) {
		heap_delete(listed);
		if (!file->get_first_child()) {
			heap_delete(file);
		}
	}
}

} // namespace

void ScriptEditorDebugger::_build_breakpoints_tree(Control *in_parent) {
	Tree *tree = heap_new(Tree);
	stack.breakpoints = tree;
	tree->set_custom_minimum_size(Size2(0, 96) * EDSCALE);
	tree->set_h_size_flags(SIZE_EXPAND_FILL);
	tree->set_column_titles_visible(true);
	tree->set_column_title(0, TTRC("Breakpoints"));
	tree->set_allow_reselect(true);
	tree->set_allow_rmb_select(true);
	tree->set_hide_root(true);
	tree->set_theme_type_variation("TreeSecondary");
	tree->connect("item_mouse_selected", member_callable(this, &ScriptEditorDebugger::_breakpoints_item_rmb_selected));
	tree->connect("item_activated", member_callable(this, &ScriptEditorDebugger::_breakpoint_tree_clicked));
	tree->create_item();
	in_parent->add_child(tree);

	stack.breakpoints_menu = heap_new(PopupMenu);
	stack.breakpoints_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &ScriptEditorDebugger::_item_menu_id_pressed));
	tree->add_child(stack.breakpoints_menu);
}

void ScriptEditorDebugger::_retranslate_breakpoints() {
	for (const TreeItem *file = stack.breakpoints->get_root()->get_first_child(); file; file = file->get_next()) {
		for (TreeItem *listed = file->get_first_child(); listed; listed = listed->get_next()) {
			listed->set_text(0, line_label(listed->get_meta("line")));
		}
	}
}

void ScriptEditorDebugger::set_breakpoint(const String &in_path, int in_line, bool in_enabled) {
	const Array msg = { in_path, in_line, in_enabled };
	_put_msg("breakpoint", msg, _debugging_or_main_thread());
	list_breakpoint(stack.breakpoints, in_path, in_line, in_enabled);
	_update_stop_places();
}

// The script editor owns breakpoints. It hears of the change here and calls
// set_breakpoint back.
void ScriptEditorDebugger::_set_breakpoint(const String &in_path, const int &in_line, const bool &in_enabled) {
	const Ref<Script> script = ResourceLoader::load(in_path);
	emit_signal(CACHED_NAME("set_breakpoint"), script, in_line - 1, in_enabled);
}

void ScriptEditorDebugger::_clear_breakpoints() {
	emit_signal(CACHED_NAME("clear_breakpoints"));
}

void ScriptEditorDebugger::_breakpoint_tree_clicked() {
	const TreeItem *selected = stack.breakpoints->get_selected();
	if (selected->has_meta("line")) {
		emit_signal(CACHED_NAME("breakpoint_selected"), selected->get_parent()->get_text(0), int(selected->get_meta("line")));
	}
}

void ScriptEditorDebugger::_breakpoints_item_rmb_selected(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button != MouseButton::RIGHT) {
		return;
	}

	PopupMenu *menu = stack.breakpoints_menu;
	menu->clear();
	menu->set_size(Size2(1, 1));

	const TreeItem *selected = stack.breakpoints->get_selected();
	const Ref<Texture2D> icon = get_editor_theme_icon(CACHED_NAME("Remove"));
	String file = selected->get_text(0);
	if (selected->has_meta("line")) {
		menu->add_icon_item(icon, TTRC("Delete Breakpoint"), ACTION_DELETE_BREAKPOINT);
		file = selected->get_parent()->get_text(0);
	}
	// The label holds a path, so it is translated here and not by the menu.
	menu->add_icon_item(icon, TTR("Delete All Breakpoints in:") + " " + file, ACTION_DELETE_BREAKPOINTS_IN_FILE);
	menu->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_DISABLED);
	menu->add_icon_item(icon, TTRC("Delete All Breakpoints"), ACTION_DELETE_ALL_BREAKPOINTS);

	menu->set_position(get_screen_position() + get_local_mouse_position());
	menu->popup();
}

void ScriptEditorDebugger::_delete_selected_breakpoint() {
	const TreeItem *selected = stack.breakpoints->get_selected();
	_set_breakpoint(selected->get_parent()->get_text(0), selected->get_meta("line"), false);
}

void ScriptEditorDebugger::_delete_breakpoints_in_selected_file() {
	const TreeItem *file = stack.breakpoints->get_selected();
	if (file->has_meta("line")) {
		file = file->get_parent();
	}

	// Each removal edits the list and the last one frees the file, so the path
	// and lines are read first.
	const String path = file->get_text(0);
	LocalVector<int> lines;
	for (const TreeItem *listed = file->get_first_child(); listed; listed = listed->get_next()) {
		lines.push_back(listed->get_meta("line"));
	}
	for (const int line : lines) {
		_set_breakpoint(path, line, false);
	}
}
