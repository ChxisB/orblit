/**************************************************************************/
/*  visual_shader_editor_graph_state.cpp                                  */

#include "../visual_shader_group.h"
#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"

#include "core/io/config_file.h"
#include "core/object/callable_mp.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/button.h"
#include "scene/ui/graph_edit.h"

namespace {

// Group instances and the group boundary nodes show ports that depend on the group.
bool depends_on_group_ports(const Ref<VisualShaderNode> &in_node) {
	const VisualShaderNode *raw = in_node.ptr();
	return Object::cast_to<VisualShaderNodeGroup>(raw) || Object::cast_to<VisualShaderNodeGroupInput>(raw) || Object::cast_to<VisualShaderNodeGroupOutput>(raw);
}

bool names_any_of(const List<int> &in_ids, const StringName &in_first, const StringName &in_second) {
	for (const int id : in_ids) {
		const StringName name = itos(id);
		if (in_first == name || in_second == name) {
			return true;
		}
	}
	return false;
}

bool links_any_of(const List<int> &in_ids, const ShaderGraph::Connection &in_link) {
	for (const int id : in_ids) {
		if (in_link.from_node == id || in_link.to_node == id) {
			return true;
		}
	}
	return false;
}

// A group can lose ports while it is open. The links of its instances then point past the last port.
void drop_links_past_group_ports(const Ref<ShaderGraph> &in_graph) {
	List<ShaderGraph::Connection> links;
	in_graph->get_node_connections(&links);

	for (const ShaderGraph::Connection &link : links) {
		const Ref<VisualShaderNodeGroup> source = in_graph->get_node(link.from_node);
		if (source.is_valid() && source->get_group().is_valid() && link.from_port >= source->get_output_port_count()) {
			in_graph->disconnect_nodes(link.from_node, link.from_port, link.to_node, link.to_port);
			continue;
		}
		const Ref<VisualShaderNodeGroup> target = in_graph->get_node(link.to_node);
		if (target.is_valid() && target->get_group().is_valid() && link.to_port >= target->get_input_port_count()) {
			in_graph->disconnect_nodes(link.from_node, link.from_port, link.to_node, link.to_port);
		}
	}
}

VisualShaderNodeParameterRef::ParameterType reference_type_of(const VisualShaderNodeParameter *in_parameter) {
	using Ref_ = VisualShaderNodeParameterRef;
	if (Object::cast_to<VisualShaderNodeFloatParameter>(in_parameter)) {
		return Ref_::PARAMETER_TYPE_FLOAT;
	}
	if (Object::cast_to<VisualShaderNodeIntParameter>(in_parameter)) {
		return Ref_::PARAMETER_TYPE_INT;
	}
	if (Object::cast_to<VisualShaderNodeUIntParameter>(in_parameter)) {
		return Ref_::PARAMETER_TYPE_UINT;
	}
	if (Object::cast_to<VisualShaderNodeBooleanParameter>(in_parameter)) {
		return Ref_::PARAMETER_TYPE_BOOLEAN;
	}
	if (Object::cast_to<VisualShaderNodeVec2Parameter>(in_parameter)) {
		return Ref_::PARAMETER_TYPE_VECTOR2;
	}
	if (Object::cast_to<VisualShaderNodeVec3Parameter>(in_parameter)) {
		return Ref_::PARAMETER_TYPE_VECTOR3;
	}
	if (Object::cast_to<VisualShaderNodeVec4Parameter>(in_parameter)) {
		return Ref_::PARAMETER_TYPE_VECTOR4;
	}
	if (Object::cast_to<VisualShaderNodeTransformParameter>(in_parameter)) {
		return Ref_::PARAMETER_TYPE_TRANSFORM;
	}
	if (Object::cast_to<VisualShaderNodeColorParameter>(in_parameter)) {
		return Ref_::PARAMETER_TYPE_COLOR;
	}
	return Ref_::UNIFORM_TYPE_SAMPLER;
}

} // namespace

void VisualShaderEditor::_edit_group_in_graph(int in_idx_arg) {
	const Ref<VisualShaderNodeGroup> instance = edited_shader_graph->get_node(in_idx_arg);
	if (instance.is_null()) {
		return;
	}

	const Ref<VisualShaderGroup> opened = instance->get_group();
	if (opened.is_null()) {
		return;
	}

	edited_shader_graph = opened->get_graph().ptr();
	group_edit_stack.push_back(instance->get_group());

	_update_available_nodes();
	_update_graph();
	_restore_editor_state();
}

void VisualShaderEditor::_exit_group() {
	RETURN_IF_MSG(group_edit_stack.is_empty(), "Cannot exit group: group edit stack is empty.");

	group_edit_stack.pop_back();
	if (group_edit_stack.is_empty()) {
		edited_shader_graph = visual_shader->get_graph(get_current_shader_type());
	} else {
		const Ref<VisualShaderGroup> parent = group_edit_stack.back()->get();
		if (parent.is_null()) {
			return;
		}
		edited_shader_graph = parent->get_graph().ptr();
	}

	// Adding or removing ports inside a group does not touch the links outside of it.
	// The stale ones have to go before the graph view is built.
	drop_links_past_group_ports(edited_shader_graph);

	_update_available_nodes();
	_update_graph();
	_restore_editor_state();
}

void VisualShaderEditor::_update_group_related_nodes() {
	List<int> affected;
	for (const int node_id : edited_shader_graph->get_node_ids()) {
		if (depends_on_group_ports(edited_shader_graph->get_node(node_id))) {
			affected.push_back(node_id);
		}
	}

	// GraphEdit keeps its links when a node is rebuilt, so the links of affected nodes are removed
	// first and restored after the rebuild. The list is copied because disconnecting edits it.
	const Vector<Ref<GraphEdit::Connection>> shown_links = graph->get_connections();
	for (const Ref<GraphEdit::Connection> &shown : shown_links) {
		if (names_any_of(affected, shown->from_node, shown->to_node)) {
			graph->disconnect_node(shown->from_node, shown->from_port, shown->to_node, shown->to_port);
		}
	}

	for (const int node_id : affected) {
		graph_plugin->update_node(get_current_shader_type(), node_id);
	}

	List<ShaderGraph::Connection> model_links;
	edited_shader_graph->get_node_connections(&model_links);
	for (const ShaderGraph::Connection &link : model_links) {
		if (links_any_of(affected, link)) {
			graph->connect_node(itos(link.from_node), link.from_port, itos(link.to_node), link.to_port);
		}
	}
}

void VisualShaderEditor::_edit_group_ports_pressed(int in_group_input_node_id, Button *in_button) {
	RETURN_IF_NULL(in_button);
	const Ref<VisualShaderNodeGroupInput> as_input = edited_shader_graph->get_node(in_group_input_node_id);
	const Ref<VisualShaderNodeGroupOutput> as_output = edited_shader_graph->get_node(in_group_input_node_id);
	if (as_input.is_null() && as_output.is_null()) {
		return;
	}

	const bool editing_inputs = as_input.is_valid();
	VisualShaderGroup *edited_group = editing_inputs ? as_input->get_group() : as_output->get_group();
	RETURN_IF_NULL(edited_group);

	group_ports_dialog->set_dialog_mode(editing_inputs);
	group_ports_dialog->set_group(edited_group);
	group_ports_dialog->set_position(get_screen_position() + get_local_mouse_position());
	group_ports_dialog->popup();
}

void VisualShaderEditor::_update_parameters(bool in_update_refs) {
	const RID shader_rid = visual_shader->get_rid();
	VisualShaderNodeParameterRef::clear_parameters(shader_rid);

	for (int t = 0; t < VisualShader::TYPE_MAX; t++) {
		const VisualShader::Type type = (VisualShader::Type)t;
		for (const int node_id : visual_shader->get_node_list(type)) {
			const Ref<VisualShaderNodeParameter> parameter = visual_shader->get_node(type, node_id);
			if (parameter.is_valid()) {
				VisualShaderNodeParameterRef::add_parameter(shader_rid, parameter->get_parameter_name(), reference_type_of(parameter.ptr()));
			}
		}
	}

	if (in_update_refs) {
		graph_plugin->update_parameter_refs();
	}
}

void VisualShaderEditor::_update_parameter_refs(HashSet<String> &in_deleted_names) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	for (int t = 0; t < VisualShader::TYPE_MAX; t++) {
		const VisualShader::Type type = VisualShader::Type(t);
		const Vector<int> node_ids = visual_shader->get_node_list(type);

		for (int pos = 1; pos < node_ids.size(); pos++) {
			const Ref<VisualShaderNodeParameterRef> reference = visual_shader->get_node(type, node_ids[pos]);
			if (reference.is_null() || !in_deleted_names.has(reference->get_parameter_name())) {
				continue;
			}
			history->add_do_method(reference.ptr(), "set_parameter_name", "[None]");
			history->add_undo_method(reference.ptr(), "set_parameter_name", reference->get_parameter_name());
			history->add_do_method(graph_plugin.ptr(), "update_node", type, node_ids[pos]);
			history->add_undo_method(graph_plugin.ptr(), "update_node", type, node_ids[pos]);
		}
	}
}

void VisualShaderEditor::_update_graph() {
	if (edited_shader_graph.is_null() || !is_inside_stage()) {
		return;
	}

	const VisualShader::Type type = get_current_shader_type();
	graph->clear_connections();

	Vector<GraphElement *> old_elements;
	for (int i = 0; i < graph->get_child_count(); i++) {
		if (GraphElement *element = Object::cast_to<GraphElement>(graph->get_child(i))) {
			old_elements.push_back(element);
		}
	}
	for (GraphElement *element : old_elements) {
		graph->remove_child(element);
		heap_delete(element);
	}

	List<ShaderGraph::Connection> links;
	edited_shader_graph->get_node_connections(&links);
	graph_plugin->set_connections(links);

	const Vector<int> node_ids = edited_shader_graph->get_node_ids();

	// Input nodes inside a group do not know the shader they will end up in. Give them the edited one.
	if (_is_editing_group()) {
		const Shader::Mode shader_mode = _get_validation_shader_mode();
		for (const int node_id : node_ids) {
			const Ref<VisualShaderNodeInput> input = edited_shader_graph->get_node(node_id);
			if (input.is_valid()) {
				input->set_shader_mode(shader_mode);
				input->set_shader_type(VisualShader::TYPE_MAX);
			}
		}
	}

	_update_parameters(false);
	_update_varyings();

	graph_plugin->clear_links();
	graph_plugin->update_theme();

	// Frames can only be filled once every node exists, so that part runs after the loop.
	for (const int node_id : node_ids) {
		graph_plugin->add_node(type, node_id, false, false);
	}
	for (const ShaderGraph::Connection &link : links) {
		graph->connect_node(itos(link.from_node), link.from_port, itos(link.to_node), link.to_port);
	}

	for (const int node_id : node_ids) {
		const Ref<VisualShaderNode> node = edited_shader_graph->get_node(node_id);
		CONTINUE_IF_MSG(node.is_null(), "Entity is null.");
		if (node->get_frame() != -1) {
			graph->attach_graph_element_to_frame(itos(node_id), itos(node->get_frame()));
		}
	}

	graph->set_minimap_opacity(float(GET_EDITOR_SETTING("editors/visual_editors/minimap_opacity")));
	graph->set_connection_lines_curvature(float(GET_EDITOR_SETTING("editors/visual_editors/lines_curvature")));
	exit_group_button->set_visible(!group_edit_stack.is_empty());
}

void VisualShaderEditor::_restore_editor_state() {
	const String section = _get_cache_id_string();
	const Vector2 remembered_offset = vs_editor_cache->get_value(section, _get_cache_key("offset"), Vector2());
	const real_t remembered_zoom = vs_editor_cache->get_value(section, _get_cache_key("zoom"), 1.0);

	// The scroll range is only final after the layout pass, and the offset is clamped to it. So both calls wait.
	member_callable(graph, &GraphEdit::set_zoom).call_deferred(remembered_zoom);
	member_callable(graph, &GraphEdit::set_scroll_offset).call_deferred(remembered_offset);

	shader_fully_loaded = true;
}

String VisualShaderEditor::_get_cache_id_string() const {
	EditorFileSystem *files = EditorFileSystem::get_singleton();
	ResourceUID *uids = ResourceUID::get_singleton();
	const bool inside_group = !group_edit_stack.is_empty();

	if (inside_group) {
		const ResourceUID::ID group_uid = files->get_file_uid(group_edit_stack.back()->get()->get_path());
		if (group_uid != ResourceUID::INVALID_ID) {
			return uids->id_to_text(group_uid);
		}
	}

	// An embedded group has no uid. It is told apart by its scene unique id behind the shader's id.
	String key = visual_shader->get_path();
	const ResourceUID::ID shader_uid = files->get_file_uid(key);
	if (shader_uid != ResourceUID::INVALID_ID) {
		key = uids->id_to_text(shader_uid);
	}
	if (inside_group) {
		key += ":" + group_edit_stack.back()->get()->get_scene_unique_id();
	}
	return key;
}

String VisualShaderEditor::_get_cache_key(const String &in_prop_name) const {
	if (!group_edit_stack.is_empty()) {
		return in_prop_name;
	}
	return "type" + itos(get_current_shader_type()) + ":" + in_prop_name;
}
