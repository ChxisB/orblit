/**************************************************************************/
/*  script_text_editor_connections.cpp                                    */

#include "script_text_editor.h"

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/script/script_text_editor_rules.h"
#include "scene/stage/stage.h"

namespace ScriptConnectionMarks {

// Only nodes of the open scene are looked at. A node that another scene owns is left out with
// everything below it.
bool belongs_to_scene(Entity *in_root, Entity *in_at) {
	return in_at == in_root || in_at->get_owner() == in_root;
}

bool chain_has_method(const Ref<Script> &in_script, const StringName &in_method) {
	for (Ref<Script> parent = in_script->get_base_script(); parent.is_valid(); parent = parent->get_base_script()) {
		if (parent->has_method(in_method)) {
			return true;
		}
	}
	return false;
}

// Names the script or the engine class that a function overrides, or gives an empty text. The walk
// over the engine classes goes on after a hit, so a hit in a parent class replaces one found lower.
String find_overridden_base(const Ref<Script> &in_script, const StringName &in_name) {
	StringName base_class = in_script->get_instance_base_type();
	for (Ref<Script> parent = in_script->get_base_script(); parent.is_valid(); parent = parent->get_base_script()) {
		if (parent->has_method(in_name)) {
			return "script:" + parent->get_path();
		}
		base_class = parent->get_instance_base_type();
	}

	String found;
	while (base_class) {
		List<MethodInfo> methods;
		ClassRegistry::get_method_list(base_class, &methods, true);
		for (const MethodInfo &method : methods) {
			if (method.name == in_name) {
				found = "builtin:" + base_class;
				break;
			}
		}
		ClassRegistry::ClassInfo *parent_info = ClassRegistry::classes.getptr(base_class)->inherits_ptr;
		if (parent_info == nullptr) {
			break;
		}
		base_class = parent_info->class_descriptor->get_name();
	}
	return found;
}

} // namespace ScriptConnectionMarks

Entity *ScriptTextEditor::_find_node_with_script(Entity *in_root, Entity *in_at, const Ref<Script> &in_script) {
	if (!ScriptConnectionMarks::belongs_to_scene(in_root, in_at)) {
		return nullptr;
	}
	const Ref<Script> attached = in_at->get_script();
	if (attached == in_script) {
		return in_at;
	}
	for (int i = 0; i < in_at->get_child_count(); i++) {
		if (Entity *found = _find_node_with_script(in_root, in_at->get_child(i), in_script)) {
			return found;
		}
	}
	return nullptr;
}

void ScriptTextEditor::_gather_nodes_with_script(Entity *in_root, Entity *in_at, const Ref<Script> &in_script, Vector<Entity *> &out_nodes) {
	if (!ScriptConnectionMarks::belongs_to_scene(in_root, in_at)) {
		return;
	}
	const Ref<Script> attached = in_at->get_script();
	if (attached == in_script) {
		out_nodes.push_back(in_at);
	}
	for (int i = 0; i < in_at->get_child_count(); i++) {
		_gather_nodes_with_script(in_root, in_at->get_child(i), in_script, out_nodes);
	}
}

Entity *ScriptTextEditor::_find_script_owner(Entity *in_at, const Ref<Script> &in_script) {
	if (in_at->get_script() == in_script) {
		return in_at;
	}
	for (int i = 0; i < in_at->get_child_count(); i++) {
		if (Entity *found = _find_script_owner(in_at->get_child(i), in_script)) {
			return found;
		}
	}
	return nullptr;
}

Entity *ScriptTextEditor::_scene_node_using_script() const {
	Entity *root = get_stage()->get_edited_scene_root();
	if (!root) {
		return nullptr;
	}
	const Ref<Script> script = edited_res;
	return _find_node_with_script(root, root, script);
}

int ScriptTextEditor::_line_of_function(const StringName &in_name) const {
	for (const String &entry : functions) {
		if (ScriptTextRules::function_name(entry) == in_name) {
			return ScriptTextRules::function_line(entry);
		}
	}
	return -1;
}

void ScriptTextEditor::_clear_connection_gutter() {
	CodeEdit *edit = _edit();
	edit->set_gutter_width(connection_gutter, edit->get_line_height());
	for (int line = 0; line < edit->get_line_count(); line++) {
		edit->set_line_gutter_metadata(line, connection_gutter, Dictionary());
		edit->set_line_gutter_icon(line, connection_gutter, nullptr);
		edit->set_line_gutter_clickable(line, connection_gutter, false);
	}
}

void ScriptTextEditor::_mark_slot(const Connection &in_connection, const Ref<Script> &in_script, HashSet<StringName> &io_marked) {
	if (!(in_connection.flags & CONNECT_PERSIST)) {
		return;
	}
	// A deleted node can still be reached through the undo history.
	Entity *source = Object::cast_to<Entity>(in_connection.signal.get_object());
	if (source && !source->is_inside_stage()) {
		return;
	}
	const StringName method = in_connection.callable.get_method();
	if (io_marked.has(method) || ClassRegistry::has_method(in_script->get_instance_base_type(), method)) {
		return;
	}

	const int line = _line_of_function(method);
	if (line >= 0) {
		Dictionary meta;
		meta["type"] = "connection";
		meta["method"] = method;
		_edit()->set_line_gutter_metadata(line, connection_gutter, meta);
		_edit()->set_line_gutter_icon(line, connection_gutter, get_parent_control()->get_editor_theme_icon(CACHED_NAME("Slot")));
		_edit()->set_line_gutter_clickable(line, connection_gutter, true);
		io_marked.insert(method);
		return;
	}
	// The method may come from a script this one extends.
	if (!ScriptConnectionMarks::chain_has_method(in_script, method)) {
		findings.missing_connections.push_back(in_connection);
	}
}

void ScriptTextEditor::_mark_override(int in_line, const StringName &in_name, const String &in_base) {
	CodeEdit *edit = _edit();
	Dictionary meta = edit->get_line_gutter_metadata(in_line, connection_gutter);
	if (!meta.is_empty()) {
		// The method is a slot as well. The icons merge and a click still lists the connections.
		edit->set_line_gutter_icon(in_line, connection_gutter, get_parent_control()->get_editor_theme_icon(CACHED_NAME("MethodOverrideAndSlot")));
		return;
	}
	meta["type"] = "inherits";
	meta["method"] = in_name;
	meta["base_class"] = in_base;
	edit->set_line_gutter_metadata(in_line, connection_gutter, meta);
	edit->set_line_gutter_icon(in_line, connection_gutter, get_parent_control()->get_editor_theme_icon(CACHED_NAME("MethodOverride")));
	edit->set_line_gutter_clickable(in_line, connection_gutter, true);
}

void ScriptTextEditor::_mark_override_methods(const Ref<Script> &in_script) {
	HashSet<StringName> marked;
	for (const String &entry : functions) {
		const String written_name = ScriptTextRules::function_name(entry);
		if (marked.has(StringName(written_name))) {
			continue;
		}
		const StringName name = ScriptTextRules::unqualified_name(written_name);
		const String base = ScriptConnectionMarks::find_overridden_base(in_script, name);
		if (base.is_empty()) {
			continue;
		}
		_mark_override(ScriptTextRules::function_line(entry), name, base);
		marked.insert(StringName(written_name));
	}
}

void ScriptTextEditor::_update_connected_methods() {
	_clear_connection_gutter();
	findings.missing_connections.clear();
	if (!validation_success) {
		return;
	}
	Entity *root = get_stage()->get_edited_scene_root();
	if (!root) {
		return;
	}

	const Ref<Script> script = edited_res;
	Vector<Entity *> nodes;
	_gather_nodes_with_script(root, root, script, nodes);
	HashSet<StringName> marked;
	for (Entity *node : nodes) {
		List<Connection> connections;
		node->get_signals_connected_to_this(&connections);
		for (const Connection &connection : connections) {
			_mark_slot(connection, script, marked);
		}
	}
	_mark_override_methods(script);
}

void ScriptTextEditor::_update_gutter_indexes() {
	CodeEdit *edit = _edit();
	for (int i = 0; i < edit->get_gutter_count(); i++) {
		const String name = edit->get_gutter_name(i);
		if (name == "connection_gutter") {
			connection_gutter = i;
		} else if (name == "line_numbers") {
			line_number_gutter = i;
		}
	}
}

void ScriptTextEditor::_show_connections_of(const String &in_method) {
	Entity *root = get_stage()->get_edited_scene_root();
	if (!root) {
		return;
	}
	const Ref<Script> script = edited_res;
	Vector<Entity *> nodes;
	_gather_nodes_with_script(root, root, script, nodes);
	connection_info_dialog->popup_connections(in_method, nodes);
}

void ScriptTextEditor::_open_overridden(const String &in_base, const String &in_method) {
	const PackedStringArray parts = in_base.split(":", true, 1);
	if (parts[0] == "script") {
		const Ref<Script> base_script = ResourceLoader::load(parts[1]);
		RETURN_IF(base_script.is_null());
		emit_signal(CACHED_NAME("go_to_method"), base_script, in_method);
	} else if (parts[0] == "builtin") {
		emit_signal(CACHED_NAME("go_to_help"), "class_method:" + parts[1] + ":" + in_method);
	}
}

void ScriptTextEditor::_gutter_clicked(int in_line, int in_gutter) {
	if (in_gutter != connection_gutter) {
		return;
	}
	Dictionary meta = _edit()->get_line_gutter_metadata(in_line, in_gutter);
	const String type = meta.get("type", "");
	if (type.is_empty()) {
		return;
	}
	// Every kind of mark needs the name of a method.
	const String method = meta.get("method", "");
	if (method.is_empty()) {
		return;
	}
	if (type == "connection") {
		_show_connections_of(method);
	} else if (type == "inherits") {
		_open_overridden(meta["base_class"], method);
	}
}
