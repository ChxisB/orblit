/**************************************************************************/
/*  animation_state_machine_editor.h                                      */

#pragma once

#include "editor/animation/animation_state_machine_rules.h"
#include "editor/animation/animation_tree_editor_plugin.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/popup.h"

class EditorFileDialog;
class EditorUndoRedoManager;
class PanelContainer;
class OptionButton;
class LineEdit;

class AnimationNodeStateMachineEditor : public AnimationTreeNodeEditorPlugin {
	ORBLIT_CLASS(AnimationNodeStateMachineEditor, AnimationTreeNodeEditorPlugin);

	using NodeRect = StateMachineRules::NodeRect;
	using TransitionLine = StateMachineRules::TransitionLine;
	using NodeArea = StateMachineRules::NodeArea;
	using Link = StateMachineRules::Link;

	// Ids of the entries after the node classes in the add menu.
	enum MenuId {
		MENU_LOAD_FILE = 1000,
		MENU_PASTE = 1001,
		MENU_LOAD_FILE_CONFIRM = 1002,
	};

	struct Toolbar {
		Button *select = nullptr;
		Button *create = nullptr;
		Button *connect = nullptr;
		Button *erase = nullptr;
		HBoxContainer *selection_row = nullptr;
		HBoxContainer *transition_row = nullptr;
		OptionButton *switch_mode = nullptr;
		Button *auto_advance = nullptr;
		OptionButton *play_mode = nullptr;
	};

	struct Canvas {
		PanelContainer *panel = nullptr;
		Control *area = nullptr;
		Control *play_pos = nullptr;
		HScrollBar *h_bar = nullptr;
		VScrollBar *v_bar = nullptr;
	};

	struct Popups {
		PopupMenu *add = nullptr;
		PopupMenu *animations = nullptr;
		PopupMenu *connect = nullptr;
		PopupMenu *machines = nullptr;
		PopupMenu *ends = nullptr;
		Popup *rename = nullptr;
		LineEdit *rename_field = nullptr;
		EditorFileDialog *open_file = nullptr;
	};

	struct NodeDrag {
		bool armed = false;
		bool moving = false;
		Vector2 from;
		Vector2 offset;
		StringName snap_x;
		StringName snap_y;
	};

	struct BoxSelect {
		bool active = false;
		Point2 from;
		Point2 to;
		Rect2 rect;
		HashSet<StringName> before;
	};

	// A transition being drawn from a node to another one.
	struct Linking {
		bool active = false;
		bool follows_cursor = false;
		StringName from;
		Vector2 to;
		StringName to_node;
	};

	// An end of an existing transition being dragged to another node.
	struct Relinking {
		bool active = false;
		int hover_index = -1;
		bool hover_start = false;
		int index = -1;
		bool moves_start = false;
		int anchor_rect = -1;
		int target_rect = -1;
		Vector2 pos;
		StringName target;
	};

	struct NodeHover {
		StringName name;
		NodeArea area = NodeArea::NONE;
	};

	// The playback as read this frame and as it was when the graph was last redrawn for it.
	struct PlaybackWatch {
		StateMachineRules::PlaybackSample now;
		StateMachineRules::PlaybackSample seen;
		float shown_play_pos = 0.0f;
		float shown_fade_from_pos = 0.0f;
	};

	// How one transition is drawn.
	struct LinkStyle {
		AnimationNodeStateMachineTransition::SwitchMode mode = AnimationNodeStateMachineTransition::SWITCH_MODE_IMMEDIATE;
		bool enabled = true;
		bool selected = false;
		bool travel = false;
		float fade_ratio = 0.0f;
		bool auto_advance = false;
		bool across_group = false;
		float opacity = 1.0f;
		bool glow = false;
		bool glow_at_start = false;
	};

	// What the draw pass reads from the playback of the edited machine.
	struct PlayState {
		Vector<StringName> travel_path;
		StringName current;
		StringName blend_from;
		bool playing = false;
	};

	struct ThemeCache {
		Ref<StyleBox> panel_style;
		Ref<StyleBox> error_panel_style;
		Color error_color;

		Ref<Texture2D> icon_select;
		Ref<Texture2D> icon_create;
		Ref<Texture2D> icon_connect;
		Ref<Texture2D> icon_erase;

		Ref<Texture2D> icon_immediate;
		Ref<Texture2D> icon_sync;
		Ref<Texture2D> icon_at_end;

		Ref<Texture2D> icon_play_start;
		Ref<Texture2D> icon_play_travel;
		Ref<Texture2D> icon_play_auto;

		Ref<Texture2D> icon_animation;

		Ref<StyleBox> frame;
		Ref<StyleBox> frame_selected;
		Ref<StyleBox> frame_playing;
		Ref<StyleBox> frame_start;
		Ref<StyleBox> frame_end;

		Ref<Font> title_font;
		int title_font_size = 0;
		Color title_color;

		Ref<Texture2D> icon_node_play;
		Ref<Texture2D> icon_node_edit;

		Color line_color;
		Color line_disabled_color;
		Color line_icon_color;
		Color line_icon_disabled_color;
		Color glow_color;
		Color glow_disabled_color;
		Color focus_color;
		Color guideline_color;

		Ref<Texture2D> arrow_icons[6]{};

		Color progress_color;
		Color progress_back_color;
	} theme_cache;

	static AnimationNodeStateMachineEditor *singleton;

	Ref<AnimationNodeStateMachine> state_machine;
	bool read_only = false;
	// Set while this editor changes the machine itself, so the change does not redraw twice.
	bool updating = false;

	Toolbar tools;
	Canvas canvas;
	Popups popups;

	StateMachineRules::Selection selection;
	NodeDrag drag;
	BoxSelect box;
	Linking link;
	Relinking relink;
	NodeHover hover;
	PlaybackWatch watch;

	Vector<NodeRect> node_rects;
	Vector<TransitionLine> transition_lines;

	String prev_name;
	Vector2 add_node_pos;
	Vector<StringName> animations_to_add;
	Vector<String> nodes_to_connect;
	Ref<AnimationNode> file_loaded;

	void _on_gui_input(const Ref<InputEvent> &in_event);
	void _on_key(const Ref<InputEventKey> &in_key);
	void _on_button(const Ref<InputEventMouseButton> &in_button, const Ref<AnimationNodeStateMachinePlayback> &in_playback, const String &in_directory);
	void _on_motion(const Ref<InputEventMouseMotion> &in_motion);
	void _on_pan_gesture(const Ref<InputEventPanGesture> &in_gesture);

	void _open_add_menu_on_click(const Ref<InputEventMouseButton> &in_button);
	bool _try_press_select(const Ref<InputEventMouseButton> &in_button, const Ref<AnimationNodeStateMachinePlayback> &in_playback, const String &in_directory);
	bool _try_press_node_part(const Point2 &in_point, const Ref<AnimationNodeStateMachinePlayback> &in_playback, const String &in_directory);
	void _begin_rename(const NodeRect &in_rect);
	void _pick_node_for_drag(const NodeRect &in_rect, const Point2 &in_point);
	void _pick_transition_at(const Point2 &in_point);
	void _arm_node_drag(const Point2 &in_point);
	void _release_node_drag(const Ref<InputEventMouseButton> &in_button);
	void _commit_node_move();
	bool _try_press_connect(const Ref<InputEventMouseButton> &in_button);
	void _release_connect(const Ref<InputEventMouseButton> &in_button);
	bool _try_press_relink(const Ref<InputEventMouseButton> &in_button);
	bool _try_release_relink(const Ref<InputEventMouseButton> &in_button);
	void _press_box(const Ref<InputEventMouseButton> &in_button);
	void _release_box(const Ref<InputEventMouseButton> &in_button);
	void _click_node(const Ref<InputEventMouseButton> &in_button);
	void _toggle_clicked(const StringName &in_name, bool in_additive);

	bool _try_track_connect(const Ref<InputEventMouseMotion> &in_motion);
	void _track_relink(const Ref<InputEventMouseMotion> &in_motion);
	void _track_node_drag(const Ref<InputEventMouseMotion> &in_motion);
	void _track_box();
	void _track_hover(const Point2 &in_point);
	void _update_node_hover(const Point2 &in_point);
	void _update_line_hover(const Point2 &in_point);
	void _forget_line_hover();

	void _draw_graph();
	void _read_play_state(AnimationTree *in_tree, PlayState &out_state) const;
	Rect2 _layout_nodes();
	void _draw_snap_guides();
	void _draw_pending_link();
	void _layout_transitions(const PlayState &in_play, AnimationTree *in_tree);
	TransitionLine _make_line(int in_index, const PlayState &in_play, AnimationTree *in_tree) const;
	void _fit_line_to_boxes(TransitionLine &io_line) const;
	void _add_line(const TransitionLine &in_line);
	void _draw_transitions();
	void _draw_dragged_link(const TransitionLine &in_line);
	void _trim_dragged_link(Vector2 &io_start, Vector2 &io_end) const;
	void _draw_nodes(const PlayState &in_play);
	void _draw_node(int in_index, const PlayState &in_play);
	void _draw_node_frames(const NodeRect &in_rect, const Ref<StyleBox> &in_frame, bool in_selected, float in_opacity, const PlayState &in_play);
	void _draw_node_parts(NodeRect &io_rect, const Ref<StyleBox> &in_frame, float in_opacity);
	void _draw_hoverable_icon(const Ref<Texture2D> &in_icon, const Point2 &in_position, bool in_hovered, const Color &in_modulate);
	void _sync_scroll_bars(const Rect2 &in_range);
	void _draw_link(const Vector2 &in_from, const Vector2 &in_to, const LinkStyle &in_style);
	void _draw_endpoint_glow(const Vector2 &in_from, const Vector2 &in_to, const LinkStyle &in_style, const Color &in_color);
	void _draw_link_icon(const Vector2 &in_from, const Vector2 &in_to, const LinkStyle &in_style, const Color &in_color);
	Vector2 _canvas_position(const StringName &in_node, const Vector2 &in_extra = Vector2()) const;
	Vector2 _drag_shift(const StringName &in_node) const;
	void _draw_progress_all();
	void _draw_progress(const StringName &in_name, float in_ratio);
	Ref<StyleBox> _faded_style(const Ref<StyleBox> &in_style, float in_opacity) const;
	void _refresh_canvas();

	void _watch_playback();
	bool _is_line_stale(const TransitionLine &in_line, AnimationTree *in_tree, const String &in_base_path) const;
	void _follow_nested_playback(AnimationTree *in_tree);
	Ref<AnimationNodeStateMachinePlayback> _playback_of(AnimationTree *in_tree) const;
	String _get_root_playback_path(String &out_node_directory);

	void _open_menu(const Vector2 &in_position);
	void _fill_animation_entries(AnimationTree *in_tree);
	void _fill_class_entries();
	void _add_menu_type(int in_index);
	void _show_load_dialog();
	void _add_animation_type(int in_index);
	void _add_node_with_transition(const String &in_name, const Ref<AnimationNode> &in_node);
	void _connect_to(int in_index);
	void _file_opened(const String &in_file);
	void _stop_connecting();

	void _add_transition(bool in_nested_action = false);
	void _create_transition(bool in_nested_action);
	void _warn_about_link(StateMachineRules::LinkVerdict in_verdict);
	void _push_transition(int in_index);
	EditorUndoRedoManager *_start_action(const String &in_name);
	void _queue_refresh(EditorUndoRedoManager *in_undo_redo);
	void _reconnect_transition();
	void _choose_transition(const StringName &in_from, const StringName &in_to);
	void _erase_selected();
	void _erase_nodes();
	void _erase_transition();
	void _name_edited(const String &in_text);
	void _name_edited_focus_out();
	void _open_editor(const String &in_name_arg);
	void _scroll_changed(double);
	void _update_connected_nodes(const StringName &in_node_arg);
	void _update_mode();
	void _apply_theme_to_widgets();

	void _build_toolbar(HBoxContainer *in_parent);
	Button *_make_tool_button(HBoxContainer *in_parent, const String &in_tooltip);
	void _build_canvas();
	void _build_menus();
	void _build_dialogs();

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
