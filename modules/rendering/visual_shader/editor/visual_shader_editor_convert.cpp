/**************************************************************************/
/*  visual_shader_editor_convert.cpp                                      */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"

#include "editor/editor_undo_redo_manager.h"

namespace {

// Reads the value of a node when it is of type T. Returns false for any other node.
template <typename T>
bool read_constant_value(VisualShaderNode *in_node, Variant &out_value) {
	const T *typed = Object::cast_to<T>(in_node);
	if (!typed) {
		return false;
	}
	out_value = typed->get_constant();
	return true;
}

template <typename T>
bool read_default_value(VisualShaderNode *in_node, Variant &out_value) {
	const T *typed = Object::cast_to<T>(in_node);
	if (!typed) {
		return false;
	}
	out_value = typed->get_default_value();
	return true;
}

// A constant class and the parameter class that holds the same kind of value.
struct ConversionRow {
	const char *constant_class;
	const char *parameter_class;
	bool (*read_constant)(VisualShaderNode *, Variant &);
	bool (*read_parameter)(VisualShaderNode *, Variant &);
};

template <typename Constant, typename Parameter>
constexpr ConversionRow conversion_row(const char *in_constant_class, const char *in_parameter_class) {
	return { in_constant_class, in_parameter_class, read_constant_value<Constant>, read_default_value<Parameter> };
}

// The order decides which row wins when a node matches more than one class.
const ConversionRow CONVERSION_ROWS[] = {
	conversion_row<VisualShaderNodeFloatConstant, VisualShaderNodeFloatParameter>("VisualShaderNodeFloatConstant", "VisualShaderNodeFloatParameter"),
	conversion_row<VisualShaderNodeIntConstant, VisualShaderNodeIntParameter>("VisualShaderNodeIntConstant", "VisualShaderNodeIntParameter"),
	conversion_row<VisualShaderNodeBooleanConstant, VisualShaderNodeBooleanParameter>("VisualShaderNodeBooleanConstant", "VisualShaderNodeBooleanParameter"),
	conversion_row<VisualShaderNodeVec2Constant, VisualShaderNodeVec2Parameter>("VisualShaderNodeVec2Constant", "VisualShaderNodeVec2Parameter"),
	conversion_row<VisualShaderNodeVec3Constant, VisualShaderNodeVec3Parameter>("VisualShaderNodeVec3Constant", "VisualShaderNodeVec3Parameter"),
	conversion_row<VisualShaderNodeVec4Constant, VisualShaderNodeVec4Parameter>("VisualShaderNodeVec4Constant", "VisualShaderNodeVec4Parameter"),
	conversion_row<VisualShaderNodeColorConstant, VisualShaderNodeColorParameter>("VisualShaderNodeColorConstant", "VisualShaderNodeColorParameter"),
	conversion_row<VisualShaderNodeTransformConstant, VisualShaderNodeTransformParameter>("VisualShaderNodeTransformConstant", "VisualShaderNodeTransformParameter"),
};

} // namespace

void VisualShaderEditor::_convert_constants_to_parameters(bool in_vice_versa) {
	const VisualShader::Type type_id = get_current_shader_type();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	_vs_create_action(in_vice_versa ? TTR("Convert Parameter Node(s) To Constant(s)") : TTR("Convert Constant Node(s) To Parameter(s)"));

	const HashSet<int> &selected_ids = in_vice_versa ? selected_parameters : selected_constants;
	HashSet<String> deleted_names;

	for (const int &node_id : selected_ids) {
		Ref<VisualShaderNode> node = visual_shader->get_node(type_id, node_id);

		Variant value;
		const ConversionRow *match = nullptr;
		for (const ConversionRow &row : CONVERSION_ROWS) {
			const auto read = in_vice_versa ? row.read_parameter : row.read_constant;
			if (read(node.ptr(), value)) {
				match = &row;
				break;
			}
		}
		if (!match) {
			continue;
		}

		const char *from_class = in_vice_versa ? match->parameter_class : match->constant_class;
		const char *to_class = in_vice_versa ? match->constant_class : match->parameter_class;
		_replace_node(type_id, node_id, from_class, to_class);

		const int preview_port = node->get_output_port_for_preview();
		// The undo step restores the node through the opposite conversion.
		undo_redo->add_do_method(this, in_vice_versa ? "_update_constant" : "_update_parameter", type_id, node_id, value, preview_port);
		undo_redo->add_undo_method(this, in_vice_versa ? "_update_parameter" : "_update_constant", type_id, node_id, value, preview_port);

		if (in_vice_versa) {
			const Ref<VisualShaderNodeParameter> parameter = Object::cast_to<VisualShaderNodeParameter>(node.ptr());
			CONTINUE_IF(parameter.is_null());
			deleted_names.insert(parameter->get_parameter_name());
		}

		undo_redo->add_do_method(graph_plugin.ptr(), "update_node", type_id, node_id);
		undo_redo->add_undo_method(graph_plugin.ptr(), "update_node", type_id, node_id);
	}

	undo_redo->add_do_method(this, "_update_parameters", true);
	undo_redo->add_undo_method(this, "_update_parameters", true);

	if (!deleted_names.is_empty()) {
		_update_parameter_refs(deleted_names);
	}

	undo_redo->commit_action();
}
