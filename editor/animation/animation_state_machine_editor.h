/**************************************************************************/
/*  animation_state_machine_editor.h                                      */

#pragma once

#include "editor/animation/animation_tree_editor_plugin.h"
#include "scene/animation/animation_node_state_machine.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/popup.h"

class ConfirmationDialog;
class EditorFileDialog;
class LineEdit;
class OptionButton;
class PanelContainer;

class AnimationNodeStateMachineEditor : public AnimationTreeNodeEditorPlugin {
	ORBLIT_CLASS(AnimationNodeStateMachineEditor, AnimationTreeNodeEditorPlugin);

	Ref<AnimationNodeStateMachine> state_machine;

	bool read_only = false;

	Button *tool_select = nullptr;
	Button *tool_create = nullptr;
	Button *tool_connect = nullptr;
	Popup *name_edit_popup = nullptr;
	LineEdit *name_edit = nullptr;

	HBoxContainer *selection_tools_hb = nullptr;
	Button *tool_erase = nullptr;

	HBoxContainer *transition_tools_hb = nullptr;
	OptionButton *switch_mode = nullptr;
	Button *auto_advance = nullptr;

	OptionButton *play_mode = nullptr;

	PanelContainer *panel = nullptr;

	StringName selected_node;
	HashSet<StringName> selected_nodes;

	HScrollBar *h_scroll = nullptr;
	VScrollBar *v_scroll = nullptr;

	Control *state_machine_draw = nullptr;
	Control *state_machine_play_pos = nullptr;

	struct ThemeCache {
		Ref<StyleBox> panel_style;
		Ref<StyleBox> error_panel_style;
		Color error_color;

		Ref<Texture2D> tool_icon_select;
		Ref<Texture2D> tool_icon_create;
		Ref<Texture2D> tool_icon_connect;
		Ref<Texture2D> tool_icon_erase;

		Ref<Texture2D> transition_icon_immediate;
		Ref<Texture2D> transition_icon_sync;
		Ref<Texture2D> transition_icon_end;

		Ref<Texture2D> play_icon_start;
		Ref<Texture2D> play_icon_travel;
		Ref<Texture2D> play_icon_auto;

		Ref<Texture2D> animation_icon;

		Ref<StyleBox> node_frame;
		Ref<StyleBox> node_frame_selected;
		Ref<StyleBox> node_frame_playing;
		Ref<StyleBox> node_frame_start;
		Ref<StyleBox> node_frame_end;

		Ref<Font> node_title_font;
		int node_title_font_size = 0;
		Color node_title_font_color;

		Ref<Texture2D> play_node;
		Ref<Texture2D> edit_entity;

		Color transition_color;
		Color transition_disabled_color;
		Color transition_icon_color;
		Color transition_icon_disabled_color;
		Color highlight_color;
		Color highlight_disabled_color;
		Color focus_color;
		Color guideline_color;

		Ref<Texture2D> transition_icons[6]{};

		Color playback_color;
		Color playback_background_color;
	} theme_cache;

	bool updating = false;

	static AnimationNodeStateMachineEditor *singleton;

	void _state_machine_gui_input(const Ref<InputEvent> &in_event);
	void _connection_draw(const Vector2 &in_from, const Vector2 &in_to, AnimationNodeStateMachineTransition::SwitchMode in_mode, bool in_enabled, bool in_selected, bool in_travel, float in_fade_ratio, bool in_auto_advance, bool in_is_across_group, float in_opacity = 1.0, bool in_endpoint_hovered = false, bool in_endpoint_hovered_start = false);

	void _state_machine_draw();

	void _state_machine_pos_draw_individual(const String &in_name_arg, float in_ratio);
	void _state_machine_pos_draw_all();

	void _update_graph();

	PopupMenu *menu = nullptr;
	PopupMenu *connect_menu = nullptr;
	PopupMenu *state_machine_menu = nullptr;
	PopupMenu *end_menu = nullptr;
	PopupMenu *animations_menu = nullptr;
	Vector<StringName> animations_to_add;
	Vector<String> nodes_to_connect;

	Vector2 add_node_pos;

	bool box_selecting = false;
	Point2 box_selecting_from;
	Point2 box_selecting_to;
	Rect2 box_selecting_rect;
	HashSet<StringName> previous_selected;

	bool dragging_selected_attempt = false;
	bool dragging_selected = false;
	Vector2 drag_from;
	Vector2 drag_ofs;
	StringName snap_x;
	StringName snap_y;

	bool connecting = false;
	bool connection_follows_cursor = false;
	StringName connecting_from;
	Vector2 connecting_to;
	StringName connecting_to_node;

	bool reconnecting = false;
	int hovered_transition_index = -1;
	bool hovered_transition_start = false;
	int reconnecting_transition_index = -1;
	bool reconnecting_transition_start = false;
	int reconnecting_from_node_rect_index = -1;
	int reconnecting_to_node_rect_index = -1;
	Vector2 reconnecting_transition_pos;
	StringName reconnecting_transition_target;

	void _add_menu_type(int in_index);
	void _add_animation_type(int in_index);
	void _connect_to(int in_index);
	void _reconnect_transition();
	void _select_transition(const StringName &in_from, const StringName &in_to);

	struct NodeRect {
		StringName node_name;
		Rect2 node;
		Rect2 play;
		Rect2 name;
		Rect2 edit;
		bool can_edit;
	};

	Vector<NodeRect> node_rects;

	struct TransitionLine {
		StringName from_node;
		StringName to_node;
		Vector2 from;
		Vector2 to;
		AnimationNodeStateMachineTransition::SwitchMode mode;
		StringName advance_condition_name;
		bool advance_condition_state = false;
		bool disabled = false;
		bool auto_advance = false;
		float width = 0;
		bool selected;
		bool travel;
		float fade_ratio;
		bool hidden;
		int transition_index;
		bool is_across_group = false;
	};

	Vector<TransitionLine> transition_lines;

	struct NodeUR {
		StringName name;
		Ref<AnimationNode> node;
		Vector2 position;
	};

	struct TransitionUR {
		StringName new_from;
		StringName new_to;
		StringName old_from;
		StringName old_to;
		Ref<AnimationNodeStateMachineTransition> transition;
	};

	StringName selected_transition_from;
	StringName selected_transition_to;
	int selected_transition_index = -1;
	void _add_transition(const bool in_nested_action = false);

	enum HoveredNodeArea {
		HOVER_NODE_NONE = -1,
		HOVER_NODE_PLAY = 0,
		HOVER_NODE_EDIT = 1,
	};

	StringName hovered_node_name;
	HoveredNodeArea hovered_node_area = HOVER_NODE_NONE;

	String prev_name;
	void _name_edited(const String &in_text);
	void _name_edited_focus_out();
	void _open_editor(const String &in_name_arg);
	void _scroll_changed(double);

	String _get_root_playback_path(String &out_node_directory);

	void _clip_src_line_to_rect(Vector2 &out_from, const Vector2 &in_to, const Rect2 &in_rect_arg);
	void _clip_dst_line_to_rect(const Vector2 &in_from, Vector2 &out_to, const Rect2 &in_rect_arg);

	void _erase_selected(const bool in_nested_action = false);
	void _update_mode();
	void _open_menu(const Vector2 &in_position);
	void _stop_connecting();

	bool last_active = false;
	StringName last_fading_from_node;
	StringName last_current_node;
	Vector<StringName> last_travel_path;

	float fade_from_last_play_pos = 0.0f;
	float fade_from_current_play_pos = 0.0f;
	float fade_from_length = 0.0f;

	float last_play_pos = 0.0f;
	float current_play_pos = 0.0f;
	float current_length = 0.0f;

	float last_fading_time = 0.0f;
	float last_fading_pos = 0.0f;
	float fading_time = 0.0f;
	float fading_pos = 0.0f;

	EditorFileDialog *open_file = nullptr;
	Ref<AnimationNode> file_loaded;
	void _file_opened(const String &in_file);

	enum {
		MENU_LOAD_FILE = 1000,
		MENU_PASTE = 1001,
		MENU_LOAD_FILE_CONFIRM = 1002
	};

	HashSet<StringName> connected_nodes;
	void _update_connected_nodes(const StringName &in_node_arg);

	Ref<StyleBox> _adjust_stylebox_opacity(Ref<StyleBox> in_style, float in_opacity);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	static AnimationNodeStateMachineEditor *get_singleton() { return singleton; }

	virtual bool can_edit(const Ref<AnimationNode> &in_node_arg) override;
	virtual void edit(const Ref<AnimationNode> &in_node_arg) override;

	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg) const override;
	virtual String get_tooltip(const Point2 &in_pos_arg) const override;

	AnimationNodeStateMachineEditor();
};

class EditorAnimationMultiTransitionEdit : public RefCounted {
	ORBLIT_CLASS(EditorAnimationMultiTransitionEdit, RefCounted);

	struct Transition {
		StringName from;
		StringName to;
		Ref<AnimationNodeStateMachineTransition> transition;
	};

	Vector<Transition> transitions;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_property);
	bool _get(const StringName &in_name_arg, Variant &out_property) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

public:
	void add_transition(const StringName &in_from, const StringName &in_to, Ref<AnimationNodeStateMachineTransition> in_transition);
};
