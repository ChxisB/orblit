/**************************************************************************/
/*  visual_shader_node_plugins.cpp                                        */

#include "visual_shader_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_properties_vector.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"

namespace {
Ref<Texture2D> editor_icon(const StringName &in_name) {
	return EditorNode::get_singleton()->get_editor_theme()->get_icon(in_name, EditorStringName(EditorIcons));
}
} //namespace

// Drop-down that lists what a node can be pointed at. The choice goes back to
// the editor through a deferred call, because picking it rebuilds this widget.
class VisualShaderNodeChoiceButton : public OptionButton {
	ORBLIT_CLASS(VisualShaderNodeChoiceButton, OptionButton);

	VisualShaderEditor *editor = nullptr;
	Ref<VisualShaderNode> subject;
	StringName editor_method;

	void _item_selected(int in_item) {
		editor->call_deferred(editor_method, subject, get_item_metadata(in_item));
	}

protected:
	void begin(VisualShaderEditor *in_editor, const Ref<VisualShaderNode> &in_subject, const StringName &in_method) {
		set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		editor = in_editor;
		subject = in_subject;
		editor_method = in_method;

		add_item(TTR("[None]"));
		set_item_metadata(-1, "[None]");
	}

	// The item that comes next is picked when its name is the one the node holds now.
	void add_choice(const Ref<Texture2D> &in_icon, const String &in_name, const String &in_current) {
		if (in_name == in_current) {
			select_on_finish = get_item_count();
		}
		add_icon_item(in_icon, in_name);
		set_item_metadata(-1, in_name);
	}

	void finish() {
		if (select_on_finish >= 0) {
			select(select_on_finish);
		}
	}

private:
	int select_on_finish = -1;

public:
	void _notification(int in_what) {
		if (in_what == NOTIFICATION_START) {
			connect(SCENE_NAME(item_selected), member_callable(this, &VisualShaderNodeChoiceButton::_item_selected));
		}
	}
};

class VisualShaderNodePluginInputEditor : public VisualShaderNodeChoiceButton {
	ORBLIT_CLASS(VisualShaderNodePluginInputEditor, VisualShaderNodeChoiceButton);

public:
	void setup(VisualShaderEditor *in_editor_arg, const Ref<VisualShaderNodeInput> &in_input) {
		begin(in_editor_arg, in_input, CACHED_NAME("_input_select_item"));
		for (int i = 0; i < in_input->get_input_index_count(); i++) {
			const StringName icon_name = VisualShaderNode::get_port_type_icon_name(in_input->get_input_index_type(i));
			add_choice(editor_icon(icon_name), in_input->get_input_index_name(i), in_input->get_input_name());
		}
		finish();
	}
};

class VisualShaderNodePluginVaryingEditor : public VisualShaderNodeChoiceButton {
	ORBLIT_CLASS(VisualShaderNodePluginVaryingEditor, VisualShaderNodeChoiceButton);

	// Getters read in the fragment or light stage. Setters write in the vertex
	// or fragment stage. A fragment to light varying moves one stage later.
	static bool is_offered_in_stage(bool in_is_getter, VisualShader::VaryingMode in_mode, VisualShader::Type in_stage) {
		const bool crosses_to_light = in_mode == VisualShader::VARYING_MODE_FRAG_TO_LIGHT;
		if (in_is_getter) {
			return crosses_to_light ? in_stage == VisualShader::TYPE_LIGHT : (in_stage == VisualShader::TYPE_FRAGMENT || in_stage == VisualShader::TYPE_LIGHT);
		}
		return in_stage == (crosses_to_light ? VisualShader::TYPE_FRAGMENT : VisualShader::TYPE_VERTEX);
	}

public:
	void setup(VisualShaderEditor *in_editor_arg, const Ref<VisualShaderNodeVarying> &in_varying, VisualShader::Type in_type_arg) {
		begin(in_editor_arg, in_varying, CACHED_NAME("_varying_select_item"));

		const bool is_getter = Ref<VisualShaderNodeVaryingGetter>(in_varying.ptr()).is_valid();
		for (int i = 0; i < in_varying->get_varyings_count(); i++) {
			if (!is_offered_in_stage(is_getter, in_varying->get_varying_mode_by_index(i), in_type_arg)) {
				continue;
			}
			const StringName icon_name = VisualShaderNode::get_port_type_icon_name((VisualShaderNode::PortType)in_varying->get_varying_type_by_index(i));
			add_choice(editor_icon(icon_name), in_varying->get_varying_name_by_index(i), in_varying->get_varying_name());
		}
		finish();
	}
};

class VisualShaderNodePluginParameterRefEditor : public VisualShaderNodeChoiceButton {
	ORBLIT_CLASS(VisualShaderNodePluginParameterRefEditor, VisualShaderNodeChoiceButton);

public:
	void setup(VisualShaderEditor *in_editor_arg, const Ref<VisualShaderNodeParameterRef> &in_parameter_ref) {
		// Same order as the parameter type enum.
		static const char *const type_icon_names[] = { "float", "int", "uint", "bool", "Vector2", "Vector3", "Vector4", "Transform3D", "Color", "ImageTexture" };
		Vector<Ref<Texture2D>> type_icons;
		for (const char *icon_name : type_icon_names) {
			type_icons.push_back(editor_icon(StringName(icon_name)));
		}

		begin(in_editor_arg, in_parameter_ref, CACHED_NAME("_parameter_ref_select_item"));
		for (int i = 0; i < in_parameter_ref->get_parameters_count(); i++) {
			add_choice(type_icons[in_parameter_ref->get_parameter_type_by_index(i)], in_parameter_ref->get_parameter_name_by_index(i), in_parameter_ref->get_parameter_name());
		}
		finish();
	}
};

struct DefaultEditorSetup {
	VisualShaderEditor *editor = nullptr;
	Ref<Resource> parent_resource;
	Ref<VisualShaderNode> node;
	Vector<EditorProperty *> editors;
	Vector<StringName> names;
	HashMap<StringName, String> label_overrides;
};

class VisualShaderNodePluginDefaultEditor : public VBoxContainer {
	ORBLIT_CLASS(VisualShaderNodePluginDefaultEditor, VBoxContainer);

	VisualShaderEditor *editor = nullptr;
	Ref<Resource> parent_resource;
	int node_id = 0;
	VisualShader::Type shader_type;
	bool updating = false;
	Ref<VisualShaderNode> node;
	Vector<EditorProperty *> properties;
	Vector<Label *> prop_names;

	// Ports can disappear when a property changes. Links to them must be cut.
	// The ports left are known only after the change, so a copy takes it first.
	List<ShaderGraph::Connection> _links_past_ports(const Ref<VisualShaderNode> &in_current, const String &in_property, const Variant &in_value) const {
		Ref<VisualShaderNode> changed = in_current->duplicate();
		changed->set(in_property, in_value);
		const int input_count = changed->get_input_port_count();
		const int output_count = changed->get_expanded_output_port_count();

		List<ShaderGraph::Connection> all_links;
		editor->get_shader_graph()->get_node_connections(&all_links);
		List<ShaderGraph::Connection> cut_links;
		for (const ShaderGraph::Connection &link : all_links) {
			const bool output_gone = link.from_node == node_id && link.from_port >= output_count;
			const bool input_gone = link.to_node == node_id && link.to_port >= input_count;
			if (output_gone || input_gone) {
				cut_links.push_back(link);
			}
		}
		return cut_links;
	}

	void _queue_link_cuts(EditorUndoRedoManager *in_history, const List<ShaderGraph::Connection> &in_links) const {
		Object *model = editor->get_shader_graph().ptr();
		Object *view = editor->get_graph_plugin();
		for (const ShaderGraph::Connection &link : in_links) {
			in_history->add_do_method(model, "disconnect_nodes", link.from_node, link.from_port, link.to_node, link.to_port);
			in_history->add_do_method(view, "disconnect_nodes", shader_type, link.from_node, link.from_port, link.to_node, link.to_port);
			// The node refreshes before the link returns, so the port exists again by then.
			in_history->add_undo_method(view, "update_node_deferred", shader_type, node_id);
			in_history->add_undo_method(model, "connect_nodes", link.from_node, link.from_port, link.to_node, link.to_port);
			in_history->add_undo_method(view, "connect_nodes", shader_type, link.from_node, link.from_port, link.to_node, link.to_port);
		}
	}

	// A resource property opens its resource in the inspector. Clearing it goes back to the parent.
	void _queue_inspector_targets(EditorUndoRedoManager *in_history, const Ref<Resource> &in_before, const Ref<Resource> &in_after) {
		in_history->add_do_method(this, "_open_inspector", in_after.is_null() ? parent_resource : in_after);
		in_history->add_undo_method(this, "_open_inspector", in_before.is_valid() ? in_before : parent_resource);
	}

	void _queue_preview_refresh(EditorUndoRedoManager *in_history, bool in_undo_refreshed_already) {
		VisualShaderGraphPlugin *view = editor->get_graph_plugin();
		if (!view) {
			return;
		}
		in_history->add_do_method(editor, "_update_next_previews", node_id);
		in_history->add_undo_method(editor, "_update_next_previews", node_id);
		in_history->add_do_method(view, "update_node_deferred", shader_type, node_id);
		if (!in_undo_refreshed_already) {
			in_history->add_undo_method(view, "update_node_deferred", shader_type, node_id);
		}
	}

	String _label_for(const StringName &in_name, const HashMap<StringName, String> &in_overrides) const {
		if (in_overrides.has(in_name)) {
			return in_overrides[in_name] + ":";
		}
		return String(in_name).capitalize() + ":";
	}

	void _add_row(int in_index, const DefaultEditorSetup &in_setup) {
		HBoxContainer *row = heap_new(HBoxContainer);
		row->set_h_size_flags(SIZE_EXPAND_FILL);
		add_child(row);

		Label *caption = heap_new(Label);
		caption->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
		// Property names come from the engine and have no translation yet.
		caption->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		caption->set_text(_label_for(in_setup.names[in_index], in_setup.label_overrides));
		caption->set_visible(false);
		row->add_child(caption);
		prop_names.push_back(caption);

		EditorProperty *field = in_setup.editors[in_index];
		field->set_h_size_flags(SIZE_EXPAND_FILL);
		row->add_child(field);
		if (Object::cast_to<EditorPropertyResource>(field)) {
			field->connect("resource_selected", member_callable(this, &VisualShaderNodePluginDefaultEditor::_resource_selected));
		}
		field->connect("property_changed", member_callable(this, &VisualShaderNodePluginDefaultEditor::_property_changed));
		field->set_object_and_property(node.ptr(), in_setup.names[in_index]);
		field->update_property();
		field->set_name_split_ratio(0);
	}

public:
	void _property_changed(const String &in_property, const Variant &in_value, const String &in_field = "", bool in_changing = false) {
		if (in_changing) {
			return;
		}

		EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
		updating = true;
		editor->_vs_create_action(vformat(TTR("Edit Visual Property: %s"), in_property), UndoRedo::MERGE_ENDS);
		history->add_do_property(node.ptr(), in_property, in_value);
		history->add_undo_property(node.ptr(), in_property, node->get(in_property));

		const Ref<VisualShaderNode> current = editor->get_shader_graph()->get_node(node_id);
		if (current.is_null()) {
			return;
		}

		const List<ShaderGraph::Connection> cut_links = _links_past_ports(current, in_property, in_value);
		_queue_link_cuts(history, cut_links);
		if (in_value.get_type() == Variant::OBJECT) {
			_queue_inspector_targets(history, current->get(in_property), in_value);
		}
		if (in_property != "constant") {
			_queue_preview_refresh(history, !cut_links.is_empty());
		}
		history->commit_action();
		updating = false;
	}

	void _node_changed() {
		if (updating) {
			return;
		}
		for (EditorProperty *field : properties) {
			field->update_property();
		}
	}

	void _resource_selected(const String &in_path, Ref<Resource> in_resource) {
		_open_inspector(in_resource);
	}

	void _open_inspector(Ref<Resource> in_resource) {
		InspectorDock::get_inspector_singleton()->edit(in_resource.ptr());
	}

	void _show_prop_names(bool in_show) {
		for (Label *caption : prop_names) {
			caption->set_visible(in_show);
		}
	}

	void setup(const DefaultEditorSetup &in_setup) {
		editor = in_setup.editor;
		parent_resource = in_setup.parent_resource;
		updating = false;
		node = in_setup.node;
		properties = in_setup.editors;
		node_id = (int)node->get_meta("id");
		shader_type = VisualShader::Type((int)node->get_meta("shader_type"));

		for (int i = 0; i < in_setup.editors.size(); i++) {
			_add_row(i, in_setup);
		}
		node->connect_changed(member_callable(this, &VisualShaderNodePluginDefaultEditor::_node_changed));
	}

	static void register_members() {
		ClassRegistry::bind_method("_open_inspector", &VisualShaderNodePluginDefaultEditor::_open_inspector); // Used by UndoRedo.
		ClassRegistry::bind_method("_show_prop_names", &VisualShaderNodePluginDefaultEditor::_show_prop_names); // Used with call_deferred.
	}
};

namespace {
Vector<PropertyInfo> infos_for_names(const Ref<VisualShaderNode> &in_node, const Vector<StringName> &in_names) {
	List<PropertyInfo> all_infos;
	in_node->get_property_list(&all_infos);

	Vector<PropertyInfo> picked;
	for (const PropertyInfo &info : all_infos) {
		for (const StringName &wanted : in_names) {
			if (info.name == String(wanted)) {
				picked.push_back(info);
			}
		}
	}
	return picked;
}

// Each kind of field gets the width its value needs.
void size_field(EditorProperty *in_field) {
	if (EditorPropertyResource *resource = Object::cast_to<EditorPropertyResource>(in_field)) {
		resource->set_use_sub_inspector(false);
		in_field->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	} else if (Object::cast_to<EditorPropertyTransform3D>(in_field) || Object::cast_to<EditorPropertyVector3>(in_field)) {
		in_field->set_custom_minimum_size(Size2(250 * EDSCALE, 0));
	} else if (Object::cast_to<EditorPropertyVector4>(in_field)) {
		in_field->set_custom_minimum_size(Size2(320 * EDSCALE, 0));
	} else if (Object::cast_to<EditorPropertyFloat>(in_field)) {
		in_field->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	} else if (EditorPropertyEnum *choice = Object::cast_to<EditorPropertyEnum>(in_field)) {
		in_field->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
		choice->set_option_button_clip(false);
	} else if (EditorPropertyColor *color = Object::cast_to<EditorPropertyColor>(in_field)) {
		color->set_live_changes_enabled(false);
	}
}

Control *build_property_rows(VisualShaderEditor *in_editor, const Ref<Resource> &in_parent_resource, const Ref<VisualShaderNode> &in_node) {
	DefaultEditorSetup setup;
	setup.editor = in_editor;
	setup.parent_resource = in_parent_resource;
	setup.node = in_node;

	const Vector<StringName> wanted = in_node->get_editable_properties();
	if (wanted.is_empty()) {
		return nullptr;
	}
	const Vector<PropertyInfo> infos = infos_for_names(in_node, wanted);
	if (infos.is_empty()) {
		return nullptr;
	}

	setup.label_overrides = in_node->get_editable_properties_names();
	for (const PropertyInfo &info : infos) {
		EditorProperty *field = EditorInspector::instantiate_property_editor(in_node.ptr(), info.type, info.name, info.hint, info.hint_string, info.usage);
		if (!field) {
			return nullptr;
		}
		field->set_deferred_drag_mode_enabled();
		size_field(field);
		setup.editors.push_back(field);
		setup.names.push_back(info.name);
	}

	VisualShaderNodePluginDefaultEditor *rows = heap_new(VisualShaderNodePluginDefaultEditor);
	rows->setup(setup);
	return rows;
}
} //namespace

Control *VisualShaderNodePluginDefault::create_editor(const Ref<Resource> &in_parent_resource, const Ref<VisualShaderNode> &in_node_arg) {
	const Ref<VisualShader> parent_shader = Ref<VisualShader>(in_parent_resource.ptr());
	const bool is_varying_node = in_node_arg->is_class("VisualShaderNodeVaryingGetter") || in_node_arg->is_class("VisualShaderNodeVaryingSetter");
	if (parent_shader.is_valid() && is_varying_node) {
		VisualShaderNodePluginVaryingEditor *picker = heap_new(VisualShaderNodePluginVaryingEditor);
		picker->setup(vseditor, in_node_arg, vseditor->get_current_shader_type());
		return picker;
	}
	if (in_node_arg->is_class("VisualShaderNodeParameterRef")) {
		VisualShaderNodePluginParameterRefEditor *picker = heap_new(VisualShaderNodePluginParameterRefEditor);
		picker->setup(vseditor, in_node_arg);
		return picker;
	}
	if (in_node_arg->is_class("VisualShaderNodeInput")) {
		VisualShaderNodePluginInputEditor *picker = heap_new(VisualShaderNodePluginInputEditor);
		picker->setup(vseditor, in_node_arg);
		return picker;
	}
	return build_property_rows(vseditor, in_parent_resource, in_node_arg);
}
