/**************************************************************************/
/*  script_text_editor_drop.cpp                                           */

#include "core/input/input.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/script/script_text_editor.h"
#include "editor/script/script_text_editor_drop_rules.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/stage/stage.h"

namespace ScriptDropParts {

bool uses_single_quotes() {
	return GET_EDITOR_SETTING("text_editor/completion/use_single_quotes");
}

String quoted(const String &in_text) {
	return ScriptDropRules::quote(in_text, uses_single_quotes());
}

// The text a dropped resource becomes when the member key is held: a preload, or a constant that
// holds one.
String resource_as_member(const Ref<Resource> &in_resource, bool in_create_field, bool in_allow_uid) {
	String path = in_resource->get_path();
	if (in_allow_uid) {
		const ResourceUID::ID id = ResourceLoader::get_resource_uid(path);
		if (id != ResourceUID::INVALID_ID) {
			path = ResourceUID::get_singleton()->id_to_text(id);
		}
	}
	if (!in_create_field) {
		return ScriptDropRules::preload_call(path, uses_single_quotes());
	}
	const bool is_script = in_resource->is_class(CACHED_NAME("Script"));
	const String name = ScriptDropRules::constant_name(in_resource->get_name(), in_resource->get_path(), is_script);
	return ScriptDropRules::preload_constant(name, path, uses_single_quotes());
}

// A node with a script that has a global name is typed by that name, and by its own class otherwise.
StringName node_type_name(Entity *in_node) {
	StringName custom;
	Ref<Script> attached = in_node->get_script();
	while (attached.is_valid() && custom.is_empty()) {
		custom = attached->get_global_name();
		attached = attached->get_base_script();
	}
	return custom.is_empty() ? in_node->get_class_name() : custom;
}

struct NodeReference {
	bool unique = false;
	String path;
};

// Names a node from the script of in_script_node. A node with a unique name is reached by that name.
NodeReference reference_to(Entity *in_node, Entity *in_script_node, bool in_ascii_only) {
	NodeReference reference;
	const bool same_owner = in_node->get_owner() == in_script_node || in_node->get_owner() == in_script_node->get_owner();
	reference.unique = in_node->is_unique_name_in_owner() && same_owner;
	const String raw = reference.unique ? String(in_node->get_name()) : String(in_script_node->get_path_to(in_node));
	reference.path = ScriptDropRules::path_text(raw, in_ascii_only, uses_single_quotes());
	return reference;
}

String node_variable_name(Entity *in_node) {
	return ScriptDropRules::variable_name(String(in_node->get_name()), String());
}

void toast(const String &in_text, EditorToaster::Severity in_severity) {
	EditorToaster::get_singleton()->popup_str(in_text, in_severity);
}

// What the help label says about the keys that change a drop.
String drop_help_text(const Dictionary &in_info) {
	const String ctrl_name = keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL);
	const String alt_name = keycode_get_string((Key)KeyModifierMask::ALT);
	const bool as_uid = bool(GET_EDITOR_SETTING("text_editor/behavior/files/drop_preload_resources_as_uid"));
	const String default_option = as_uid ? TTR("UID path") : TTR("file path");
	const String other_option = as_uid ? TTR("file path") : TTR("UID path");

	const String type = in_info.get("type", "");
	if (type == "files" || type == "files_and_dirs" || type == "resource") {
		const Array files = in_info.get("files", Array());
		const int count = files.size();
		return String("\n").join({
				TPL(count, TTR("Drop file path."), TTR("Drop file paths.")),
				vformat(TPL(count, TTR("Hold %s: Add const preload by %s."), TTR("Hold %s: Add const preloads by %s.")), ctrl_name, default_option),
				vformat(TPL(count, TTR("Hold %s+Shift: Add const preload by %s."), TTR("Hold %s+Shift: Add const preloads by %s.")), ctrl_name, other_option),
				vformat(TPL(count, TTR("Hold %s: Add @export var pointing to the resource."), TTR("Hold %s: Add @export vars pointing to the resources.")), alt_name),
		});
	}
	if (type == "nodes") {
		const Array nodes = in_info["nodes"];
		const int count = nodes.size();
		return String("\n").join({
				TPL(count, TTR("Drop node path."), TTR("Drop node paths.")),
				vformat(TPL(count, TTR("Hold %s: Add @onready var pointing to the node path."), TTR("Hold %s: Add @onready vars pointing to the node paths.")), ctrl_name),
				vformat(TPL(count, TTR("Hold %s: Add @export var pointing to the node."), TTR("Hold %s: Add @export vars pointing to the nodes.")), alt_name),
		});
	}
	if (type == "obj_property") {
		return TTR("Drop property path.");
	}
	return String();
}

// The nodes the inspector shows, when they use the script.
void collect_inspected_nodes(const Ref<Script> &in_script, Vector<ObjectID> &out_ids) {
	EditorInspector *inspector = EditorInterface::get_singleton()->get_inspector();
	if (!inspector) {
		return;
	}
	Object *shown = inspector->get_edited_object();
	if (Entity *single = Object::cast_to<Entity>(shown)) {
		if (single->get_script() == in_script) {
			out_ids.push_back(single->get_instance_id());
		}
		return;
	}
	MultiEntityEdit *several = Object::cast_to<MultiEntityEdit>(shown);
	if (!several) {
		return;
	}
	Entity *scene = EditorNode::get_singleton()->get_edited_scene();
	for (int i = 0; i < several->get_entity_count(); i++) {
		EntityPath path = several->get_entity(i);
		Entity *node = scene->get_entity(path);
		if (node->get_script() == in_script) {
			out_ids.push_back(node->get_instance_id());
		}
	}
}

} // namespace ScriptDropParts

Variant ScriptTextEditor::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	return Variant();
}

bool ScriptTextEditor::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	Dictionary drag_data = in_data_arg;
	if (!drag_data.has("type")) {
		return false;
	}
	static const char *const ACCEPTED_TYPES[] = { "resource", "files", "nodes", "obj_property", "files_and_dirs" };
	const String type = drag_data["type"];
	for (const char *accepted : ACCEPTED_TYPES) {
		if (type == accepted) {
			_set_drop_info_text(drag_data);
			return true;
		}
	}
	return false;
}

void ScriptTextEditor::_set_drop_info_text(const Dictionary &in_info) const {
	if (drag_info_label->is_visible() || !GET_EDITOR_SETTING("text_editor/appearance/drag_and_drop_info/show_drag_and_drop_info")) {
		return;
	}
	const String text = ScriptDropParts::drop_help_text(in_info);
	if (text.is_empty()) {
		return;
	}
	drag_info_label->show();
	drag_info_label->set_text(text);
	drag_info_label->set_anchors_and_offsets_preset(Control::PRESET_BOTTOM_RIGHT, Control::PRESET_MODE_MINSIZE, 20 * EDSCALE);
}

ScriptTextEditor::DropRequest ScriptTextEditor::_read_drop_request(const Point2 &in_point) const {
	CodeEdit *edit = _edit();
	DropRequest request;

	// A drop without a position goes to the caret. Both pairs are (column, line).
	const bool at_caret = in_point == Vector2(Math::INF, Math::INF);
	const Point2i spot = at_caret ? Point2i(edit->get_caret_column(0), edit->get_caret_line(0)) : edit->get_line_column_at_pos(in_point);
	request.line = spot.y;
	request.column = spot.x;
	request.selection = edit->get_selection_at_line_column(request.line, request.column);

	if (request.selection >= 0) {
		// A drop on a selection replaces it.
		const int selection = request.selection;
		request.line = edit->get_selection_from_line(selection);
		request.column = edit->get_selection_from_column(selection);
		const bool starts_line = request.column <= edit->get_first_non_whitespace_column(request.line);
		const bool ends_line = edit->get_selection_to_column(selection) == edit->get_line(edit->get_selection_to_line(selection)).length();
		request.on_empty_line = starts_line && ends_line;
	} else {
		const String text = edit->get_line(request.line);
		request.on_empty_line = text.is_empty() || edit->get_first_non_whitespace_column(request.line) == text.length();
	}

	Input *input = Input::get_singleton();
	request.as_member = input->is_key_pressed(Key::CMD_OR_CTRL);
	request.as_export = input->is_key_pressed(Key::ALT);
	request.as_uid = input->is_key_pressed(Key::SHIFT) != bool(GET_EDITOR_SETTING("text_editor/behavior/files/drop_preload_resources_as_uid"));
	return request;
}

String ScriptTextEditor::_get_dropped_resource_as_exported_member(const Ref<Resource> &in_resource, const Vector<ObjectID> &in_script_instance_obj_ids) {
	const String variable = ScriptDropRules::variable_name(in_resource->get_name(), in_resource->get_path());

	StringName class_name = in_resource->get_class();
	const Ref<Script> attached = in_resource->get_script();
	if (attached.is_valid() && !attached->get_global_name().is_empty()) {
		class_name = attached->get_global_name();
	}

	for (ObjectID id : in_script_instance_obj_ids) {
		pending_dragged_exports.push_back(DraggedExport{ id, class_name, variable, in_resource });
	}
	return vformat("@export var %s: %s", variable, class_name);
}

String ScriptTextEditor::_text_for_resource_drop(Dictionary &in_data, const DropRequest &in_request) {
	const Ref<Resource> resource = in_data["resource"];
	if (resource.is_null()) {
		return String();
	}
	const String path = resource->get_path();
	if (path.is_empty() || path.ends_with("::")) {
		ScriptDropParts::toast(TTR("The resource does not have a valid path because it has not been saved.\nPlease save the scene or resource that contains this resource and try again."), EditorToaster::SEVERITY_ERROR);
		return String();
	}

	String text;
	if (in_request.as_member) {
		if (resource->is_built_in()) {
			ScriptDropParts::toast(TTR("Preloading internal resources is not supported."), EditorToaster::SEVERITY_ERROR);
		} else {
			text = ScriptDropParts::resource_as_member(resource, in_request.on_empty_line, in_request.as_uid);
		}
	} else if (in_request.as_export) {
		text = _get_dropped_resource_as_exported_member(resource, _get_objects_for_export_assignment());
	} else {
		text = ScriptDropParts::quoted(path);
	}
	// A refused drop inserts nothing, not even the line break.
	if (in_request.on_empty_line && !text.is_empty()) {
		text += "\n";
	}
	return text;
}

String ScriptTextEditor::_text_for_file_drop(Dictionary &in_data, const DropRequest &in_request) {
	const PackedStringArray files = in_data["files"];
	const bool wants_resources = in_request.as_member || in_request.as_export;

	PackedStringArray parts;
	for (const String &path : files) {
		if (!wants_resources || !ResourceLoader::exists(path)) {
			parts.append(ScriptDropParts::quoted(path));
			continue;
		}
		Ref<Resource> resource = ResourceLoader::load(path);
		if (resource.is_null()) {
			// The file exists but did not load. The path and the name are all that is needed, and an empty resource holds both.
			resource.instantiate();
			resource->set_path_cache(path);
		}
		if (in_request.as_member) {
			parts.append(ScriptDropParts::resource_as_member(resource, in_request.on_empty_line, in_request.as_uid));
		} else {
			parts.append(_get_dropped_resource_as_exported_member(resource, _get_objects_for_export_assignment()));
		}
	}

	CodeEdit *edit = _edit();
	ScriptDropRules::Indent indent;
	if (in_request.on_empty_line) {
		indent.level = edit->get_indent_level(in_request.line);
		indent.tab_size = edit->get_tab_size();
		indent.spaces = edit->is_indent_using_spaces();
	}
	const String separator = ScriptDropRules::list_separator(in_request.on_empty_line, indent);
	const String joined = separator.join(parts);
	return in_request.on_empty_line ? joined + separator : joined;
}

String ScriptTextEditor::_onready_text(const Array &in_nodes, Entity *in_script_node, const DropRequest &in_request, bool &out_new_line_first) {
	const bool typed = GET_EDITOR_SETTING("text_editor/completion/add_type_hints");
	out_new_line_first = !in_request.on_empty_line && in_request.column != 0;

	String text;
	for (int i = 0; i < in_nodes.size(); i++) {
		EntityPath path = in_nodes[i];
		Entity *node = get_entity(path);
		if (!node) {
			continue;
		}
		if (!text.is_empty()) {
			text += "\n";
		}
		const ScriptDropParts::NodeReference reference = ScriptDropParts::reference_to(node, in_script_node, false);
		const char sigil = reference.unique ? '%' : '$';
		const String name = ScriptDropParts::node_variable_name(node);
		if (typed) {
			text += vformat("@onready var %s: %s = %c%s", name, ScriptDropParts::node_type_name(node), sigil, reference.path);
		} else {
			text += vformat("@onready var %s = %c%s", name, sigil, reference.path);
		}
	}
	if (!text.is_empty() && (in_request.on_empty_line || in_request.column == 0)) {
		text += "\n";
	}
	return text;
}

String ScriptTextEditor::_export_text(const Array &in_nodes) {
	const Vector<ObjectID> targets = _get_objects_for_export_assignment();

	String text;
	for (int i = 0; i < in_nodes.size(); i++) {
		EntityPath path = in_nodes[i];
		Entity *node = get_entity(path);
		if (!node) {
			continue;
		}
		const String name = ScriptDropParts::node_variable_name(node);
		const StringName class_name = ScriptDropParts::node_type_name(node);
		text += vformat("@export var %s: %s\n", name, class_name);
		for (ObjectID id : targets) {
			pending_dragged_exports.push_back(DraggedExport{ id, class_name, name, node });
		}
	}
	return text;
}

String ScriptTextEditor::_path_list_text(const Array &in_nodes, Entity *in_script_node) {
	String text;
	for (int i = 0; i < in_nodes.size(); i++) {
		EntityPath path = in_nodes[i];
		Entity *node = get_entity(path);
		if (!node) {
			continue;
		}
		if (!text.is_empty()) {
			text += ", ";
		}
		const ScriptDropParts::NodeReference reference = ScriptDropParts::reference_to(node, in_script_node, true);
		text += String(reference.unique ? "%" : "$") + reference.path;
	}
	return text;
}

String ScriptTextEditor::_text_for_node_drop(Dictionary &in_data, const DropRequest &in_request, bool &out_new_line_first) {
	Entity *scene_root = get_stage()->get_edited_scene_root();
	if (!scene_root) {
		EditorNode::get_singleton()->show_warning(TTR("Can't drop nodes without an open scene."));
		return String();
	}
	const Ref<Script> script = edited_res;
	if (!ClassRegistry::is_parent_class(script->get_instance_base_type(), "Entity")) {
		ScriptDropParts::toast(vformat(TTR("Can't drop nodes because script '%s' does not inherit Node."), get_document_name()), EditorToaster::SEVERITY_WARNING);
		return String();
	}

	Entity *script_node = _find_script_owner(scene_root, script);
	if (!script_node) {
		script_node = scene_root;
	}
	const Array nodes = in_data["nodes"];
	if (in_request.as_member) {
		return _onready_text(nodes, script_node, in_request, out_new_line_first);
	}
	if (in_request.as_export) {
		return _export_text(nodes);
	}
	return _path_list_text(nodes, script_node);
}

void ScriptTextEditor::_insert_dropped_text(const DropRequest &in_request, const String &in_text, bool in_new_line_first) {
	CodeEdit *edit = _edit();
	// The drag caret leaves before the edit, so that it is not part of the undo step.
	edit->remove_drag_caret();
	edit->begin_complex_operation();
	if (in_request.selection >= 0) {
		edit->delete_selection(in_request.selection);
	}
	edit->remove_secondary_carets();
	edit->deselect();
	edit->set_caret_line(in_request.line);

	String text = in_text;
	if (in_new_line_first) {
		edit->set_caret_column(edit->get_line(in_request.line).length());
		text = "\n" + text;
	} else {
		edit->set_caret_column(in_request.column);
	}
	edit->insert_text_at_caret(text);
	edit->end_complex_operation();
	edit->grab_focus();
	drag_info_label->hide();
}

void ScriptTextEditor::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	Dictionary drag_data = in_data_arg;
	const DropRequest request = _read_drop_request(in_point);

	String text;
	bool new_line_first = false;
	const String type = drag_data.get("type", "");
	if (type == "resource") {
		text = _text_for_resource_drop(drag_data, request);
	} else if (type == "files" || type == "files_and_dirs") {
		text = _text_for_file_drop(drag_data, request);
	} else if (type == "nodes") {
		text = _text_for_node_drop(drag_data, request, new_line_first);
	} else if (type == "obj_property") {
		// Quotes may appear in a property name. The text is escaped for the quote style in use.
		const bool literal = GET_EDITOR_SETTING("text_editor/completion/add_node_path_literals");
		text = String(literal ? "^" : "") + ScriptDropParts::quoted(String(drag_data["property"]));
	}

	if (!text.is_empty()) {
		_insert_dropped_text(request, text, new_line_first);
	}
}

Vector<ObjectID> ScriptTextEditor::_get_objects_for_export_assignment() const {
	Vector<ObjectID> objects;
	Entity *scene_root = get_stage()->get_edited_scene_root();
	const Ref<Script> script = edited_res;
	if (!scene_root || !ClassRegistry::is_parent_class(script->get_instance_base_type(), "Entity")) {
		return objects;
	}

	ScriptDropParts::collect_inspected_nodes(script, objects);
	// Nothing inspected may use this script. The first node in the scene that does is the next best target.
	if (objects.is_empty()) {
		if (Entity *first = _find_script_owner(scene_root, script)) {
			objects.push_back(first->get_instance_id());
		}
	}
	return objects;
}

bool ScriptTextEditor::_assign_dragged_export(const DraggedExport &in_export, bool &out_assigned) {
	Object *target = ObjectRegistry::get_instance(in_export.obj_id);
	if (!target) {
		PRINT_WARNING("Object not found, can't assign export variable.");
		return true;
	}
	ScriptInstance *instance = target->get_script_instance();
	if (!instance) {
		PRINT_WARNING("Script on " + target->to_string() + " does not exist anymore, can't assign export variable.");
		return true;
	}

	// The variable can only be set once its script compiles.
	const String script_path = instance->get_script()->get_path();
	for (const EditorLanguage::ScriptError &error : findings.errors) {
		if (error.path == script_path) {
			return false;
		}
	}

	List<PropertyInfo> properties;
	instance->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		if (property.name == in_export.variable_name && property.hint_string == in_export.class_name) {
			out_assigned = instance->set(in_export.variable_name, in_export.value);
			break;
		}
	}
	return true;
}

void ScriptTextEditor::_assign_dragged_export_variables() {
	RETURN_IF(pending_dragged_exports.is_empty());

	bool any_assigned = false;
	for (int i = pending_dragged_exports.size() - 1; i >= 0; i--) {
		bool assigned = false;
		if (_assign_dragged_export(pending_dragged_exports[i], assigned)) {
			pending_dragged_exports.remove_at(i);
		}
		any_assigned = any_assigned || assigned;
	}
	if (any_assigned) {
		EditorInterface::get_singleton()->mark_scene_as_unsaved();
	}
}
