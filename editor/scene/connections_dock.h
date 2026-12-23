/**************************************************************************/
/*  connections_dock.h                                                    */

#pragma once

#include "core/object/method_info.h"
#include "editor/scene/connections_dialog.h"
#include "scene/ui/box_container.h"
#include "scene/ui/tree.h"

class Label;
class LineEdit;
class PopupMenu;
class Script;

// Tooltips of signal rows are documentation pages, which only a `Tree` subclass can supply.
class ConnectionsDockTree final : public Tree {
	Control *make_custom_tooltip(const String &in_text) const override;
};

// Lists the signals of the selected node or resource, with the connections under each one.
class ConnectionsDock : public VBoxContainer {
	ORBLIT_CLASS(ConnectionsDock, VBoxContainer);

	enum TreeItemType {
		TREE_ITEM_TYPE_ROOT,
		TREE_ITEM_TYPE_CLASS,
		TREE_ITEM_TYPE_SIGNAL,
		TREE_ITEM_TYPE_CONNECTION,
	};

	// Right-click context menu options.
	enum ClassMenuOption {
		CLASS_MENU_OPEN_DOCS,
	};
	enum SignalMenuOption {
		SIGNAL_MENU_CONNECT,
		SIGNAL_MENU_DISCONNECT_ALL,
		SIGNAL_MENU_COPY_NAME,
		SIGNAL_MENU_OPEN_DOCS,
	};
	enum SlotMenuOption {
		SLOT_MENU_EDIT,
		SLOT_MENU_GO_TO_METHOD,
		SLOT_MENU_DISCONNECT,
	};

	// One class of the inheritance chain and the signals it declares.
	struct SignalSection;
	// What every row of one refresh of the list shares.
	struct ListState;

	// The list and the controls around it.
	VBoxContainer *holder = nullptr;
	LineEdit *search_box = nullptr;
	ConnectionsDockTree *tree = nullptr;
	Button *connect_button = nullptr;
	Label *select_an_object = nullptr;

	// What opens from the list.
	ConnectDialog *connect_dialog = nullptr;
	ConfirmationDialog *disconnect_all_dialog = nullptr;
	PopupMenu *class_menu = nullptr;
	PopupMenu *signal_menu = nullptr;
	PopupMenu *slot_menu = nullptr;

	// What the list currently shows.
	ObjectID selected_object_id;
	bool is_editing_resource = false;
	String class_menu_doc_class_name;

	void _build_search();
	void _build_tree();
	void _build_connect_row();
	void _build_dialogs();
	void _build_menus();
	PopupMenu *_add_context_menu(const Callable &in_chosen, const Callable &in_about_to_popup);
	void _build_placeholder();
	void _connect_signals();

	[[nodiscard]] SignalSection _script_section(const Ref<Script> &in_script, const StringName &in_native_class) const;
	[[nodiscard]] SignalSection _native_section(const StringName &in_native_class) const;
	void _fill_section(TreeItem *in_root, SignalSection &r_section, ListState &r_state);
	TreeItem *_add_section(TreeItem *in_root, const SignalSection &in_section);
	void _add_signal(TreeItem *in_section_item, const MethodInfo &in_signal, const String &in_doc_class_name, ListState &r_state);
	void _add_connections(TreeItem *in_signal_item, const StringName &in_signal_name, const ListState &in_state);
	void _add_connection(TreeItem *in_signal_item, const Object::Connection &in_connection, const ListState &in_state);

	[[nodiscard]] Object *_get_selected_object() const;
	// The selected row, when it is of the wanted type.
	[[nodiscard]] TreeItem *_get_selected_of(TreeItemType in_type) const;
	[[nodiscard]] TreeItemType _get_item_type(const TreeItem &in_item) const;
	// An inherited connection belongs to the scene this one extends, so it cannot change here.
	[[nodiscard]] static bool _is_inherited(const Object::Connection &in_connection);

	void _filter_changed(const String &in_text);
	void _make_or_edit_connection();
	[[nodiscard]] bool _needs_method_stub(const Entity &in_target, const StringName &in_method) const;
	void _request_method_stub(const SignalConnectionData &in_connection);
	void _connect(const SignalConnectionData &in_connection);
	void _disconnect(const SignalConnectionData &in_connection);
	void _disconnect_all();
	void _commit_with_refresh();
	void _disconnect_item(const TreeItem &in_item);

	void _tree_item_selected();
	void _tree_item_activated();

	void _open_connection_dialog(TreeItem &in_item);
	void _open_edit_connection_dialog(TreeItem &in_item);
	void _go_to_method(TreeItem &in_item);
	void _popup_connect_dialog(const String &in_title, const StringName &in_signal, const PackedStringArray &in_signal_args);

	void _handle_class_menu_option(int in_option);
	void _class_menu_about_to_popup();
	void _handle_signal_menu_option(int in_option);
	void _signal_menu_about_to_popup();
	void _handle_slot_menu_option(int in_option);
	void _slot_menu_about_to_popup();
	void _tree_gui_input(const Ref<InputEvent> &in_event);
	void _tree_key_input(const Ref<InputEventKey> &in_key);
	void _tree_mouse_input(const Ref<InputEventMouseButton> &in_click);
	void _open_context_menu(TreeItem &in_item, const Point2 &in_position);
	void _popup_menu_at(PopupMenu *in_menu, const Point2 &in_screen_position);
	void _apply_menu_icons();

	void _changed_callback();

protected:
	void _connect_pressed();
	void _notification(int in_what);
	static void register_members();

public:
	void set_object(Object *in_object);
	void update_tree();

	ConnectionsDock();
};
