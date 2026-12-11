/**************************************************************************/
/*  visual_shader_editor_varyings.cpp                                     */

#include "../vs_nodes/visual_shader_nodes.h"
#include "visual_shader_editor_dialogs.h"
#include "visual_shader_editor_plugin.h"
#include "visual_shader_editor_undo.h"

#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tree.h"
#include "systems/display/display_system.h"

using VisualShaderEditorUndo::GraphTarget;

namespace {

// A varying that goes from fragment to light has no meaning in the vertex stage, so the scan starts one type later.
int first_type_that_sees(VisualShader::VaryingMode in_mode) {
	return in_mode == VisualShader::VARYING_MODE_FRAG_TO_LIGHT ? 1 : 0;
}

StringName icon_for_varying_type(VisualShader::VaryingType in_type) {
	switch (in_type) {
		case VisualShader::VARYING_TYPE_FLOAT:
			return CACHED_NAME("float");
		case VisualShader::VARYING_TYPE_INT:
			return CACHED_NAME("int");
		case VisualShader::VARYING_TYPE_UINT:
			return CACHED_NAME("uint");
		case VisualShader::VARYING_TYPE_VECTOR_2D:
			return CACHED_NAME("Vector2");
		case VisualShader::VARYING_TYPE_VECTOR_3D:
			return CACHED_NAME("Vector3");
		case VisualShader::VARYING_TYPE_VECTOR_4D:
			return CACHED_NAME("Vector4");
		case VisualShader::VARYING_TYPE_BOOLEAN:
			return CACHED_NAME("bool");
		case VisualShader::VARYING_TYPE_TRANSFORM:
			return CACHED_NAME("Transform3D");
		default:
			return StringName();
	}
}

// A removed varying leaves its users behind. They are reset to "[None]" and their links to ports that no longer exist are cut.
void queue_varying_node_reset(const GraphTarget &in_target, VisualShader *in_shader, const String &in_name) {
	for (const int node_id : in_shader->get_node_list(in_target.type)) {
		const Ref<VisualShaderNodeVarying> user = in_shader->get_node(in_target.type, node_id);
		if (user.is_null()) {
			continue;
		}
		const String user_name = user->get_varying_name();
		if (user_name == in_name) {
			in_target.history->add_do_method(user.ptr(), "set_varying_name", "[None]");
			in_target.history->add_undo_method(user.ptr(), "set_varying_name", user_name);
			in_target.history->add_do_method(user.ptr(), "set_varying_type", VisualShader::VARYING_TYPE_FLOAT);
			in_target.history->add_undo_method(user.ptr(), "set_varying_type", user->get_varying_type());
		}
		in_target.refresh_view(node_id);
	}
}

void queue_varying_link_cleanup(const GraphTarget &in_target, VisualShader *in_shader) {
	List<ShaderGraph::Connection> links;
	in_shader->get_node_connections(in_target.type, &links);

	for (const ShaderGraph::Connection &link : links) {
		// Port 0 of a getter or setter is the value. Further ports belong to the varying itself.
		const bool from_getter = Object::cast_to<VisualShaderNodeVaryingGetter>(in_shader->get_node(in_target.type, link.from_node).ptr()) && link.from_port > 0;
		if (from_getter) {
			in_target.unlink(link, "connect_nodes");
		}
		const bool to_setter = Object::cast_to<VisualShaderNodeVaryingSetter>(in_shader->get_node(in_target.type, link.to_node).ptr()) && link.to_port > 0;
		if (to_setter) {
			in_target.unlink(link, "connect_nodes");
		}
	}
}

} // namespace

void VisualShaderEditor::_add_varying(const String &in_name_arg, VisualShader::VaryingMode in_mode, VisualShader::VaryingType in_type_arg) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(vformat(TTR("Add Varying to Visual Shader: %s"), in_name_arg));

	history->add_do_method(visual_shader.ptr(), "add_varying", in_name_arg, in_mode, in_type_arg);
	history->add_undo_method(visual_shader.ptr(), "remove_varying", in_name_arg);
	history->add_do_method(this, "_update_varyings");
	history->add_undo_method(this, "_update_varyings");

	// Getters and setters that already exist have to show the new varying in their list.
	for (int t = first_type_that_sees(in_mode); t <= VisualShader::TYPE_LIGHT; t++) {
		const VisualShader::Type type = VisualShader::Type(t);
		const GraphTarget target{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), type };
		for (const int node_id : edited_shader_graph->get_node_ids()) {
			if (Object::cast_to<VisualShaderNodeVarying>(visual_shader->get_node(type, node_id).ptr())) {
				target.refresh_view(node_id);
			}
		}
	}

	history->add_do_method(this, "_update_varying_tree");
	history->add_undo_method(this, "_update_varying_tree");
	history->commit_action();
}

void VisualShaderEditor::_remove_varying(const String &in_name_arg) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	_vs_create_action(vformat(TTR("Remove Varying from Visual Shader: %s"), in_name_arg));

	const VisualShader::VaryingMode removed_mode = visual_shader->get_varying_mode(in_name_arg);
	history->add_do_method(visual_shader.ptr(), "remove_varying", in_name_arg);
	history->add_undo_method(visual_shader.ptr(), "add_varying", in_name_arg, removed_mode, visual_shader->get_varying_type(in_name_arg));
	history->add_do_method(this, "_update_varyings");
	history->add_undo_method(this, "_update_varyings");

	for (int t = first_type_that_sees(removed_mode); t <= VisualShader::TYPE_LIGHT; t++) {
		const GraphTarget target{ history, edited_shader_graph.ptr(), graph_plugin.ptr(), VisualShader::Type(t) };
		queue_varying_node_reset(target, visual_shader.ptr(), in_name_arg);
		queue_varying_link_cleanup(target, visual_shader.ptr());
	}

	history->add_do_method(this, "_update_varying_tree");
	history->add_undo_method(this, "_update_varying_tree");
	history->commit_action();
}

void VisualShaderEditor::_update_varyings() {
	const RID shader_rid = visual_shader->get_rid();
	VisualShaderNodeVarying::clear_varyings(shader_rid);

	for (int i = 0; i < visual_shader->get_varyings_count(); i++) {
		const VisualShader::Varying *entry = visual_shader->get_varying_by_index(i);
		if (entry != nullptr) {
			VisualShaderNodeVarying::add_varying(shader_rid, entry->name, entry->mode, entry->type);
		}
	}
}

void VisualShaderEditor::_update_varying_tree() {
	varyings->clear();
	TreeItem *root = varyings->create_item();

	const int count = visual_shader->get_varyings_count();
	for (int i = 0; i < count; i++) {
		const VisualShader::Varying *entry = visual_shader->get_varying_by_index(i);
		if (!entry) {
			continue;
		}

		TreeItem *row = varyings->create_item(root);
		row->set_text(0, entry->name);
		if (i == 0) {
			row->select(0);
		}
		const StringName icon_name = icon_for_varying_type(entry->type);
		if (icon_name != StringName()) {
			row->set_icon(0, EditorNode::get_singleton()->get_editor_theme()->get_icon(icon_name, EditorStringName(EditorIcons)));
		}
	}

	varying_button->get_popup()->set_item_disabled(int(VaryingMenuOptions::REMOVE), count == 0);
}

void VisualShaderEditor::_varying_create() {
	_add_varying(varying_name->get_text(), (VisualShader::VaryingMode)varying_mode->get_selected(), (VisualShader::VaryingType)varying_type->get_selected());
	add_varying_dialog->hide();
}

void VisualShaderEditor::_varying_validate() {
	const String typed_name = varying_name->get_text();

	Vector<String> problems;
	if (!typed_name.is_valid_ascii_identifier()) {
		problems.push_back(TTR("Invalid name for varying."));
	} else if (visual_shader->has_varying(typed_name)) {
		problems.push_back(TTR("Varying with that name already exists."));
	}
	if (varying_type->get_selected() == VisualShader::VARYING_TYPE_BOOLEAN && varying_mode->get_selected() == VisualShader::VaryingMode::VARYING_MODE_VERTEX_TO_FRAG_LIGHT) {
		problems.push_back(vformat(TTR("Boolean type cannot be used with `%s` varying mode."), U"Vertex → [Fragment, Light]"));
	}

	const bool has_problem = !problems.is_empty();
	varying_error_label->set_visible(has_problem);
	varying_error_label->set_text(String("\n").join(problems));
	add_varying_dialog->get_ok_button()->set_disabled(has_problem);
	add_varying_dialog->reset_size();
}

void VisualShaderEditor::_varying_type_changed(int in_index) {
	_varying_validate();
}

void VisualShaderEditor::_varying_mode_changed(int in_index) {
	_varying_validate();
}

void VisualShaderEditor::_varying_name_changed(const String &in_name_arg) {
	_varying_validate();
}

void VisualShaderEditor::_varying_deleted() {
	const TreeItem *chosen = varyings->get_selected();
	if (chosen == nullptr) {
		return;
	}
	_remove_varying(chosen->get_text(0));
	remove_varying_dialog->hide();
}

void VisualShaderEditor::_varying_selected() {
	add_varying_dialog->get_ok_button()->set_disabled(false);
}

void VisualShaderEditor::_varying_unselected() {
	add_varying_dialog->get_ok_button()->set_disabled(true);
}

void VisualShaderEditor::_varying_menu_id_pressed(int in_idx_arg) {
	const VaryingMenuOptions choice = VaryingMenuOptions(in_idx_arg);
	if (choice == VaryingMenuOptions::ADD) {
		_show_add_varying_dialog();
	} else if (choice == VaryingMenuOptions::REMOVE) {
		_show_remove_varying_dialog();
	}
}

void VisualShaderEditor::_show_add_varying_dialog() {
	_varying_name_changed(varying_name->get_text());

	add_varying_dialog->set_position(graph->get_screen_position() + varying_button->get_position() + Point2(5 * EDSCALE, 65 * EDSCALE));
	add_varying_dialog->popup();
	varying_name->grab_focus();

	DisplaySystem *display = DisplaySystem::get_singleton();
	VisualShaderEditorDialogs::keep_inside(add_varying_dialog, Rect2(display->window_get_position(), display->window_get_size()));
}

void VisualShaderEditor::_show_remove_varying_dialog() {
	remove_varying_dialog->set_position(graph->get_screen_position() + varying_button->get_position() + Point2(5 * EDSCALE, 65 * EDSCALE));
	remove_varying_dialog->popup();
	varyings->grab_focus();

	DisplaySystem *display = DisplaySystem::get_singleton();
	VisualShaderEditorDialogs::keep_inside(remove_varying_dialog, Rect2(display->window_get_position(), display->window_get_size()));
}
