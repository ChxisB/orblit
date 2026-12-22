/**************************************************************************/
/*  visual_shader_editor_rules.cpp                                        */

#include "visual_shader_editor_rules.h"

#include "../vs_nodes/visual_shader_nodes.h"

#include "core/containers/hash_set.h"
#include "core/containers/list.h"
#include "core/object/class_registry.h"

namespace VisualShaderEditorRules {

TypeSelector selector_for_mode(int in_mode) {
	switch (in_mode) {
		case VisualShader::MODE_SKY:
			return TypeSelector::SKY;
		case VisualShader::MODE_FOG:
			return TypeSelector::FOG;
		case VisualShader::MODE_PARTICLES:
			return TypeSelector::PARTICLES;
		case VisualShader::MODE_TEXTURE_BLIT:
			return TypeSelector::TEXTURE_BLIT;
		default:
			return TypeSelector::STANDARD;
	}
}

int type_range_end(int in_mode, int in_first_type) {
	switch (selector_for_mode(in_mode)) {
		case TypeSelector::PARTICLES:
			return VisualShader::TYPE_SKY; // Includes the custom particle types.
		case TypeSelector::SKY:
			return VisualShader::TYPE_FOG;
		case TypeSelector::FOG:
			return VisualShader::TYPE_TEXTURE_BLIT;
		case TypeSelector::TEXTURE_BLIT:
			return VisualShader::TYPE_MAX;
		case TypeSelector::STANDARD:
			break;
	}
	return in_first_type + 3; // Vertex, fragment and light.
}

int expanded_component_count(VisualShaderNode::PortType in_type) {
	switch (in_type) {
		case VisualShaderNode::PORT_TYPE_VECTOR_2D:
			return 2;
		case VisualShaderNode::PORT_TYPE_VECTOR_3D:
			return 3;
		case VisualShaderNode::PORT_TYPE_VECTOR_4D:
			return 4;
		default:
			return 0;
	}
}

String default_expression_for(VisualShaderNode::PortType in_type) {
	switch (in_type) {
		case VisualShaderNode::PORT_TYPE_SCALAR:
			return "output0 = 1.0;";
		case VisualShaderNode::PORT_TYPE_SCALAR_INT:
			return "output0 = 1;";
		case VisualShaderNode::PORT_TYPE_SCALAR_UINT:
			return "output0 = 1u;";
		case VisualShaderNode::PORT_TYPE_VECTOR_2D:
			return "output0 = vec2(1.0, 1.0);";
		case VisualShaderNode::PORT_TYPE_VECTOR_3D:
			return "output0 = vec3(1.0, 1.0, 1.0);";
		case VisualShaderNode::PORT_TYPE_VECTOR_4D:
			return "output0 = vec4(1.0, 1.0, 1.0, 1.0);";
		case VisualShaderNode::PORT_TYPE_BOOLEAN:
			return "output0 = true;";
		case VisualShaderNode::PORT_TYPE_TRANSFORM:
			return "output0 = mat4(1.0);";
		default:
			return String();
	}
}

bool is_type_disallowed_in_group(const StringName &in_type_name, bool in_inside_group) {
	if (!in_inside_group) {
		return in_type_name == VisualShaderNodeGroupInput::get_static_class_name() || in_type_name == VisualShaderNodeGroupOutput::get_static_class_name();
	}
	return ClassRegistry::is_parent_class(in_type_name, VisualShaderNodeParameter::get_static_class_name()) ||
			in_type_name == VisualShaderNodeParameterRef::get_static_class_name() ||
			in_type_name == VisualShaderNodeVaryingGetter::get_static_class_name() ||
			in_type_name == VisualShaderNodeVaryingSetter::get_static_class_name() ||
			in_type_name == VisualShaderNodeGlobalExpression::get_static_class_name();
}

bool group_would_create_cycle(const Ref<VisualShaderGroup> &in_pasted_group, const Ref<VisualShaderGroup> &in_target_group) {
	if (in_pasted_group.is_null() || in_target_group.is_null()) {
		return false;
	}
	if (in_pasted_group == in_target_group) {
		return true;
	}

	// Breadth first walk through the groups that the pasted group uses.
	HashSet<Ref<VisualShaderGroup>> seen;
	List<Ref<VisualShaderGroup>> frontier;
	seen.insert(in_pasted_group);
	frontier.push_back(in_pasted_group);

	while (!frontier.is_empty()) {
		const Ref<VisualShaderGroup> current = frontier.front()->get();
		frontier.pop_front();

		const Ref<ShaderGraph> inner_graph = current->get_graph();
		for (const int node_id : inner_graph->get_node_ids()) {
			const Ref<VisualShaderNodeGroup> instance = inner_graph->get_node(node_id);
			if (instance.is_null() || instance->get_group().is_null()) {
				continue;
			}
			const Ref<VisualShaderGroup> used = instance->get_group();
			if (used == in_target_group) {
				return true;
			}
			if (!seen.has(used)) {
				seen.insert(used);
				frontier.push_back(used);
			}
		}
	}
	return false;
}

} // namespace VisualShaderEditorRules
