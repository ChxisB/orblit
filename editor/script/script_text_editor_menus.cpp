/**************************************************************************/
/*  script_text_editor_menus.cpp                                          */

#include "editor/editor_node.h"
#include "editor/script/script_text_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/tree.h"

// A row of the table shows the object, with its icon, in a cell that cannot be picked or edited.
static void fill_connection_cell(TreeItem *in_row, int in_column, const String &in_text, const Ref<Texture2D> &in_icon) {
	in_row->set_text(in_column, in_text);
	in_row->set_icon(in_column, in_icon);
	in_row->set_selectable(in_column, false);
	in_row->set_editable(in_column, false);
}

static Tree *make_connection_table() {
	Tree *table = heap_new(Tree);
	table->set_auto_translate_mode(Control::AUTO_TRANSLATE_MODE_DISABLED);
	table->set_theme_type_variation("TreeTable");
	table->set_hide_folding(true);
	table->set_hide_root(true);
	table->set_allow_rmb_select(true);
	table->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	table->set_columns(3);
	table->set_column_titles_visible(true);
	table->set_column_title(0, TTRC("Source"));
	table->set_column_title(1, TTRC("Signal"));
	table->set_column_title(2, TTRC("Target"));
	return table;
}

void ConnectionInfoDialog::ok_pressed() {
}

void ConnectionInfoDialog::popup_connections(const String &in_method, const Vector<Entity *> &in_nodes) {
	method->set_text(in_method);
	tree->clear();
	TreeItem *root = tree->create_item();

	for (Entity *target : in_nodes) {
		List<Connection> signal_links;
		target->get_signals_connected_to_this(&signal_links);
		for (const Connection &connection : signal_links) {
			if (connection.callable.get_method() != in_method) {
				continue;
			}
			Object *emitter = connection.signal.get_object();
			Object *receiver = connection.callable.get_object();
			const Ref<Texture2D> slot_icon = Object::cast_to<Control>(get_parent())->get_editor_theme_icon(CACHED_NAME("Slot"));

			TreeItem *row = tree->create_item(root);
			fill_connection_cell(row, 0, Object::cast_to<Entity>(emitter)->get_name(), EditorNode::get_singleton()->get_object_icon(emitter));
			fill_connection_cell(row, 1, connection.signal.get_name(), slot_icon);
			fill_connection_cell(row, 2, Object::cast_to<Entity>(receiver)->get_name(), EditorNode::get_singleton()->get_object_icon(receiver));
		}
	}

	popup_centered(Size2(600, 300) * EDSCALE);
}

ConnectionInfoDialog::ConnectionInfoDialog() {
	set_title(TTRC("Connections to method:"));

	const float margin = 8 * EDSCALE;
	VBoxContainer *rows = heap_new(VBoxContainer);
	rows->set_anchor_and_offset(SIDE_LEFT, Control::ANCHOR_BEGIN, margin);
	rows->set_anchor_and_offset(SIDE_TOP, Control::ANCHOR_BEGIN, margin);
	rows->set_anchor_and_offset(SIDE_RIGHT, Control::ANCHOR_END, -margin);
	rows->set_anchor_and_offset(SIDE_BOTTOM, Control::ANCHOR_END, -margin);
	add_child(rows);

	method = heap_new(Label);
	method->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	method->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	method->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	rows->add_child(method);

	tree = make_connection_table();
	rows->add_child(tree);
}

static void add_shortcut_item(PopupMenu *in_menu, const char *in_shortcut, int in_id) {
	in_menu->add_shortcut(ED_GET_SHORTCUT(in_shortcut), in_id);
}

void ScriptTextEditor::EditMenusScTE::_update_breakpoint_list() {
	EditMenusCEB::_update_breakpoint_list();

	// Each item goes to the top, so the last one added shows first.
	struct Entry {
		const char *shortcut;
		int id;
	};
	static const Entry entries[] = {
		{ "script_text_editor/goto_previous_breakpoint", DEBUG_GOTO_PREV_BREAKPOINT },
		{ "script_text_editor/goto_next_breakpoint", DEBUG_GOTO_NEXT_BREAKPOINT },
		{ "script_text_editor/remove_all_breakpoints", DEBUG_REMOVE_ALL_BREAKPOINTS },
		{ "script_text_editor/toggle_breakpoint", DEBUG_TOGGLE_BREAKPOINT },
	};
	for (const Entry &entry : entries) {
		add_shortcut_item(breakpoints_menu, entry.shortcut, entry.id);
		breakpoints_menu->set_item_index(-1, 0);
	}
}

ScriptTextEditor::EditMenusScTE::EditMenusScTE(DocumentEditorContainer *in_document_editor_container) :
		EditMenusCEB(in_document_editor_container, "Breakpoints") {
	PopupMenu *edit_popup = edit_menu->get_popup();
	PopupMenu *goto_popup = goto_menu->get_popup();
	PopupMenu *search_popup = search_menu->get_popup();

	add_shortcut_item(edit_popup, "script_text_editor/evaluate_selection", EDIT_EVALUATE);
	_popup_move_item(EDIT_DUPLICATE_LINES, edit_popup);

	add_shortcut_item(goto_popup, "script_text_editor/goto_function", SEARCH_LOCATE_FUNCTION);
	_popup_move_item(SEARCH_GOTO_LINE, goto_popup, false);
	add_shortcut_item(goto_popup, "script_text_editor/goto_symbol", LOOKUP_SYMBOL);
	_popup_move_item(SEARCH_GOTO_LINE, goto_popup);

	add_shortcut_item(edit_menu_fold, "script_text_editor/create_code_region", EDIT_CREATE_CODE_REGION);
	add_shortcut_item(edit_menu_convert_indent, "script_text_editor/auto_indent", EDIT_AUTO_INDENT);

	search_popup->add_separator();
	add_shortcut_item(search_popup, "script_text_editor/show_tooltip", SHOW_TOOLTIP_AT_CARET);
	add_shortcut_item(search_popup, "script_text_editor/contextual_help", HELP_CONTEXTUAL);
}
