/**************************************************************************/
/*  stage_dock.h                                                          */

#pragma once

#include "editor/docks/editor_dock.h"
#include "editor/scene/stage_editor.h"
#include "editor/script/script_create_dialog.h"
#include "scene/resources/animation.h"

class CheckBox;
class EditorData;
class EditorSelection;
class MenuButton;
class PanelContainer;
class RenameDialog;
class ReparentDialog;
class Shader;
class ShaderCreateDialog;
class ShaderMaterial;
class StyleBoxFlat;
class TextureRect;
class VBoxContainer;
class MultiEntityEdit;

class StageDock : public EditorDock {
	ORBLIT_CLASS(StageDock, EditorDock);

	enum Tool {
		TOOL_NEW,
		TOOL_INSTANTIATE,
		TOOL_EXPAND_COLLAPSE,
		TOOL_CUT,
		TOOL_COPY,
		TOOL_PASTE,
		TOOL_PASTE_AS_SIBLING,
		TOOL_PASTE_AS_REPLACEMENT,
		TOOL_RENAME,
		TOOL_BATCH_RENAME,
		TOOL_CHANGE_TYPE,
		TOOL_EXTEND_SCRIPT,
		TOOL_ATTACH_SCRIPT,
		TOOL_DETACH_SCRIPT,
		TOOL_MOVE_UP,
		TOOL_MOVE_DOWN,
		TOOL_DUPLICATE,
		TOOL_REPARENT,
		TOOL_REPARENT_TO_NEW_NODE,
		TOOL_MAKE_ROOT,
		TOOL_NEW_SCENE_FROM,
		TOOL_MULTI_EDIT,
		TOOL_ERASE,
		TOOL_COPY_ENTITY_PATH,
		TOOL_SHOW_IN_FILE_SYSTEM,
		TOOL_OPEN_DOCUMENTATION,
		TOOL_AUTO_EXPAND,
		TOOL_SCENE_EDITABLE_CHILDREN,
		TOOL_SCENE_USE_PLACEHOLDER,
		TOOL_SCENE_MAKE_LOCAL,
		TOOL_SCENE_OPEN,
		TOOL_SCENE_CLEAR_INHERITANCE,
		TOOL_SCENE_CLEAR_INHERITANCE_CONFIRM,
		TOOL_SCENE_OPEN_INHERITED,
		TOOL_TOGGLE_SCENE_UNIQUE_NAME,
		TOOL_CREATE_2D_SCENE,
		TOOL_CREATE_3D_SCENE,
		TOOL_CREATE_USER_INTERFACE,
		TOOL_CREATE_FAVORITE,
		TOOL_CENTER_PARENT,
		TOOL_HIDE_FILTERED_OUT_PARENTS,
		TOOL_ACCESSIBILITY_WARNINGS,
	};

	enum {
		EDIT_SUBRESOURCE_BASE = 100
	};

	struct ThemeCache {
		Ref<StyleBoxFlat> item_highlight;
	} theme_cache;

	Vector<ObjectID> subresources;

	int current_option = 0;

	MarginContainer *main_mc = nullptr;

	CreateDialog *create_dialog = nullptr;
	RenameDialog *rename_dialog = nullptr;

	Button *button_add = nullptr;
	Label *thing_count = nullptr;
	Button *button_instance = nullptr;
	Button *button_create_script = nullptr;
	Button *button_detach_script = nullptr;
	Button *button_extend_script = nullptr;
	MenuButton *button_tree_menu = nullptr;

	Button *node_shortcuts_toggle = nullptr;
	VBoxContainer *beginner_node_shortcuts = nullptr;
	VBoxContainer *favorite_node_shortcuts = nullptr;

	Button *button_2d = nullptr;
	Button *button_3d = nullptr;
	Button *button_ui = nullptr;
	Button *button_custom = nullptr;
	Button *button_clipboard = nullptr;

	PanelContainer *button_panel = nullptr;
	Button *edit_local, *edit_remote;
	StageEditor *scene_tree = nullptr;
	Tree *remote_tree = nullptr;

	void _tool_selected(int in_tool, bool in_confirm_override = false);
	void _property_selected(int in_idx_arg);

	Entity *property_drop_node = nullptr;
	String resource_drop_path;
	void _perform_property_drop(Entity *in_node_arg, const String &in_property, Ref<Resource> in_res);

	EditorData *editor_data = nullptr;
	EditorSelection *editor_selection = nullptr;
	LocalVector<ObjectID> node_previous_selection;
	bool update_script_button_queued = false;

	List<Entity *> node_clipboard;
	HashSet<Entity *> node_clipboard_edited_scene_owned;
	String clipboard_source_scene;
	HashMap<String, HashMap<Entity *, HashMap<Ref<Resource>, Ref<Resource>>>> clipboard_resource_remap;

	ScriptCreateDialog *script_create_dialog = nullptr;
	ShaderCreateDialog *shader_create_dialog = nullptr;
	AcceptDialog *accept = nullptr;
	ConfirmationDialog *delete_dialog = nullptr;
	Label *delete_dialog_label = nullptr;
	CheckBox *delete_tracks_checkbox = nullptr;
	ConfirmationDialog *editable_instance_remove_dialog = nullptr;
	ConfirmationDialog *placeholder_editable_instance_remove_dialog = nullptr;

	ReparentDialog *reparent_dialog = nullptr;
	EditorFileDialog *new_scene_from_dialog = nullptr;

	enum FilterMenuItems {
		FILTER_BY_TYPE = 64, // Used in the same menus as the Tool enum.
		FILTER_BY_GROUP,
	};

	LineEdit *filter = nullptr;
	PopupMenu *filter_quick_menu = nullptr;

	PopupMenu *menu = nullptr;
	PopupMenu *menu_subresources = nullptr;
	PopupMenu *menu_properties = nullptr;
	ConfirmationDialog *clear_inherit_confirm = nullptr;

	bool first_enter = true;

	void _create();
	Entity *_do_create(Entity *in_parent);
	Entity *_do_create_multi(Ref<MultiEntityEdit> in_parent);
	void _post_do_create(Entity *in_child);
	void _post_do_create_multi(Ref<MultiEntityEdit> in_child);
	Entity *scene_root = nullptr;
	Entity *edited_scene = nullptr;
	Entity *pending_click_select = nullptr;
	bool tree_clicked = false;

	VBoxContainer *create_root_dialog = nullptr;
	String selected_favorite_root;

	Ref<ShaderMaterial> selected_shader_material;

	void _add_children_to_popup(Object *in_obj, int in_depth);

	void _node_reparent(EntityPath in_path, bool in_keep_global_xform);
	void _do_reparent(Entity *in_new_parent, int in_position_in_parent, Vector<Entity *> in_nodes, bool in_keep_global_xform);

	void _make_owners_map(Entity *in_node_arg, Dictionary &out_owners_arg);
	void _apply_owners_map(Entity *in_node_arg, const Dictionary &in_owners);
	void _set_owners(Entity *in_owner, const Array &in_nodes);

	enum ReplaceOwnerMode {
		MODE_BIDI,
		MODE_DO,
		MODE_UNDO
	};

	enum ItemCheckState {
		STATE_INDETERMINATE = -1,
		STATE_UNCHECKED = 0,
		STATE_CHECKED = 1,
	};

	void _node_replace_owner(Entity *in_base, Entity *in_node_arg, Entity *in_root, ReplaceOwnerMode in_mode = MODE_BIDI);
	void _node_strip_signal_inheritance(Entity *in_node_arg);
	void _load_request(const String &in_path);
	void _script_open_request(const Ref<Script> &in_script);
	void _push_item(Object *in_object);
	void _handle_select(Entity *in_node_arg);

	bool _cyclical_dependency_exists(const String &in_target_scene_path, Entity *in_desired_node);
	bool _track_inherit(const String &in_target_scene_path, Entity *in_desired_node);

	void _node_selected();
	void _node_renamed();
	void _script_created(Ref<Script> in_script);
	void _shader_created(Ref<Shader> in_shader);
	void _script_creation_closed();
	void _shader_creation_closed();

	void _delete_confirm(bool in_cut = false);
	void _delete_dialog_closed();

	void _toggle_editable_children_from_selection();

	void _reparent_nodes_to_root(Entity *in_root, const Array &in_nodes, Entity *in_owner);
	void _reparent_nodes_to_paths_with_transform_and_name(Entity *in_root, const Array &in_nodes, const Array &in_paths, const Array &in_transforms, const Array &in_names, Entity *in_owner);
	void _toggle_editable_children(List<Entity *> &in_nodes, ItemCheckState in_current_state = STATE_INDETERMINATE);

	bool _is_external(Entity *in_node_arg) const;
	bool _is_top_level(Entity *in_node_arg) const;

	ItemCheckState _is_editable_children(List<Entity *> &in_nodes);
	ItemCheckState _is_placeholder(List<Entity *> &in_nodes);
	ItemCheckState _is_unique_name(List<Entity *> &in_nodes);

	void _toggle_placeholder_from_selection();

	void _node_prerenamed(Entity *in_node_arg, const String &in_new_name);

	void _nodes_drag_begin();

	void _handle_hover_to_inspect();
	void _inspect_hovered_node();
	void _reset_hovering_timer();
	Timer *inspect_hovered_node_delay = nullptr;
	TreeItem *tree_item_inspected = nullptr;
	Entity *node_hovered_now = nullptr;
	Entity *node_hovered_previously = nullptr;
	Object *edited_object_at_drag_start = nullptr;
	bool scene_tree_drag_active = false;

	ObjectID highlighted_item;
	float highlight_timer = 0;

	virtual void input(const Ref<InputEvent> &in_event) override;
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	void _scene_tree_gui_input(Ref<InputEvent> in_event);
	void _scene_tree_draw();
	void _scene_tree_item_selected();

	void _new_scene_from(const String &in_file);
	void _set_node_owner_recursive(Entity *in_node_arg, Entity *in_owner, const HashMap<const Entity *, Entity *> &in_inverse_duplimap);

	bool _validate_no_foreign_selected(const List<Entity *> &in_selected);
	bool _validate_no_instance_selected(const List<Entity *> &in_selected);
	void _selection_changed();
	void _update_script_button();
	void _queue_update_script_button();
	void _cancel_highlight();

	void _fill_path_renames(Vector<StringName> base_path, Vector<StringName> new_base_path, Entity *in_node_arg, HashMap<Entity *, EntityPath> *in_renames);
	bool _has_tracks_to_delete(Entity *in_node_arg, List<Entity *> &in_to_delete) const;

	void _normalize_drop(Entity *&to_node, int &to_pos, int in_type_arg);

	void _nodes_dragged(const Array &in_nodes, Entity *in_to_node, int in_type_arg);
	void _files_dropped(const Vector<String> &in_files_arg, Entity *in_to_node, int in_type_arg);
	void _script_dropped(const String &in_file, Entity *in_to_node);
	void _quick_open(const String &in_file_path);

	void _tree_rmb(const Vector2 &in_menu_pos);
	void _setup_tree_menu();
	void _update_tree_menu();

	void _filter_changed(const String &in_filter);
	void _filter_gui_input(const Ref<InputEvent> &in_event);
	void _filter_option_selected(int option);
	void _append_filter_options_to(PopupMenu *in_menu);

	void _perform_instantiate_scenes(const Vector<String> &in_files_arg, Entity *in_parent, int in_pos_arg);
	void _perform_create_audio_stream_players(const Vector<String> &in_files_arg, Entity *in_parent, int in_pos_arg);
	void _replace_with_branch_scene(const String &in_file, Entity *in_base);

	void _remote_tree_selected();
	void _local_tree_selected();

	void _update_create_root_dialog(bool in_initializing = false);
	void _update_create_root_dialog_visibility();
	void _update_thing_count();
	void _favorite_root_selected(const String &in_class);

	void _feature_profile_changed();

	void _clear_clipboard();
	void _create_remap_for_node(Entity *in_node_arg, HashMap<Ref<Resource>, Ref<Resource>> &out_remap);
	void _create_remap_for_resource(Ref<Resource> in_resource, HashMap<Ref<Resource>, Ref<Resource>> &out_remap);

	void _list_all_subresources(PopupMenu *in_menu);
	void _gather_resources(Entity *in_node_arg, List<Pair<Ref<Resource>, Entity *>> &out_resources);
	void _edit_subresource(int in_idx_arg, const PopupMenu *in_from_menu);

	bool profile_allow_editing = true;
	bool profile_allow_script_editing = true;
	bool determine_path_automatically = true;

	static void _update_configuration_warning();
	static Dictionary _get_context_data(const List<Entity *> &in_selected_nodes);

	bool _update_node_path(Entity *in_root_node, EntityPath &out_node_path, HashMap<Entity *, EntityPath> *in_renames) const;
	void _check_object_properties_recursive(Entity *in_root_node, Object *in_obj, HashMap<Entity *, EntityPath> *in_renames, bool in_inside_resource = false) const;
	bool _check_node_path_recursive(Entity *in_root_node, Variant &out_variant, HashMap<Entity *, EntityPath> *in_renames, bool in_inside_resource = false) const;
	bool _check_node_recursive(Variant &out_variant, Entity *in_node_arg, Entity *in_by_node, const String type_hint, String &out_warn_message);
	void _replace_node(Entity *in_node_arg, Entity *in_by_node, bool in_keep_properties = true);

private:
	static StageDock *singleton;

public:
	static StageDock *get_singleton() { return singleton; }

protected:
	void _notification(int in_what);
	static void register_members();

public:
	String get_filter();
	void set_filter(const String &in_filter);
	void save_branch_to_file(const String &in_directory);

	void _focus_node();

	void add_root_entity(Entity *in_node_arg);
	void set_edited_scene(Entity *in_scene_arg);
	void instantiate(const String &in_file);
	void instantiate_scenes(const Vector<String> &in_files_arg, Entity *in_parent = nullptr);
	void clear_previous_node_selection();
	void set_selection(const Vector<Entity *> &in_nodes);
	void set_selected(Entity *in_node_arg, bool in_emit_selected = false);
	void highlight_node(Entity *in_node_arg);
	void fill_path_renames(Entity *in_node_arg, Entity *in_new_parent, HashMap<Entity *, EntityPath> *in_renames);
	void perform_node_renames(Entity *in_base, HashMap<Entity *, EntityPath> *in_renames, HashMap<Ref<Animation>, HashSet<int>> *out_rem_anims = nullptr, LocalVector<Pair<StringName, StringName>> *out_folded_group_renames = nullptr);
	void perform_node_replace(Entity *in_base, Entity *in_node_arg, Entity *in_by_node);
	StageEditor *get_tree_editor() { return scene_tree; }
	EditorData *get_editor_data() { return editor_data; }

	void add_remote_tree_editor(Tree *in_remote);
	void show_remote_tree();
	void hide_remote_tree();
	void show_tab_buttons();
	void hide_tab_buttons();

	void replace_node(Entity *in_node_arg, Entity *in_by_node);

	void attach_script_to_selected(bool in_extend);
	void open_script_dialog(Entity *in_for_node, bool in_extend);

	void attach_shader_to_selected(int in_preferred_mode = -1);
	void open_shader_dialog(const Ref<ShaderMaterial> &in_for_material, int in_preferred_mode = -1);

	List<Entity *> paste_nodes(bool in_paste_as_sibling = false);
	void paste_node_as_replacement();
	List<Entity *> get_node_clipboard() const;

	ScriptCreateDialog *get_script_create_dialog() {
		return script_create_dialog;
	}

	StageDock(Entity *in_scene_root, EditorSelection *in_editor_selection, EditorData &in_editor_data);
	~StageDock();
};
