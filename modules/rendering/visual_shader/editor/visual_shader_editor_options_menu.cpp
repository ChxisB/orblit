/**************************************************************************/
/*  visual_shader_editor_options_menu.cpp                                 */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_plugin.h"
#include "visual_shader_editor_rules.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"
#include "editor/editor_string_names.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/tree.h"

namespace {

// Nodes that make their own ports, so the dragged port type never rules them out.
bool builds_own_ports(const String &in_type) {
	return in_type == "VisualShaderNodeExpression" || in_type == "VisualShaderNodeReroute";
}

// The editor icon that stands for a node's result type, or null when the type has none.
const StringName *return_type_icon(int in_return_type) {
	static const StringName icons[VisualShaderNode::PORT_TYPE_MAX] = {
		"float", "int", "uint", "Vector2", "Vector3", "Vector4", "bool", "Transform3D", "ImageTexture"
	};
	if (in_return_type < 0 || in_return_type >= VisualShaderNode::PORT_TYPE_MAX) {
		return nullptr;
	}
	return &icons[in_return_type];
}

} // namespace

// Verdict for an option when a port was dragged into the empty graph: 1 keeps it, -1 drops it and
// 0 leaves the decision to a scan of the ports.
int VisualShaderEditor::_preview_port_verdict(const AddOption &in_option, Ref<VisualShaderNode> &out_node) {
	if (in_option.is_custom) {
		return 1;
	}
	out_node = Ref<VisualShaderNode>(Object::cast_to<VisualShaderNode>(ClassRegistry::instantiate(in_option.type)));
	if (out_node.is_null()) {
		return -1;
	}

	int verdict = builds_own_ports(in_option.type) ? 1 : 0;

	if (Ref<VisualShaderNodeInput> input = Object::cast_to<VisualShaderNodeInput>(out_node.ptr()); input.is_valid()) {
		input->set_shader_mode(_get_validation_shader_mode());
		input->set_shader_type(_get_validation_shader_type());
		if (!in_option.ops.is_empty() && in_option.ops[0].is_string()) {
			input->set_input_name((String)in_option.ops[0]);
		}
	}

	// An expression grows a port of the needed type by itself, except for a sampler output.
	if (Object::cast_to<VisualShaderNodeExpression>(out_node.ptr()) && members_input_port_type == VisualShaderNode::PORT_TYPE_SAMPLER) {
		verdict = -1;
	}

	Ref<VisualShaderNodeParameterRef> parameter_ref = Object::cast_to<VisualShaderNodeParameterRef>(out_node.ptr());
	if (parameter_ref.is_valid() && parameter_ref->is_shader_valid()) {
		verdict = -1;
		if (members_input_port_type != VisualShaderNode::PORT_TYPE_MAX) {
			for (int j = 0; j < parameter_ref->get_parameters_count(); j++) {
				if (visual_shader->is_port_types_compatible(parameter_ref->get_port_type_by_index(j), members_input_port_type)) {
					verdict = 1;
					break;
				}
			}
		}
	}
	return verdict;
}

bool VisualShaderEditor::_option_fits_dragged_ports(const AddOption &in_option) {
	const bool from_output = members_output_port_type != VisualShaderNode::PORT_TYPE_MAX;
	const bool from_input = members_input_port_type != VisualShaderNode::PORT_TYPE_MAX;
	if (!from_output && !from_input) {
		return true;
	}

	Ref<VisualShaderNode> node;
	int verdict = _preview_port_verdict(in_option, node);
	if (!in_option.is_custom && node.is_null()) {
		return false;
	}

	if (from_output) {
		for (int j = 0; verdict == 0 && j < node->get_input_port_count(); j++) {
			if (edited_shader_graph->is_port_types_compatible(node->get_input_port_type(j), members_output_port_type)) {
				verdict = 1;
			}
		}
		if (verdict != 1) {
			return false;
		}
	}
	if (from_input) {
		for (int j = 0; verdict == 0 && j < node->get_output_port_count(); j++) {
			if (edited_shader_graph->is_port_types_compatible(node->get_output_port_type(j), members_input_port_type)) {
				verdict = 1;
			}
		}
		if (verdict != 1) {
			return false;
		}
	}
	return true;
}

// Custom options come first, sorted. The built-in ones keep the order of the catalog.
Vector<VisualShaderEditor::AddOption> VisualShaderEditor::_gather_listed_options(const String &in_filter) {
	Vector<AddOption> custom_options;
	Vector<AddOption> builtin_options;

	for (int i = 0; i < add_options.size(); i++) {
		const AddOption &option = add_options[i];
		if (!in_filter.is_empty() && !option.name.containsn(in_filter)) {
			continue;
		}
		if (!_option_fits_dragged_ports(option) || !_is_add_option_available_in_context(option)) {
			continue;
		}
		if (!option.type.is_empty() && VisualShaderEditorRules::is_type_disallowed_in_group(option.type, _is_editing_group())) {
			continue;
		}

		option.temp_idx = i; // The tree item keeps this index, because the list is reordered.
		(option.is_custom ? custom_options : builtin_options).push_back(option);
	}

	SortArray<AddOption, _OptionComparator> sorter;
	sorter.sort(custom_options.ptrw(), custom_options.size());

	Vector<AddOption> listed;
	listed.append_array(custom_options);
	listed.append_array(builtin_options);
	return listed;
}

// Finds or creates the tree item for a category path such as "Vector/Functions".
TreeItem *VisualShaderEditor::_member_folder(TreeItem *in_root, const String &in_path, HashMap<String, TreeItem *> &io_folders, bool in_collapsed) {
	if (TreeItem *const *known = io_folders.getptr(in_path)) {
		return *known;
	}

	TreeItem *folder = in_root;
	String prefix;
	for (const String &part : in_path.split("/")) {
		prefix += part;
		if (TreeItem *const *existing = io_folders.getptr(prefix)) {
			folder = *existing;
			continue;
		}
		folder = members->create_item(folder);
		folder->set_selectable(0, false);
		folder->set_collapsed(in_collapsed);
		folder->set_text(0, part);
		io_folders.insert(prefix, folder);
	}
	return folder;
}

void VisualShaderEditor::_update_options_menu() {
	node_desc->set_text("");
	highend_label->set_visible(false);
	members_dialog->get_ok_button()->set_disabled(true);

	members->clear();
	TreeItem *root = members->create_item();

	const String filter = node_filter->get_text().strip_edges();
	const bool use_filter = !filter.is_empty();

	const Color unsupported_color = get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
	const Color supported_color = get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor));
	static const bool low_driver = GET_PROJECT_SETTING("rendering/renderer/rendering_method") == "gl_compatibility";

	HashMap<String, TreeItem *> folders;
	bool first_item_pending = use_filter;

	const Vector<AddOption> options = _gather_listed_options(filter);
	for (const AddOption &option : options) {
		TreeItem *item = members->create_item(_member_folder(root, option.category, folders, !use_filter));
		if (option.highend) {
			item->set_custom_color(0, low_driver ? unsupported_color : supported_color);
		}
		item->set_text(0, option.name);
		if (first_item_pending) {
			// With a search term the first hit is ready to be created with a single confirm.
			item->select(0);
			node_desc->set_text(option.description);
			members_dialog->get_ok_button()->set_disabled(false);
			first_item_pending = false;
		}
		if (const StringName *icon = return_type_icon(option.return_type)) {
			item->set_icon(0, get_editor_theme_icon(*icon));
		}
		item->set_meta("id", option.temp_idx);
	}
}
