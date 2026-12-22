/**************************************************************************/
/*  visual_shader_editor_plugin.cpp                                       */

#include "visual_shader_editor_plugin.h"

#include "../vs_nodes/visual_shader_nodes.h"
#include "../vs_nodes/visual_shader_particle_nodes.h"
#include "visual_shader_editor_constants.h"
#include "visual_shader_editor_rules.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_paths.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/themes/editor_scale.h"
#include "scene/animation/tween.h"
#include "scene/ui/button.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/split_container.h"
#include "scene/ui/texture_rect.h"
#include "systems/rendering/shader_language.h"

void VisualShaderNodePlugin::set_editor(VisualShaderEditor *in_editor_arg) {
	vseditor = in_editor_arg;
}

Control *VisualShaderNodePlugin::create_editor(const Ref<Resource> &in_parent_resource, const Ref<VisualShaderNode> &in_node_arg) {
	Object *ret = nullptr;
	ORBLIT_VIRTUAL_CALL(_create_editor, in_parent_resource, in_node_arg, ret);
	return Object::cast_to<Control>(ret);
}

void VisualShaderNodePlugin::register_members() {
	ORBLIT_VIRTUAL_BIND(_create_editor, "parent_resource", "visual_shader_node");
}

void VSGraphNode::_draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color, const Color &in_rim_color) {
	Ref<Texture2D> port_icon = in_left_arg ? get_slot_custom_icon_left(in_slot_index) : get_slot_custom_icon_right(in_slot_index);

	Point2 icon_offset;
	if (port_icon.is_null()) {
		port_icon = get_theme_icon(CACHED_NAME("port"), CACHED_NAME("GraphNode"));
	}

	icon_offset = -port_icon->get_size() * 0.5;

	// Draw "shadow"/outline in the connection rim color.
	draw_texture_rect(port_icon, Rect2(in_pos_arg + (icon_offset - Size2(2, 2)) * EDSCALE, (port_icon->get_size() + Size2(4, 4)) * EDSCALE), false, in_rim_color);
	draw_texture_rect(port_icon, Rect2(in_pos_arg + icon_offset * EDSCALE, port_icon->get_size() * EDSCALE), false, in_color);
}

void VSGraphNode::draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color) {
	Color rim_color = get_theme_color(CACHED_NAME("connection_rim_color"), CACHED_NAME("GraphEdit"));
	_draw_port(in_slot_index, in_pos_arg, in_left_arg, in_color, rim_color);
}

void VSRerouteNode::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			connect(SCENE_NAME(mouse_entered), member_callable(this, &VSRerouteNode::_on_mouse_entered));
			connect(SCENE_NAME(mouse_exited), member_callable(this, &VSRerouteNode::_on_mouse_exited));
		} break;
		case NOTIFICATION_DRAW: {
			Vector2 offset = Vector2(0, -16 * EDSCALE);
			Color drag_bg_color = get_theme_color(CACHED_NAME("drag_background"), CACHED_NAME("VSRerouteNode"));
			draw_circle(get_size() * 0.5 + offset, 16 * EDSCALE, Color(drag_bg_color, selected ? 1 : icon_opacity), true, -1, true);

			Ref<Texture2D> icon = get_editor_theme_icon(CACHED_NAME("ToolMove"));
			Point2 icon_offset = -icon->get_size() * 0.5 + get_size() * 0.5 + offset;
			draw_texture(icon, icon_offset, Color(1, 1, 1, selected ? 1 : icon_opacity));
		} break;
	}
}

void VSRerouteNode::draw_port(int in_slot_index, Point2i in_pos_arg, bool in_left_arg, const Color &in_color) {
	Color rim_color = selected ? get_theme_color("selected_rim_color", "VSRerouteNode") : get_theme_color("connection_rim_color", "GraphEdit");
	_draw_port(in_slot_index, in_pos_arg, in_left_arg, in_color, rim_color);
}

VSRerouteNode::VSRerouteNode() {
	// A reroute has no caption. Only its port and the drag handle are shown.
	Label *caption = Object::cast_to<Label>(get_titlebar_hbox()->get_child(0));
	caption->hide();

	// The empty area gives the node a body that can be grabbed, but it takes no mouse input itself.
	const Size2 body_size = Size2(32, 32) * EDSCALE;
	Control *body = heap_new(Control);
	body->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	body->set_custom_minimum_size(body_size);
	add_child(body);

	// Lay the input and output ports on top of each other to create the illusion of a single port.
	add_theme_constant_override("port_h_offset", body_size.width / 2);
}

void VSRerouteNode::set_icon_opacity(float in_opacity) {
	icon_opacity = in_opacity;
	queue_redraw();
}

void VSRerouteNode::_fade_icon(float in_from, float in_to) {
	Ref<Tween> fade = create_tween();
	fade->tween_method(member_callable(this, &VSRerouteNode::set_icon_opacity), in_from, in_to, FADE_ANIMATION_LENGTH_SEC);
}

void VSRerouteNode::_on_mouse_entered() {
	_fade_icon(0.0, 1.0);
}

void VSRerouteNode::_on_mouse_exited() {
	_fade_icon(1.0, 0.0);
}

void VisualShaderEditedProperty::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_edited_property", "value"), &VisualShaderEditedProperty::set_edited_property);
	ClassRegistry::bind_method(D_METHOD("get_edited_property"), &VisualShaderEditedProperty::get_edited_property);

	ADD_PROPERTY(PropertyInfo(Variant::NIL, "edited_property", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NIL_IS_VARIANT), "set_edited_property", "get_edited_property");
}

void VisualShaderEditedProperty::set_edited_property(const Variant &in_variant) {
	edited_property = in_variant;
}

Variant VisualShaderEditedProperty::get_edited_property() const {
	return edited_property;
}

// The copy buffer is shared by all editors, so a copy in one shader can be pasted into another.
List<VisualShaderEditor::CopyItem> VisualShaderEditor::copy_items_buffer;
List<ShaderGraph::Connection> VisualShaderEditor::copy_connections_buffer;
Vector2 VisualShaderEditor::selection_center;

String VisualShaderEditor::_get_description(int in_idx_arg) {
	return add_options[in_idx_arg].description;
}

void VisualShaderEditor::_set_mode(int in_which) {
	using VisualShaderEditorRules::TypeSelector;
	// One entry per TypeSelector value, in the same order.
	OptionButton *const selectors[] = { edit_type_standard, edit_type_particles, edit_type_sky, edit_type_fog, edit_type_texture_blit };
	const int flags_for_selector[] = { MODE_FLAGS_SPATIAL_CANVASITEM, MODE_FLAGS_PARTICLES, MODE_FLAGS_SKY, MODE_FLAGS_FOG, MODE_FLAGS_TEXTURE_BLIT };

	const TypeSelector kind = VisualShaderEditorRules::selector_for_mode(in_which);
	const int kind_index = int(kind);
	for (int i = 0; i < 5; i++) {
		selectors[i]->set_visible(i == kind_index);
	}
	edit_type = selectors[kind_index];
	mode = flags_for_selector[kind_index];
	varying_button->set_visible(kind == TypeSelector::STANDARD);

	// The custom toggle only applies to the first two particle stages.
	const bool in_first_particle_stages = (edit_type->get_selected() + 3) <= VisualShader::TYPE_PROCESS;
	custom_mode_box->set_visible(kind == TypeSelector::PARTICLES && in_first_particle_stages);

	const String id_string = _get_cache_id_string();
	const int default_type = _get_default_shader_type();
	const int upper_type = VisualShaderEditorRules::type_range_end(in_which, default_type);

	// A stored stage that belongs to another mode falls back to the first stage of this mode.
	const int stored_type = vs_editor_cache->get_value(id_string, "edited_type", default_type);
	const bool stored_fits = stored_type >= default_type && stored_type < upper_type;
	const VisualShader::Type shown_type = VisualShader::Type(stored_fits ? stored_type : default_type);

	_select_shader_type(shown_type);
	set_current_shader_type(shown_type);
}

void VisualShaderEditor::_draw_color_over_button(Object *in_obj, Color in_color) {
	Button *button = Object::cast_to<Button>(in_obj);
	if (!button) {
		return;
	}

	Ref<StyleBox> normal = get_theme_stylebox(CoreStringName(normal), CACHED_NAME("Button"));
	button->draw_rect(Rect2(normal->get_offset(), button->get_size() - normal->get_minimum_size()), in_color);
}

void VisualShaderEditor::_setup_node(VisualShaderNode *in_node_arg, const Vector<Variant> &in_ops) {
	// INPUT
	{
		VisualShaderNodeInput *input = Object::cast_to<VisualShaderNodeInput>(in_node_arg);

		if (input) {
			RETURN_IF(!in_ops[0].is_string());
			input->set_input_name((String)in_ops[0]);
			return;
		}
	}

	// FLOAT_CONST
	{
		VisualShaderNodeFloatConstant *float_const = Object::cast_to<VisualShaderNodeFloatConstant>(in_node_arg);

		if (float_const) {
			RETURN_IF(in_ops[0].get_type() != Variant::FLOAT);
			float_const->set_constant((float)in_ops[0]);
			return;
		}
	}

	// FLOAT_OP
	{
		VisualShaderNodeFloatOp *float_op = Object::cast_to<VisualShaderNodeFloatOp>(in_node_arg);

		if (float_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			float_op->set_operator((VisualShaderNodeFloatOp::Operator)(int)in_ops[0]);
			return;
		}
	}

	// FLOAT_FUNC
	{
		VisualShaderNodeFloatFunc *float_func = Object::cast_to<VisualShaderNodeFloatFunc>(in_node_arg);

		if (float_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			float_func->set_function((VisualShaderNodeFloatFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// VECTOR_OP
	{
		VisualShaderNodeVectorOp *vec_op = Object::cast_to<VisualShaderNodeVectorOp>(in_node_arg);

		if (vec_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			RETURN_IF(in_ops[1].get_type() != Variant::INT);
			vec_op->set_operator((VisualShaderNodeVectorOp::Operator)(int)in_ops[0]);
			vec_op->set_op_type((VisualShaderNodeVectorOp::OpType)(int)in_ops[1]);
			return;
		}
	}

	// VECTOR_FUNC
	{
		VisualShaderNodeVectorFunc *vec_func = Object::cast_to<VisualShaderNodeVectorFunc>(in_node_arg);

		if (vec_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			RETURN_IF(in_ops[1].get_type() != Variant::INT);
			vec_func->set_function((VisualShaderNodeVectorFunc::Function)(int)in_ops[0]);
			vec_func->set_op_type((VisualShaderNodeVectorFunc::OpType)(int)in_ops[1]);
			return;
		}
	}

	// COLOR_OP
	{
		VisualShaderNodeColorOp *color_op = Object::cast_to<VisualShaderNodeColorOp>(in_node_arg);

		if (color_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			color_op->set_operator((VisualShaderNodeColorOp::Operator)(int)in_ops[0]);
			return;
		}
	}

	// COLOR_FUNC
	{
		VisualShaderNodeColorFunc *color_func = Object::cast_to<VisualShaderNodeColorFunc>(in_node_arg);

		if (color_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			color_func->set_function((VisualShaderNodeColorFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// INT_OP
	{
		VisualShaderNodeIntOp *int_op = Object::cast_to<VisualShaderNodeIntOp>(in_node_arg);

		if (int_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			int_op->set_operator((VisualShaderNodeIntOp::Operator)(int)in_ops[0]);
			return;
		}
	}

	// INT_FUNC
	{
		VisualShaderNodeIntFunc *int_func = Object::cast_to<VisualShaderNodeIntFunc>(in_node_arg);

		if (int_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			int_func->set_function((VisualShaderNodeIntFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// UINT_OP
	{
		VisualShaderNodeUIntOp *uint_op = Object::cast_to<VisualShaderNodeUIntOp>(in_node_arg);

		if (uint_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			uint_op->set_operator((VisualShaderNodeUIntOp::Operator)(int)in_ops[0]);
			return;
		}
	}

	// UINT_FUNC
	{
		VisualShaderNodeUIntFunc *uint_func = Object::cast_to<VisualShaderNodeUIntFunc>(in_node_arg);

		if (uint_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			uint_func->set_function((VisualShaderNodeUIntFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// TRANSFORM_OP
	{
		VisualShaderNodeTransformOp *mat_op = Object::cast_to<VisualShaderNodeTransformOp>(in_node_arg);

		if (mat_op) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			mat_op->set_operator((VisualShaderNodeTransformOp::Operator)(int)in_ops[0]);
			return;
		}
	}

	// TRANSFORM_FUNC
	{
		VisualShaderNodeTransformFunc *mat_func = Object::cast_to<VisualShaderNodeTransformFunc>(in_node_arg);

		if (mat_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			mat_func->set_function((VisualShaderNodeTransformFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// VECTOR_COMPOSE
	{
		VisualShaderNodeVectorCompose *vec_compose = Object::cast_to<VisualShaderNodeVectorCompose>(in_node_arg);

		if (vec_compose) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			vec_compose->set_op_type((VisualShaderNodeVectorCompose::OpType)(int)in_ops[0]);
			return;
		}
	}

	// VECTOR_DECOMPOSE
	{
		VisualShaderNodeVectorDecompose *vec_decompose = Object::cast_to<VisualShaderNodeVectorDecompose>(in_node_arg);

		if (vec_decompose) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			vec_decompose->set_op_type((VisualShaderNodeVectorDecompose::OpType)(int)in_ops[0]);
			return;
		}
	}

	// UV_FUNC
	{
		VisualShaderNodeUVFunc *uv_func = Object::cast_to<VisualShaderNodeUVFunc>(in_node_arg);

		if (uv_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			uv_func->set_function((VisualShaderNodeUVFunc::Function)(int)in_ops[0]);
			return;
		}
	}

	// IS
	{
		VisualShaderNodeIs *is = Object::cast_to<VisualShaderNodeIs>(in_node_arg);

		if (is) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			is->set_function((VisualShaderNodeIs::Function)(int)in_ops[0]);
			return;
		}
	}

	// COMPARE
	{
		VisualShaderNodeCompare *cmp = Object::cast_to<VisualShaderNodeCompare>(in_node_arg);

		if (cmp) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			cmp->set_function((VisualShaderNodeCompare::Function)(int)in_ops[0]);
			return;
		}
	}

	// DISTANCE
	{
		VisualShaderNodeVectorDistance *dist = Object::cast_to<VisualShaderNodeVectorDistance>(in_node_arg);

		if (dist) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			dist->set_op_type((VisualShaderNodeVectorDistance::OpType)(int)in_ops[0]);
			return;
		}
	}

	// DERIVATIVE
	{
		VisualShaderNodeDerivativeFunc *der_func = Object::cast_to<VisualShaderNodeDerivativeFunc>(in_node_arg);

		if (der_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			RETURN_IF(in_ops[1].get_type() != Variant::INT);
			der_func->set_function((VisualShaderNodeDerivativeFunc::Function)(int)in_ops[0]);
			der_func->set_op_type((VisualShaderNodeDerivativeFunc::OpType)(int)in_ops[1]);
			return;
		}
	}

	// MIX
	{
		VisualShaderNodeMix *mix = Object::cast_to<VisualShaderNodeMix>(in_node_arg);

		if (mix) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			mix->set_op_type((VisualShaderNodeMix::OpType)(int)in_ops[0]);
			return;
		}
	}

	// CLAMP
	{
		VisualShaderNodeClamp *clamp_func = Object::cast_to<VisualShaderNodeClamp>(in_node_arg);

		if (clamp_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			clamp_func->set_op_type((VisualShaderNodeClamp::OpType)(int)in_ops[0]);
			return;
		}
	}

	// SWITCH
	{
		VisualShaderNodeSwitch *switch_func = Object::cast_to<VisualShaderNodeSwitch>(in_node_arg);

		if (switch_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			switch_func->set_op_type((VisualShaderNodeSwitch::OpType)(int)in_ops[0]);
			return;
		}
	}

	// FACEFORWARD
	{
		VisualShaderNodeFaceForward *face_forward = Object::cast_to<VisualShaderNodeFaceForward>(in_node_arg);
		if (face_forward) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			face_forward->set_op_type((VisualShaderNodeFaceForward::OpType)(int)in_ops[0]);
			return;
		}
	}

	// LENGTH
	{
		VisualShaderNodeVectorLen *length = Object::cast_to<VisualShaderNodeVectorLen>(in_node_arg);
		if (length) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			length->set_op_type((VisualShaderNodeVectorLen::OpType)(int)in_ops[0]);
			return;
		}
	}

	// SMOOTHSTEP
	{
		VisualShaderNodeSmoothStep *smooth_step_func = Object::cast_to<VisualShaderNodeSmoothStep>(in_node_arg);

		if (smooth_step_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			smooth_step_func->set_op_type((VisualShaderNodeSmoothStep::OpType)(int)in_ops[0]);
			return;
		}
	}

	// STEP
	{
		VisualShaderNodeStep *step_func = Object::cast_to<VisualShaderNodeStep>(in_node_arg);

		if (step_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			step_func->set_op_type((VisualShaderNodeStep::OpType)(int)in_ops[0]);
			return;
		}
	}

	// MULTIPLY_ADD
	{
		VisualShaderNodeMultiplyAdd *fma_func = Object::cast_to<VisualShaderNodeMultiplyAdd>(in_node_arg);

		if (fma_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			fma_func->set_op_type((VisualShaderNodeMultiplyAdd::OpType)(int)in_ops[0]);
		}
	}

	// REMAP
	{
		VisualShaderNodeRemap *remap_func = Object::cast_to<VisualShaderNodeRemap>(in_node_arg);

		if (remap_func) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			remap_func->set_op_type((VisualShaderNodeRemap::OpType)(int)in_ops[0]);
		}
	}

	// REFRACT
	{
		VisualShaderNodeVectorRefract *refract = Object::cast_to<VisualShaderNodeVectorRefract>(in_node_arg);

		if (refract) {
			RETURN_IF(in_ops[0].get_type() != Variant::INT);
			refract->set_op_type((VisualShaderNodeVectorRefract::OpType)(int)in_ops[0]);
			return;
		}
	}
}

void VisualShaderEditor::_replace_node(VisualShader::Type in_type_id, int in_node_id, const StringName &in_from, const StringName &in_to) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(edited_shader_graph.ptr(), "replace_node", in_node_id, in_to);
	undo_redo->add_undo_method(edited_shader_graph.ptr(), "replace_node", in_node_id, in_from);
}

void VisualShaderEditor::_update_constant(VisualShader::Type in_type_id, int in_node_id, const Variant &in_var_arg, int in_preview_port) {
	Ref<VisualShaderNode> node = edited_shader_graph->get_node(in_node_id);
	RETURN_IF(node.is_null());
	RETURN_IF(!node->has_method("set_constant"));
	node->call("set_constant", in_var_arg);
	if (in_preview_port != -1) {
		node->set_output_port_for_preview(in_preview_port);
	}
}

void VisualShaderEditor::_update_parameter(VisualShader::Type in_type_id, int in_node_id, const Variant &in_var_arg, int in_preview_port) {
	Ref<VisualShaderNodeParameter> parameter = visual_shader->get_node(in_type_id, in_node_id);
	RETURN_IF(parameter.is_null());

	String valid_name = visual_shader->validate_parameter_name(parameter->get_parameter_name(), parameter);
	parameter->set_parameter_name(valid_name);
	graph_plugin->set_parameter_name(in_type_id, in_node_id, valid_name);

	if (parameter->has_method("set_default_value_enabled")) {
		parameter->call("set_default_value_enabled", true);
		parameter->call("set_default_value", in_var_arg);
	}
	if (in_preview_port != -1) {
		parameter->set_output_port_for_preview(in_preview_port);
	}
}

void VisualShaderEditor::_node_selected(Object *in_node_arg) {
	GraphElement *graph_element = Object::cast_to<GraphElement>(in_node_arg);
	RETURN_IF_NULL(graph_element);

	int id = String(graph_element->get_name()).to_int();

	Ref<VisualShaderNode> vsnode = edited_shader_graph->get_node(id);
	RETURN_IF(vsnode.is_null());
}

void VisualShaderEditor::_nodes_linked_to_frame_request(const TypedArray<StringName> &in_nodes, const StringName &in_frame_arg) {
	Vector<int> node_ids;
	for (int i = 0; i < in_nodes.size(); i++) {
		node_ids.push_back(in_nodes[i].operator String().to_int());
	}
	frame_node_id_to_link_to = in_frame_arg.string().to_int();
	nodes_link_to_frame_buffer = node_ids;
}

void VisualShaderEditor::_frame_rect_changed(const GraphFrame *in_frame_arg, const Rect2 &in_new_rect) {
	if (in_frame_arg == nullptr) {
		return;
	}

	int node_id = String(in_frame_arg->get_name()).to_int();
	Ref<VisualShaderNodeResizableBase> vsnode = edited_shader_graph->get_node(node_id);
	if (vsnode.is_null()) {
		return;
	}
	vsnode->set_size(in_new_rect.size / graph->get_zoom());
}

void VisualShaderEditor::register_members() {
	ClassRegistry::bind_method("_update_available_nodes", &VisualShaderEditor::_update_available_nodes);
	ClassRegistry::bind_method("_update_graph", &VisualShaderEditor::_update_graph);
	ClassRegistry::bind_method("_input_select_item", &VisualShaderEditor::_input_select_item);
	ClassRegistry::bind_method("_parameter_ref_select_item", &VisualShaderEditor::_parameter_ref_select_item);
	ClassRegistry::bind_method("_varying_select_item", &VisualShaderEditor::_varying_select_item);
	ClassRegistry::bind_method("_set_node_size", &VisualShaderEditor::_set_node_size);
	ClassRegistry::bind_method("_update_parameters", &VisualShaderEditor::_update_parameters);
	ClassRegistry::bind_method("_update_varyings", &VisualShaderEditor::_update_varyings);
	ClassRegistry::bind_method("_update_varying_tree", &VisualShaderEditor::_update_varying_tree);
	ClassRegistry::bind_method("_set_mode", &VisualShaderEditor::_set_mode);
	ClassRegistry::bind_method("_restore_graph_context", &VisualShaderEditor::_restore_graph_context);
	ClassRegistry::bind_method("_update_constant", &VisualShaderEditor::_update_constant);
	ClassRegistry::bind_method("_update_parameter", &VisualShaderEditor::_update_parameter);
	ClassRegistry::bind_method("_update_next_previews", &VisualShaderEditor::_update_next_previews);
	ClassRegistry::bind_method("_update_current_param", &VisualShaderEditor::_update_current_param);
}

ScriptEditorBase *VisualShaderEditor::create_editor(const Ref<Resource> &in_resource) {
	if (Object::cast_to<VisualShader>(*in_resource)) {
		return heap_new(VisualShaderEditor);
	}
	return nullptr;
}

void VisualShaderEditor::register_editor() {
	ScriptEditor::register_create_script_editor_function(create_editor);
}

VisualShaderEditor::VisualShaderEditor() {
	const String cache_path = EditorPaths::get_singleton()->get_project_settings_dir().path_join("vs_editor_cache.cfg");
	vs_editor_cache.instantiate();
	vs_editor_cache->load(cache_path);

	ShaderLanguage::get_keyword_list(&keyword_list);

	// The editor follows saves and removals, because a script can define a node that is shown here.
	EditorNode *editor_node = EditorNode::get_singleton();
	FileSystemDock *file_dock = FileSystemDock::get_singleton();
	editor_node->connect("resource_saved", member_callable(this, &VisualShaderEditor::_resource_saved));
	file_dock->get_script_create_dialog()->connect("script_created", member_callable(this, &VisualShaderEditor::_script_created));
	file_dock->connect("resource_removed", member_callable(this, &VisualShaderEditor::_resource_removed));

	HSplitContainer *main_box = heap_new(HSplitContainer);
	main_box->set_v_size_flags(SIZE_EXPAND_FILL);
	main_box->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	add_child(main_box);

	_build_graph(main_box);
	_build_toolbar();
	_build_code_preview();
	_build_context_menus();
	_build_preview_pane(main_box);
	_build_members_dialog();
	_build_varying_dialogs();
	_build_frame_popups();
	_build_node_catalogue();
	_build_support_objects();
}

VisualShaderEditor::~VisualShaderEditor() {
	save_editor_layout();
	// At shutdown the scenes are already gone, and clearing the history would crash.
	const bool scenes_remain = EditorNode::get_editor_data().get_edited_scene_count() > 0;
	if (scenes_remain) {
		// Undo steps would otherwise point at graphs that this editor is about to delete.
		EditorUndoRedoManager::get_singleton()->clear_history();
	}
}
