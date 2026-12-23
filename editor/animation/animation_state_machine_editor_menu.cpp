/**************************************************************************/
/*  animation_state_machine_editor_menu.cpp                               */

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/animation/animation_state_machine_editor.h"
#include "editor/editor_node.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/stage/viewport.h"
#include "scene/ui/popup_menu.h"

void AnimationNodeStateMachineEditor::_open_menu(const Vector2 &in_position) {
	AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	if (!tree) {
		return;
	}

	popups.add->clear(false);
	popups.animations->clear();
	animations_to_add.clear();
	_fill_animation_entries(tree);
	_fill_class_entries();

	// Only an animation node on the clipboard can be pasted into the machine.
	const Ref<AnimationNode> clipboard = EditorSettings::get_singleton()->get_resource_clipboard();
	if (clipboard.is_valid()) {
		popups.add->add_separator();
		popups.add->add_item(TTR("Paste"), MENU_PASTE);
	}
	popups.add->add_separator();
	popups.add->add_item(TTR("Load..."), MENU_LOAD_FILE);

	popups.add->set_position(canvas.area->get_screen_transform().xform(in_position));
	popups.add->popup();
	add_node_pos = in_position / EDSCALE + state_machine->get_graph_offset();
}

void AnimationNodeStateMachineEditor::_fill_animation_entries(AnimationTree *in_tree) {
	const LocalVector<StringName> names = in_tree->get_sorted_animation_list();
	popups.add->add_submenu_entity_item(TTR("Add Animation"), popups.animations);
	if (names.is_empty()) {
		popups.add->set_item_disabled(-1, true);
		return;
	}
	for (const StringName &name : names) {
		popups.animations->add_icon_item(theme_cache.icon_animation, name);
		animations_to_add.push_back(name);
	}
}

void AnimationNodeStateMachineEditor::_fill_class_entries() {
	LocalVector<StringName> classes;
	ClassRegistry::get_inheriters_from_class("AnimationRootNode", classes);
	classes.sort_custom<StringName::AlphCompare>();

	for (const StringName &class_name : classes) {
		const String label = String(class_name).replace_first("AnimationNode", "");
		// Animations have their own submenu and the boundary states cannot be added.
		if (label == "Animation" || label == "StartState" || label == "EndState") {
			continue;
		}
		const int id = popups.add->get_item_count();
		popups.add->add_item(vformat(TTR("Add %s"), label), id);
		popups.add->set_item_metadata(id, class_name);
	}
}

void AnimationNodeStateMachineEditor::_show_load_dialog() {
	popups.open_file->clear_filters();
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type("AnimationRootNode", &extensions);
	for (const String &extension : extensions) {
		popups.open_file->add_filter("*." + extension);
	}
	popups.open_file->popup_file_dialog();
}

void AnimationNodeStateMachineEditor::_add_menu_type(int in_index) {
	Ref<AnimationRootNode> node;
	String base_name;

	switch (in_index) {
		case MENU_LOAD_FILE: {
			_show_load_dialog();
			return;
		}
		case MENU_LOAD_FILE_CONFIRM: {
			node = file_loaded;
			file_loaded.unref();
		} break;
		case MENU_PASTE: {
			node = EditorSettings::get_singleton()->get_resource_clipboard();
		} break;
		default: {
			const String type = popups.add->get_item_metadata(in_index);
			Object *created = ClassRegistry::instantiate(type);
			RETURN_IF_NULL(created);
			AnimationNode *created_node = Object::cast_to<AnimationNode>(created);
			RETURN_IF_NULL(created_node);
			node = Ref<AnimationNode>(created_node);
			base_name = type.replace_first("AnimationNode", "");
		} break;
	}

	if (node.is_valid() && base_name.is_empty()) {
		base_name = node->get_class().replace_first("AnimationNode", "");
	}
	if (node.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("This type of node can't be used. Only root nodes are allowed."));
		return;
	}

	const String name = StateMachineRules::unused_name(base_name, [this](const String &in_taken) { return state_machine->has_node(in_taken); });
	_add_node_with_transition(name, node);
}

void AnimationNodeStateMachineEditor::_add_animation_type(int in_index) {
	Ref<AnimationNodeAnimation> animation_node;
	animation_node.instantiate();
	animation_node->set_animation(animations_to_add[in_index]);

	const String base_name = String(animations_to_add[in_index]).validate_node_name();
	const String name = StateMachineRules::unused_name(base_name, [this](const String &in_taken) { return state_machine->has_node(in_taken); });
	_add_node_with_transition(name, animation_node);
}

void AnimationNodeStateMachineEditor::_connect_to(int in_index) {
	link.to_node = nodes_to_connect[in_index];
	_add_transition();
}

void AnimationNodeStateMachineEditor::_file_opened(const String &in_file) {
	file_loaded = ResourceLoader::load(in_file);
	if (file_loaded.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("This type of node can't be used. Only animation nodes are allowed."));
		return;
	}
	_add_menu_type(MENU_LOAD_FILE_CONFIRM);
}

void AnimationNodeStateMachineEditor::_stop_connecting() {
	link.active = false;
	canvas.area->queue_redraw();
}
