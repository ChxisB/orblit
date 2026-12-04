/**************************************************************************/
/*  animation_blend_tree_editor_plugin.h                                  */

#pragma once

#include "core/object/script_language.h"
#include "editor/animation/animation_tree_editor_plugin.h"
#include "editor/inspector/editor_inspector.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/tree.h"

class AcceptDialog;
class CheckBox;
class ProgressBar;
class EditorFileDialog;
class EditorProperty;
class MenuButton;
class PanelContainer;
class RichTextLabel;
class EditorInspectorPluginAnimationNodeAnimation;

class AnimationNodeBlendTreeEditor : public AnimationTreeNodeEditorPlugin {
	ORBLIT_CLASS(AnimationNodeBlendTreeEditor, AnimationTreeNodeEditorPlugin);

	Ref<AnimationNodeBlendTree> blend_tree;

	bool read_only = false;

	GraphEdit *graph = nullptr;
	MenuButton *add_node = nullptr;
	Vector2 position_from_popup_menu;
	bool use_position_from_popup_menu;

	AcceptDialog *filter_dialog = nullptr;
	Tree *filters = nullptr;
	CheckBox *filter_enabled = nullptr;
	Button *filter_fill_selection = nullptr;
	Button *filter_invert_selection = nullptr;
	Button *filter_clear_selection = nullptr;

	HashMap<StringName, ProgressBar *> animations;
	Vector<EditorProperty *> visible_properties;

	String to_node = "";
	int to_slot = -1;
	String from_node = "";

	struct AddOption {
		String name;
		String type;
		Ref<Script> script;
		int input_port_count;
		AddOption(const String &in_name_arg = String(), const String &in_type_arg = String(), int in_input_port_count = 0) :
				name(in_name_arg),
				type(in_type_arg),
				input_port_count(in_input_port_count) {
		}
	};

	Vector<AddOption> add_options;

	void _add_node(int in_idx_arg);
	void _update_options_menu(bool in_has_input_ports = false);

	StringName animation_node_name_meta = StringName("_animation_node_name");
	static AnimationNodeBlendTreeEditor *singleton;

	void _node_dragged(const Vector2 &in_from, const Vector2 &in_to, const StringName &in_which);
	void _node_renamed(const String &in_text, Ref<AnimationNode> in_node_arg, const StringName &in_name_arg);
	void _node_renamed_focus_out(Ref<AnimationNode> in_node_arg, const StringName &in_name_arg);
	void _node_rename_lineedit_changed(const String &in_text);
	void _node_changed(const StringName &in_node_name);

	String current_node_rename_text;
	bool graph_update_queued = false;
	bool updating = false;

	void _connection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index);
	void _disconnection_request(const String &in_from, int in_from_index, const String &in_to, int in_to_index);

	void _scroll_changed(const Vector2 &in_scroll);
	void _node_selected(Object *in_node_arg);
	void _node_deselected(Object *in_node_arg);
	void _open_in_editor(const String &in_which);
	void _anim_selected(int in_index, const Array &in_options, const String &in_node_arg);
	void _delete_node_request(const String &in_which);
	void _delete_nodes_request(const TypedArray<StringName> &in_nodes);

	bool _update_filters(const Ref<AnimationNode> &anode);
	void _inspect_filters(const String &in_which);
	void _filter_edited();
	void _filter_toggled();
	void _filter_fill_selection();
	void _filter_invert_selection();
	void _filter_clear_selection();
	void _filter_fill_selection_recursive(EditorUndoRedoManager *in_undo_redo, TreeItem *in_item, bool in_parent_filtered);
	void _filter_invert_selection_recursive(EditorUndoRedoManager *in_undo_redo, TreeItem *in_item);
	void _filter_clear_selection_recursive(EditorUndoRedoManager *in_undo_redo, TreeItem *in_item);
	Ref<AnimationNode> _filter_edit;

	void _popup(bool in_has_input_ports, const Vector2 &in_node_position);
	void _popup_request(const Vector2 &in_position);
	void _connection_to_empty(const String &in_from, int in_from_slot, const Vector2 &in_release_position);
	void _connection_from_empty(const String &in_to, int in_to_slot, const Vector2 &in_release_position);
	void _popup_hide();

	void _property_changed(const StringName &in_property, const Variant &in_value, const String &in_field, bool in_changing);

	void _update_editor_settings();

	EditorFileDialog *open_file = nullptr;
	Ref<AnimationNode> file_loaded;
	void _file_opened(const String &in_file);

	enum {
		MENU_LOAD_FILE = 1000,
		MENU_PASTE = 1001,
		MENU_LOAD_FILE_CONFIRM = 1002
	};

	Ref<EditorInspectorPluginAnimationNodeAnimation> animation_node_inspector_plugin;
	Ref<Tween> pan_to_tween;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	static AnimationNodeBlendTreeEditor *get_singleton() { return singleton; }

	void add_custom_type(const String &in_name_arg, const Ref<Script> &in_script);
	void remove_custom_type(const Ref<Script> &in_script);

	virtual Size2 get_minimum_size() const override;

	virtual bool can_edit(const Ref<AnimationNode> &in_node_arg) override;
	virtual void edit(const Ref<AnimationNode> &in_node_arg) override;

	void update_graph();
	void update_graph_immediately();

	void pan_to_node(const StringName &in_node_name, int in_input_index = -1);
	AnimationNodeBlendTreeEditor();
};

// EditorPluginAnimationNodeAnimation

class EditorInspectorPluginAnimationNodeAnimation : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginAnimationNodeAnimation, EditorInspectorPlugin);

public:
	virtual bool can_handle(Object *in_object) override;
	virtual bool parse_property(Object *in_object, const Variant::Type in_type_arg, const String &in_path, const PropertyHint in_hint, const String &in_hint_text, const BitField<PropertyUsageFlags> in_usage, const bool in_wide) override;
};

class AnimationNodeAnimationEditorDialog : public ConfirmationDialog {
	ORBLIT_CLASS(AnimationNodeAnimationEditorDialog, ConfirmationDialog);

	friend class AnimationNodeAnimationEditor;

	OptionButton *select_start = nullptr;
	OptionButton *select_end = nullptr;

public:
	AnimationNodeAnimationEditorDialog();
};

class AnimationNodeAnimationEditor : public VBoxContainer {
	ORBLIT_CLASS(AnimationNodeAnimationEditor, VBoxContainer);

	Ref<AnimationNodeAnimation> animation_node_animation;
	Button *button = nullptr;
	AnimationNodeAnimationEditorDialog *dialog = nullptr;
	void _open_set_custom_timeline_from_marker_dialog();
	void _validate_markers(int in_id_arg);
	void _confirm_set_custom_timeline_from_marker_dialog();

public:
	AnimationNodeAnimationEditor(Ref<AnimationNodeAnimation> in_animation_node_animation);

protected:
	void _notification(int in_what);
};
