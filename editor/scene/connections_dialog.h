/**************************************************************************/
/*  connections_dialog.h                                                  */

#pragma once

#include "core/variant/callable_bind.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/tree.h"

class Button;
class CheckBox;
class CheckButton;
class ConnectDialogBinds;
class EditorInspector;
class EditorVariantTypeOptionButton;
class Label;
class LineEdit;
class OptionButton;
class PopupMenu;
class StageEditor;
class SpinBox;

class ConnectDialog : public ConfirmationDialog {
	ORBLIT_CLASS(ConnectDialog, ConfirmationDialog);

public:
	struct ConnectionData {
		Object *source = nullptr;
		Object *target = nullptr;
		StringName signal;
		StringName method;
		uint32_t flags = 0;
		int unbinds = 0;
		Vector<Variant> binds;

		ConnectionData() {}

		ConnectionData(const Connection &in_connection) {
			source = in_connection.signal.get_object();
			signal = in_connection.signal.get_name();
			target = in_connection.callable.get_object();
			flags = in_connection.flags;

			Callable base_callable;
			if (in_connection.callable.is_custom()) {
				CallableCustomBind *ccb = dynamic_cast<CallableCustomBind *>(in_connection.callable.get_custom());
				if (ccb) {
					binds = ccb->get_binds();
					unbinds = ccb->get_unbound_arguments_count();

					base_callable = ccb->get_callable();
				}

				CallableCustomUnbind *ccu = dynamic_cast<CallableCustomUnbind *>(in_connection.callable.get_custom());
				if (ccu) {
					ccu->get_bound_arguments(binds);
					unbinds = ccu->get_unbinds();
					base_callable = ccu->get_callable();
				}
			} else {
				base_callable = in_connection.callable;
			}
			method = base_callable.get_method();
		}

		Callable get_callable() const {
			Callable callable = Callable(target, method);

			if (!binds.is_empty()) {
				const Variant **argptrs = (const Variant **)alloca(sizeof(Variant *) * binds.size());
				for (int i = 0; i < binds.size(); i++) {
					argptrs[i] = &binds[i];
				}
				callable = callable.bindp(argptrs, binds.size());
			}

			if (unbinds > 0) {
				callable = callable.unbind(unbinds);
			}

			return callable;
		}
	};

private:
	Label *connect_to_label = nullptr;
	LineEdit *from_signal = nullptr;
	LineEdit *filter_nodes = nullptr;
	Object *source = nullptr;
	ConnectionData source_connection_data;
	StringName signal;
	PackedStringArray signal_args;
	LineEdit *dst_method = nullptr;
	ConnectDialogBinds *cdbinds = nullptr;
	bool edit_mode = false;
	bool first_popup = true;
	EntityPath dst_path;
	VBoxContainer *vbc_right = nullptr;
	StageEditor *tree = nullptr;
	AcceptDialog *error = nullptr;

	Button *open_method_tree = nullptr;
	AcceptDialog *method_popup = nullptr;
	Tree *method_tree = nullptr;
	Label *empty_tree_label = nullptr;
	LineEdit *method_search = nullptr;
	CheckButton *script_methods_only = nullptr;
	CheckButton *compatible_methods_only = nullptr;

	SpinBox *unbind_count = nullptr;
	EditorInspector *bind_editor = nullptr;
	EditorVariantTypeOptionButton *type_list = nullptr;
	CheckBox *deferred = nullptr;
	CheckBox *one_shot = nullptr;
	CheckBox *append_source = nullptr;
	CheckButton *advanced = nullptr;
	Vector<Control *> bind_controls;

	Label *warning_label = nullptr;
	Label *error_label = nullptr;

	void ok_pressed() override;
	void _cancel_pressed();
	void _item_activated();
	void _tree_node_selected();
	void _focus_currently_connected();

	void _method_selected();
	void _create_method_tree_items(const List<MethodInfo> &in_methods, TreeItem *in_parent_item);
	List<MethodInfo> _filter_method_list(const List<MethodInfo> &in_methods, const MethodInfo &in_signal, const String &in_search_string) const;
	void _update_method_tree();
	void _method_check_button_pressed(const CheckButton *in_button);
	void _open_method_popup();

	void _unbind_count_changed(double in_count);
	void _add_bind();
	void _remove_bind(const String &in_bind);
	void _advanced_pressed();
	void _update_ok_enabled();
	void _update_warning_label();

protected:
	virtual void _post_popup() override;
	void _notification(int in_what);
	static void register_members();

public:
	static StringName generate_method_callback_name(Object *in_source, const String &in_signal_name, Object *in_target);
	Object *get_source() const;
	ConnectionData get_source_connection_data() const;
	StringName get_signal_name() const;
	PackedStringArray get_signal_args() const;
	EntityPath get_dst_path() const;
	void set_dst_node(Entity *in_node_arg);
	StringName get_dst_method_name() const;
	void set_dst_method(const StringName &in_method);
	int get_unbinds() const;
	Vector<Variant> get_binds() const;
	String get_signature(const MethodInfo &in_method, PackedStringArray *out_arg_names = nullptr);

	bool get_deferred() const;
	bool get_one_shot() const;
	bool get_append_source() const;
	bool is_editing() const;

	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

	void init(const ConnectionData &in_cd, const PackedStringArray &in_signal_args, bool in_edit = false);

	void popup_dialog(const String &in_for_signal);
	ConnectDialog();
	~ConnectDialog();
};

//////////////////////////////////////////

// Custom `Tree` needed to use `EditorHelpBit` to display signal documentation.
class ConnectionsDockTree : public Tree {
	virtual Control *make_custom_tooltip(const String &in_text) const;
};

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

	VBoxContainer *holder = nullptr;
	Label *select_an_object = nullptr;

	ObjectID selected_object_id;
	ConnectionsDockTree *tree = nullptr;

	ConfirmationDialog *disconnect_all_dialog = nullptr;
	ConnectDialog *connect_dialog = nullptr;
	Button *connect_button = nullptr;
	PopupMenu *class_menu = nullptr;
	String class_menu_doc_class_name;
	PopupMenu *signal_menu = nullptr;
	PopupMenu *slot_menu = nullptr;
	LineEdit *search_box = nullptr;

	bool is_editing_resource = false;

	void _filter_changed(const String &in_text);

	void _make_or_edit_connection();
	void _connect(const ConnectDialog::ConnectionData &in_cd);
	void _disconnect(const ConnectDialog::ConnectionData &in_cd);
	void _disconnect_all();

	void _tree_item_selected();
	void _tree_item_activated();
	TreeItemType _get_item_type(const TreeItem &in_item) const;
	bool _is_connection_inherited(Connection &in_connection);

	void _open_connection_dialog(TreeItem &in_item);
	void _open_edit_connection_dialog(TreeItem &in_item);
	void _go_to_method(TreeItem &in_item);

	void _handle_class_menu_option(int in_option);
	void _class_menu_about_to_popup();
	void _handle_signal_menu_option(int in_option);
	void _signal_menu_about_to_popup();
	void _handle_slot_menu_option(int in_option);
	void _slot_menu_about_to_popup();
	void _tree_gui_input(const Ref<InputEvent> &in_event);
	void _close();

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
