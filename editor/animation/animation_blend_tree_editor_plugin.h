/**************************************************************************/
/*  animation_blend_tree_editor_plugin.h                                  */

#pragma once

#include "core/object/script_language.h"
#include "editor/animation/animation_node_animation_editor.h"
#include "editor/animation/animation_tree_editor_plugin.h"
#include "editor/animation/blend_tree_rules.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/tree.h"

class CheckBox;
class EditorFileDialog;
class EditorProperty;
class EditorUndoRedoManager;
class MenuButton;
class ProgressBar;
class Tween;

// Draws an AnimationNodeBlendTree as a graph and records every edit for undo.
class AnimationNodeBlendTreeEditor : public AnimationTreeNodeEditorPlugin {
	ORBLIT_CLASS(AnimationNodeBlendTreeEditor, AnimationTreeNodeEditorPlugin);

	// Add menu ids, above every index into add_options.
	enum {
		MENU_LOAD_FILE = 1000,
		MENU_PASTE = 1001,
		MENU_LOAD_FILE_CONFIRM = 1002
	};

	struct AddOption {
		String name;
		String type; // Empty for a script type.
		Ref<Script> script;
		int input_port_count = 0;
	};

	static AnimationNodeBlendTreeEditor *singleton;

	const StringName animation_node_name_meta = StringName("_animation_node_name");
	Ref<EditorInspectorPluginAnimationNodeAnimation> animation_node_inspector_plugin;

	Ref<AnimationNodeBlendTree> blend_tree;
	bool read_only = false;
	// Set while this editor changes the resource, to skip the redraws that causes.
	bool updating = false;
	bool graph_update_queued = false;

	// The graph and the widgets in it that follow the running tree.
	GraphEdit *graph = nullptr;
	HashMap<StringName, ProgressBar *> animations;
	Vector<EditorProperty *> visible_properties;
	Ref<Tween> pan_to_tween;
	String current_node_rename_text;

	// The add menu.
	MenuButton *add_node = nullptr;
	Vector<AddOption> add_options;
	EditorFileDialog *open_file = nullptr;
	Ref<AnimationNode> file_loaded;
	Vector2 position_from_popup_menu;
	bool use_position_from_popup_menu = false;
	// A wire dragged to empty space connects the node picked next.
	String from_node;
	String to_node;
	int to_slot = -1;

	// The track filter dialog.
	AcceptDialog *filter_dialog = nullptr;
	Tree *filters = nullptr;
	CheckBox *filter_enabled = nullptr;
	Ref<AnimationNode> _filter_edit;

	void _build_graph_widget();
	void _build_add_menu();
	void _build_filter_dialog();
	void _add_filter_action(HBoxContainer *in_row, const String &in_text, BlendTreeRules::FilterAction in_action);
	void _build_file_dialog();
	void _apply_graph_settings();
	void _update_editor_settings();
	void _update_live_values();
	void _update_connection_activity(const AnimationTree *in_tree);
	void _update_progress_bars(const AnimationTree *in_tree);

	// animation_blend_tree_editor_menu.cpp
	void _update_options_menu(bool in_has_input_ports = false);
	void _popup(bool in_has_input_ports, const Vector2 &in_node_position);
	void _popup_request(const Vector2 &in_position);
	void _connection_to_empty(const String &in_from, int in_from_slot, const Vector2 &in_release_position);
	void _connection_from_empty(const String &in_to, int in_to_slot, const Vector2 &in_release_position);
	void _popup_hide();
	void _popup_open_file();
	void _file_opened(const String &in_file);
	void _add_node(int in_idx_arg);
	void _create_menu_node(int in_idx_arg, Ref<AnimationNode> &r_node, String &r_base_name);
	void _insert_node(const Ref<AnimationNode> &in_node, const String &in_base_name);

	// animation_blend_tree_editor_graph.cpp
	void _rebuild_graph(AnimationTree *in_tree);
	void _fill_graph_node(GraphNode *in_node, const StringName &in_id, const Ref<AnimationNode> &in_anode, AnimationTree *in_tree);
	void _add_name_row(GraphNode *in_node, const StringName &in_id, const Ref<AnimationNode> &in_anode);
	void _add_input_rows(GraphNode *in_node, const Ref<AnimationNode> &in_anode, int in_first_slot);
	void _add_parameter_editors(GraphNode *in_node, const StringName &in_id, const Ref<AnimationNode> &in_anode, AnimationTree *in_tree);
	void _add_parameter_editor(GraphNode *in_node, AnimationTree *in_tree, const PropertyInfo &in_info, const String &in_path);
	Button *_add_node_button(GraphNode *in_node, const String &in_text, const StringName &in_icon, const Callable &in_pressed);
	void _add_animation_picker(GraphNode *in_node, const StringName &in_id, const Ref<AnimationNodeAnimation> &in_anim, AnimationTree *in_tree);
	void _connect_graph_nodes();
	LocalVector<GraphNode *> _get_graph_nodes() const;
	LocalVector<StringName> _get_selected_node_names() const;

	// animation_blend_tree_editor_actions.cpp
	void _commit_with_redraw(EditorUndoRedoManager *in_undo_redo);
	void _property_changed(const StringName &in_property, const Variant &in_value, const String &in_field, bool in_changing);
	void _node_dragged(const Vector2 &in_from, const Vector2 &in_to, const StringName &in_which);
	void _connection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index);
	void _disconnection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index);
	void _anim_selected(int in_index, const Array &in_options, const String &in_node_arg);
	void _delete_node_request(const String &in_which);
	void _delete_nodes_request(const TypedArray<StringName> &in_nodes);
	void _node_selected(Object *in_node_arg);
	void _node_deselected(Object *in_node_arg);
	void _open_in_editor(const String &in_which);
	void _scroll_changed(const Vector2 &in_scroll);
	void _node_changed(const StringName &in_node_name);
	void _node_renamed(const String &in_text, const StringName &in_name_arg);
	void _node_renamed_focus_out(const StringName &in_name_arg);
	void _node_rename_lineedit_changed(const String &in_text);
	void _repath_property_editors(const String &in_old_prefix, const String &in_new_prefix);

	// animation_blend_tree_editor_filters.cpp
	void _inspect_filters(const String &in_which);
	bool _update_filters(const Ref<AnimationNode> &anode);
	void _commit_with_filter_refresh(EditorUndoRedoManager *in_undo_redo);
	void _filter_toggled();
	void _filter_edited();
	void _change_all_filters(int in_action);
	void _change_filters_below(EditorUndoRedoManager *in_undo_redo, const TreeItem *in_item, BlendTreeRules::FilterAction in_action, bool in_parent_filtered);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	static AnimationNodeBlendTreeEditor *get_singleton() { return singleton; }

	virtual Size2 get_minimum_size() const override;
	virtual bool can_edit(const Ref<AnimationNode> &in_node_arg) override;
	virtual void edit(const Ref<AnimationNode> &in_node_arg) override;

	void add_custom_type(const String &in_name_arg, const Ref<Script> &in_script);
	void remove_custom_type(const Ref<Script> &in_script);

	// Redraws at idle time, so that several requests make one redraw.
	void update_graph();
	void update_graph_immediately();
	void pan_to_node(const StringName &in_node_name, int in_input_index = -1);

	AnimationNodeBlendTreeEditor();
};
