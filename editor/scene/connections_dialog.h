/**************************************************************************/
/*  connections_dialog.h                                                  */

#pragma once

#include "editor/scene/signal_connection_data.h"
#include "scene/ui/dialogs.h"

class Button;
class CheckButton;
class ConnectCallOptions;
class ConnectMethodPicker;
class Entity;
class Label;
class LineEdit;
class StageEditor;
class VBoxContainer;

// Asks where a signal goes: a target node, a method and, in advanced mode, how it is called.
class ConnectDialog : public ConfirmationDialog {
	ORBLIT_CLASS(ConnectDialog, ConfirmationDialog);

	// What is being connected.
	Object *source = nullptr;
	StringName signal;
	PackedStringArray signal_args;
	SignalConnectionData source_connection_data;
	EntityPath dst_path;
	bool edit_mode = false;
	bool first_popup = true;

	// Target column.
	LineEdit *from_signal = nullptr;
	Label *connect_to_label = nullptr;
	LineEdit *filter_nodes = nullptr;
	StageEditor *tree = nullptr;
	Label *warning_label = nullptr;
	Label *error_label = nullptr;
	LineEdit *dst_method = nullptr;
	Button *open_method_tree = nullptr;
	CheckButton *advanced = nullptr;

	ConnectMethodPicker *picker = nullptr;
	ConnectCallOptions *options = nullptr;
	AcceptDialog *error = nullptr;

	void _build_target_picker(VBoxContainer *in_column);
	void _build_notices(VBoxContainer *in_column);
	void _build_method_row(VBoxContainer *in_column);
	void _build_advanced_toggle(VBoxContainer *in_column);
	void _build_error_popup();

	void _show_error(const String &in_text);
	void _item_activated();
	void _tree_node_selected();
	void _focus_currently_connected();
	void _advanced_pressed();
	void _update_no_script_notice();
	void _update_ok_enabled();
	void _update_warning_label();
	void _apply_symbol_font();

protected:
	void ok_pressed() override;
	void _post_popup() override;
	void _notification(int in_what);
	static void register_members();

public:
	// The method name the project naming patterns give a new connection.
	static StringName generate_method_callback_name(Object *in_source, const String &in_signal_name, Object *in_target);

	[[nodiscard]] Object *get_source() const;
	[[nodiscard]] StringName get_signal_name() const;
	[[nodiscard]] PackedStringArray get_signal_args() const;
	[[nodiscard]] SignalConnectionData get_source_connection_data() const;
	[[nodiscard]] EntityPath get_dst_path() const;
	[[nodiscard]] Entity *get_selected_target() const;
	[[nodiscard]] int get_unbinds() const;
	[[nodiscard]] Vector<Variant> get_binds() const;
	[[nodiscard]] bool is_editing() const;
	// The connection to make to a target, as the dialog is filled in now.
	[[nodiscard]] SignalConnectionData build_connection(Object *in_target) const;

	void set_dst_method(const StringName &in_method);
	void shortcut_input(const Ref<InputEvent> &in_event) override;

	// Fills the dialog from a new connection with defaults, or from the one being edited.
	void init(const SignalConnectionData &in_connection, const PackedStringArray &in_signal_args, bool in_edit = false);
	void popup_dialog(const String &in_for_signal);

	ConnectDialog();
};
