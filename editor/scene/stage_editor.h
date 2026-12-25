/**************************************************************************/
/*  stage_editor.h                                                        */

#pragma once

#include "editor/scene/stage_dialog.h"
#include "editor/scene/stage_node_cache.h"
#include "editor/scene/stage_visibility_drag.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/tree.h"

class CheckBox;
class EditorSelection;
class Label;
class Timer;

// The entities of the edited scene as a tree with row buttons. Each group of private members below
// is defined in the file that its comment names.
class StageEditor : public Control {
	ORBLIT_CLASS(StageEditor, Control);

	// Ids of the row buttons. UNIQUE keeps the number the dock has always used.
	enum StageEditorButton {
		BUTTON_SUBSCENE = 0,
		BUTTON_VISIBILITY = 1,
		BUTTON_SCRIPT = 2,
		BUTTON_LOCK = 3,
		BUTTON_GROUP = 4,
		BUTTON_WARNING = 5,
		BUTTON_SIGNALS = 6,
		BUTTON_GROUPS = 7,
		BUTTON_PIN = 8,
		BUTTON_UNIQUE = 9,
	};

	// Widgets and collaborators.
	Tree *tree = nullptr;
	AcceptDialog *error = nullptr;
	AcceptDialog *warning = nullptr;
	Timer *update_timer = nullptr; // Batches configuration warnings.
	Timer *update_node_tooltip_delay = nullptr;
	struct RevokePrompt {
		ConfirmationDialog *dialog = nullptr;
		Label *question = nullptr;
		CheckBox *never_again = nullptr;
		Entity *target = nullptr;
	} revoke;
	EditorSelection *editor_selection = nullptr; // Only the dock has one.
	LocalVector<StringName> script_types;

	// What is shown. The cache refers to the two sets above it.
	Entity *selected = nullptr;
	HashSet<Entity *> marked;
	StageNodeCache cache{ selected, marked };
	StageVisibilityDrag visibility_drag;
	String filter;
	String filter_term_warning;
	Vector<StringName> valid_types;

	// Options of the owner.
	bool can_rename = false;
	bool can_open_instance = false;
	bool is_scene_tree_dock = false;
	bool marked_selectable = false;
	bool marked_children_selectable = false;
	bool display_foreign = false;
	bool show_enabled_subscene = false;
	bool show_all_nodes = false;
	bool auto_expand_selected = true;
	bool hide_filtered_out_parents = false;
	bool accessibility_warnings = false;
	bool connect_to_script_mode = false;
	bool connecting_signal = false;
	bool update_when_invisible = true;

	// Progress of the updates.
	uint64_t last_hash = 0;
	int blocked = 0; // Above zero while a selection signal is being handled.
	bool updating_tree = false;
	bool tree_dirty = true;
	bool pending_test_update = false;
	bool pending_selection_update = false;

	// stage_editor.cpp
	struct StageLink {
		StringName signal;
		Callable callable;
	};
	static void register_members();
	void _notification(int in_what);
	LocalVector<StageLink> _stage_links();
	void _connect_stage();
	void _disconnect_stage();
	void _apply_theme();
	void _refresh_after_show();
	void _build_tree_widget(bool in_label);
	void _build_dialogs();
	void _build_revoke_prompt();
	Entity *get_scene_node() const;
	EntityPath _get_node_path(Entity *in_node_arg) const;
	Entity *_get_node(const EntityPath &in_path) const;
	TreeItem *_find(TreeItem *in_node_arg, const EntityPath &in_path);
	PackedStringArray _get_node_warnings(Entity *in_node_arg) const;
	bool _is_allowed_type(Entity *in_node_arg) const;
	void _selected_changed();
	void _deselect_items();
	void _cell_multi_selected(Object *in_object, int in_cell, bool in_selected);
	void _process_selection_update();
	void _selection_changed();
	void _update_selection(TreeItem *item);
	void _cell_collapsed(Object *in_obj);
	void _tree_scroll_to_item(ObjectID in_item_id, bool in_center_on_item);
	void _update_marking_list(const HashSet<Entity *> &in_marked);
	void _empty_clicked(const Vector2 &in_pos_arg, MouseButton in_button);
	void _rmb_select(const Vector2 &in_pos_arg, MouseButton in_button = MouseButton::RIGHT);

	// stage_editor_sync.cpp
	void _adopt_scene(Entity *in_scene);
	void _rebuild_rows();
	void _update_node_subtree(Entity *in_node_arg, TreeItem *in_parent, bool in_force = false);
	StageNodeCache::Row *_obtain_row(Entity *in_node_arg, TreeItem *in_parent, bool &r_is_new);
	void _grey_out_if_not_allowed(Entity *in_node_arg, TreeItem *in_item);
	void _update_node_path(Entity *in_node_arg);
	void _update_if_clean();
	void _compute_hash(Entity *in_node_arg, uint64_t &hash);
	void _reset();
	void _test_update_tree();
	void _stage_changed();
	void _stage_run_mode_changed();
	void _node_child_order_changed(Entity *in_node_arg);
	void _node_editor_state_changed(Entity *in_node_arg);
	void _node_script_changed(Entity *in_node_arg);
	void _node_added(Entity *in_node_arg);
	void _node_removed(Entity *in_node_arg);
	void _node_renamed(Entity *in_node_arg);
	void _warning_changed(Entity *in_for_node);

	// stage_editor_rows.cpp
	void _update_node(Entity *in_node_arg, TreeItem *in_item, bool in_part_of_subscene);
	void _reset_row(Entity *in_node_arg, TreeItem *in_item, bool in_part_of_subscene);
	void _watch_node(Entity *in_node_arg);
	void _add_signal_script_button(Entity *in_node_arg, TreeItem *in_item);
	Color _editor_color(const StringName &in_name) const;
	void _tint_row(Entity *in_node_arg, TreeItem *in_item, bool in_part_of_subscene);
	void _label_marked(Entity *in_node_arg, TreeItem *in_item);
	void _tint_for_connecting(Entity *in_node_arg, TreeItem *in_item);
	void _tint_under_marked(Entity *in_node_arg, TreeItem *in_item);
	void _add_warning_button(Entity *in_node_arg, TreeItem *in_item);
	void _add_unique_name_button(Entity *in_node_arg, TreeItem *in_item);
	void _add_link_button(Entity *in_node_arg, TreeItem *in_item);
	void _watch_description(Entity *in_node_arg, TreeItem *in_item);
	void _add_script_button(Entity *in_node_arg, TreeItem *in_item);
	void _add_toggle_buttons(Entity *in_node_arg, TreeItem *in_item);
	void _add_visibility_button(Entity *in_node_arg, TreeItem *in_item);
	void _add_pin_button(Entity *in_node_arg, TreeItem *in_item);
	void _select_row(Entity *in_node_arg, TreeItem *in_item);
	void _add_open_scene_button(TreeItem *in_item);
	void _update_node_tooltip(Entity *in_node_arg, TreeItem *in_item);
	void _queue_update_node_tooltip(Entity *in_node_arg, TreeItem *in_item);
	void _node_visibility_changed(Entity *in_node_arg);
	void _update_visibility_color(Entity *in_node_arg, TreeItem *in_item);
	void _set_item_custom_color(TreeItem *in_item, Color in_color);
	void _draw_kind_names();

	// stage_editor_buttons.cpp
	void _cell_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);
	void _press_open_scene(Entity *in_node_arg);
	void _press_open_script(Entity *in_node_arg);
	void _press_visibility(Entity *in_node_arg);
	void _press_lock(Entity *in_node_arg);
	void _press_group(Entity *in_node_arg);
	void _press_pin(Entity *in_node_arg);
	void _press_warning(Entity *in_node_arg);
	void _press_dock_link(Entity *in_node_arg, bool in_groups);
	void _press_unique_name(Entity *in_node_arg);
	void _update_ask_before_revoking_unique_name();
	void _revoke_unique_name();
	void _toggle_visible(Entity *in_node_arg);
	void _gui_input(const Ref<InputEvent> &in_event);
	void _visibility_drag_button(const Ref<InputEventMouseButton> &in_button);
	void _visibility_drag_motion(const Ref<InputEventMouseMotion> &in_motion);
	void _reset_visibility_drag();

	// stage_editor_filter.cpp
	void _update_filter(bool in_scroll_to_selected = false);
	bool _filter_item(TreeItem *in_item, bool in_scroll_to_selected, TreeItem *&out_last_selected);
	bool _item_matches_terms(TreeItem *in_item, const PackedStringArray &in_terms);
	void _restore_hidden_children(Entity *in_node_arg, TreeItem *in_item);
	void _hoist_out_of_filtered(TreeItem *in_item);
	void _move_items_up(TreeItem *in_from, TreeItem *in_to, TreeItem *in_after);
	void _grey_out_filtered(TreeItem *in_item);
	void _show_as_match(TreeItem *in_item);
	void _note_selected_match(TreeItem *in_item, bool in_scroll_to_selected, TreeItem *&out_last_selected);

	// stage_editor_rename.cpp
	void _edited();
	void _rename_selected(TreeItem *in_first, TreeItem *in_edited);
	String _resolve_new_name(Entity *in_node_arg, const String &in_name_arg) const;
	void _apply_new_name(Entity *in_node_arg, TreeItem *in_item, const String &in_name_arg, bool in_make_unique);
	void _reject_taken_unique_name(Entity *in_node_arg, TreeItem *in_item, const String &in_name_arg);
	void _make_name_unique(Entity *in_node_arg);
	void _commit_rename(Entity *in_node_arg, TreeItem *in_item, const String &in_name_arg, bool in_make_unique);

	// stage_editor_drag.cpp
	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	Control *_make_drag_preview(const Vector<Entity *> &in_nodes, const Vector<Ref<Texture2D>> &in_icons);
	bool _can_drop_files(TreeItem *in_item, const Point2 &in_point, const Vector<String> &in_files) const;
	bool _can_drop_nodes(TreeItem *in_item, const Point2 &in_point, const Array &in_nodes) const;
	bool _has_drop_selection(TreeItem *in_item, const Point2 &in_point) const;
	bool _is_script_type(const StringName &in_type_arg) const;
	Ref<Resource> _listed_script(Dictionary in_data_arg) const;
	void _drop_listed_script(Ref<Resource> in_script, Entity *in_target);

public:
	// Public for use as signal callback.
	void _update_tree(bool in_scroll_to_selected = false);

	void rename_node(Entity *in_node_arg, const String &in_name_arg, TreeItem *in_item = nullptr);

	void set_filter(const String &in_filter);
	String get_filter() const;
	String get_filter_term_warning();
	void set_show_all_nodes(bool in_show_all_nodes);

	void set_as_scene_tree_dock();
	void set_display_foreign_nodes(bool in_display);

	void set_marked(const HashSet<Entity *> &in_marked, bool in_selectable = true, bool in_children_selectable = true);
	void set_marked(Entity *in_marked, bool in_selectable = true, bool in_children_selectable = true);
	void set_selected(Entity *in_node_arg, bool in_emit_selected = true);
	Entity *get_selected();
	void set_can_rename(bool in_can_rename) { can_rename = in_can_rename; }
	void set_editor_selection(EditorSelection *in_selection);
	TreeItem *get_node_item(Entity *in_node_arg) const;

	void set_show_enabled_subscene(bool in_show) { show_enabled_subscene = in_show; }
	void set_valid_types(const Vector<StringName> &in_valid);
	void clear_cache();

	inline void update_tree() { _update_tree(); }

	void set_auto_expand_selected(bool in_auto, bool in_update_settings);
	void set_hide_filtered_out_parents(bool in_hide, bool in_update_settings);
	void set_accessibility_warnings(bool in_enable, bool in_update_settings);
	void set_connect_to_script_mode(bool in_enable);
	void set_connecting_signal(bool in_enable);
	void set_update_when_invisible(bool in_enable);

	Tree *get_scene_tree() { return tree; }
	// How many things a stage tree lists, in words.
	[[nodiscard]] static String describe_rows(const Tree *in_tree);

	void update_warning();

	StageEditor(bool in_label = true, bool in_can_rename = false, bool in_can_open_instance = false);
};
