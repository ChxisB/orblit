/**************************************************************************/
/*  connections_dock_menus.cpp                                            */

#include "connections_dock.h"

#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/popup_menu.h"
#include "systems/display/display_system.h"

void ConnectionsDock::_handle_class_menu_option(int in_option) {
	if (in_option != CLASS_MENU_OPEN_DOCS) {
		return;
	}
	ScriptEditor::get_singleton()->goto_help("class:" + class_menu_doc_class_name);
	// Opening a help page does not move focus by itself.
	ScriptEditor::get_singleton()->focus_editor();
}

void ConnectionsDock::_class_menu_about_to_popup() {
	class_menu->set_item_disabled(class_menu->get_item_index(CLASS_MENU_OPEN_DOCS), class_menu_doc_class_name.is_empty());
}

void ConnectionsDock::_handle_signal_menu_option(int in_option) {
	TreeItem *item = _get_selected_of(TREE_ITEM_TYPE_SIGNAL);
	if (!item) {
		return;
	}
	const Dictionary meta = item->get_metadata(0);

	switch (in_option) {
		case SIGNAL_MENU_CONNECT: {
			_open_connection_dialog(*item);
		} break;
		case SIGNAL_MENU_DISCONNECT_ALL: {
			disconnect_all_dialog->set_text(vformat(TTR("Are you sure you want to remove all connections from the \"%s\" signal?"), meta["name"]));
			disconnect_all_dialog->popup_centered();
		} break;
		case SIGNAL_MENU_COPY_NAME: {
			DisplaySystem::get_singleton()->clipboard_set(meta["name"]);
		} break;
		case SIGNAL_MENU_OPEN_DOCS: {
			ScriptEditor::get_singleton()->goto_help("class_signal:" + String(meta["class"]) + ":" + String(meta["name"]));
			ScriptEditor::get_singleton()->focus_editor();
		} break;
	}
}

void ConnectionsDock::_signal_menu_about_to_popup() {
	TreeItem *item = _get_selected_of(TREE_ITEM_TYPE_SIGNAL);
	if (!item) {
		return;
	}
	const Dictionary meta = item->get_metadata(0);

	bool all_inherited = true;
	for (int i = 0; i < item->get_child_count() && all_inherited; i++) {
		all_inherited = item->get_child(i)->has_meta("_inherited_connection");
	}

	signal_menu->set_item_disabled(signal_menu->get_item_index(SIGNAL_MENU_CONNECT), is_editing_resource);
	signal_menu->set_item_disabled(signal_menu->get_item_index(SIGNAL_MENU_DISCONNECT_ALL), all_inherited);
	signal_menu->set_item_disabled(signal_menu->get_item_index(SIGNAL_MENU_OPEN_DOCS), String(meta["class"]).is_empty());
}

void ConnectionsDock::_handle_slot_menu_option(int in_option) {
	TreeItem *item = _get_selected_of(TREE_ITEM_TYPE_CONNECTION);
	if (!item) {
		return;
	}

	switch (in_option) {
		case SLOT_MENU_EDIT: {
			_open_edit_connection_dialog(*item);
		} break;
		case SLOT_MENU_GO_TO_METHOD: {
			_go_to_method(*item);
		} break;
		case SLOT_MENU_DISCONNECT: {
			_disconnect_item(*item);
		} break;
	}
}

void ConnectionsDock::_slot_menu_about_to_popup() {
	TreeItem *item = _get_selected_of(TREE_ITEM_TYPE_CONNECTION);
	if (!item) {
		return;
	}
	const bool inherited = item->has_meta("_inherited_connection");
	slot_menu->set_item_disabled(slot_menu->get_item_index(SLOT_MENU_EDIT), inherited);
	slot_menu->set_item_disabled(slot_menu->get_item_index(SLOT_MENU_DISCONNECT), inherited);
}

void ConnectionsDock::_popup_menu_at(PopupMenu *in_menu, const Point2 &in_screen_position) {
	in_menu->set_position(in_screen_position);
	in_menu->reset_size();
	in_menu->popup();
}

void ConnectionsDock::_open_context_menu(TreeItem &in_item, const Point2 &in_position) {
	// The menus read the selection in `about_to_popup`, so the row is selected first.
	if (in_item.is_selectable(0)) {
		tree->set_selected(&in_item);
	}
	const Point2 screen_position = tree->get_screen_position() + in_position;

	switch (_get_item_type(in_item)) {
		case TREE_ITEM_TYPE_ROOT:
			break;
		case TREE_ITEM_TYPE_CLASS:
			class_menu_doc_class_name = in_item.get_metadata(0);
			_popup_menu_at(class_menu, screen_position);
			accept_event(); // The click must not fold the class.
			break;
		case TREE_ITEM_TYPE_SIGNAL:
			_popup_menu_at(signal_menu, screen_position);
			break;
		case TREE_ITEM_TYPE_CONNECTION:
			_popup_menu_at(slot_menu, screen_position);
			break;
	}
}

void ConnectionsDock::_tree_key_input(const Ref<InputEventKey> &in_key) {
	TreeItem *item = nullptr;
	Point2 position;
	if (!in_key->is_echo()) {
		if (ED_IS_SHORTCUT("connections_editor/disconnect", in_key)) {
			// On any other row the menu below opens at the corner of the tree.
			item = tree->get_selected();
			if (item && _get_item_type(*item) == TREE_ITEM_TYPE_CONNECTION) {
				_disconnect_item(*item);
				accept_event(); // Delete must not reach the scene.
				return;
			}
		} else if (ED_IS_SHORTCUT("editor/open_search", in_key)) {
			search_box->grab_focus();
			search_box->select_all();
			accept_event();
			return;
		}
	}
	if (in_key->is_action("ui_menu", true)) {
		item = tree->get_selected();
		if (!item) {
			return;
		}
		position = tree->get_item_rect(item).position;
	}
	if (item) {
		_open_context_menu(*item, position);
	}
}

void ConnectionsDock::_tree_mouse_input(const Ref<InputEventMouseButton> &in_click) {
	if (!in_click->is_pressed() || in_click->get_button_index() != MouseButton::RIGHT) {
		return;
	}
	TreeItem *item = tree->get_item_at_position(in_click->get_position());
	if (item) {
		_open_context_menu(*item, in_click->get_position());
	}
}

void ConnectionsDock::_tree_gui_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventKey> key = in_event;
	const Ref<InputEventMouseButton> click = in_event;

	if (key.is_valid() && key->is_pressed()) {
		_tree_key_input(key);
	} else if (click.is_valid()) {
		_tree_mouse_input(click);
	}
}
