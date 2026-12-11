/**************************************************************************/
/*  visual_shader_editor_resource.cpp                                     */

#include "../visual_shader_group.h"
#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"

#include "core/io/config_file.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_paths.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/material.h"
#include "scene/ui/check_box.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/option_button.h"

namespace {

String view_cache_file() {
	return EditorPaths::get_singleton()->get_project_settings_dir().path_join("vs_editor_cache.cfg");
}

bool group_stack_differs(const List<Ref<VisualShaderGroup>> &in_current, const TypedArray<VisualShaderGroup> &in_wanted) {
	if ((int)in_current.size() != in_wanted.size()) {
		return true;
	}
	int position = 0;
	for (const Ref<VisualShaderGroup> &entry : in_current) {
		if (entry != Ref<VisualShaderGroup>(in_wanted[position++])) {
			return true;
		}
	}
	return false;
}

// Links of the graph that leave from or arrive at a node that runs the script.
struct ScriptLinks {
	List<ShaderGraph::Connection> leaving;
	List<ShaderGraph::Connection> arriving;
};

ScriptLinks collect_script_links(const Ref<ShaderGraph> &in_graph, const VisualShaderGraphPlugin *in_plugin, const Ref<Script> &in_script) {
	List<ShaderGraph::Connection> everything;
	in_graph->get_node_connections(&everything);

	ScriptLinks found;
	for (const ShaderGraph::Connection &link : everything) {
		if (in_plugin->get_node_script(link.from_node) == in_script) {
			found.leaving.push_back(link);
		} else if (in_plugin->get_node_script(link.to_node) == in_script) {
			found.arriving.push_back(link);
		}
	}
	return found;
}

// Cuts every listed link whose port index is not below the port count any more.
void cut_links_past_ports(const Ref<ShaderGraph> &in_graph, VisualShaderGraphPlugin *in_plugin, VisualShader::Type in_type, const List<ShaderGraph::Connection> &in_links, bool in_use_from_port, int in_port_count) {
	for (const ShaderGraph::Connection &link : in_links) {
		if ((in_use_from_port ? link.from_port : link.to_port) < in_port_count) {
			continue;
		}
		in_graph->disconnect_nodes(link.from_node, link.from_port, link.to_node, link.to_port);
		in_plugin->disconnect_nodes(in_type, link.from_node, link.from_port, link.to_node, link.to_port);
	}
}

// Asks the node for its ports again and drops the links that no longer fit.
void refresh_custom_ports(const Ref<VisualShaderNodeCustom> &in_node, const ScriptLinks &in_links, const Ref<ShaderGraph> &in_graph, VisualShaderGraphPlugin *in_plugin, VisualShader::Type in_type) {
	const VisualShaderNode *as_node = in_node.ptr();
	const int inputs_before = as_node->get_input_port_count();
	const int outputs_before = as_node->get_output_port_count();
	in_node->update_ports();
	const int inputs_now = as_node->get_input_port_count();
	const int outputs_now = as_node->get_output_port_count();

	if (outputs_now != outputs_before) {
		cut_links_past_ports(in_graph, in_plugin, in_type, in_links.leaving, true, outputs_now);
	}
	if (inputs_now != inputs_before) {
		cut_links_past_ports(in_graph, in_plugin, in_type, in_links.arriving, false, inputs_now);
	}
}

// Returns true when at least one node in the graph runs the script.
bool refresh_script_nodes(const Ref<ShaderGraph> &in_graph, VisualShaderGraphPlugin *in_plugin, const Ref<Script> &in_script, int in_first_type, int in_end_type) {
	bool any_node = false;
	for (int t = in_first_type; t < in_end_type; t++) {
		const VisualShader::Type type = (VisualShader::Type)t;
		const ScriptLinks links = collect_script_links(in_graph, in_plugin, in_script);

		for (const int node_id : in_graph->get_node_ids()) {
			const Ref<VisualShaderNodeCustom> custom = in_graph->get_node(node_id);
			if (custom.is_null() || custom->get_script() != in_script) {
				continue;
			}
			any_node = true;
			refresh_custom_ports(custom, links, in_graph, in_plugin, type);
			in_plugin->update_node(type, node_id);
		}
	}
	return any_node;
}

// Removes the nodes that run a deleted script, after cutting their links. Returns true when a node was removed.
bool remove_script_nodes(VisualShader *in_shader, const Ref<ShaderGraph> &in_graph, VisualShaderGraphPlugin *in_plugin, const Ref<Script> &in_script, int in_first_type, int in_end_type) {
	bool removed_any = false;
	for (int t = in_first_type; t < in_end_type; t++) {
		const VisualShader::Type type = (VisualShader::Type)t;

		List<ShaderGraph::Connection> links;
		in_graph->get_node_connections(&links);
		for (const ShaderGraph::Connection &link : links) {
			if (in_plugin->get_node_script(link.from_node) != in_script && in_plugin->get_node_script(link.to_node) != in_script) {
				continue;
			}
			in_graph->disconnect_nodes(link.from_node, link.from_port, link.to_node, link.to_port);
			in_plugin->disconnect_nodes(type, link.from_node, link.from_port, link.to_node, link.to_port);
		}

		for (const int node_id : in_graph->get_node_ids()) {
			const Ref<VisualShaderNodeCustom> custom = in_graph->get_node(node_id);
			if (custom.is_null() || custom->get_script() != in_script) {
				continue;
			}
			in_shader->remove_node(type, node_id);
			in_plugin->remove_node(type, node_id, false);
			removed_any = true;
		}
	}
	return removed_any;
}

String listing_key(const Dictionary &in_data) {
	return String(in_data["category"]) + "/" + String(in_data["name"]);
}

} // namespace

int VisualShaderEditor::_get_default_shader_type() const {
	static const struct {
		int flag;
		VisualShader::Type first_type;
	} first_types[] = {
		{ MODE_FLAGS_PARTICLES, VisualShader::TYPE_START },
		{ MODE_FLAGS_SKY, VisualShader::TYPE_SKY },
		{ MODE_FLAGS_FOG, VisualShader::TYPE_FOG },
		{ MODE_FLAGS_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT },
	};
	for (const auto &entry : first_types) {
		if (mode & entry.flag) {
			return entry.first_type;
		}
	}
	return VisualShader::TYPE_VERTEX;
}

void VisualShaderEditor::_select_shader_type(VisualShader::Type in_type_arg) {
	const int offset = in_type_arg - _get_default_shader_type();
	const bool is_particles = mode & MODE_FLAGS_PARTICLES;

	// Particle types past the third one are the custom ones. They share the selector with the first three.
	if (is_particles && offset >= 3) {
		edit_type->select(offset - 3);
		custom_mode_box->set_pressed(true);
		return;
	}
	edit_type->select(offset);
	if (is_particles) {
		custom_mode_box->set_pressed(false);
	}
}

// Every undo and redo step of this editor runs this first. The step may belong to another shader type or group.
void VisualShaderEditor::_restore_graph_context(int in_shader_type, TypedArray<VisualShaderGroup> in_group_stack) {
	bool rebuild = false;

	if (visual_shader.is_valid() && current_type != (VisualShader::Type)in_shader_type) {
		current_type = (VisualShader::Type)in_shader_type;
		_select_shader_type(current_type);
		rebuild = true;
	}

	if (group_stack_differs(group_edit_stack, in_group_stack)) {
		rebuild = true;
		group_edit_stack.clear();
		for (int i = 0; i < in_group_stack.size(); i++) {
			const Ref<VisualShaderGroup> entry = in_group_stack[i];
			if (entry.is_valid()) {
				group_edit_stack.push_back(entry);
			}
		}
	}

	if (!group_edit_stack.is_empty()) {
		edited_shader_graph = group_edit_stack.back()->get()->get_graph();
	} else if (visual_shader.is_valid()) {
		edited_shader_graph = visual_shader->get_graph(current_type);
	} else if (visual_shader_group.is_valid()) {
		edited_shader_graph = visual_shader_group->get_graph();
	}

	// Rebuilding while nothing changed could free nodes that are in the middle of emitting a signal.
	if (!rebuild) {
		return;
	}
	_update_available_nodes();
	_update_graph();
	_restore_editor_state();
}

void VisualShaderEditor::_vs_create_action(const String &in_name_arg, UndoRedo::MergeMode in_merge_mode) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action_for_history(in_name_arg, EditorUndoRedoManager::GLOBAL_HISTORY, in_merge_mode);
	history->force_fixed_history();

	// The snapshot lets undo and redo switch back to this graph before they touch it.
	TypedArray<VisualShaderGroup> stack_snapshot;
	for (const Ref<VisualShaderGroup> &entry : group_edit_stack) {
		stack_snapshot.push_back(entry);
	}
	history->add_do_method(this, "_restore_graph_context", (int)current_type, stack_snapshot);
	history->add_undo_method(this, "_restore_graph_context", (int)current_type, stack_snapshot);
}

void VisualShaderEditor::set_edited_resource(const Ref<Resource> &in_shader) {
	// Groups cannot be opened on their own yet. Only a shader can be the edited resource.
	shader_fully_loaded = false;
	const Ref<VisualShader> incoming = in_shader;

	if (incoming.is_null()) {
		if (visual_shader.is_valid()) {
			visual_shader->disconnect_changed(member_callable(this, &VisualShaderEditor::_update_preview));
		}
		visual_shader.unref();
		edited_res.unref();
		hide();
		return;
	}

	const bool switched_shader = visual_shader != incoming;
	visual_shader = incoming;
	edited_res = in_shader;
	edited_shader_graph = visual_shader->get_graph(current_type);
	visual_shader_group = nullptr;

	graph_plugin->register_shader(visual_shader.ptr());
	visual_shader->connect_changed(member_callable(this, &VisualShaderEditor::_update_preview));
	_set_mode(visual_shader->get_mode());

	preview_material->set_shader(visual_shader);
	_update_available_nodes();

	// Refreshing the lists for the same shader would collapse the trees.
	if (!switched_shader) {
		return;
	}
	_update_varying_tree();
	_update_options_menu();
	_update_preview();
	_update_graph();
	member_callable(this, &VisualShaderEditor::_restore_editor_state).call_deferred();
}

void VisualShaderEditor::apply_code() {
	// Visual shaders have no text buffer to apply, unlike text shaders.
}

bool VisualShaderEditor::is_unsaved() {
	// Visual shaders do not track unsaved edits in this editor, unlike text shaders.
	return false;
}

// The script editor saves the edited shader. The groups it uses are separate resources and are saved here.
void VisualShaderEditor::_save_nested_groups() {
	if (visual_shader_group.is_valid()) {
		ResourceSaver::save(visual_shader_group, visual_shader_group->get_path());
	}

	HashSet<Ref<VisualShaderGroup>> already_saved;
	List<Ref<ShaderGraph>> queue;
	const auto enqueue = [&queue](const Ref<ShaderGraph> &in_graph) {
		if (in_graph.is_valid()) {
			queue.push_back(in_graph);
		}
	};

	if (visual_shader.is_valid()) {
		for (int type = 0; type < VisualShader::TYPE_MAX; type++) {
			enqueue(visual_shader->get_graph(type));
		}
	}
	if (visual_shader_group.is_valid()) {
		already_saved.insert(visual_shader_group);
		enqueue(visual_shader_group->get_graph());
	}

	// Breadth first, so that a group used by several groups is saved only once.
	while (!queue.is_empty()) {
		const Ref<ShaderGraph> current = queue.front()->get();
		queue.pop_front();

		for (const int node_id : current->get_node_ids()) {
			const Ref<VisualShaderNodeGroup> instance = current->get_node(node_id);
			if (instance.is_null()) {
				continue;
			}
			const Ref<VisualShaderGroup> used_group = instance->get_group();
			if (used_group.is_null() || already_saved.has(used_group)) {
				continue;
			}
			already_saved.insert(used_group);
			ResourceSaver::save(used_group, used_group->get_path());
			enqueue(used_group->get_graph());
		}
	}
}

void VisualShaderEditor::validate_script() {
	if (visual_shader.is_valid()) {
		_update_available_nodes();
	}
}

void VisualShaderEditor::save_editor_layout() {
	const String section = _get_cache_id_string();
	vs_editor_cache->set_value(section, _get_cache_key("offset"), graph->get_scroll_offset() / EDSCALE);
	vs_editor_cache->set_value(section, _get_cache_key("zoom"), graph->get_zoom());
	vs_editor_cache->save(view_cache_file());
}

void VisualShaderEditor::set_current_shader_type(VisualShader::Type in_type_arg) {
	current_type = in_type_arg;
	edited_shader_graph = visual_shader->get_graph(in_type_arg);

	const String section = _get_cache_id_string();
	vs_editor_cache->set_value(section, "edited_type", in_type_arg);
	vs_editor_cache->save(view_cache_file());

	const Vector2 remembered_offset = vs_editor_cache->get_value(section, _get_cache_key("offset"), Vector2());
	const real_t remembered_zoom = vs_editor_cache->get_value(section, _get_cache_key("zoom"), 1.0);
	graph->set_scroll_offset(remembered_offset);
	graph->set_zoom(remembered_zoom);
}

VisualShader::Type VisualShaderEditor::get_current_shader_type() const {
	return current_type;
}

void VisualShaderEditor::add_plugin(const Ref<VisualShaderNodePlugin> &in_plugin) {
	if (!plugins.has(in_plugin)) {
		plugins.push_back(in_plugin);
	}
}

void VisualShaderEditor::remove_plugin(const Ref<VisualShaderNodePlugin> &in_plugin) {
	plugins.erase(in_plugin);
}

void VisualShaderEditor::clear_custom_types() {
	for (int i = add_options.size() - 1; i >= 0; i--) {
		if (add_options[i].is_custom) {
			add_options.remove_at(i);
		}
	}
}

void VisualShaderEditor::add_custom_type(const String &in_name_arg, const String &in_type_arg, const Ref<Script> &in_script, const String &in_description, int in_return_icon_type, const String &in_category, bool in_highend) {
	RETURN_IF_MSG(!in_name_arg.is_valid_ascii_identifier(), "Custom Visual Shader Entity name '" + in_name_arg + "' is not a valid identifier. It must start with a letter or underscore and can only contain letters, digits, and underscores.");
	RETURN_IF(in_type_arg.is_empty() && in_script.is_null());

	// A native class identifies the entry. Without one the script does.
	for (const AddOption &existing : add_options) {
		if (!existing.is_custom) {
			continue;
		}
		const bool same_entry = in_type_arg.is_empty() ? existing.script == in_script : existing.type == in_type_arg;
		if (same_entry) {
			return;
		}
	}

	AddOption entry;
	entry.name = in_name_arg;
	entry.type = in_type_arg;
	entry.script = in_script;
	entry.return_type = in_return_icon_type;
	entry.description = in_description;
	entry.category = in_category;
	entry.highend = in_highend;
	entry.is_custom = true;
	entry.is_native = !in_type_arg.is_empty();

	// Keep the custom entries of one top level category together. The new entry goes behind the last of them.
	const String top_category = in_category.get_slicec('/', 0);
	bool inside_category = false;
	for (int i = 0; i < add_options.size(); i++) {
		if (!add_options[i].is_custom) {
			continue;
		}
		if (add_options[i].category == top_category) {
			inside_category = true;
		} else if (inside_category) {
			add_options.insert(i, entry);
			return;
		}
	}
	add_options.push_back(entry);
}

Dictionary VisualShaderEditor::get_custom_node_data(Ref<VisualShaderNodeCustom> &in_custom_node) {
	Dictionary node_data;
	node_data["script"] = in_custom_node->get_script();
	node_data["name"] = in_custom_node->_get_name();
	node_data["description"] = in_custom_node->_get_description();
	node_data["return_icon_type"] = in_custom_node->_get_return_icon_type();
	node_data["highend"] = in_custom_node->_is_highend();

	String category = "Addons/" + in_custom_node->_get_category().rstrip("/").lstrip("/");
	// The subcategory method is optional, so a failed call only means there is none.
	Callable::CallError call_error;
	const String subcategory = in_custom_node->callp("_get_subcategory", nullptr, 0, call_error);
	if (call_error.error == Callable::CallError::CALL_OK && !subcategory.is_empty()) {
		category += "/" + subcategory;
	}
	node_data["category"] = category;
	return node_data;
}

void VisualShaderEditor::_get_current_mode_limits(int &out_begin_type, int &out_end_type) const {
	static const struct {
		Shader::Mode shader_mode;
		int first_type;
		int end_type;
	} spans[] = {
		{ Shader::MODE_CANVAS_ITEM, VisualShader::TYPE_VERTEX, VisualShader::TYPE_START },
		{ Shader::MODE_SPATIAL, VisualShader::TYPE_VERTEX, VisualShader::TYPE_START },
		{ Shader::MODE_PARTICLES, VisualShader::TYPE_START, VisualShader::TYPE_SKY },
		{ Shader::MODE_SKY, VisualShader::TYPE_SKY, VisualShader::TYPE_FOG },
		{ Shader::MODE_FOG, VisualShader::TYPE_FOG, VisualShader::TYPE_TEXTURE_BLIT },
		{ Shader::MODE_TEXTURE_BLIT, VisualShader::TYPE_TEXTURE_BLIT, VisualShader::TYPE_MAX },
	};
	const Shader::Mode shader_mode = visual_shader->get_mode();
	for (const auto &span : spans) {
		if (span.shader_mode == shader_mode) {
			out_begin_type = span.first_type;
			out_end_type = span.end_type;
			return;
		}
	}
}

void VisualShaderEditor::_script_created(const Ref<Script> &in_script) {
	if (in_script.is_null() || in_script->get_instance_base_type() != "VisualShaderNodeCustom") {
		return;
	}
	Ref<VisualShaderNodeCustom> probe;
	probe.instantiate();
	probe->set_script(in_script);

	const Dictionary node_data = get_custom_node_data(probe);
	add_custom_type(node_data["name"], String(), node_data["script"], node_data["description"], node_data["return_icon_type"], node_data["category"], node_data["highend"]);
	_update_options_menu();
}

void VisualShaderEditor::_update_custom_script(const Ref<Script> &in_script) {
	if (in_script.is_null() || in_script->get_instance_base_type() != "VisualShaderNodeCustom") {
		return;
	}

	Ref<VisualShaderNodeCustom> probe;
	probe.instantiate();
	probe->set_script(in_script);

	// No shader is open while a group resource is edited on its own.
	if (visual_shader.is_valid() && !probe->is_available(visual_shader->get_mode(), get_current_shader_type())) {
		// The script cannot run in this shader mode, so its entry leaves the list.
		for (int i = 0; i < add_options.size(); i++) {
			if (add_options[i].is_custom && add_options[i].script == in_script) {
				add_options.remove_at(i);
				_update_options_menu();
				break;
			}
		}
		return;
	}

	const Dictionary node_data = get_custom_node_data(probe);
	bool nodes_changed = false;
	bool entry_exists = false;

	for (int i = custom_node_option_idx; i < add_options.size(); i++) {
		if (add_options[i].script != in_script) {
			continue;
		}
		entry_exists = true;
		AddOption &entry = add_options.write[i];
		entry.name = node_data["name"];
		entry.return_type = node_data["return_icon_type"];
		entry.description = node_data["description"];
		entry.category = node_data["category"];
		entry.highend = node_data["highend"];

		if (visual_shader.is_valid()) {
			int first_type = 0;
			int end_type = 0;
			_get_current_mode_limits(first_type, end_type);
			nodes_changed = refresh_script_nodes(edited_shader_graph, graph_plugin.ptr(), in_script, first_type, end_type);
		}
		break;
	}

	if (!entry_exists) {
		add_custom_type(node_data["name"], String(), node_data["script"], node_data["description"], node_data["return_icon_type"], node_data["category"], node_data["highend"]);
	}

	// Saving several scripts in a row must not refresh the menu or the shader once per script.
	if (!_block_update_options_menu) {
		_block_update_options_menu = true;
		member_callable(this, &VisualShaderEditor::_update_options_menu_deferred).call_deferred();
	}
	if (nodes_changed && !_block_rebuild_shader) {
		_block_rebuild_shader = true;
		member_callable(this, &VisualShaderEditor::_rebuild_shader_deferred).call_deferred();
	}
}

void VisualShaderEditor::_resource_saved(const Ref<Resource> &in_resource) {
	_update_custom_script(Ref<Script>(in_resource.ptr()));

	if (in_resource == visual_shader || in_resource == visual_shader_group) {
		_save_nested_groups();
	}
}

void VisualShaderEditor::_resources_removed() {
	bool nodes_removed = false;

	for (const Ref<Script> &script : custom_scripts_to_delete) {
		for (int i = custom_node_option_idx; i < add_options.size(); i++) {
			if (add_options[i].script != script) {
				continue;
			}
			add_options.remove_at(i);

			int first_type = 0;
			int end_type = 0;
			_get_current_mode_limits(first_type, end_type);
			if (remove_script_nodes(visual_shader.ptr(), edited_shader_graph, graph_plugin.ptr(), script, first_type, end_type)) {
				nodes_removed = true;
			}
			break;
		}
	}

	if (nodes_removed) {
		// Old undo steps still point at nodes of the removed script. Replaying them could crash the editor.
		EditorUndoRedoManager::get_singleton()->clear_history();
		if (visual_shader.is_valid()) {
			ResourceSaver::save(visual_shader, visual_shader->get_path());
		}
		if (visual_shader_group.is_valid()) {
			ResourceSaver::save(visual_shader_group, visual_shader_group->get_path());
		}
		for (const Ref<VisualShaderGroup> &open_group : group_edit_stack) {
			if (open_group.is_valid()) {
				ResourceSaver::save(open_group, open_group->get_path());
			}
		}
	}
	_update_options_menu();

	custom_scripts_to_delete.clear();
	pending_custom_scripts_to_delete = false;
}

void VisualShaderEditor::_resource_removed(const Ref<Resource> &in_resource) {
	const Ref<Script> removed = Ref<Script>(in_resource.ptr());
	if (removed.is_null() || removed->get_instance_base_type() != "VisualShaderNodeCustom") {
		return;
	}

	custom_scripts_to_delete.push_back(removed);
	if (pending_custom_scripts_to_delete) {
		return;
	}
	pending_custom_scripts_to_delete = true;
	member_callable(this, &VisualShaderEditor::_resources_removed).call_deferred();
}

void VisualShaderEditor::_update_options_menu_deferred() {
	_update_options_menu();
	_block_update_options_menu = false;
}

void VisualShaderEditor::_rebuild_shader_deferred() {
	if (visual_shader.is_valid()) {
		visual_shader->rebuild();
	}
	_block_rebuild_shader = false;
}

bool VisualShaderEditor::_is_available(int in_mode) const {
	if (in_mode == -1) {
		return true;
	}
	// The first three entries of the type selector stand for the vertex, fragment and light flags.
	const int selected = edit_type->get_selected();
	const int selected_flag = (selected >= 0 && selected <= 2) ? (1 << selected) : selected;
	return (in_mode & selected_flag) != 0;
}

bool VisualShaderEditor::_is_editing_group() const {
	return !group_edit_stack.is_empty() || visual_shader_group.is_valid();
}

Shader::Mode VisualShaderEditor::_get_validation_shader_mode() const {
	return visual_shader.is_valid() ? visual_shader->get_mode() : Shader::MODE_MAX;
}

VisualShader::Type VisualShaderEditor::_get_validation_shader_type() const {
	return _is_editing_group() ? VisualShader::TYPE_MAX : get_current_shader_type();
}

bool VisualShaderEditor::_is_node_available_in_context(const Ref<VisualShaderNode> &in_node_arg) const {
	RETURN_VALUE_IF(in_node_arg.is_null(), false);

	const Shader::Mode shader_mode = _get_validation_shader_mode();
	return shader_mode == Shader::MODE_MAX || in_node_arg->is_available(shader_mode, _get_validation_shader_type());
}

bool VisualShaderEditor::_is_add_option_available_in_context(const AddOption &in_option) const {
	const Shader::Mode shader_mode = _get_validation_shader_mode();
	if (shader_mode == Shader::MODE_MAX) {
		return true;
	}
	// The func field of an option holds the shader mode it was made for.
	if (in_option.func != -1 && in_option.func != shader_mode) {
		return false;
	}
	return _is_editing_group() || _is_available(in_option.mode);
}

void VisualShaderEditor::_gather_script_node_data(Dictionary &io_found) {
	LocalVector<StringName> script_classes;
	ScriptSystem::get_global_class_list(script_classes);

	for (const StringName &script_class : script_classes) {
		if (ScriptSystem::get_global_class_native_base(script_class) != "VisualShaderNodeCustom") {
			continue;
		}
		const Ref<Resource> loaded = ResourceLoader::load(ScriptSystem::get_global_class_path(script_class));
		CONTINUE_IF(loaded.is_null());
		CONTINUE_IF(!loaded->is_class("Script"));

		Ref<VisualShaderNodeCustom> probe;
		probe.instantiate();
		probe->set_script(Ref<Script>(loaded));
		if (!_is_node_available_in_context(probe)) {
			continue;
		}
		Dictionary node_data = get_custom_node_data(probe);
		node_data["type"] = String();
		io_found[listing_key(node_data)] = node_data;
	}
}

void VisualShaderEditor::_gather_native_node_data(Dictionary &io_found) {
	LocalVector<StringName> native_classes;
	ClassRegistry::get_class_list(native_classes);

	for (const StringName &native_class : native_classes) {
		if (ClassRegistry::get_parent_class(native_class) != "VisualShaderNodeCustom") {
			continue;
		}
		Ref<VisualShaderNodeCustom> probe = Object::cast_to<VisualShaderNodeCustom>(ClassRegistry::instantiate(native_class));
		CONTINUE_IF(probe.is_null());
		if (!_is_node_available_in_context(probe)) {
			continue;
		}
		Dictionary node_data = get_custom_node_data(probe);
		node_data["type"] = native_class;
		node_data["script"] = Ref<Script>();
		io_found[listing_key(node_data)] = node_data;
	}
}

// Copied nodes that the edited shader cannot use stay in the buffer, but cannot be pasted.
void VisualShaderEditor::_refresh_copied_item_flags() {
	for (CopyItem &entry : copy_items_buffer) {
		if (_is_node_disallowed_in_context(entry.node)) {
			entry.disabled = true;
			continue;
		}

		const Ref<VisualShaderNodeCustom> custom = Object::cast_to<VisualShaderNodeCustom>(entry.node.ptr());
		if (custom.is_valid()) {
			entry.disabled = !_is_node_available_in_context(custom);
			continue;
		}
		for (const AddOption &option : add_options) {
			if (option.type == entry.node->get_class_name()) {
				entry.disabled = !_is_add_option_available_in_context(option);
				break;
			}
		}
	}
}

void VisualShaderEditor::_update_available_nodes() {
	clear_custom_types();

	Dictionary found;
	_gather_script_node_data(found);
	_gather_native_node_data(found);
	_refresh_copied_item_flags();

	LocalVector<Variant> keys = found.get_key_list();
	keys.sort_custom<StringLikeVariantOrder>();
	for (const Variant &key : keys) {
		const Dictionary &node_data = (Dictionary)found[key];
		add_custom_type(node_data["name"], node_data["type"], node_data["script"], node_data["description"], node_data["return_icon_type"], node_data["category"], node_data["highend"]);
	}

	_update_options_menu();
}
