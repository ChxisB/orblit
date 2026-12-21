/**************************************************************************/
/*  visual_shader_graph_plugin.cpp                                        */

#include "../visual_shader_group.h"
#include "../vs_nodes/visual_shader_nodes.h"
#include "../vs_nodes/visual_shader_particle_nodes.h"
#include "visual_shader_editor_constants.h"
#include "visual_shader_editor_plugin.h"
#include "visual_shader_editor_rules.h"

#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/config_file.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/math/math_defs.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_paths.h"
#include "editor/inspector/editor_properties_vector.h"
#include "editor/scene/curve_editor_plugin.h"
#include "editor/scene/material_editor_plugin.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/widgets/editor_icon_manager.h"
#include "editor/widgets/editor_toaster.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/animation/tween.h"
#include "scene/resources/curve_texture.h"
#include "scene/resources/environment.h"
#include "scene/resources/material.h"
#include "scene/resources/sky.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/syntax_highlighter.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/code_edit.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/item_list.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/popup.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"
#include "scene/ui/texture_button.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/tree.h"
#include "scene/ui/view_panner.h"
#include "systems/display/display_system.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/shader_preprocessor.h"
#include "systems/rendering/shader_types.h"

VisualShaderGraphPlugin::VisualShaderGraphPlugin() {
	vs_msdf_fonts_theme.instantiate();
}

void VisualShaderGraphPlugin::register_members() {
	ClassRegistry::bind_method("add_node", &VisualShaderGraphPlugin::add_node);
	ClassRegistry::bind_method("remove_node", &VisualShaderGraphPlugin::remove_node);
	ClassRegistry::bind_method("connect_nodes", &VisualShaderGraphPlugin::connect_nodes);
	ClassRegistry::bind_method("disconnect_nodes", &VisualShaderGraphPlugin::disconnect_nodes);
	ClassRegistry::bind_method("set_node_position", &VisualShaderGraphPlugin::set_node_position);
	ClassRegistry::bind_method("update_node", &VisualShaderGraphPlugin::update_node);
	ClassRegistry::bind_method("update_node_deferred", &VisualShaderGraphPlugin::update_node_deferred);
	ClassRegistry::bind_method("set_input_port_default_value", &VisualShaderGraphPlugin::set_input_port_default_value);
	ClassRegistry::bind_method("set_parameter_name", &VisualShaderGraphPlugin::set_parameter_name);
	ClassRegistry::bind_method("set_expression", &VisualShaderGraphPlugin::set_expression);
	ClassRegistry::bind_method("update_curve", &VisualShaderGraphPlugin::update_curve);
	ClassRegistry::bind_method("update_curve_xyz", &VisualShaderGraphPlugin::update_curve_xyz);
	ClassRegistry::bind_method(D_METHOD("attach_node_to_frame", "type", "id", "frame"), &VisualShaderGraphPlugin::attach_node_to_frame);
	ClassRegistry::bind_method(D_METHOD("detach_node_from_frame", "type", "id"), &VisualShaderGraphPlugin::detach_node_from_frame);
	ClassRegistry::bind_method(D_METHOD("set_frame_color_enabled", "type", "id", "enabled"), &VisualShaderGraphPlugin::set_frame_color_enabled);
	ClassRegistry::bind_method(D_METHOD("set_frame_color", "type", "id", "color"), &VisualShaderGraphPlugin::set_frame_color);
	ClassRegistry::bind_method(D_METHOD("set_frame_autoshrink_enabled", "type", "id", "enabled"), &VisualShaderGraphPlugin::set_frame_autoshrink_enabled);
}

Vector<Color> VisualShaderGraphPlugin::get_connection_type_colors() {
	const Vector<Color> type_color = {
		GET_EDITOR_SETTING("editors/visual_editors/connection_colors/scalar_color"),
		GET_EDITOR_SETTING("editors/visual_editors/connection_colors/scalar_color"),
		GET_EDITOR_SETTING("editors/visual_editors/connection_colors/scalar_color"),
		GET_EDITOR_SETTING("editors/visual_editors/connection_colors/vector2_color"),
		GET_EDITOR_SETTING("editors/visual_editors/connection_colors/vector3_color"),
		GET_EDITOR_SETTING("editors/visual_editors/connection_colors/vector4_color"),
		GET_EDITOR_SETTING("editors/visual_editors/connection_colors/boolean_color"),
		GET_EDITOR_SETTING("editors/visual_editors/connection_colors/transform_color"),
		GET_EDITOR_SETTING("editors/visual_editors/connection_colors/sampler_color"),
	};
	return type_color;
}

void VisualShaderGraphPlugin::set_editor(VisualShaderEditor *in_editor_arg) {
	editor = in_editor_arg;
}

void VisualShaderGraphPlugin::register_shader(VisualShader *in_shader) {
	visual_shader = Ref<VisualShader>(in_shader);
}

void VisualShaderGraphPlugin::set_connections(const List<ShaderGraph::Connection> &in_connections) {
	connections = in_connections;
}

void VisualShaderGraphPlugin::show_port_preview(VisualShader::Type in_type_arg, int in_node_id, int in_port_id, bool in_is_valid) {
	if (editor->get_current_shader_type() == in_type_arg && links.has(in_node_id) && links[in_node_id].output_ports.has(in_port_id)) {
		Link &link = links[in_node_id];

		for (const KeyValue<int, Port> &E : link.output_ports) {
			if (E.value.preview_button != nullptr) {
				E.value.preview_button->set_pressed(false);
			}
		}
		bool is_dirty = link.preview_pos < 0;

		if (!is_dirty && link.preview_visible && link.preview_box != nullptr) {
			link.graph_element->remove_child(link.preview_box);
			heap_delete(link.preview_box);
			link.preview_box = nullptr;
			link.graph_element->reset_size();
			link.preview_visible = false;
		}

		if (in_port_id != -1 && link.output_ports[in_port_id].preview_button != nullptr) {
			if (is_dirty) {
				link.preview_pos = link.graph_element->get_child_count();
			}

			VBoxContainer *vbox = heap_new(VBoxContainer);
			link.graph_element->add_child(vbox);
			link.graph_element->move_child(vbox, link.preview_pos);

			GraphNode *graph_node = Object::cast_to<GraphNode>(link.graph_element);
			if (graph_node) {
				graph_node->set_slot_draw_stylebox(vbox->get_index(false), false);
			}

			Control *offset = heap_new(Control);
			offset->set_custom_minimum_size(Size2(0, 5 * EDSCALE));
			vbox->add_child(offset);

			VisualShaderNodePortPreview *port_preview = heap_new(VisualShaderNodePortPreview);
			port_preview->setup(editor->get_shader_graph(), editor->preview_material, links[in_node_id].output_ports[in_port_id].type == VisualShaderNode::PORT_TYPE_VECTOR_4D, in_node_id, in_port_id, in_is_valid);
			port_preview->set_h_size_flags(Control::SIZE_SHRINK_CENTER);
			vbox->add_child(port_preview);
			link.preview_visible = true;
			link.preview_box = vbox;
			link.output_ports[in_port_id].preview_button->set_pressed(true);
		}
	}
}

void VisualShaderGraphPlugin::update_node_deferred(VisualShader::Type in_type_arg, int in_node_id) {
	member_callable(this, &VisualShaderGraphPlugin::update_node).call_deferred(in_type_arg, in_node_id);
}

void VisualShaderGraphPlugin::update_node(VisualShader::Type in_type_arg, int in_node_id) {
	// TODO: Adjust this check to node groups.
	if (in_type_arg != editor->get_current_shader_type() || !links.has(in_node_id)) {
		return;
	}
	remove_node(in_type_arg, in_node_id, true);
	add_node(in_type_arg, in_node_id, true, true);

	// TODO: Restore focus here?
}

void VisualShaderGraphPlugin::set_input_port_default_value(VisualShader::Type in_type_arg, int in_node_id, int in_port_id, const Variant &in_value) {
	if (in_type_arg != editor->get_current_shader_type() || !links.has(in_node_id)) {
		return;
	}

	Button *button = links[in_node_id].input_ports[in_port_id].default_input_button;

	switch (in_value.get_type()) {
		case Variant::COLOR: {
			button->set_custom_minimum_size(Size2(30, 0) * EDSCALE);

			Callable ce = member_callable(editor, &VisualShaderEditor::_draw_color_over_button);
			if (!button->is_connected(SCENE_NAME(draw), ce)) {
				button->connect(SCENE_NAME(draw), ce.bind(button, in_value));
			}
		} break;
		case Variant::BOOL: {
			button->set_text(((bool)in_value) ? "true" : "false");
		} break;
		case Variant::INT:
		case Variant::FLOAT: {
			button->set_text(String::num(in_value, 4));
		} break;
		case Variant::VECTOR2: {
			Vector2 v = in_value;
			button->set_text(String::num(v.x, 3) + "," + String::num(v.y, 3));
		} break;
		case Variant::VECTOR3: {
			Vector3 v = in_value;
			button->set_text(String::num(v.x, 3) + "," + String::num(v.y, 3) + "," + String::num(v.z, 3));
		} break;
		case Variant::VECTOR4: {
			Vector4 v = in_value;
			button->set_text(String::num(v.x, 3) + "," + String::num(v.y, 3) + "," + String::num(v.z, 3) + "," + String::num(v.w, 3));
		} break;
		default: {
		}
	}
}

void VisualShaderGraphPlugin::set_parameter_name(VisualShader::Type in_type_arg, int in_node_id, const String &in_name_arg) {
	if (editor->get_current_shader_type() == in_type_arg && links.has(in_node_id) && links[in_node_id].parameter_name != nullptr) {
		links[in_node_id].parameter_name->set_text(in_name_arg);
	}
}

void VisualShaderGraphPlugin::update_curve(int in_node_id) {
	if (links.has(in_node_id) && links[in_node_id].curve_editors[0]) {
		Ref<VisualShaderNodeCurveTexture> tex = Object::cast_to<VisualShaderNodeCurveTexture>(links[in_node_id].visual_node);
		RETURN_IF(tex.is_null());

		if (tex->get_texture().is_valid()) {
			links[in_node_id].curve_editors[0]->set_curve(tex->get_texture()->get_curve());
		}
		tex->emit_changed();
	}
}

void VisualShaderGraphPlugin::update_curve_xyz(int in_node_id) {
	if (links.has(in_node_id) && links[in_node_id].curve_editors[0] && links[in_node_id].curve_editors[1] && links[in_node_id].curve_editors[2]) {
		Ref<VisualShaderNodeCurveXYZTexture> tex = Object::cast_to<VisualShaderNodeCurveXYZTexture>(links[in_node_id].visual_node);
		RETURN_IF(tex.is_null());

		if (tex->get_texture().is_valid()) {
			links[in_node_id].curve_editors[0]->set_curve(tex->get_texture()->get_curve_x());
			links[in_node_id].curve_editors[1]->set_curve(tex->get_texture()->get_curve_y());
			links[in_node_id].curve_editors[2]->set_curve(tex->get_texture()->get_curve_z());
		}
		tex->emit_changed();
	}
}

int VisualShaderGraphPlugin::get_constant_index(float in_constant) const {
	for (int i = 0; i < MAX_FLOAT_CONST_DEFS; i++) {
		if (Math::is_equal_approx(in_constant, float_constant_defs[i].value)) {
			return i + 1;
		}
	}
	return 0;
}

void VisualShaderGraphPlugin::set_expression(VisualShader::Type in_type_arg, int in_node_id, const String &in_expression) {
	if (in_type_arg != editor->get_current_shader_type() || !links.has(in_node_id) || !links[in_node_id].expression_edit) {
		return;
	}
	links[in_node_id].expression_edit->set_text(in_expression);
}

void VisualShaderGraphPlugin::attach_node_to_frame(VisualShader::Type in_type_arg, int in_node_id, int in_frame_id) {
	if (in_type_arg != editor->get_current_shader_type() || !links.has(in_node_id) || !links.has(in_frame_id)) {
		return;
	}

	GraphEdit *graph = editor->graph;
	if (!graph) {
		return;
	}

	// Get the hint label and hide it before attaching the node to prevent resizing issues with the frame.
	GraphFrame *frame = Object::cast_to<GraphFrame>(links[in_frame_id].graph_element);
	RETURN_IF_MSG(!frame, "VisualShader node to attach to is not a frame node.");

	Label *frame_hint_label = Object::cast_to<Label>(frame->get_child(0, false));
	if (frame_hint_label) {
		frame_hint_label->hide();
	}

	graph->attach_graph_element_to_frame(itos(in_node_id), itos(in_frame_id));
}

void VisualShaderGraphPlugin::detach_node_from_frame(VisualShader::Type in_type_arg, int in_node_id) {
	GraphEdit *graph = editor->graph;
	if (!graph) {
		return;
	}

	const StringName node_name = itos(in_node_id);
	GraphFrame *frame = graph->get_element_frame(node_name);
	if (!frame) {
		return;
	}

	graph->detach_graph_element_from_frame(node_name);

	bool no_more_frames_attached = graph->get_attached_nodes_of_frame(frame->get_name()).is_empty();

	if (no_more_frames_attached) {
		// Get the hint label and show it.
		Label *frame_hint_label = Object::cast_to<Label>(frame->get_child(0, false));
		RETURN_IF_MSG(!frame_hint_label, "Frame node does not have a hint label.");

		frame_hint_label->show();
	}
}

void VisualShaderGraphPlugin::set_frame_color_enabled(VisualShader::Type in_type_arg, int in_node_id, bool in_enable) {
	GraphEdit *graph = editor->graph;
	RETURN_IF(!graph);

	const EntityPath node_name = itos(in_node_id);
	GraphFrame *frame = Object::cast_to<GraphFrame>(graph->get_entity_or_null(node_name));
	if (!frame) {
		return;
	}

	frame->set_tint_color_enabled(in_enable);
}

void VisualShaderGraphPlugin::set_frame_color(VisualShader::Type in_type_arg, int in_node_id, const Color &in_color) {
	GraphEdit *graph = editor->graph;
	RETURN_IF(!graph);

	const EntityPath node_name = itos(in_node_id);
	GraphFrame *frame = Object::cast_to<GraphFrame>(graph->get_entity_or_null(node_name));
	if (!frame) {
		return;
	}

	frame->set_tint_color(in_color);
}

void VisualShaderGraphPlugin::set_frame_autoshrink_enabled(VisualShader::Type in_type_arg, int in_node_id, bool in_enable) {
	GraphEdit *graph = editor->graph;
	RETURN_IF(!graph);

	const EntityPath node_name = itos(in_node_id);
	GraphFrame *frame = Object::cast_to<GraphFrame>(graph->get_entity_or_null(node_name));
	if (!frame) {
		return;
	}

	frame->set_autoshrink_enabled(in_enable);
}

void VisualShaderGraphPlugin::update_reroute_nodes() {
	for (const KeyValue<int, Link> &E : links) {
		Ref<VisualShaderNodeReroute> reroute_node = Object::cast_to<VisualShaderNodeReroute>(E.value.visual_node);
		if (reroute_node.is_valid()) {
			update_node(editor->get_current_shader_type(), E.key);
		}
	}
}

Ref<Script> VisualShaderGraphPlugin::get_node_script(int in_node_id) const {
	if (!links.has(in_node_id)) {
		return Ref<Script>();
	}

	Ref<VisualShaderNodeCustom> custom = Ref<VisualShaderNodeCustom>(links[in_node_id].visual_node);
	if (custom.is_valid()) {
		return custom->get_script();
	}

	return Ref<Script>();
}

void VisualShaderGraphPlugin::register_default_input_button(int in_node_id, int in_port_id, Button *in_button) {
	links[in_node_id].input_ports.insert(in_port_id, { in_button });
}

void VisualShaderGraphPlugin::register_expression_edit(int in_node_id, CodeEdit *in_expression_edit) {
	links[in_node_id].expression_edit = in_expression_edit;
}

void VisualShaderGraphPlugin::register_curve_editor(int in_node_id, int in_index, CurveEditor *in_curve_editor) {
	links[in_node_id].curve_editors[in_index] = in_curve_editor;
}

void VisualShaderGraphPlugin::update_parameter_refs() {
	for (KeyValue<int, Link> &E : links) {
		VisualShaderNodeParameterRef *ref = Object::cast_to<VisualShaderNodeParameterRef>(E.value.visual_node);
		if (ref) {
			remove_node(E.value.type, E.key, true);
			add_node(E.value.type, E.key, true, true);
		}
	}
}

// Only updates the linked frames of the given node, not the node itself (in case it's a frame node).
void VisualShaderGraphPlugin::update_frames(VisualShader::Type in_type_arg, int in_node_arg) {
	GraphEdit *graph = editor->graph;
	if (!graph) {
		return;
	}

	Ref<ShaderGraph> sgraph = editor->get_shader_graph();
	Ref<VisualShaderNode> vsnode = sgraph->get_node(in_node_arg);
	if (vsnode.is_null()) {
		PRINT_WARNING("Update linked frames: Entity not found.");
		return;
	}

	int frame_vsnode_id = vsnode->get_frame();
	if (frame_vsnode_id == -1) {
		return;
	}

	Ref<VisualShaderNodeFrame> frame_node = sgraph->get_node(frame_vsnode_id);
	if (frame_node.is_null() || !links.has(frame_vsnode_id)) {
		return;
	}

	GraphFrame *frame = Object::cast_to<GraphFrame>(links[frame_vsnode_id].graph_element);
	if (!frame) {
		return;
	}

	// Update the frame node recursively.
	editor->graph->_update_graph_frame(frame);
}

void VisualShaderGraphPlugin::set_node_position(VisualShader::Type in_type_arg, int in_id_arg, const Vector2 &in_position) {
	if (editor->get_current_shader_type() == in_type_arg && links.has(in_id_arg)) {
		links[in_id_arg].graph_element->set_position_offset(in_position * editor->cached_theme_base_scale);
	}
}

bool VisualShaderGraphPlugin::is_preview_visible(int in_id_arg) const {
	return links[in_id_arg].preview_visible;
}

void VisualShaderGraphPlugin::clear_links() {
	links.clear();
}

void VisualShaderGraphPlugin::register_link(VisualShader::Type in_type_arg, int in_id_arg, VisualShaderNode *in_visual_node, GraphElement *in_graph_element) {
	links.insert(in_id_arg, { in_type_arg, in_visual_node, in_graph_element, in_visual_node->get_output_port_for_preview() != -1, -1, HashMap<int, InputPort>(), HashMap<int, Port>(), nullptr, nullptr, nullptr, { nullptr, nullptr, nullptr } });
}

void VisualShaderGraphPlugin::register_output_port(int in_node_id, int in_port_arg, VisualShaderNode::PortType in_port_type, TextureButton *in_button) {
	links[in_node_id].output_ports.insert(in_port_arg, { in_port_type, in_button });
}

void VisualShaderGraphPlugin::register_parameter_name(int in_node_id, LineEdit *in_parameter_name) {
	links[in_node_id].parameter_name = in_parameter_name;
}

void VisualShaderGraphPlugin::update_theme() {
	vector_expanded_color[0] = editor->get_theme_color(CACHED_NAME("axis_x_color"), EditorStringName(Editor)); // red
	vector_expanded_color[1] = editor->get_theme_color(CACHED_NAME("axis_y_color"), EditorStringName(Editor)); // green
	vector_expanded_color[2] = editor->get_theme_color(CACHED_NAME("axis_z_color"), EditorStringName(Editor)); // blue
	vector_expanded_color[3] = editor->get_theme_color(CACHED_NAME("axis_w_color"), EditorStringName(Editor)); // alpha

	Ref<Font> label_font = EditorNode::get_singleton()->get_editor_theme()->get_font("main_msdf", EditorStringName(EditorFonts));
	Ref<Font> label_bold_font = EditorNode::get_singleton()->get_editor_theme()->get_font("main_bold_msdf", EditorStringName(EditorFonts));
	vs_msdf_fonts_theme->set_font(SCENE_NAME(font), "Label", label_font);
	vs_msdf_fonts_theme->set_font(SCENE_NAME(font), "GraphNodeTitleLabel", label_bold_font);
	if (!EditorThemeManager::is_dark_icon_and_font()) {
		// Override the color to white for light themes.
		vs_msdf_fonts_theme->set_color(SCENE_NAME(font_color), "GraphNodeTitleLabel", Color(1, 1, 1));
	}
	vs_msdf_fonts_theme->set_font(SCENE_NAME(font), "LineEdit", label_font);
	vs_msdf_fonts_theme->set_font(SCENE_NAME(font), "Button", label_font);
}

namespace {

Label *new_plain_label(const String &in_text) {
	Label *label = heap_new(Label);
	label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	label->set_text(in_text);
	return label;
}

// Port and property names are not translated, so the label opts out before it gets its text.
Label *new_untranslated_label(const String &in_text) {
	Label *label = heap_new(Label);
	label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	label->set_auto_translate_mode(Entity::AUTO_TRANSLATE_MODE_DISABLED);
	label->set_text(in_text);
	return label;
}

Control *new_spacer(float in_height) {
	Control *spacer = heap_new(Control);
	spacer->set_custom_minimum_size(Size2(0, in_height * EDSCALE));
	return spacer;
}

// Both lists hold a port type per entry. Outputs have no sampler entry.
void fill_port_type_choices(OptionButton *in_box, bool in_with_sampler) {
	const String labels[] = { TTR("Float"), TTR("Int"), TTR("UInt"), TTR("Vector2"), TTR("Vector3"), TTR("Vector4"), TTR("Boolean"), TTR("Transform"), TTR("Sampler") };
	const int count = in_with_sampler ? 9 : 8;
	for (int k = 0; k < count; k++) {
		in_box->add_item(labels[k]);
	}
}

// Indexed by VisualShaderNode::Category. The first entry is the unused "none" category.
const char *const CATEGORY_COLOR_KEYS[VisualShaderNode::Category::CATEGORY_MAX] = {
	nullptr,
	"editors/visual_editors/category_colors/output_color",
	"editors/visual_editors/category_colors/color_color",
	"editors/visual_editors/category_colors/conditional_color",
	"editors/visual_editors/category_colors/input_color",
	"editors/visual_editors/category_colors/scalar_color",
	"editors/visual_editors/category_colors/textures_color",
	"editors/visual_editors/category_colors/transform_color",
	"editors/visual_editors/category_colors/utility_color",
	"editors/visual_editors/category_colors/vector_color",
	"editors/visual_editors/category_colors/special_color",
	"editors/visual_editors/category_colors/particle_color",
};

// Connects a group's change signal once. The graph is rebuilt often, so a plain connect would stack up.
void connect_group_changed_once(VisualShaderGroup *in_group, const Callable &in_callback) {
	if (!in_group->is_connected(CoreStringName(changed), in_callback)) {
		in_group->connect_changed(in_callback);
	}
}

} // namespace

// What one add_node call knows while it builds a graph element.
struct VisualShaderGraphPlugin::NodeBuild {
	VisualShader::Type type = VisualShader::TYPE_MAX;
	int id = 0;
	Shader::Mode mode = Shader::MODE_SPATIAL;
	Ref<VisualShaderNode> vsnode;
	Ref<VisualShaderNodeResizableBase> resizable;
	Ref<VisualShaderNodeFrame> frame;
	Ref<VisualShaderNodeGroup> group;
	Ref<VisualShaderNodeExpression> expression;
	Ref<VisualShaderNodeCustom> custom;
	Ref<VisualShaderNodeCurveTexture> curve;
	Ref<VisualShaderNodeCurveXYZTexture> curve_xyz;
	bool is_reroute = false;

	GraphElement *element = nullptr;
	Control *custom_editor = nullptr;
	HBoxContainer *first_row = nullptr; // A row that already exists before the port rows are made.
	int port_offset = 1; // Child index of the first port row.
	Vector<Color> type_colors;

	void classify() {
		resizable = vsnode;
		frame = vsnode;
		group = vsnode;
		expression = vsnode;
		custom = vsnode;
		curve = vsnode;
		curve_xyz = vsnode;
		is_reroute = Ref<VisualShaderNodeReroute>(vsnode).is_valid();
	}
};

// One pair of ports (input on the left, output on the right) shown on a single row.
struct VisualShaderGraphPlugin::PortRow {
	int out_index = 0;
	int in_index = 0;
	bool has_input = false;
	bool input_connected = false;
	bool has_output = true;
	VisualShaderNode::PortType input_type = VisualShaderNode::PORT_TYPE_SCALAR;
	VisualShaderNode::PortType output_type = VisualShaderNode::PORT_TYPE_SCALAR;
	String input_name;
	String output_name;
	HBoxContainer *row = nullptr;
	bool reuses_first_row = false;
};

// Tracks a vector output that is shown as separate scalar rows.
struct VisualShaderGraphPlugin::Expansion {
	VisualShaderNode::PortType type = VisualShaderNode::PORT_TYPE_SCALAR;
	int rows_done = 0;
};

void VisualShaderGraphPlugin::add_node(VisualShader::Type in_type_arg, int in_id_arg, bool in_just_update, bool in_update_frames) {
	if (visual_shader.is_null() || in_type_arg != editor->get_current_shader_type()) {
		return;
	}
	if (!editor->graph || !editor->get_graph_plugin()) {
		return;
	}

	NodeBuild build;
	build.type = in_type_arg;
	build.id = in_id_arg;
	build.mode = visual_shader->get_mode();
	const Ref<ShaderGraph> shader_graph = editor->get_shader_graph();
	build.vsnode = shader_graph->get_node(in_id_arg);
	if (build.vsnode.is_null()) {
		return;
	}
	build.classify();
	build.type_colors = get_connection_type_colors();
	if (build.custom.is_valid()) {
		build.custom->_set_initialized(true);
	}

	_create_element(build);
	_place_element(build, in_just_update);

	build.element->set_position_offset(shader_graph->get_node_position(in_id_arg) * editor->cached_theme_base_scale);
	build.element->connect("dragged", member_callable(editor, &VisualShaderEditor::_node_dragged).bind(in_id_arg));

	if (in_update_frames) {
		const int frame_id = build.vsnode->get_frame();
		if (frame_id > -1) {
			editor->graph->attach_graph_element_to_frame(itos(in_id_arg), itos(frame_id));
		} else {
			editor->graph->detach_graph_element_from_frame(itos(in_id_arg));
		}
	}

	if (build.frame.is_valid()) {
		_fill_frame(build, in_update_frames);
		return;
	}

	_add_node_header(build);
	_add_custom_widgets(build);
	_add_port_rows(build);
	_add_node_footer(build);
}

void VisualShaderGraphPlugin::_create_element(NodeBuild &io_build) {
	if (io_build.frame.is_valid()) {
		GraphFrame *frame = heap_new(GraphFrame);
		frame->set_title(io_build.vsnode->get_caption());
		io_build.element = frame;
		return;
	}
	if (io_build.is_reroute) {
		VSRerouteNode *reroute = heap_new(VSRerouteNode);
		reroute->set_ignore_invalid_connection_type(true);
		io_build.element = reroute;
		return;
	}

	VSGraphNode *graph_node = heap_new(VSGraphNode);
	graph_node->set_title(io_build.vsnode->get_caption());
	io_build.element = graph_node;
	if (io_build.group.is_valid()) {
		_add_group_titlebar(io_build, graph_node);
	}
}

void VisualShaderGraphPlugin::_add_group_titlebar(const NodeBuild &in_build, VSGraphNode *in_graph_node) {
	HBoxContainer *titlebar = in_graph_node->get_titlebar_hbox();
	TextureRect *group_icon = heap_new(TextureRect);
	group_icon->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	group_icon->set_texture(editor->get_editor_theme_icon("VisualShaderGroup"));
	titlebar->add_child(group_icon, false, Entity::INTERNAL_MODE_FRONT);

	const Ref<VisualShaderGroup> group = in_build.group->get_group();

	Button *edit_button = heap_new(Button);
	edit_button->set_tooltip_text(TTRC("Edit"));
	edit_button->set_button_icon(editor->get_editor_theme_icon("Edit"));
	edit_button->set_disabled(group.is_null());
	edit_button->connect(SCENE_NAME(pressed), member_callable(editor, &VisualShaderEditor::_edit_group_in_graph).bind(in_build.id), CONNECT_DEFERRED);
	titlebar->add_child(edit_button);

	// Title and ports follow the group definition, so the node listens for its changes.
	if (group.is_valid()) {
		connect_group_changed_once(group.ptr(), member_callable(editor, &VisualShaderEditor::_update_group_related_nodes));
	}
}

void VisualShaderGraphPlugin::_place_element(NodeBuild &io_build, bool in_just_update) {
	GraphElement *element = io_build.element;
	element->set_name(itos(io_build.id));
	if (io_build.vsnode->is_deletable()) {
		element->connect("delete_request", member_callable(editor, &VisualShaderEditor::_delete_node_request).bind(io_build.type, io_build.id), CONNECT_DEFERRED);
	}
	editor->graph->add_child(element);
	element->set_theme(vs_msdf_fonts_theme);

	const VisualShaderNode::Category category = io_build.vsnode->get_category();
	if (category != VisualShaderNode::CATEGORY_NONE && io_build.frame.is_null() && !io_build.is_reroute) {
		const Color base_color = GET_EDITOR_SETTING(CATEGORY_COLOR_KEYS[category]);
		Ref<StyleBoxFlat> idle_box = editor->get_theme_stylebox("titlebar", "GraphNode")->duplicate();
		idle_box->set_bg_color(base_color);
		element->add_theme_style_override("titlebar", idle_box);

		Ref<StyleBoxFlat> selected_box = editor->get_theme_stylebox("titlebar_selected", "GraphNode")->duplicate();
		selected_box->set_bg_color(base_color.lightened(0.2));
		element->add_theme_style_override("titlebar_selected", selected_box);
	}

	if (in_just_update) {
		// Keep the entry and reset what the rebuild fills in again.
		Link &link = links[io_build.id];
		link.visual_node = io_build.vsnode.ptr();
		link.graph_element = element;
		link.preview_box = nullptr;
		link.preview_pos = -1;
		link.output_ports.clear();
		link.input_ports.clear();
	} else {
		register_link(io_build.type, io_build.id, io_build.vsnode.ptr(), element);
	}

	if (io_build.resizable.is_valid() && io_build.group.is_null()) {
		element->set_resizable(true);
		element->connect("resize_end", member_callable(editor, &VisualShaderEditor::_node_resized).bind((int)io_build.type, io_build.id));
		element->set_size(io_build.resizable->get_size());
	}
}

void VisualShaderGraphPlugin::_fill_frame(const NodeBuild &in_build, bool in_update_frames) {
	GraphFrame *graph_frame = Object::cast_to<GraphFrame>(in_build.element);
	RETURN_IF_NULL(graph_frame);

	graph_frame->set_tint_color_enabled(in_build.frame->is_tint_color_enabled());
	graph_frame->set_tint_color(in_build.frame->get_tint_color());

	Label *hint = new_plain_label(TTR("Drag and drop nodes here to attach them."));
	in_build.element->add_child(hint);
	hint->set_horizontal_alignment(HorizontalAlignment::HORIZONTAL_ALIGNMENT_CENTER);
	hint->set_vertical_alignment(VerticalAlignment::VERTICAL_ALIGNMENT_CENTER);
	hint->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	hint->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	hint->set_modulate(Color(1.0, 1.0, 1.0, 0.3));
	graph_frame->set_autoshrink_enabled(in_build.frame->is_autoshrink_enabled());

	const auto &attached = in_build.frame->get_attached_nodes();
	hint->set_visible(attached.is_empty());

	if (in_update_frames) {
		for (const int &attached_id : attached) {
			editor->graph->attach_graph_element_to_frame(itos(attached_id), in_build.element->get_name());
		}
	}
}

void VisualShaderGraphPlugin::_add_node_header(NodeBuild &io_build) {
	GraphElement *element = io_build.element;
	const Ref<VisualShaderNode> &vsnode = io_build.vsnode;

	if (!io_build.is_reroute) {
		element->add_child(new_spacer(5));
	}
	if (io_build.expression.is_valid()) {
		io_build.port_offset++;
	}

	// A node is at least as wide as its port preview, so toggling the preview does not resize it.
	const Ref<StyleBoxFlat> panel_box = editor->graph->get_theme_stylebox(SCENE_NAME(panel), "GraphNode");
	const int preview_size = GET_EDITOR_SETTING("editors/visual_editors/visual_shader/port_preview_size");
	if (!io_build.is_reroute) {
		element->set_custom_minimum_size(Size2((Math::ceil(panel_box->get_minimum_size().width) + preview_size) * EDSCALE, 0));
	}
	if (Ref<VisualShaderNodeParticleEmit>(vsnode).is_valid()) {
		element->set_custom_minimum_size(Size2(200 * EDSCALE, 0));
	}

	const Ref<VisualShaderNodeParameterRef> parameter_ref = vsnode;
	if (parameter_ref.is_valid()) {
		parameter_ref->set_shader_rid(visual_shader->get_rid());
		parameter_ref->update_parameter_type();
	}
	const Ref<VisualShaderNodeVarying> varying = vsnode;
	if (varying.is_valid()) {
		varying->set_shader_rid(visual_shader->get_rid());
	}

	const Ref<VisualShaderNodeParameter> parameter = vsnode;
	if (parameter.is_valid()) {
		_add_parameter_name_editor(io_build, parameter);
	}
}

void VisualShaderGraphPlugin::_add_parameter_name_editor(NodeBuild &io_build, const Ref<VisualShaderNodeParameter> &in_parameter) {
	LineEdit *name_edit = heap_new(LineEdit);
	register_parameter_name(io_build.id, name_edit);
	name_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	name_edit->set_text(in_parameter->get_parameter_name());
	name_edit->connect(SCENE_NAME(text_submitted), member_callable(editor, &VisualShaderEditor::_parameter_line_edit_changed).bind(io_build.id));
	name_edit->connect(SCENE_NAME(focus_exited), member_callable(editor, &VisualShaderEditor::_parameter_line_edit_focus_out).bind(name_edit, io_build.id));

	// A parameter with one unnamed output shares its row with that output.
	const bool shares_row = io_build.vsnode->get_output_port_count() == 1 && io_build.vsnode->get_output_port_name(0) == "";
	if (shares_row) {
		io_build.first_row = heap_new(HBoxContainer);
		io_build.first_row->add_child(name_edit);
		io_build.element->add_child(io_build.first_row);
	} else {
		io_build.element->add_child(name_edit);
	}
	io_build.port_offset++;
}

void VisualShaderGraphPlugin::_add_custom_widgets(NodeBuild &io_build) {
	const Ref<VisualShaderNode> &vsnode = io_build.vsnode;
	for (int i = 0; i < editor->plugins.size(); i++) {
		vsnode->set_meta("id", io_build.id);
		vsnode->set_meta("shader_type", (int)io_build.type);
		// TODO: Adapt when direct group editing is implemented.
		io_build.custom_editor = editor->plugins.write[i]->create_editor(visual_shader, vsnode);
		vsnode->remove_meta("id");
		vsnode->remove_meta("shader_type");
		if (io_build.custom_editor) {
			if (vsnode->is_show_prop_names()) {
				io_build.custom_editor->call_deferred(CACHED_NAME("_show_prop_names"), true);
			}
			break;
		}
	}

	if (io_build.custom.is_valid()) {
		_add_dropdown_properties(io_build);
	}

	const bool is_curve = io_build.curve.is_valid() || io_build.curve_xyz.is_valid();
	if (is_curve) {
		io_build.first_row = heap_new(HBoxContainer);
		io_build.element->add_child(io_build.first_row);
		_add_curve_editors(io_build);
	}

	if (io_build.custom_editor) {
		const bool no_port_names = (vsnode->get_output_port_count() == 0 || vsnode->get_output_port_name(0) == "") && (vsnode->get_input_port_count() == 0 || vsnode->get_input_port_name(0) == "");
		const bool embeds_in_first_port = is_curve || (io_build.first_row == nullptr && !vsnode->is_use_prop_slots() && no_port_names);
		if (!embeds_in_first_port) {
			io_build.port_offset++;
			io_build.element->add_child(io_build.custom_editor);
			io_build.custom_editor = nullptr;
		}
	}

	if (io_build.expression.is_valid() && io_build.expression->is_editable()) {
		_add_expression_port_buttons(io_build);
	}
}

void VisualShaderGraphPlugin::_add_dropdown_properties(NodeBuild &io_build) {
	VBoxContainer *column = nullptr;
	int index = 0;
	for (const VisualShaderNodeCustom::DropDownListProperty &prop : io_build.custom->dp_props) {
		if (!column) {
			column = heap_new(VBoxContainer);
			io_build.element->add_child(column);
			io_build.port_offset++;
		}

		HBoxContainer *line = heap_new(HBoxContainer);
		column->add_child(line);
		line->set_h_size_flags(Control::SIZE_EXPAND_FILL);

		const String title = prop.name.strip_edges();
		if (!title.is_empty()) {
			line->add_child(new_untranslated_label(title + ":"));
		}

		OptionButton *choices = heap_new(OptionButton);
		line->add_child(choices);
		choices->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		choices->connect(SCENE_NAME(item_selected), member_callable(editor, &VisualShaderEditor::_set_custom_node_option).bind(io_build.id, index), CONNECT_DEFERRED);
		for (const String &option : prop.options) {
			choices->add_item(option);
		}
		choices->select(io_build.custom->dp_selected_cache.has(index) ? io_build.custom->dp_selected_cache[index] : 0);
		index++;
	}
}

void VisualShaderGraphPlugin::_add_curve_editors(NodeBuild &io_build) {
	io_build.custom_editor->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	const auto add_editor = [&](int in_slot, bool in_has_texture, const Ref<Curve> &in_curve) {
		CurveEditor *curve_editor = heap_new(CurveEditor);
		io_build.element->add_child(curve_editor);
		register_curve_editor(io_build.id, in_slot, curve_editor);
		curve_editor->set_custom_minimum_size(Size2(300, 0));
		curve_editor->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		if (in_has_texture) {
			curve_editor->set_curve(in_curve);
		}
	};

	if (io_build.curve.is_valid()) {
		const Ref<CurveTexture> texture = io_build.curve->get_texture();
		if (texture.is_valid()) {
			texture->connect_changed(member_callable(editor->get_graph_plugin(), &VisualShaderGraphPlugin::update_curve).bind(io_build.id));
		}
		add_editor(0, texture.is_valid(), texture.is_valid() ? texture->get_curve() : Ref<Curve>());
	}

	if (io_build.curve_xyz.is_valid()) {
		const Ref<CurveXYZTexture> texture = io_build.curve_xyz->get_texture();
		const bool has_texture = texture.is_valid();
		if (has_texture) {
			texture->connect_changed(member_callable(editor->get_graph_plugin(), &VisualShaderGraphPlugin::update_curve_xyz).bind(io_build.id));
		}
		add_editor(0, has_texture, has_texture ? texture->get_curve_x() : Ref<Curve>());
		add_editor(1, has_texture, has_texture ? texture->get_curve_y() : Ref<Curve>());
		add_editor(2, has_texture, has_texture ? texture->get_curve_z() : Ref<Curve>());
	}
}

void VisualShaderGraphPlugin::_add_expression_port_buttons(const NodeBuild &in_build) {
	const Ref<VisualShaderNodeExpression> &expression = in_build.expression;
	const Ref<VisualShaderNode> &vsnode = in_build.vsnode;

	// Pick names that no port uses yet by prefixing underscores on a clash.
	const int free_input = expression->get_free_input_port_id();
	const int free_output = expression->get_free_output_port_id();
	String input_name = "input" + itos(free_input);
	String output_name = "output" + itos(free_output);
	for (int i = 0; i < MAX(vsnode->get_input_port_count(), vsnode->get_output_port_count()); i++) {
		if (i < vsnode->get_input_port_count() && input_name == vsnode->get_input_port_name(i)) {
			input_name = "_" + input_name;
		}
		if (i < vsnode->get_output_port_count() && output_name == vsnode->get_output_port_name(i)) {
			output_name = "_" + output_name;
		}
	}

	HBoxContainer *buttons = heap_new(HBoxContainer);

	Button *add_input = heap_new(Button);
	add_input->set_text(TTR("Add Input"));
	add_input->connect(SCENE_NAME(pressed), member_callable(editor, &VisualShaderEditor::_add_input_port).bind(in_build.id, free_input, VisualShaderNode::PORT_TYPE_VECTOR_3D, input_name), CONNECT_DEFERRED);
	buttons->add_child(add_input);

	buttons->add_spacer();

	Button *add_output = heap_new(Button);
	add_output->set_text(TTR("Add Output"));
	add_output->connect(SCENE_NAME(pressed), member_callable(editor, &VisualShaderEditor::_add_output_port).bind(in_build.id, free_output, VisualShaderNode::PORT_TYPE_VECTOR_3D, output_name), CONNECT_DEFERRED);
	buttons->add_child(add_output);

	in_build.element->add_child(buttons);
}

void VisualShaderGraphPlugin::_add_port_rows(NodeBuild &io_build) {
	const Ref<VisualShaderNode> &vsnode = io_build.vsnode;

	int total_rows = 0;
	for (int i = 0; i < vsnode->get_output_port_count(); i++) {
		if (vsnode->_is_output_port_expanded(i)) {
			total_rows += VisualShaderEditorRules::expanded_component_count(vsnode->get_output_port_type(i));
		}
		total_rows++;
	}
	const int max_ports = MAX(vsnode->get_input_port_count(), total_rows);

	Expansion expansion;
	for (int i = 0, j = 0; i < max_ports; i++, j++) {
		// After the last scalar row of a vector, go back to the port that follows it.
		const int components = VisualShaderEditorRules::expanded_component_count(expansion.type);
		if (components > 0 && expansion.rows_done >= components) {
			expansion = Expansion();
			i -= components;
		}

		if (vsnode->is_port_separator(i)) {
			HSeparator *separator = heap_new(HSeparator);
			separator->add_theme_style_override("separator", editor->get_theme_stylebox("separator", "GraphNode"));
			io_build.element->add_child(separator);
			io_build.port_offset++;
		}

		PortRow port = _describe_port_row(io_build, i, j, expansion);
		_prepare_row(io_build, port);
		_add_row_content(io_build, port);
		_add_row_toggles(io_build, port, expansion);

		if (io_build.expression.is_valid()) {
			io_build.element->add_child(new_spacer(5));
			io_build.port_offset++;
		}

		if (!port.reuses_first_row && !io_build.is_reroute) {
			io_build.element->add_child(port.row);
			if (io_build.curve_xyz.is_valid()) {
				io_build.element->move_child(port.row, 1 + expansion.rows_done);
			}
		}

		if (expansion.type == VisualShaderNode::PORT_TYPE_SCALAR) {
			_assign_slots(io_build, port, expansion);
		}
	}
}

VisualShaderGraphPlugin::PortRow VisualShaderGraphPlugin::_describe_port_row(const NodeBuild &in_build, int in_out_index, int in_in_index, Expansion &io_expansion) const {
	const Ref<VisualShaderNode> &vsnode = in_build.vsnode;
	PortRow port;
	port.out_index = in_out_index;
	port.in_index = in_in_index;

	port.has_input = in_in_index < vsnode->get_input_port_count();
	if (port.has_input) {
		port.input_name = vsnode->get_input_port_name(in_in_index);
		port.input_type = vsnode->get_input_port_type(in_in_index);
		for (const ShaderGraph::Connection &connection : connections) {
			if (connection.to_node == in_build.id && connection.to_port == in_in_index) {
				port.input_connected = true;
				break;
			}
		}
	}

	if (io_expansion.type == VisualShaderNode::PORT_TYPE_SCALAR) {
		port.has_output = in_out_index < vsnode->get_output_port_count();
		if (port.has_output) {
			port.output_name = vsnode->get_output_port_name(in_out_index);
			port.output_type = vsnode->get_output_port_type(in_out_index);
		}
	} else {
		port.output_name = vector_expanded_name[io_expansion.rows_done++];
	}
	return port;
}

void VisualShaderGraphPlugin::_prepare_row(const NodeBuild &in_build, PortRow &io_port) {
	io_port.reuses_first_row = io_port.out_index == 0 && in_build.first_row != nullptr;
	io_port.row = io_port.reuses_first_row ? in_build.first_row : heap_new(HBoxContainer);
	io_port.row->add_theme_constant_override("separation", 7 * EDSCALE);

	// The button that edits the default value of an unconnected input.
	Variant default_value;
	if (io_port.has_input && !io_port.input_connected) {
		default_value = in_build.vsnode->get_input_port_default_value(io_port.in_index);
	}

	Button *default_button = heap_new(Button);
	io_port.row->add_child(default_button);
	register_default_input_button(in_build.id, io_port.in_index, default_button);
	default_button->connect(SCENE_NAME(pressed), member_callable(editor, &VisualShaderEditor::_edit_port_default_input).bind(default_button, in_build.id, io_port.in_index));
	if (default_value.get_type() != Variant::NIL) {
		set_input_port_default_value(in_build.type, in_build.id, io_port.in_index, default_value);
	} else {
		default_button->hide();
	}
}

Button *VisualShaderGraphPlugin::_new_remove_port_button(const String &in_port_name) const {
	Button *button = heap_new(Button);
	button->set_button_icon(EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Remove"), EditorStringName(EditorIcons)));
	button->set_tooltip_text(TTR("Remove") + " " + in_port_name);
	return button;
}

Label *VisualShaderGraphPlugin::_new_port_label(const String &in_text) const {
	Label *label = new_untranslated_label(in_text);
	label->add_theme_style_override(CoreStringName(normal), editor->get_theme_stylebox(CACHED_NAME("label_style"), CACHED_NAME("VShaderEditor")));
	return label;
}

void VisualShaderGraphPlugin::_add_row_content(NodeBuild &io_build, PortRow &io_port) {
	HBoxContainer *row = io_port.row;
	if (io_port.in_index == 0 && io_build.custom_editor) {
		row->add_child(io_build.custom_editor);
		io_build.custom_editor->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		return;
	}

	const bool editable = io_build.expression.is_valid();
	if (io_port.has_input) {
		if (editable) {
			_add_editable_input(io_build, io_port);
		} else {
			row->add_child(_new_port_label(io_port.input_name));
			if (io_build.vsnode->is_input_port_default(io_port.in_index, io_build.mode) && !io_port.input_connected) {
				Label *hint = new_plain_label(TTR("[default]"));
				hint->add_theme_color_override(SCENE_NAME(font_color), editor->get_theme_color(CACHED_NAME("font_readonly_color"), CACHED_NAME("TextEdit")));
				hint->add_theme_style_override(CoreStringName(normal), editor->get_theme_stylebox(CACHED_NAME("label_style"), CACHED_NAME("VShaderEditor")));
				row->add_child(hint);
			}
		}
	}

	if (!editable && !io_port.reuses_first_row) {
		row->add_spacer();
	}

	if (io_port.has_output) {
		if (editable) {
			_add_editable_output(io_build, io_port);
		} else {
			row->add_child(_new_port_label(io_port.output_name));
		}
	}
}

void VisualShaderGraphPlugin::_add_editable_input(const NodeBuild &in_build, const PortRow &in_port) {
	HBoxContainer *row = in_port.row;
	const int node_id = in_build.id;
	const int j = in_port.in_index;

	OptionButton *type_box = heap_new(OptionButton);
	row->add_child(type_box);
	fill_port_type_choices(type_box, true);
	type_box->select(in_build.expression->get_input_port_type(j));
	type_box->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	type_box->connect(SCENE_NAME(item_selected), member_callable(editor, &VisualShaderEditor::_change_input_port_type).bind(node_id, j), CONNECT_DEFERRED);

	LineEdit *name_box = heap_new(LineEdit);
	row->add_child(name_box);
	name_box->set_custom_minimum_size(Size2(65 * EDSCALE, 0));
	name_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	name_box->set_text(in_port.input_name);
	name_box->connect(SCENE_NAME(text_submitted), member_callable(editor, &VisualShaderEditor::_change_input_port_name).bind(name_box, node_id, j), CONNECT_DEFERRED);
	name_box->connect(SCENE_NAME(focus_exited), member_callable(editor, &VisualShaderEditor::_port_name_focus_out).bind(name_box, node_id, j, false), CONNECT_DEFERRED);

	Button *remove_button = _new_remove_port_button(in_port.input_name);
	remove_button->connect(SCENE_NAME(pressed), member_callable(editor, &VisualShaderEditor::_remove_input_port).bind(node_id, j), CONNECT_DEFERRED);
	row->add_child(remove_button);
}

void VisualShaderGraphPlugin::_add_editable_output(const NodeBuild &in_build, const PortRow &in_port) {
	HBoxContainer *row = in_port.row;
	const int node_id = in_build.id;
	const int i = in_port.out_index;

	Button *remove_button = _new_remove_port_button(in_port.output_name);
	remove_button->connect(SCENE_NAME(pressed), member_callable(editor, &VisualShaderEditor::_remove_output_port).bind(node_id, i), CONNECT_DEFERRED);
	row->add_child(remove_button);

	LineEdit *name_box = heap_new(LineEdit);
	row->add_child(name_box);
	name_box->set_custom_minimum_size(Size2(65 * EDSCALE, 0));
	name_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	name_box->set_text(in_port.output_name);
	name_box->connect(SCENE_NAME(text_submitted), member_callable(editor, &VisualShaderEditor::_change_output_port_name).bind(name_box, node_id, i), CONNECT_DEFERRED);
	name_box->connect(SCENE_NAME(focus_exited), member_callable(editor, &VisualShaderEditor::_port_name_focus_out).bind(name_box, node_id, i, true), CONNECT_DEFERRED);

	OptionButton *type_box = heap_new(OptionButton);
	row->add_child(type_box);
	fill_port_type_choices(type_box, false);
	type_box->select(in_build.expression->get_output_port_type(i));
	type_box->set_custom_minimum_size(Size2(100 * EDSCALE, 0));
	type_box->connect(SCENE_NAME(item_selected), member_callable(editor, &VisualShaderEditor::_change_output_port_type).bind(node_id, i), CONNECT_DEFERRED);
}

void VisualShaderGraphPlugin::_add_row_toggles(const NodeBuild &in_build, const PortRow &in_port, const Expansion &in_expansion) {
	if (!in_port.has_output) {
		return;
	}
	const Ref<VisualShaderNode> &vsnode = in_build.vsnode;
	const int i = in_port.out_index;
	const int node_id = in_build.id;

	const auto new_eye_button = [this](const StringName &in_name, const char *in_off_icon, const char *in_on_icon) {
		TextureButton *button = heap_new(TextureButton);
		button->set_accessibility_name(in_name);
		button->set_toggle_mode(true);
		button->set_texture_normal(editor->get_editor_theme_icon(StringName(in_off_icon)));
		button->set_texture_pressed(editor->get_editor_theme_icon(StringName(in_on_icon)));
		button->set_v_size_flags(Control::SIZE_SHRINK_CENTER);
		return button;
	};

	if (in_expansion.rows_done == 0 && vsnode->is_output_port_expandable(i)) {
		TextureButton *expand = new_eye_button(TTRC("Expand output port"), "GuiTreeArrowRight", "GuiTreeArrowDown");
		expand->set_pressed(vsnode->_is_output_port_expanded(i));
		expand->connect(SCENE_NAME(pressed), member_callable(editor, &VisualShaderEditor::_expand_output_port).bind(node_id, i, !vsnode->_is_output_port_expanded(i)), CONNECT_DEFERRED);
		in_port.row->add_child(expand);
	}

	const bool previewable_type = in_port.output_type != VisualShaderNode::PORT_TYPE_TRANSFORM && in_port.output_type != VisualShaderNode::PORT_TYPE_SAMPLER;
	if (vsnode->has_output_port_preview(i) && previewable_type) {
		TextureButton *preview = new_eye_button(TTRC("Select preview port"), "GuiVisibilityHidden", "GuiVisibilityVisible");
		register_output_port(node_id, in_port.in_index, in_port.output_type, preview);
		preview->connect(SCENE_NAME(pressed), member_callable(editor, &VisualShaderEditor::_preview_select_port).bind(node_id, in_port.in_index), CONNECT_DEFERRED);
		in_port.row->add_child(preview);
	}
}

void VisualShaderGraphPlugin::_assign_slots(NodeBuild &io_build, const PortRow &in_port, Expansion &io_expansion) {
	int slot = in_port.reuses_first_row ? 1 : in_port.out_index + io_build.port_offset;
	if (io_build.is_reroute) {
		slot = 0;
	}

	const Ref<VisualShaderNode> &vsnode = io_build.vsnode;
	const Vector<Color> &type_color = io_build.type_colors;
	GraphNode *graph_node = Object::cast_to<GraphNode>(io_build.element);
	graph_node->set_slot(slot, in_port.has_input, in_port.input_type, type_color[in_port.input_type], in_port.has_output, in_port.output_type, type_color[in_port.output_type]);

	const int i = in_port.out_index;
	if (!vsnode->_is_output_port_expanded(i)) {
		return;
	}
	const VisualShaderNode::PortType output_type = vsnode->get_output_port_type(i);
	const int components = VisualShaderEditorRules::expanded_component_count(output_type);
	// Each component gets its own slot below the port, taking the matching input port when there is one.
	for (int k = 1; k <= components; k++) {
		io_build.port_offset++;
		const bool has_input = (i + k) < vsnode->get_input_port_count();
		const VisualShaderNode::PortType input_type = has_input ? vsnode->get_input_port_type(i + k) : VisualShaderNode::PORT_TYPE_SCALAR;
		graph_node->set_slot(i + io_build.port_offset, has_input, input_type, type_color[input_type], true, VisualShaderNode::PORT_TYPE_SCALAR, vector_expanded_color[k - 1]);
	}
	if (components > 0) {
		io_expansion.type = output_type;
	}
}

void VisualShaderGraphPlugin::_add_node_footer(const NodeBuild &in_build) {
	const Ref<VisualShaderNode> &vsnode = in_build.vsnode;
	GraphElement *element = in_build.element;

	bool relative_to_instances = false;
	if (vsnode->get_output_port_for_preview() >= 0) {
		// In groups this only checks the group's own graph, which cannot contain parameters yet.
		const Ref<ShaderGraph> shader_graph = editor->get_shader_graph();
		if (shader_graph.is_valid()) {
			relative_to_instances = shader_graph->depends_on_instance_parameter(in_build.id);
		}
		show_port_preview(in_build.type, in_build.id, vsnode->get_output_port_for_preview(), !relative_to_instances);
	} else if (!in_build.is_reroute) {
		element->add_child(new_spacer(4));
	}

	String warning = vsnode->get_warning(in_build.mode, in_build.type);
	if (relative_to_instances) {
		warning += "\n" + TTR("The 2D preview cannot correctly show the result retrieved from instance parameter.");
	}
	if (!warning.is_empty()) {
		Label *warning_label = new_plain_label(warning);
		warning_label->add_theme_color_override(SCENE_NAME(font_color), editor->get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
		warning_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
		element->add_child(warning_label);
	}

	if (in_build.expression.is_valid()) {
		_add_expression_editor(in_build);
	}

	const bool is_group_port_node = Ref<VisualShaderNodeGroupInput>(vsnode).is_valid() || Ref<VisualShaderNodeGroupOutput>(vsnode).is_valid();
	if (is_group_port_node) {
		_add_group_ports_button(in_build);
	}
}

void VisualShaderGraphPlugin::_add_expression_editor(const NodeBuild &in_build) {
	CodeEdit *expression_box = heap_new(CodeEdit);
	Ref<CodeHighlighter> highlighter;
	highlighter.instantiate();
	in_build.expression->set_ctrl_pressed(expression_box, 0);
	expression_box->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	in_build.element->add_child(expression_box);
	in_build.element->add_child(new_spacer(11));

	register_expression_edit(in_build.id, expression_box);

	const auto highlight_color = [](const char *in_name) -> Color {
		return GET_EDITOR_SETTING(String("text_editor/theme/highlighting/") + in_name);
	};
	expression_box->set_syntax_highlighter(highlighter);

	const Color keyword_color = highlight_color("keyword_color");
	const Color flow_color = highlight_color("control_flow_keyword_color");
	for (const String &keyword : editor->keyword_list) {
		highlighter->add_keyword_color(keyword, ShaderLanguage::is_control_flow_keyword(keyword) ? flow_color : keyword_color);
	}

	expression_box->begin_bulk_theme_override();
	expression_box->add_theme_font_override(SCENE_NAME(font), editor->get_theme_font(CACHED_NAME("expression"), EditorStringName(EditorFonts)));
	expression_box->add_theme_font_size_override(SCENE_NAME(font_size), editor->get_theme_font_size(CACHED_NAME("expression_size"), EditorStringName(EditorFonts)));
	expression_box->add_theme_color_override(SCENE_NAME(font_color), highlight_color("text_color"));
	expression_box->end_bulk_theme_override();

	const Color comment_color = highlight_color("comment_color");
	highlighter->set_number_color(highlight_color("number_color"));
	highlighter->set_symbol_color(highlight_color("symbol_color"));
	highlighter->set_function_color(highlight_color("function_color"));
	highlighter->set_member_variable_color(highlight_color("member_variable_color"));
	highlighter->add_color_region("/*", "*/", comment_color, false);
	highlighter->add_color_region("//", "", comment_color, true);

	expression_box->clear_comment_delimiters();
	expression_box->add_comment_delimiter("/*", "*/", false);
	expression_box->add_comment_delimiter("//", "", true);
	if (!expression_box->has_auto_brace_completion_open_key("/*")) {
		expression_box->add_auto_brace_completion_pair("/*", "*/");
	}

	expression_box->set_text(in_build.expression->get_expression());
	expression_box->set_context_menu_enabled(false);
	expression_box->set_draw_line_numbers(true);
	expression_box->connect(SCENE_NAME(focus_exited), member_callable(editor, &VisualShaderEditor::_expression_focus_out).bind(expression_box, in_build.id));
}

void VisualShaderGraphPlugin::_add_group_ports_button(const NodeBuild &in_build) {
	Button *edit_ports = heap_new(Button);
	edit_ports->set_text(TTR("Edit Ports"));
	edit_ports->connect(SCENE_NAME(pressed), member_callable(editor, &VisualShaderEditor::_edit_group_ports_pressed).bind(in_build.id, edit_ports));
	edit_ports->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	in_build.element->add_child(edit_ports);
	in_build.element->add_child(new_spacer(5));

	const Ref<VisualShaderNodeGroupInput> group_input = in_build.vsnode;
	const Ref<VisualShaderNodeGroupOutput> group_output = in_build.vsnode;
	VisualShaderGroup *group = group_input.is_valid() ? group_input->get_group() : group_output->get_group();
	if (group) {
		connect_group_changed_once(group, member_callable(editor, &VisualShaderEditor::_update_group_related_nodes));
	}
}

void VisualShaderGraphPlugin::remove_node(VisualShader::Type in_type_arg, int in_id_arg, bool in_just_update) {
	if (editor->get_current_shader_type() == in_type_arg && links.has(in_id_arg)) {
		GraphEdit *graph_edit = editor->graph;
		if (!graph_edit) {
			return;
		}

		graph_edit->remove_child(links[in_id_arg].graph_element);
		heap_delete(links[in_id_arg].graph_element);
		if (!in_just_update) {
			links.erase(in_id_arg);
		}
	}
}

void VisualShaderGraphPlugin::connect_nodes(VisualShader::Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port) {
	GraphEdit *graph = editor->graph;
	if (!graph) {
		return;
	}

	Ref<ShaderGraph> sgraph = editor->get_shader_graph();

	if (visual_shader.is_valid() && editor->get_current_shader_type() == in_type_arg) {
		// Update reroute nodes since their port type might have changed.
		Ref<VisualShaderNodeReroute> reroute_to = sgraph->get_node(in_to_node);
		Ref<VisualShaderNodeReroute> reroute_from = sgraph->get_node(in_from_node);
		if (reroute_to.is_valid() || reroute_from.is_valid()) {
			update_reroute_nodes();
		}

		graph->connect_node(itos(in_from_node), in_from_port, itos(in_to_node), in_to_port);

		connections.push_back({ in_from_node, in_from_port, in_to_node, in_to_port });
		if (links[in_to_node].input_ports.has(in_to_port) && links[in_to_node].input_ports[in_to_port].default_input_button != nullptr) {
			links[in_to_node].input_ports[in_to_port].default_input_button->hide();
		}
	}
}

void VisualShaderGraphPlugin::disconnect_nodes(VisualShader::Type in_type_arg, int in_from_node, int in_from_port, int in_to_node, int in_to_port) {
	GraphEdit *graph = editor->graph;
	if (!graph) {
		return;
	}

	if (visual_shader.is_valid() && editor->get_current_shader_type() == in_type_arg) {
		graph->disconnect_node(itos(in_from_node), in_from_port, itos(in_to_node), in_to_port);

		for (List<ShaderGraph::Connection>::Element *E = connections.front(); E; E = E->next()) {
			if (E->get().from_node == in_from_node && E->get().from_port == in_from_port && E->get().to_node == in_to_node && E->get().to_port == in_to_port) {
				connections.erase(E);
				break;
			}
		}
		if (links[in_to_node].input_ports.has(in_to_port) && links[in_to_node].input_ports[in_to_port].default_input_button != nullptr && links[in_to_node].visual_node->get_input_port_default_value(in_to_port).get_type() != Variant::NIL) {
			links[in_to_node].input_ports[in_to_port].default_input_button->show();
			set_input_port_default_value(in_type_arg, in_to_node, in_to_port, links[in_to_node].visual_node->get_input_port_default_value(in_to_port));
		}
	}
}
