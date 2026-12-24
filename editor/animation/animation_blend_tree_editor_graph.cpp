/**************************************************************************/
/*  animation_blend_tree_editor_graph.cpp                                 */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_blend_tree_editor_plugin.h"
#include "editor/inspector/editor_properties.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/window.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/progress_bar.h"
#include "scene/ui/separator.h"

namespace {

void _pad_blend_graph_node(GraphNode *in_node) {
	Ref<StyleBox> panel = in_node->get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("GraphNode"))->duplicate();
	if (panel.is_valid()) {
		panel->set_content_margin(SIDE_TOP, 12 * EDSCALE);
		panel->set_content_margin(SIDE_BOTTOM, 12 * EDSCALE);
		in_node->add_theme_style_override(SCENE_NAME(panel), panel);
	}
	in_node->add_theme_constant_override(CACHED_NAME("separation"), 4 * EDSCALE);
}

} // namespace

void AnimationNodeBlendTreeEditor::update_graph() {
	if (updating || blend_tree.is_null() || graph_update_queued) {
		return;
	}
	graph_update_queued = true;
	member_callable(this, &AnimationNodeBlendTreeEditor::update_graph_immediately).call_deferred();
}

void AnimationNodeBlendTreeEditor::update_graph_immediately() {
	if (!updating && blend_tree.is_valid()) {
		AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
		if (tree) {
			_rebuild_graph(tree);
		}
	}
	graph_update_queued = false;
}

void AnimationNodeBlendTreeEditor::_rebuild_graph(AnimationTree *in_tree) {
	visible_properties.clear();
	const LocalVector<StringName> selected = _get_selected_node_names();

	graph->set_scroll_offset(blend_tree->get_graph_offset() * EDSCALE);
	graph->clear_connections();
	for (GraphNode *node : _get_graph_nodes()) {
		heap_delete(node);
	}
	animations.clear();

	for (const StringName &id : blend_tree->get_node_list()) {
		GraphNode *node = heap_new(GraphNode);
		graph->add_child(node);
		node->set_draggable(!read_only);

		const Ref<AnimationNode> agnode = blend_tree->get_node(id);
		CONTINUE_IF(agnode.is_null());
		_fill_graph_node(node, id, agnode, in_tree);
	}

	_connect_graph_nodes();
	_apply_graph_settings();

	for (const StringName &name : selected) {
		for (GraphNode *node : _get_graph_nodes()) {
			if (node->get_name() == name) {
				node->set_selected(true);
				break;
			}
		}
	}
}

// The order of the children sets the slot numbers, so rows come first.
void AnimationNodeBlendTreeEditor::_fill_graph_node(GraphNode *in_node, const StringName &in_id, const Ref<AnimationNode> &in_anode, AnimationTree *in_tree) {
	in_node->set_position_offset(blend_tree->get_node_position(in_id) * EDSCALE);
	in_node->set_title(in_anode->get_caption());
	in_node->set_name(in_id);
	in_node->set_meta(animation_node_name_meta, in_id);

	const bool is_output = in_id == SCENE_NAME(output);
	if (!is_output) {
		_add_name_row(in_node, in_id, in_anode);
	}
	_add_input_rows(in_node, in_anode, is_output ? 0 : 1);
	_add_parameter_editors(in_node, in_id, in_anode, in_tree);
	in_node->connect(CACHED_NAME("dragged"), member_callable(this, &AnimationNodeBlendTreeEditor::_node_dragged).bind(in_id));

	if (AnimationTreeEditor::get_singleton()->can_edit(in_anode)) {
		Button *open = _add_node_button(in_node, TTR("Open"), CACHED_NAME("Edit"), member_callable(this, &AnimationNodeBlendTreeEditor::_open_in_editor).bind(in_id));
		open->set_tooltip_text(TTR("Open in editor."));
	}
	if (in_anode->has_filter()) {
		const String text = read_only ? TTR("Inspect Filters") : TTR("Edit Filters");
		_add_node_button(in_node, text, CACHED_NAME("AnimationFilter"), member_callable(this, &AnimationNodeBlendTreeEditor::_inspect_filters).bind(in_id));
	}
	const Ref<AnimationNodeAnimation> player = in_anode;
	if (player.is_valid()) {
		_add_animation_picker(in_node, in_id, player, in_tree);
	}
	_pad_blend_graph_node(in_node);
}

void AnimationNodeBlendTreeEditor::_add_name_row(GraphNode *in_node, const StringName &in_id, const Ref<AnimationNode> &in_anode) {
	LineEdit *name = heap_new(LineEdit);
	name->set_text(in_id);
	name->set_editable(!read_only);
	name->set_expand_to_text_length_enabled(true);
	name->set_custom_minimum_size(Vector2(100, 0) * EDSCALE);
	in_node->add_child(name);
	in_node->set_slot(0, false, 0, Color(), true, read_only ? -1 : 0, get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label")));
	name->connect(SCENE_NAME(text_submitted), member_callable(this, &AnimationNodeBlendTreeEditor::_node_renamed).bind(in_id), CONNECT_DEFERRED);
	name->connect(SCENE_NAME(focus_exited), member_callable(this, &AnimationNodeBlendTreeEditor::_node_renamed_focus_out).bind(in_id), CONNECT_DEFERRED);
	name->connect(SCENE_NAME(text_changed), member_callable(this, &AnimationNodeBlendTreeEditor::_node_rename_lineedit_changed), CONNECT_DEFERRED);
	in_anode->set_deletable(true);

	if (read_only) {
		return;
	}
	Button *remove = heap_new(Button);
	remove->set_flat(true);
	remove->set_focus_mode(FOCUS_ACCESSIBILITY);
	remove->set_button_icon(get_editor_theme_icon(CACHED_NAME("Close")));
	remove->set_accessibility_name(TTRC("Delete"));
	remove->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendTreeEditor::_delete_node_request).bind(in_id), CONNECT_DEFERRED);
	in_node->get_titlebar_hbox()->add_child(remove);
}

void AnimationNodeBlendTreeEditor::_add_input_rows(GraphNode *in_node, const Ref<AnimationNode> &in_anode, int in_first_slot) {
	for (int i = 0; i < in_anode->get_input_count(); i++) {
		Label *input = heap_new(Label);
		in_node->add_child(input);
		input->set_text(in_anode->get_input_name(i));
		in_node->set_slot(in_first_slot + i, true, read_only ? -1 : 0, get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label")), false, 0, Color());
	}
}

void AnimationNodeBlendTreeEditor::_add_parameter_editors(GraphNode *in_node, const StringName &in_id, const Ref<AnimationNode> &in_anode, AnimationTree *in_tree) {
	LocalVector<PropertyInfo> parameters;
	in_anode->get_parameter_list(&parameters);
	for (const PropertyInfo &info : parameters) {
		if (info.usage & PROPERTY_USAGE_EDITOR) {
			const String path = AnimationTreeEditor::get_singleton()->get_base_path() + String(in_id) + "/" + info.name;
			_add_parameter_editor(in_node, in_tree, info, path);
		}
	}
}

void AnimationNodeBlendTreeEditor::_add_parameter_editor(GraphNode *in_node, AnimationTree *in_tree, const PropertyInfo &in_info, const String &in_path) {
	EditorProperty *editor = EditorInspector::instantiate_property_editor(in_tree, in_info.type, in_path, in_info.hint, in_info.hint_string, in_info.usage);
	if (!editor) {
		return;
	}
	editor->set_read_only(read_only || (in_info.usage & PROPERTY_USAGE_READ_ONLY));
	editor->set_object_and_property(in_tree, in_path);

	const Vector<String> parts = in_info.name.split("/");
	float name_ratio = 0.0f;
	if (parts.size() >= 2 && parts[0] == "conditions") {
		editor->set_draw_label(true);
		editor->set_label(parts[1]);
		name_ratio = 0.9;
	}
	editor->set_name_split_ratio(name_ratio);
	editor->update_property();
	editor->connect(CACHED_NAME("property_changed"), member_callable(this, &AnimationNodeBlendTreeEditor::_property_changed));

	if (in_info.hint == PROPERTY_HINT_RESOURCE_TYPE) {
		// A resource editor needs room to show its contents. Folding it again
		// does not resize the node by itself.
		editor->set_custom_minimum_size(Vector2(180, 0) * EDSCALE);
		editor->connect(SCENE_NAME(resized), Callable(in_node, "reset_size"));
	}
	in_node->add_child(editor);
	visible_properties.push_back(editor);
}

Button *AnimationNodeBlendTreeEditor::_add_node_button(GraphNode *in_node, const String &in_text, const StringName &in_icon, const Callable &in_pressed) {
	in_node->add_child(heap_new(HSeparator));
	Button *button = heap_new(Button);
	button->set_text(in_text);
	button->set_button_icon(get_editor_theme_icon(in_icon));
	button->set_h_size_flags(SIZE_SHRINK_CENTER);
	button->connect(SCENE_NAME(pressed), in_pressed, CONNECT_DEFERRED);
	in_node->add_child(button);
	return button;
}

void AnimationNodeBlendTreeEditor::_add_animation_picker(GraphNode *in_node, const StringName &in_id, const Ref<AnimationNodeAnimation> &in_anim, AnimationTree *in_tree) {
	MenuButton *picker = heap_new(MenuButton);
	picker->set_text(in_anim->get_animation());
	picker->set_button_icon(get_editor_theme_icon(CACHED_NAME("Animation")));
	picker->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	picker->set_disabled(read_only);
	in_node->add_child(heap_new(HSeparator));
	in_node->add_child(picker);

	Array names;
	for (const StringName &animation : in_tree->get_sorted_animation_list()) {
		picker->get_popup()->add_item(animation);
		names.push_back(animation);
	}
	picker->get_popup()->connect(CACHED_NAME("index_pressed"), member_callable(this, &AnimationNodeBlendTreeEditor::_anim_selected).bind(names, in_id), CONNECT_DEFERRED);

	ProgressBar *progress = heap_new(ProgressBar);
	progress->set_show_percentage(false);
	progress->set_custom_minimum_size(Vector2(0, 14) * EDSCALE);
	in_node->add_child(progress);
	animations[in_id] = progress;
}

void AnimationNodeBlendTreeEditor::_connect_graph_nodes() {
	LocalVector<AnimationNodeBlendTree::NodeConnection> connections;
	blend_tree->get_node_connections(&connections);
	for (const AnimationNodeBlendTree::NodeConnection &wire : connections) {
		graph->connect_node(wire.output_node, 0, wire.input_node, wire.input_index);
	}
}

LocalVector<GraphNode *> AnimationNodeBlendTreeEditor::_get_graph_nodes() const {
	LocalVector<GraphNode *> nodes;
	for (int i = 0; i < graph->get_child_count(); i++) {
		if (GraphNode *node = Object::cast_to<GraphNode>(graph->get_child(i))) {
			nodes.push_back(node);
		}
	}
	return nodes;
}

LocalVector<StringName> AnimationNodeBlendTreeEditor::_get_selected_node_names() const {
	LocalVector<StringName> names;
	for (GraphNode *node : _get_graph_nodes()) {
		if (node->is_selected()) {
			names.push_back(node->get_name());
		}
	}
	return names;
}

void AnimationNodeBlendTreeEditor::pan_to_node(const StringName &in_node_name, int in_input_index) {
	GraphNode *target_node = nullptr;
	for (GraphNode *node : _get_graph_nodes()) {
		if (node->has_meta(animation_node_name_meta) && node->get_meta(animation_node_name_meta).operator StringName() == in_node_name) {
			target_node = node;
			break;
		}
	}
	RETURN_IF_NULL(target_node);

	// Center on the input port, or on the middle of the node.
	const Vector2 offset = in_input_index == -1 ? target_node->get_size() * 0.5f : target_node->get_input_port_position(in_input_index);
	const Vector2 target = (target_node->get_position_offset() + offset) * graph->get_zoom() - graph->get_size() * 0.5f;

	if (pan_to_tween.is_valid()) {
		pan_to_tween->kill();
	}
	pan_to_tween = Ref<Tween>(graph->create_tween());

	const bool already_there = graph->get_scroll_offset().distance_to(target) < 10.0f;
	if (!already_there) {
		pan_to_tween->set_trans(Tween::TRANS_CUBIC)->set_ease(Tween::EASE_OUT)->tween_method(member_callable(graph, &GraphEdit::set_scroll_offset), graph->get_scroll_offset(), target, 0.25);
	}

	// Flash the node once the view arrives.
	const EntityPath modulate("modulate");
	pan_to_tween->tween_property(target_node, modulate, Color(1, 1, 1, 1) * 10, 0.05);
	pan_to_tween->set_trans(Tween::TRANS_LINEAR)->set_ease(Tween::EASE_OUT)->tween_property(target_node, modulate, Color(1, 1, 1, 1), 0.3);
}
