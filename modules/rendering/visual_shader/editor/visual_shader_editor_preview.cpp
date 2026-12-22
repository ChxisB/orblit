/**************************************************************************/
/*  visual_shader_editor_preview.cpp                                      */

#include "visual_shader_editor_plugin.h"

#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/code_edit.h"
#include "systems/rendering/rendering_system.h"
#include "systems/rendering/shader_preprocessor.h"
#include "systems/rendering/shader_types.h"

namespace {
ShaderLanguage::DataType global_uniform_datatype(const StringName &in_variable) {
	const auto parameter_type = RS::get_singleton()->global_shader_parameter_get_type(in_variable);
	return ShaderLanguage::DataType(RS::global_shader_uniform_type_get_shader_datatype(parameter_type));
}

void fill_compile_info(ShaderLanguage::ShaderCompileInfo &out_info, Shader::Mode in_mode) {
	const RenderingSystemEnums::ShaderMode mode = RenderingSystemEnums::ShaderMode(in_mode);
	const ShaderTypes *types = ShaderTypes::get_singleton();
	out_info.functions = types->get_functions(mode);
	out_info.render_modes = types->get_modes(mode);
	out_info.stencil_modes = types->get_stencil_modes(mode);
	out_info.shader_types = types->get_types();
	out_info.global_shader_uniform_type_func = global_uniform_datatype;
}

// Both error kinds paint the offending line and fill the same label.
struct PreviewError {
	int line = 0;
	String text;
};

PreviewError describe_compile_error(ShaderLanguage &in_compiler) {
	PreviewError found;
	const Vector<ShaderLanguage::FilePosition> includes = in_compiler.get_include_positions();
	if (includes.size() > 1) {
		const ShaderLanguage::FilePosition &innermost = includes[includes.size() - 1];
		found.line = includes[0].line;
		found.text = "error(" + itos(found.line) + ") in include " + innermost.file + ":" + itos(innermost.line) + ": " + in_compiler.get_error_text();
	} else {
		found.line = in_compiler.get_error_line();
		found.text = "error(" + itos(found.line) + "): " + in_compiler.get_error_text();
	}
	return found;
}
} //namespace

void VisualShaderEditor::_show_preview_text() {
	code_preview_showed = !code_preview_showed;
	if (!code_preview_showed) {
		code_preview_window->hide();
		return;
	}

	// The first opening picks a size and centers the window. Later openings keep where the user left it.
	if (code_preview_first) {
		code_preview_first = false;
		code_preview_window->set_size(Size2(400 * EDSCALE, 600 * EDSCALE));
		code_preview_window->popup_centered();
	} else {
		code_preview_window->popup();
	}

	// Edits made while the window was closed were skipped, so the code is generated now.
	if (pending_update_preview) {
		pending_update_preview = false;
		_update_preview();
	}
}

void VisualShaderEditor::_preview_close_requested() {
	// The window closes itself. The toolbar button and the flag follow it.
	code_preview_showed = false;
	code_preview_button->set_pressed(false);
}

void VisualShaderEditor::_update_preview() {
	if (!code_preview_showed) {
		// Nobody looks at the code, so the work waits until the window opens.
		pending_update_preview = true;
		return;
	}

	const String code = visual_shader->get_code();
	preview_text->set_text(code);
	for (int line = 0; line < preview_text->get_line_count(); line++) {
		preview_text->set_line_background_color(line, Color(0, 0, 0, 0));
	}

	const Color mark_color = GET_EDITOR_SETTING("text_editor/theme/highlighting/mark_color");

	String expanded_code;
	String preprocess_message;
	List<ShaderPreprocessor::FilePosition> preprocess_positions;
	ShaderPreprocessor preprocessor;
	if (preprocessor.preprocess_for_editor(code, visual_shader->get_path(), expanded_code, &preprocess_message, &preprocess_positions) != OK) {
		if (preprocess_positions.is_empty()) {
			return;
		}

		const ShaderPreprocessor::FilePosition &first = preprocess_positions.front()->get();
		preview_text->set_line_background_color(first.line - 1, mark_color);
		error_panel->show();
		error_label->set_text("error(" + first.file + ":" + itos(first.line) + "): " + preprocess_message);
		shader_error = true;
		return;
	}

	ShaderLanguage::ShaderCompileInfo info;
	fill_compile_info(info, visual_shader->get_mode());
	ShaderLanguage compiler;
	if (compiler.compile(expanded_code, info) == OK) {
		error_panel->hide();
		shader_error = false;
		return;
	}

	const PreviewError failure = describe_compile_error(compiler);
	preview_text->set_line_background_color(failure.line - 1, mark_color);
	error_panel->show();
	error_label->set_text(failure.text);
	shader_error = true;
}

void VisualShaderEditor::_update_next_previews(int in_node_id) {
	const VisualShader::Type type = get_current_shader_type();

	LocalVector<int> downstream;
	_get_next_nodes_recursively(type, in_node_id, downstream);
	for (const int node_id : downstream) {
		if (graph_plugin->is_preview_visible(node_id)) {
			graph_plugin->update_node_deferred(type, node_id);
		}
	}
}

void VisualShaderEditor::_get_next_nodes_recursively(VisualShader::Type in_type_arg, int in_node_id, LocalVector<int> &out_nodes) const {
	for (const int next_id : edited_shader_graph->get_next_connected_node_ids(in_node_id)) {
		out_nodes.push_back(next_id);
		_get_next_nodes_recursively(in_type_arg, next_id, out_nodes);
	}
}

void VisualShaderEditor::_visibility_changed() {
	if (is_visible() || !code_preview_window->is_visible()) {
		return;
	}
	// A floating window must not stay open when its editor tab is hidden.
	code_preview_window->hide();
	code_preview_button->set_pressed(false);
	code_preview_showed = false;
}

void VisualShaderEditor::_show_shader_preview() {
	shader_preview_showed = !shader_preview_showed;
	shader_preview_vbox->set_visible(shader_preview_showed);
	// A hidden pane keeps no parameter selected.
	if (!shader_preview_showed) {
		_param_unselected();
	}
}
