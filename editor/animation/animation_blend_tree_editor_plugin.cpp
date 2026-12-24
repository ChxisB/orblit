/**************************************************************************/
/*  animation_blend_tree_editor_plugin.cpp                                */

#include "animation_blend_tree_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_properties.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/check_box.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/progress_bar.h"
#include "scene/ui/separator.h"
#include "scene/ui/view_panner.h"

namespace {

struct BlendBuiltinNode {
	const char *name;
	const char *type;
	int input_port_count;
};

// The add menu lists these in this order.
const BlendBuiltinNode blend_builtin_nodes[] = {
	{ "Animation", "AnimationNodeAnimation", 0 },
	{ "OneShot", "AnimationNodeOneShot", 2 },
	{ "Add2", "AnimationNodeAdd2", 2 },
	{ "Add3", "AnimationNodeAdd3", 3 },
	{ "Blend2", "AnimationNodeBlend2", 2 },
	{ "Blend3", "AnimationNodeBlend3", 3 },
	{ "Sub2", "AnimationNodeSub2", 2 },
	{ "TimeSeek", "AnimationNodeTimeSeek", 1 },
	{ "TimeScale", "AnimationNodeTimeScale", 1 },
	{ "Transition", "AnimationNodeTransition", 0 },
	{ "BlendTree", "AnimationNodeBlendTree", 0 },
	{ "BlendSpace1D", "AnimationNodeBlendSpace1D", 0 },
	{ "BlendSpace2D", "AnimationNodeBlendSpace2D", 0 },
	{ "StateMachine", "AnimationNodeStateMachine", 0 },
};

} // namespace

AnimationNodeBlendTreeEditor *AnimationNodeBlendTreeEditor::singleton = nullptr;

void AnimationNodeBlendTreeEditor::register_members() {
	ClassRegistry::bind_method("update_graph", &AnimationNodeBlendTreeEditor::update_graph);
	ClassRegistry::bind_method("_update_filters", &AnimationNodeBlendTreeEditor::_update_filters);
}

AnimationNodeBlendTreeEditor::AnimationNodeBlendTreeEditor() {
	singleton = this;
	_build_graph_widget();
	_build_add_menu();
	_build_filter_dialog();
	_build_file_dialog();

	animation_node_inspector_plugin.instantiate();
	EditorInspector::add_inspector_plugin(animation_node_inspector_plugin);
}

void AnimationNodeBlendTreeEditor::_build_graph_widget() {
	graph = heap_new(GraphEdit);
	add_child(graph);
	graph->add_valid_right_disconnect_type(0);
	graph->add_valid_left_disconnect_type(0);
	graph->set_v_size_flags(SIZE_EXPAND_FILL);
	graph->connect("connection_request", member_callable(this, &AnimationNodeBlendTreeEditor::_connection_request), CONNECT_DEFERRED);
	graph->connect("disconnection_request", member_callable(this, &AnimationNodeBlendTreeEditor::_disconnection_request), CONNECT_DEFERRED);
	graph->connect("node_selected", member_callable(this, &AnimationNodeBlendTreeEditor::_node_selected));
	graph->connect("node_deselected", member_callable(this, &AnimationNodeBlendTreeEditor::_node_deselected));
	graph->connect("scroll_offset_changed", member_callable(this, &AnimationNodeBlendTreeEditor::_scroll_changed));
	graph->connect("delete_nodes_request", member_callable(this, &AnimationNodeBlendTreeEditor::_delete_nodes_request));
	graph->connect("popup_request", member_callable(this, &AnimationNodeBlendTreeEditor::_popup_request));
	graph->connect("connection_to_empty", member_callable(this, &AnimationNodeBlendTreeEditor::_connection_to_empty));
	graph->connect("connection_from_empty", member_callable(this, &AnimationNodeBlendTreeEditor::_connection_from_empty));
	_apply_graph_settings();
}

void AnimationNodeBlendTreeEditor::_build_add_menu() {
	HBoxContainer *toolbar = graph->get_menu_hbox();
	VSeparator *separator = heap_new(VSeparator);
	toolbar->add_child(separator);
	toolbar->move_child(separator, 0);

	add_node = heap_new(MenuButton);
	toolbar->add_child(add_node);
	add_node->set_text(TTR("Add Node..."));
	toolbar->move_child(add_node, 0);
	add_node->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &AnimationNodeBlendTreeEditor::_add_node));
	add_node->get_popup()->connect("popup_hide", member_callable(this, &AnimationNodeBlendTreeEditor::_popup_hide), CONNECT_DEFERRED);
	add_node->connect("about_to_popup", member_callable(this, &AnimationNodeBlendTreeEditor::_update_options_menu).bind(false));

	for (const BlendBuiltinNode &builtin : blend_builtin_nodes) {
		add_options.push_back({ builtin.name, builtin.type, Ref<Script>(), builtin.input_port_count });
	}
	_update_options_menu();
}

void AnimationNodeBlendTreeEditor::_build_filter_dialog() {
	filter_dialog = heap_new(AcceptDialog);
	add_child(filter_dialog);
	filter_dialog->set_title(TTR("Edit Filtered Tracks:"));

	VBoxContainer *column = heap_new(VBoxContainer);
	filter_dialog->add_child(column);
	HBoxContainer *row = heap_new(HBoxContainer);
	column->add_child(row);

	filter_enabled = heap_new(CheckBox);
	filter_enabled->set_text(TTR("Enable Filtering"));
	filter_enabled->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendTreeEditor::_filter_toggled));
	row->add_child(filter_enabled);
	_add_filter_action(row, TTR("Fill Selected Children"), BlendTreeRules::FilterAction::FILL);
	_add_filter_action(row, TTR("Invert"), BlendTreeRules::FilterAction::INVERT);
	_add_filter_action(row, TTR("Clear"), BlendTreeRules::FilterAction::CLEAR);

	filters = heap_new(Tree);
	column->add_child(filters);
	filters->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	filters->set_v_size_flags(SIZE_EXPAND_FILL);
	filters->set_hide_root(true);
	filters->connect("item_edited", member_callable(this, &AnimationNodeBlendTreeEditor::_filter_edited));
}

void AnimationNodeBlendTreeEditor::_add_filter_action(HBoxContainer *in_row, const String &in_text, BlendTreeRules::FilterAction in_action) {
	Button *button = heap_new(Button);
	button->set_text(in_text);
	button->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendTreeEditor::_change_all_filters).bind(int(in_action)));
	in_row->add_child(button);
}

void AnimationNodeBlendTreeEditor::_build_file_dialog() {
	open_file = heap_new(EditorFileDialog);
	add_child(open_file);
	open_file->set_title(TTR("Open Animation Node"));
	open_file->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	open_file->connect("file_selected", member_callable(this, &AnimationNodeBlendTreeEditor::_file_opened));
}

Size2 AnimationNodeBlendTreeEditor::get_minimum_size() const {
	return Size2(10, 200);
}

bool AnimationNodeBlendTreeEditor::can_edit(const Ref<AnimationNode> &in_node_arg) {
	const Ref<AnimationNodeBlendTree> candidate = in_node_arg;
	return candidate.is_valid();
}

void AnimationNodeBlendTreeEditor::edit(const Ref<AnimationNode> &in_node_arg) {
	if (blend_tree.is_valid()) {
		blend_tree->disconnect("node_changed", member_callable(this, &AnimationNodeBlendTreeEditor::_node_changed));
	}

	blend_tree = in_node_arg;
	read_only = blend_tree.is_valid() && EditorNode::get_singleton()->is_resource_read_only(blend_tree);

	if (blend_tree.is_valid()) {
		blend_tree->connect("node_changed", member_callable(this, &AnimationNodeBlendTreeEditor::_node_changed));
		update_graph();
	} else {
		hide();
	}

	add_node->set_disabled(read_only);
	graph->set_show_arrange_button(!read_only);
}

void AnimationNodeBlendTreeEditor::add_custom_type(const String &in_name_arg, const Ref<Script> &in_script) {
	for (int i = 0; i < add_options.size(); i++) {
		RETURN_IF(add_options[i].script == in_script);
	}

	add_options.push_back({ in_name_arg, String(), in_script, 0 });
	_update_options_menu();
}

void AnimationNodeBlendTreeEditor::remove_custom_type(const Ref<Script> &in_script) {
	// The menu is rebuilt each time it opens, so a removal needs no refresh.
	for (int i = 0; i < add_options.size(); i++) {
		if (add_options[i].script == in_script) {
			add_options.remove_at(i);
			return;
		}
	}

	_update_options_menu();
}

void AnimationNodeBlendTreeEditor::_apply_graph_settings() {
	const float minimap_opacity = GET_EDITOR_SETTING("editors/visual_editors/minimap_opacity");
	graph->set_minimap_opacity(minimap_opacity);
	const float lines_curvature = GET_EDITOR_SETTING("editors/visual_editors/lines_curvature");
	graph->set_connection_lines_curvature(lines_curvature);
}

void AnimationNodeBlendTreeEditor::_update_editor_settings() {
	const ViewPanner::ControlScheme scheme = (ViewPanner::ControlScheme)GET_EDITOR_SETTING("editors/panning/sub_editors_panning_scheme").operator int();
	const bool simple_panning = GET_EDITOR_SETTING("editors/panning/simple_panning");
	graph->get_panner()->setup(scheme, ED_GET_SHORTCUT("canvas_item_editor/pan_view"), simple_panning);
	graph->set_warped_panning(GET_EDITOR_SETTING("editors/panning/warped_mouse_panning"));
}

void AnimationNodeBlendTreeEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			_update_editor_settings();
		} break;
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/panning")) {
				_update_editor_settings();
			}
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			if (is_visible_in_stage()) {
				update_graph();
			}
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			set_frame_enabled(is_visible_in_stage());
		} break;
		case NOTIFICATION_FRAME: {
			_update_live_values();
		} break;
	}
}

void AnimationNodeBlendTreeEditor::_update_live_values() {
	const AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	// The edited node may be gone, and a queued redraw leaves stale widgets.
	if (!tree || graph_update_queued) {
		return;
	}

	_update_connection_activity(tree);
	_update_progress_bars(tree);
	for (EditorProperty *property : visible_properties) {
		property->update_property();
	}
}

void AnimationNodeBlendTreeEditor::_update_connection_activity(const AnimationTree *in_tree) {
	LocalVector<AnimationNodeBlendTree::NodeConnection> connections;
	blend_tree->get_node_connections(&connections);
	for (const AnimationNodeBlendTree::NodeConnection &wire : connections) {
		const StringName path = AnimationTreeEditor::get_singleton()->get_base_path() + wire.input_node;
		float activity = 0;
		if (!in_tree->is_state_invalid()) {
			activity = in_tree->get_connection_activity(path, wire.input_index);
		}
		graph->set_connection_activity(wire.output_node, 0, wire.input_node, wire.input_index, activity);
	}
}

void AnimationNodeBlendTreeEditor::_update_progress_bars(const AnimationTree *in_tree) {
	for (const KeyValue<StringName, ProgressBar *> &entry : animations) {
		const Ref<AnimationNodeAnimation> player = blend_tree->get_node(entry.key);
		if (player.is_null() || !in_tree->has_animation(player->get_animation()) || in_tree->get_animation(player->get_animation()).is_null()) {
			continue;
		}
		const String prefix = AnimationTreeEditor::get_singleton()->get_base_path() + String(entry.key) + "/";
		entry.value->set_max(in_tree->get(prefix + "current_length"));
		entry.value->set_value(in_tree->get(prefix + "current_position"));
	}
}
