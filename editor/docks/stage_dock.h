/**************************************************************************/
/*  stage_dock.h                                                          */

#pragma once

#include "editor/docks/editor_dock.h"
#include "editor/scene/stage_editor.h"
#include "editor/script/script_create_dialog.h"
#include "scene/resources/animation.h"

class Label;
class MenuButton;
class CheckBox;
class PanelContainer;
class VBoxContainer;
class TextureRect;
class StyleBoxFlat;
class AnimationMixer;
class MultiEntityEdit;
class EditorUndoRedoManager;
class EditorData;
class EditorSelection;
class RenameDialog;
class ReparentDialog;
class ShaderCreateDialog;
class Shader;
class ShaderMaterial;

class StageDock : public EditorDock {
	ORBLIT_CLASS(StageDock, EditorDock);

	// Ids of the entries in the context menu and the toolbar. They only live in menus,
	// so the order carries no meaning.
	enum Tool {
		// Adding and removing entities.
		TOOL_NEW,
		TOOL_INSTANTIATE,
		TOOL_DUPLICATE,
		TOOL_ERASE,
		TOOL_CHANGE_TYPE,
		// Clipboard.
		TOOL_CUT,
		TOOL_COPY,
		TOOL_PASTE,
		TOOL_PASTE_AS_SIBLING,
		TOOL_PASTE_AS_REPLACEMENT,
		// Names and scripts.
		TOOL_RENAME,
		TOOL_BATCH_RENAME,
		TOOL_ATTACH_SCRIPT,
		TOOL_EXTEND_SCRIPT,
		TOOL_DETACH_SCRIPT,
		TOOL_TOGGLE_SCENE_UNIQUE_NAME,
		// Position in the tree.
		TOOL_MOVE_UP,
		TOOL_MOVE_DOWN,
		TOOL_MAKE_ROOT,
		TOOL_REPARENT_TO_NEW_NODE,
		TOOL_REPARENT,
		// Scenes and instances.
		TOOL_NEW_SCENE_FROM,
		TOOL_SCENE_OPEN,
		TOOL_SCENE_OPEN_INHERITED,
		TOOL_SCENE_MAKE_LOCAL,
		TOOL_SCENE_EDITABLE_CHILDREN,
		TOOL_SCENE_USE_PLACEHOLDER,
		TOOL_SCENE_CLEAR_INHERITANCE,
		TOOL_SCENE_CLEAR_INHERITANCE_CONFIRM,
		// Looking at the selection.
		TOOL_EXPAND_COLLAPSE,
		TOOL_MULTI_EDIT,
		TOOL_COPY_ENTITY_PATH,
		TOOL_SHOW_IN_FILE_SYSTEM,
		TOOL_OPEN_DOCUMENTATION,
		// Roots of a new scene.
		TOOL_CREATE_FAVORITE,
		TOOL_CREATE_USER_INTERFACE,
		TOOL_CREATE_3D_SCENE,
		TOOL_CREATE_2D_SCENE,
		// Options of the tree menu.
		TOOL_AUTO_EXPAND,
		TOOL_ACCESSIBILITY_WARNINGS,
		TOOL_HIDE_FILTERED_OUT_PARENTS,
		TOOL_CENTER_PARENT,
	};

	// Menu ids from here on belong to the subresource list.
	enum {
		EDIT_SUBRESOURCE_BASE = 100
	};

	// Share the menus with the Tool enum, so the ids start where the tools stop.
	enum FilterMenuItems {
		FILTER_BY_TYPE = 64,
		FILTER_BY_GROUP,
	};

	enum ReplaceOwnerMode {
		MODE_BIDI,
		MODE_DO,
		MODE_UNDO
	};

	enum ItemCheckState {
		STATE_CHECKED = 1,
		STATE_UNCHECKED = 0,
		STATE_INDETERMINATE = -1,
	};

	struct ThemeCache {
		Ref<StyleBoxFlat> item_highlight;
	} theme_cache;

	// Everything one rename pass needs to know. The maps are owned by the caller.
	struct RenameArgs {
		Entity *base = nullptr;
		HashMap<Entity *, EntityPath> *renames = nullptr;
		HashMap<Ref<Animation>, HashSet<int>> *remaining = nullptr;
		LocalVector<Pair<StringName, StringName>> *group_renames = nullptr;
	};

	// The entity that gets swapped out, the one that takes its place and what went wrong while swapping.
	struct NodeSwap {
		Entity *old_node = nullptr;
		Entity *new_node = nullptr;
		String warning;
	};

	struct ReparentJob;
	struct MenuState;
	struct PasteTarget;

	using LocalResourceRemap = HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>>;

	// Scene and selection.
	Entity *scene_root = nullptr;
	Entity *edited_scene = nullptr;
	LocalVector<ObjectID> node_previous_selection;
	EditorSelection *editor_selection = nullptr;
	EditorData *editor_data = nullptr;
	Entity *pending_click_select = nullptr;
	bool tree_clicked = false;

	// Widgets of the dock.
	MarginContainer *main_mc = nullptr;
	PanelContainer *button_panel = nullptr;
	StageEditor *scene_tree = nullptr;
	Tree *remote_tree = nullptr;
	Button *edit_local, *edit_remote;
	LineEdit *filter = nullptr;
	PopupMenu *filter_quick_menu = nullptr;
	MenuButton *button_tree_menu = nullptr;
	Button *button_create_script = nullptr;
	Button *button_extend_script = nullptr;
	Button *button_detach_script = nullptr;
	Button *button_add = nullptr;
	Label *thing_count = nullptr;
	Button *button_instance = nullptr;
	Button *button_clipboard = nullptr;

	// The page that shows while the scene has no root.
	VBoxContainer *create_root_dialog = nullptr;
	VBoxContainer *beginner_node_shortcuts = nullptr;
	VBoxContainer *favorite_node_shortcuts = nullptr;
	Button *node_shortcuts_toggle = nullptr;
	Button *button_custom = nullptr;
	Button *button_ui = nullptr;
	Button *button_3d = nullptr;
	Button *button_2d = nullptr;
	String selected_favorite_root;

	// Menus.
	PopupMenu *menu = nullptr;
	PopupMenu *menu_properties = nullptr;
	PopupMenu *menu_subresources = nullptr;
	Vector<ObjectID> subresources;

	// Dialogs.
	CreateDialog *create_dialog = nullptr;
	RenameDialog *rename_dialog = nullptr;
	ReparentDialog *reparent_dialog = nullptr;
	ScriptCreateDialog *script_create_dialog = nullptr;
	ShaderCreateDialog *shader_create_dialog = nullptr;
	EditorFileDialog *new_scene_from_dialog = nullptr;
	AcceptDialog *accept = nullptr;
	ConfirmationDialog *placeholder_editable_instance_remove_dialog = nullptr;
	ConfirmationDialog *editable_instance_remove_dialog = nullptr;
	ConfirmationDialog *delete_dialog = nullptr;
	CheckBox *delete_tracks_checkbox = nullptr;
	Label *delete_dialog_label = nullptr;
	ConfirmationDialog *clear_inherit_confirm = nullptr;
	Ref<ShaderMaterial> selected_shader_material;

	// State of the clipboard.
	List<Entity *> node_clipboard;
	HashSet<Entity *> node_clipboard_edited_scene_owned;
	String clipboard_source_scene;
	HashMap<String, LocalResourceRemap> clipboard_resource_remap;

	// State of hovering and dragging.
	Timer *inspect_hovered_node_delay = nullptr;
	TreeItem *tree_item_inspected = nullptr;
	Entity *node_hovered_now = nullptr;
	Entity *node_hovered_previously = nullptr;
	Object *edited_object_at_drag_start = nullptr;
	bool scene_tree_drag_active = false;
	Entity *property_drop_node = nullptr;
	String resource_drop_path;
	ObjectID highlighted_item;
	float highlight_timer = 0;

	int current_option = 0;
	bool update_script_button_queued = false;
	bool determine_path_automatically = true;
	bool profile_allow_script_editing = true;
	bool profile_allow_editing = true;
	bool first_enter = true;

	static StageDock *singleton;

	// Tool dispatch and the handler of each tool.
	void _tool_selected(int in_tool, bool in_confirm_override = false);
	void _tool_batch_rename();
	void _tool_rename();
	void _tool_new_node();
	void _tool_instantiate();
	void _tool_expand_collapse();
	void _tool_copy(bool in_cut);
	void _tool_paste_as_replacement();
	void _tool_change_type();
	void _tool_detach_script();
	void _tool_move(bool in_down);
	void _tool_reparent();
	void _tool_make_root();
	void _tool_multi_edit();
	void _tool_erase(bool in_confirm_override);
	void _tool_new_scene_from();
	void _tool_inspect_selection(int in_tool);
	void _tool_toggle_option(int in_tool);
	void _tool_editable_children();
	void _tool_use_placeholder();
	void _tool_make_local();
	void _tool_scene_inheritance(int in_tool);
	void _tool_toggle_unique_name();
	void _tool_create_root(int in_tool);
	void _tool_extra(int in_tool);
	void _tool_duplicate();
	void _property_selected(int in_idx_arg);
	void _notify(const String &in_text);
	[[nodiscard]] Entity *_first_selected() const;
	[[nodiscard]] bool _is_at_move_limit(const Entity *in_entity, bool in_down) const;
	[[nodiscard]] String _make_root_problem(Entity *in_node, Entity *in_root) const;
	[[nodiscard]] String _describe_deletion(const List<Entity *> &in_picked, bool in_confirm_override, bool in_has_tracks);
	[[nodiscard]] String _save_branch_problem(const List<Entity *> &in_picked) const;
	void _enable_unique_names(const List<Entity *> &in_nodes);
	void _disable_unique_names(const List<Entity *> &in_nodes);
	Entity *_create_favorite_root();
	Entity *_create_default_root(int in_tool);
	void _queue_duplicate(Entity *in_source, Entity *in_copy, const HashMap<const Entity *, Entity *> &in_copies, HashMap<const Entity *, Entity *> &in_insert_after);

	// Creating and deleting.
	void _create();
	void _create_new_nodes();
	void _create_change_type();
	void _create_reparent_to_new();
	void _center_new_parent(Entity *in_parent, const Vector<Entity *> &in_children);
	Entity *_do_create(Entity *in_parent);
	Entity *_do_create_multi(Ref<MultiEntityEdit> in_parent);
	void _post_do_create(Entity *in_child);
	void _post_do_create_multi(Ref<MultiEntityEdit> in_child);
	void _delete_confirm(bool in_cut = false);
	void _queue_scene_removal(EditorUndoRedoManager *in_history);
	void _queue_node_removal(EditorUndoRedoManager *in_history, List<Entity *> &io_selection, bool in_cut);

	// Replacing an entity by another one.
	void _replace_node(Entity *in_node_arg, Entity *in_by_node, bool in_keep_properties = true);
	Entity *_make_default_twin(const Entity *in_old, const Ref<Script> &in_custom_script);
	void _copy_changed_properties(Entity *in_old, Entity *in_new, const Ref<Script> &in_custom_script);
	void _carry_over_signals(Entity *in_old, Entity *in_new);
	void _replace_in_tree(Entity *in_base, NodeSwap &io_swap);
	void _replace_in_property(Entity *in_base, const PropertyInfo &in_info, NodeSwap &io_swap);
	bool _check_node_recursive(Variant &out_variant, NodeSwap &io_swap, const String &in_type_hint);
	bool _swap_object_variant(Variant &out_variant, NodeSwap &io_swap, const String &in_type_hint);

	// Branches saved as scenes.
	void _new_scene_from(const String &in_file);
	Entity *_duplicate_branch_for_scene(Entity *in_base);
	void _reset_branch_transform(Entity *in_copy);
	void _set_node_owner_recursive(Entity *in_node_arg, Entity *in_owner, const HashMap<const Entity *, Entity *> &in_inverse_duplimap);
	void _replace_with_branch_scene(const String &in_file, Entity *in_base);
	void _connect_persisted_signals(Entity *in_base, Entity *in_instance);
	Entity *_load_scene_instance(const String &in_file);
	Entity *_make_audio_player(const String &in_path, const StringName &in_type);
	void _queue_added_child(Entity *in_parent, Entity *in_child, int in_position);
	void _queue_live_debug_add(Entity *in_parent, const StringName &in_method, const String &in_source, const String &in_name);
	bool _cyclical_dependency_exists(const String &in_target_scene_path, Entity *in_desired_node);
	bool _track_inherit(const String &in_target_scene_path, Entity *in_desired_node);

	// Moving entities.
	void _node_reparent(EntityPath in_path, bool in_keep_global_xform);
	void _do_reparent(Entity *in_new_parent, int in_position_in_parent, Vector<Entity *> in_nodes, bool in_keep_global_xform);
	bool _can_reparent_to(Entity *in_new_parent, int in_position, const Vector<Entity *> &in_sorted) const;
	static void _fix_renamed_entity_path(StringName in_node_name, Entity *in_entity, HashMap<Entity *, EntityPath> &io_renames);
	void _queue_reparent(ReparentJob &io_job, Entity *in_entity);
	void _queue_reparent_undo(const ReparentJob &in_job, Entity *in_entity);
	void _reparent_nodes_to_root(Entity *in_root, const Array &in_nodes, Entity *in_owner);
	void _reparent_nodes_to_paths_with_transform_and_name(Entity *in_root, const Array &in_nodes, const Array &in_paths, const Array &in_transforms, const Array &in_names, Entity *in_owner);
	void _make_owners_map(Entity *in_node_arg, Dictionary &out_owners_arg);
	void _apply_owners_map(Entity *in_node_arg, const Dictionary &in_owners);
	void _set_owners(Entity *in_owner, const Array &in_nodes);
	void _node_replace_owner(Entity *in_base, Entity *in_node_arg, Entity *in_root, ReplaceOwnerMode in_mode = MODE_BIDI);
	void _node_strip_signal_inheritance(Entity *in_node_arg);
	bool _validate_no_foreign_selected(const List<Entity *> &in_selected);
	bool _validate_no_instance_selected(const List<Entity *> &in_selected);

	// Instances of other scenes.
	void _toggle_editable_children(List<Entity *> &in_nodes, ItemCheckState in_current_state = STATE_INDETERMINATE);
	void _toggle_editable_children_from_selection();
	void _toggle_placeholder_from_selection();
	void _queue_editable_off(Entity *in_instance);
	bool _is_external(Entity *in_node_arg) const;
	bool _is_top_level(Entity *in_node_arg) const;
	ItemCheckState _is_editable_children(List<Entity *> &in_nodes);
	ItemCheckState _is_placeholder(List<Entity *> &in_nodes);
	ItemCheckState _is_unique_name(List<Entity *> &in_nodes);
	static ItemCheckState _state_from_counts(int in_checked, int in_total);
	void _keep_instances_below_scene(List<Entity *> &io_nodes) const;

	// Renaming and the paths that follow a rename.
	void _node_prerenamed(Entity *in_node_arg, const String &in_new_name);
	bool _has_tracks_to_delete(Entity *in_node_arg, List<Entity *> &in_to_delete) const;
	void _check_object_properties_recursive(Entity *in_root_node, Object *in_obj, HashMap<Entity *, EntityPath> *in_renames, bool in_inside_resource = false) const;
	bool _check_node_path_recursive(Entity *in_root_node, Variant &out_variant, HashMap<Entity *, EntityPath> *in_renames, bool in_inside_resource = false) const;
	bool _check_array_paths(Entity *in_root_node, Variant &io_variant, HashMap<Entity *, EntityPath> *in_renames, bool in_inside_resource) const;
	bool _check_dictionary_paths(Entity *in_root_node, Variant &io_variant, HashMap<Entity *, EntityPath> *in_renames, bool in_inside_resource) const;
	void _rename_mixer_tracks(AnimationMixer *in_mixer, const RenameArgs &in_args);

	// Selection and the script buttons.
	void _selection_changed();
	void _node_selected();
	void _node_renamed();
	void _push_item(Object *in_object);
	void _handle_select(Entity *in_node_arg);
	void _queue_update_script_button();
	void _update_script_button();
	void _cancel_highlight();
	void _script_created(Ref<Script> in_script);
	void _shader_created(Ref<Shader> in_shader);
	void _script_creation_closed();
	void _shader_creation_closed();
	void _queue_script_swap(Entity *in_target, const Ref<Script> &in_script);
	[[nodiscard]] String _default_script_path(const Entity *in_entity) const;
	[[nodiscard]] String _script_base_name(const Entity *in_entity, const Ref<Script> &in_existing) const;
	[[nodiscard]] String _default_shader_path() const;
	void _load_request(const String &in_path);
	void _script_open_request(const Ref<Script> &in_script);

	// Dropping files and entities.
	void _normalize_drop(Entity *&io_node, int &out_position, int in_type_arg);
	void _nodes_dragged(const Array &in_nodes, Entity *in_to_node, int in_type_arg);
	void _files_dropped(const Vector<String> &in_files_arg, Entity *in_to_node, int in_type_arg);
	void _script_dropped(const String &in_file, Entity *in_to_node);
	void _quick_open(const String &in_file_path);
	void _perform_property_drop(Entity *in_node_arg, const String &in_property, Ref<Resource> in_res);
	void _perform_instantiate_scenes(const Vector<String> &in_files_arg, Entity *in_parent, int in_pos_arg);
	void _perform_create_audio_stream_players(const Vector<String> &in_files_arg, Entity *in_parent, int in_pos_arg);
	[[nodiscard]] List<String> _find_drop_properties(const Entity *in_target, const StringName &in_type) const;
	void _popup_drop_properties(Entity *in_target, const String &in_path, const List<String> &in_properties);
	[[nodiscard]] String _custom_type_name(const Ref<Script> &in_type_script);
	void _instantiate_dropped_script(const String &in_file, const Ref<Script> &in_script, Entity *in_parent);
	void _attach_dropped_script(const Ref<Script> &in_script, Entity *in_target);

	// Hovering and drawing.
	void _nodes_drag_begin();
	void _handle_hover_to_inspect();
	void _inspect_hovered_node();
	void _reset_hovering_timer();
	void _scene_tree_gui_input(Ref<InputEvent> in_event);
	void _scene_tree_draw();
	void _scene_tree_item_selected();
	bool _run_custom_shortcut(const Ref<InputEvent> &in_event);
	void _end_drag();
	void _finish_drag_to_inspector();
	void _advance_highlight();

	// Context menu and tree menu.
	void _tree_rmb(const Vector2 &in_menu_pos);
	void _menu_add_tool(const StringName &in_icon, const String &in_shortcut, int in_tool);
	void _menu_show_check_state(ItemCheckState in_state);
	void _menu_add_plugin_options(const List<Entity *> &in_selection);
	void _menu_popup_at(const Vector2 &in_position);
	void _menu_fill_for_nothing();
	void _menu_add_start(MenuState &io_state, const List<Entity *> &in_selection);
	void _menu_add_clipboard(MenuState &io_state, const List<Entity *> &in_selection);
	void _menu_add_paste_entries(const MenuState &in_state, const List<Entity *> &in_selection);
	void _menu_add_script_entries(MenuState &io_state, const List<Entity *> &in_everything);
	void _menu_add_edit_entries(MenuState &io_state, const List<Entity *> &in_selection, const List<Entity *> &in_everything);
	void _menu_add_scene_entries(MenuState &io_state, const List<Entity *> &in_selection, List<Entity *> &in_everything);
	void _menu_add_instance_entries(MenuState &io_state, List<Entity *> &in_everything);
	void _menu_add_unique_name(MenuState &io_state, List<Entity *> &in_everything);
	void _menu_add_closing(MenuState &io_state, const List<Entity *> &in_selection, const List<Entity *> &in_everything);
	void _add_children_to_popup(Object *in_obj, int in_depth);
	void _add_subresource_item(Object *in_resource, const PropertyInfo &in_info, int in_depth);
	void _setup_tree_menu();
	void _update_tree_menu();
	void _filter_changed(const String &in_filter);
	void _filter_gui_input(const Ref<InputEvent> &in_event);
	void _filter_option_selected(int option);
	void _append_filter_options_to(PopupMenu *in_menu);
	void _list_all_subresources(PopupMenu *in_menu);
	void _gather_resources(Entity *in_node_arg, List<Pair<Ref<Resource>, Entity *>> &out_resources);
	void _add_resource_group(PopupMenu *in_menu, const String &in_type, const List<Pair<Ref<Resource>, Entity *>> &in_group, HashMap<Ref<Resource>, int> &io_uses);
	[[nodiscard]] bool _is_local_subresource(const Ref<Resource> &in_resource) const;
	void _edit_subresource(int in_idx_arg, const PopupMenu *in_from_menu);

	// Clipboard and paste.
	void _clear_clipboard();
	[[nodiscard]] PasteTarget _find_paste_target(bool in_as_sibling) const;
	void _begin_paste_action(const PasteTarget &in_target, bool in_as_sibling);
	LocalResourceRemap &_prepare_clipboard_remap();
	[[nodiscard]] List<Entity *> _clipboard_owned_copies(const HashMap<const Entity *, Entity *> &in_copies, const Entity *in_top) const;
	Entity *_queue_paste_of(Entity *in_source, PasteTarget &io_target, LocalResourceRemap &io_remaps);
	void _detach_children_for_replacement(Entity *in_selected, Dictionary &out_owners, LocalVector<Entity *> &out_children);
	void _queue_replacement_paste(Entity *in_clipboard_node, Entity *in_selected);

	// Building the dock.
	void _register_shortcuts();
	HBoxContainer *_build_toolbar();
	Button *_make_toolbar_button(HBoxContainer *in_row, int in_tool, const String &in_tooltip, const String &in_shortcut);
	void _build_tree_switch(VBoxContainer *in_column);
	Button *_make_switch_button(HBoxContainer *in_row, const String &in_text, const Callable &in_pressed);
	void _build_tree_page(VBoxContainer *in_column);
	void _build_thing_count(VBoxContainer *in_column);
	void _build_dialogs();
	void _build_delete_dialog();
	ConfirmationDialog *_make_fixed_confirm(const Callable &in_confirmed);
	void _build_popup_menus();
	void _build_create_root_page();
	Button *_make_root_button(VBoxContainer *in_column, const String &in_text, const StringName &in_icon, int in_tool);
	void _connect_editor_plugins();
	void _apply_tree_settings();
	void _apply_theme_icons();

	// The page that shows without a scene root, and the feature profile.
	void _remote_tree_selected();
	void _local_tree_selected();
	void _update_create_root_dialog(bool in_initializing = false);
	void _update_create_root_dialog_visibility();
	void _update_thing_count();
	void _favorite_root_selected(const String &in_class);
	bool _fill_favorite_buttons();
	void _feature_profile_changed();

	static void _update_configuration_warning();
	static Dictionary _get_context_data(const List<Entity *> &in_selected_nodes);

public:
	static StageDock *get_singleton() { return singleton; }

protected:
	void _notification(int in_what);
	static void register_members();

	virtual void input(const Ref<InputEvent> &in_event) override;
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;

public:
	StageDock(Entity *in_scene_root, EditorSelection *in_editor_selection, EditorData &in_editor_data);
	~StageDock();

	StageEditor *get_tree_editor() { return scene_tree; }
	EditorData *get_editor_data() { return editor_data; }
	ScriptCreateDialog *get_script_create_dialog() {
		return script_create_dialog;
	}

	void set_edited_scene(Entity *in_scene_arg);
	void add_root_entity(Entity *in_node_arg);
	void instantiate(const String &in_file);
	void instantiate_scenes(const Vector<String> &in_files_arg, Entity *in_parent = nullptr);

	void set_selection(const Vector<Entity *> &in_nodes);
	void set_selected(Entity *in_node_arg, bool in_emit_selected = false);
	void clear_previous_node_selection();
	void highlight_node(Entity *in_node_arg);
	void _focus_node();

	String get_filter();
	void set_filter(const String &in_filter);
	void save_branch_to_file(const String &in_directory);

	void fill_path_renames(Entity *in_node_arg, Entity *in_new_parent, HashMap<Entity *, EntityPath> *in_renames);
	void perform_node_renames(Entity *in_base, HashMap<Entity *, EntityPath> *in_renames, HashMap<Ref<Animation>, HashSet<int>> *out_rem_anims = nullptr, LocalVector<Pair<StringName, StringName>> *out_folded_group_renames = nullptr);
	void perform_node_replace(Entity *in_base, Entity *in_node_arg, Entity *in_by_node);
	void replace_node(Entity *in_node_arg, Entity *in_by_node);

	void add_remote_tree_editor(Tree *in_remote);
	void show_remote_tree();
	void hide_remote_tree();
	void show_tab_buttons();
	void hide_tab_buttons();

	void attach_script_to_selected(bool in_extend);
	void open_script_dialog(Entity *in_for_node, bool in_extend);
	void attach_shader_to_selected(int in_preferred_mode = -1);
	void open_shader_dialog(const Ref<ShaderMaterial> &in_for_material, int in_preferred_mode = -1);

	List<Entity *> paste_nodes(bool in_paste_as_sibling = false);
	void paste_node_as_replacement();
	List<Entity *> get_node_clipboard() const;
};
