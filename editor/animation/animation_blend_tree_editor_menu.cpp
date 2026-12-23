/**************************************************************************/
/*  animation_blend_tree_editor_menu.cpp                                  */

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/animation/animation_blend_tree_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/menu_button.h"

void AnimationNodeBlendTreeEditor::_update_options_menu(bool in_has_input_ports) {
	PopupMenu *menu = add_node->get_popup();
	menu->clear();
	menu->reset_size();
	// Dragging a wire out offers only nodes that have somewhere to plug it in.
	for (int i = 0; i < add_options.size(); i++) {
		if (!in_has_input_ports || add_options[i].input_port_count > 0) {
			menu->add_item(add_options[i].name, i);
		}
	}

	const Ref<AnimationNode> clipboard = EditorSettings::get_singleton()->get_resource_clipboard();
	if (clipboard.is_valid()) {
		menu->add_separator();
		menu->add_item(TTR("Paste"), MENU_PASTE);
	}
	menu->add_separator();
	menu->add_item(TTR("Load..."), MENU_LOAD_FILE);
	use_position_from_popup_menu = false;
}

void AnimationNodeBlendTreeEditor::_popup(bool in_has_input_ports, const Vector2 &in_node_position) {
	_update_options_menu(in_has_input_ports);
	use_position_from_popup_menu = true;
	position_from_popup_menu = in_node_position;

	PopupMenu *menu = add_node->get_popup();
	menu->set_position(graph->get_screen_position() + graph->get_local_mouse_position());
	menu->reset_size();
	menu->popup();
}

void AnimationNodeBlendTreeEditor::_popup_request(const Vector2 &in_position) {
	if (!read_only) {
		_popup(false, in_position);
	}
}

void AnimationNodeBlendTreeEditor::_connection_to_empty(const String &in_from, int in_from_slot, const Vector2 &in_release_position) {
	if (read_only || blend_tree->get_node(in_from).is_null()) {
		return;
	}
	from_node = in_from;
	_popup(true, in_release_position);
}

void AnimationNodeBlendTreeEditor::_connection_from_empty(const String &in_to, int in_to_slot, const Vector2 &in_release_position) {
	if (read_only || blend_tree->get_node(in_to).is_null()) {
		return;
	}
	to_node = in_to;
	to_slot = in_to_slot;
	_popup(false, in_release_position);
}

void AnimationNodeBlendTreeEditor::_popup_hide() {
	to_node = "";
	to_slot = -1;
}

void AnimationNodeBlendTreeEditor::_popup_open_file() {
	open_file->clear_filters();
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type("AnimationNode", &extensions);
	for (const String &extension : extensions) {
		open_file->add_filter("*." + extension);
	}
	open_file->popup_file_dialog();
}

void AnimationNodeBlendTreeEditor::_file_opened(const String &in_file) {
	file_loaded = ResourceLoader::load(in_file);
	if (file_loaded.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("This type of node can't be used. Only animation nodes are allowed."));
		return;
	}
	_add_node(MENU_LOAD_FILE_CONFIRM);
}

void AnimationNodeBlendTreeEditor::_add_node(int in_idx_arg) {
	if (in_idx_arg == MENU_LOAD_FILE) {
		_popup_open_file();
		return;
	}

	Ref<AnimationNode> node;
	String base_name;
	_create_menu_node(in_idx_arg, node, base_name);
	if (node.is_valid()) {
		_insert_node(node, base_name);
	}
}

void AnimationNodeBlendTreeEditor::_create_menu_node(int in_idx_arg, Ref<AnimationNode> &r_node, String &r_base_name) {
	if (in_idx_arg == MENU_LOAD_FILE_CONFIRM) {
		r_node = file_loaded;
		file_loaded.unref();
		r_base_name = r_node->get_class();
		return;
	}
	if (in_idx_arg == MENU_PASTE) {
		const Ref<AnimationNode> anode = EditorSettings::get_singleton()->get_resource_clipboard();
		RETURN_IF(anode.is_null());
		r_node = anode;
		r_base_name = anode->get_class();
		return;
	}

	const bool builtin = !add_options[in_idx_arg].type.is_empty();
	if (!builtin) {
		RETURN_IF(add_options[in_idx_arg].script.is_null());
	}
	const StringName class_name = builtin ? StringName(add_options[in_idx_arg].type) : add_options[in_idx_arg].script->get_instance_base_type();
	AnimationNode *an = Object::cast_to<AnimationNode>(ClassRegistry::instantiate(class_name));
	RETURN_IF_NULL(an);

	r_node = Ref<AnimationNode>(an);
	if (!builtin) {
		r_node->set_script(add_options[in_idx_arg].script);
	}
	r_base_name = add_options[in_idx_arg].name;
}

void AnimationNodeBlendTreeEditor::_insert_node(const Ref<AnimationNode> &in_node, const String &in_base_name) {
	const Ref<AnimationNodeOutput> output = in_node;
	if (output.is_valid()) {
		EditorNode::get_singleton()->show_warning(TTR("Output node can't be added to the blend tree."));
		return;
	}
	if (!from_node.is_empty() && in_node->get_input_count() == 0) {
		from_node = "";
		return;
	}

	// Where the menu was opened, or the middle of the view.
	const Vector2 offset = use_position_from_popup_menu ? position_from_popup_menu : graph->get_size() * 0.5;
	const Point2 position = (graph->get_scroll_offset() + offset) / graph->get_zoom();
	const String name = BlendTreeRules::get_free_node_name(blend_tree, in_base_name);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add Node to BlendTree"));
	undo_redo->add_do_method(blend_tree.ptr(), "add_node", name, in_node, position / EDSCALE);
	undo_redo->add_undo_method(blend_tree.ptr(), "remove_node", name);

	if (!from_node.is_empty()) {
		undo_redo->add_do_method(blend_tree.ptr(), "connect_node", name, 0, from_node);
		from_node = "";
	}
	if (!to_node.is_empty() && to_slot != -1) {
		undo_redo->add_do_method(blend_tree.ptr(), "connect_node", to_node, to_slot, name);
		to_node = "";
		to_slot = -1;
	}
	_commit_with_redraw(undo_redo);
}
