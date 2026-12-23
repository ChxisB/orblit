/**************************************************************************/
/*  connections_dock_actions.cpp                                          */

#include "core/object/class_registry.h"
#include "core/object/editor_language.h"
#include "core/object/script_language.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/connection_rules.h"
#include "editor/scene/connections_dock.h"
#include "editor/scene/stage_editor.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/stage.h"
#include "scene/ui/button.h"

static bool _script_declares_method(const Ref<Script> &in_script, const StringName &in_method) {
	return in_script->get_language()->get_editor_language()->find_function(in_method, in_script->get_source_code()) != -1;
}

bool ConnectionsDock::_is_inherited(const Object::Connection &in_connection) {
	return in_connection.flags & CONNECT_INHERITED;
}

TreeItem *ConnectionsDock::_get_selected_of(TreeItemType in_type) const {
	TreeItem *item = tree->get_selected();
	return item && _get_item_type(*item) == in_type ? item : nullptr;
}

ConnectionsDock::TreeItemType ConnectionsDock::_get_item_type(const TreeItem &in_item) const {
	// The depth below the hidden root is the type.
	int depth = 0;
	for (const TreeItem *item = &in_item; item != tree->get_root() && depth < TREE_ITEM_TYPE_CONNECTION; item = item->get_parent()) {
		depth++;
	}
	return TreeItemType(depth);
}

// Runs when the connect dialog is confirmed, for a new connection and for an edited one.
void ConnectionsDock::_make_or_edit_connection() {
	const Entity *from = Object::cast_to<Entity>(_get_selected_object());
	if (!from) {
		return;
	}
	Entity *target = from->get_entity(connect_dialog->get_dst_path());
	RETURN_IF_NULL(target);

	const SignalConnectionData connection = connect_dialog->build_connection(target);
	if (_needs_method_stub(*target, connection.method)) {
		_request_method_stub(connection);
	}
	if (connect_dialog->is_editing()) {
		_disconnect(connect_dialog->get_source_connection_data());
	}
	_connect(connection);
	update_tree();
}

// True when the script lacks the method, or holds it and its user wants to see it.
bool ConnectionsDock::_needs_method_stub(const Entity &in_target, const StringName &in_method) const {
	const Ref<Script> script = in_target.get_script();
	if (script.is_null() || ClassRegistry::has_method(in_target.get_class(), in_method)) {
		return false;
	}
	if (_script_declares_method(script, in_method)) {
		return GET_EDITOR_SETTING("text_editor/behavior/navigation/open_script_when_connecting_signal_to_existing_method");
	}
	// An inherited method needs nothing but the connection.
	for (Ref<Script> base = script->get_base_script(); base.is_valid(); base = base->get_base_script()) {
		if (_script_declares_method(base, in_method)) {
			return false;
		}
	}
	return true;
}

void ConnectionsDock::_request_method_stub(const SignalConnectionData &in_connection) {
	PackedStringArray arguments = connect_dialog->get_signal_args();
	arguments.resize(arguments.size() - in_connection.unbinds);
	if (in_connection.flags & CONNECT_APPEND_SOURCE_OBJECT) {
		arguments.push_back("source:" + connection_rules::declaring_class_name(*in_connection.source, in_connection.signal));
	}
	for (int i = 0; i < in_connection.binds.size(); i++) {
		arguments.push_back("extra_arg_" + itos(i) + ": " + Variant::get_type_name(in_connection.binds[i].get_type()));
	}
	EditorNode::get_singleton()->emit_signal(CACHED_NAME("script_add_function_request"), in_connection.target, in_connection.method, arguments);
}

// Every change redraws this list and the connection badges of the scene tree.
void ConnectionsDock::_commit_with_refresh() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	StageEditor *scene_tree = StageDock::get_singleton()->get_tree_editor();
	undo_redo->add_do_method(this, "update_tree");
	undo_redo->add_undo_method(this, "update_tree");
	undo_redo->add_do_method(scene_tree, "update_tree");
	undo_redo->add_undo_method(scene_tree, "update_tree");
	undo_redo->commit_action();
}

void ConnectionsDock::_connect(const SignalConnectionData &in_connection) {
	Object *source = in_connection.source;
	if (!source || !Object::cast_to<Entity>(in_connection.target)) {
		return;
	}

	const Callable callable = in_connection.get_callable();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Connect '%s' to '%s'"), String(in_connection.signal), String(in_connection.method)));
	undo_redo->add_do_method(source, "connect", in_connection.signal, callable, in_connection.flags);
	undo_redo->add_undo_method(source, "disconnect", in_connection.signal, callable);
	_commit_with_refresh();
}

void ConnectionsDock::_disconnect(const SignalConnectionData &in_cd) {
	Object *selected_object = _get_selected_object();
	RETURN_IF(in_cd.source != selected_object); // Shouldn't happen but... Bugcheck.

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Disconnect '%s' from '%s'"), in_cd.signal, in_cd.method));

	const Callable callable = in_cd.get_callable();
	undo_redo->add_do_method(selected_object, "disconnect", in_cd.signal, callable);
	undo_redo->add_undo_method(selected_object, "connect", in_cd.signal, callable, in_cd.flags);
	_commit_with_refresh();
}

void ConnectionsDock::_disconnect_item(const TreeItem &in_item) {
	const Object::Connection connection = in_item.get_metadata(0);
	_disconnect(connection);
	update_tree();
}

// One undo step for all the connections of the selected signal.
void ConnectionsDock::_disconnect_all() {
	TreeItem *item = _get_selected_of(TREE_ITEM_TYPE_SIGNAL);
	if (!item) {
		return;
	}
	const String signal_name = item->get_metadata(0).operator Dictionary()["name"];
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Disconnect all from signal: '%s'"), signal_name));

	Object *selected_object = _get_selected_object();
	for (TreeItem *child = item->get_first_child(); child; child = child->get_next()) {
		const Object::Connection connection = child->get_metadata(0);
		if (_is_inherited(connection)) {
			continue;
		}
		const SignalConnectionData cd = connection;
		undo_redo->add_do_method(selected_object, "disconnect", cd.signal, cd.get_callable());
		undo_redo->add_undo_method(selected_object, "connect", cd.signal, cd.get_callable(), cd.flags);
	}
	_commit_with_refresh();
}

void ConnectionsDock::_popup_connect_dialog(const String &in_title, const StringName &in_signal, const PackedStringArray &in_signal_args) {
	connect_dialog->set_title(in_title);
	connect_dialog->popup_dialog(in_signal.string() + "(" + String(", ").join(in_signal_args) + ")");
}

// Starts a new connection from a signal row.
void ConnectionsDock::_open_connection_dialog(TreeItem &in_item) {
	if (is_editing_resource) {
		return;
	}
	const Dictionary info = in_item.get_metadata(0);
	const StringName signal_name = info["name"];
	const PackedStringArray signal_args = info["args"];

	Object *selected_object = _get_selected_object();
	const Entity *selected_node = Object::cast_to<Entity>(selected_object);
	// The scene root usually holds the script, so it is the first choice of target.
	Entity *target = selected_node->get_owner() ? selected_node->get_owner() : Object::cast_to<Entity>(selected_object);
	if (!target || target->get_script().is_null()) {
		target = connection_rules::first_scripted_node(get_stage()->get_edited_scene_root());
	}

	SignalConnectionData cd;
	cd.source = selected_object;
	cd.target = target;
	cd.signal = signal_name;
	cd.method = ConnectDialog::generate_method_callback_name(cd.source, signal_name, cd.target);
	connect_dialog->init(cd, signal_args);
	_popup_connect_dialog(TTR("Connect a Signal to a Method"), signal_name, signal_args);
}

void ConnectionsDock::_open_edit_connection_dialog(TreeItem &in_item) {
	TreeItem *signal_item = in_item.get_parent();
	RETURN_IF_NULL(signal_item);

	const Object::Connection connection = in_item.get_metadata(0);
	const SignalConnectionData cd = connection;
	if (!cd.source || !cd.target) {
		return;
	}
	const PackedStringArray signal_args = signal_item->get_metadata(0).operator Dictionary()["args"];
	connect_dialog->init(cd, signal_args, true);
	_popup_connect_dialog(vformat(TTR("Edit Connection: '%s'"), cd.signal), cd.signal, signal_args);
}

void ConnectionsDock::_go_to_method(TreeItem &in_item) {
	if (_get_item_type(in_item) != TREE_ITEM_TYPE_CONNECTION) {
		return;
	}
	const Object::Connection connection = in_item.get_metadata(0);
	const SignalConnectionData cd = connection;
	Object *selected_object = _get_selected_object();
	RETURN_IF(cd.source != selected_object); // Shouldn't happen but... bugcheck.

	if (!cd.target) {
		return;
	}
	const Ref<Script> script = cd.target->get_script();
	if (script.is_valid() && ScriptEditor::get_singleton()->script_goto_method(script, cd.method)) {
		// Going to a method does not move focus by itself.
		ScriptEditor::get_singleton()->focus_script_editor(script);
	}
}

void ConnectionsDock::_connect_pressed() {
	TreeItem *item = tree->get_selected();
	if (!item) {
		connect_button->set_disabled(true);
		return;
	}
	const TreeItemType type = _get_item_type(*item);
	if (type == TREE_ITEM_TYPE_SIGNAL) {
		_open_connection_dialog(*item);
	} else if (type == TREE_ITEM_TYPE_CONNECTION) {
		_disconnect_item(*item);
	}
}

void ConnectionsDock::_tree_item_selected() {
	TreeItem *item = tree->get_selected();
	const TreeItemType type = item ? _get_item_type(*item) : TREE_ITEM_TYPE_ROOT;
	const bool is_connection = type == TREE_ITEM_TYPE_CONNECTION;

	connect_button->set_text(is_connection ? TTR("Disconnect") : TTR("Connect..."));
	connect_button->set_button_icon(get_editor_theme_icon(is_connection ? CACHED_NAME("Unlinked") : CACHED_NAME("Instance")));

	bool disabled = true;
	if (is_connection) {
		const Object::Connection connection = item->get_metadata(0);
		disabled = _is_inherited(connection);
	} else if (type == TREE_ITEM_TYPE_SIGNAL) {
		disabled = is_editing_resource;
	}
	connect_button->set_disabled(disabled);
}

// Activation is a double click.
void ConnectionsDock::_tree_item_activated() {
	TreeItem *item = tree->get_selected();
	if (!item) {
		return;
	}
	const TreeItemType type = _get_item_type(*item);
	if (type == TREE_ITEM_TYPE_SIGNAL) {
		_open_connection_dialog(*item);
	} else if (type == TREE_ITEM_TYPE_CONNECTION) {
		_go_to_method(*item);
	}
}
