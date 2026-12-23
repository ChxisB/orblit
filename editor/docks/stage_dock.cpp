/**************************************************************************/
/*  stage_dock.cpp                                                        */

#include "stage_dock.h"

#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/stage_dock_selection_rules.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_paths.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/inspector/editor_property_name_processor.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel_container.h"

void StageDock::_property_selected(int in_idx_arg) {
	RETURN_IF_NULL(property_drop_node);
	_perform_property_drop(property_drop_node, menu_properties->get_item_metadata(in_idx_arg), ResourceLoader::load(resource_drop_path));
	property_drop_node = nullptr;
}

void StageDock::_perform_property_drop(Entity *in_node_arg, const String &in_property, Ref<Resource> in_res) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(vformat(TTR("Set %s"), in_property));
	history->add_do_property(in_node_arg, in_property, in_res);
	history->add_undo_property(in_node_arg, in_property, in_node_arg->get(in_property));
	history->commit_action();
}

void StageDock::add_root_entity(Entity *in_node_arg) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	EditorNode *editor = EditorNode::get_singleton();
	history->create_action_for_history(TTR("New Scene Root"), editor_data->get_current_edited_scene_history_id());
	history->add_do_method(editor, "set_edited_scene", in_node_arg);
	history->add_do_method(scene_tree, "update_tree");
	history->add_do_reference(in_node_arg);
	history->add_undo_method(editor, "set_edited_scene", (Object *)nullptr);
	history->commit_action();
}

void StageDock::_load_request(const String &in_path) {
	EditorNode::get_singleton()->open_scene(in_path);
	_local_tree_selected();
}

void StageDock::_script_open_request(const Ref<Script> &in_script) {
	EditorNode::get_singleton()->push_item_no_inspector(in_script.ptr());
}

void StageDock::_push_item(Object *in_object) {
	EditorNode *editor = EditorNode::get_singleton();
	Entity *entity = Object::cast_to<Entity>(in_object);

	// A null object is handled like an entity, so that the inspector clears.
	if (entity || !in_object) {
		editor->push_node_item(entity);
	} else {
		editor->push_item(in_object);
	}
	if (!in_object) {
		editor->hide_unused_editors(this);
	}
}

void StageDock::_handle_select(Entity *in_node_arg) {
	if (!tree_clicked) {
		_push_item(in_node_arg);
		return;
	}
	pending_click_select = in_node_arg;
}

void StageDock::_node_selected() {
	Entity *selected = scene_tree->get_selected();
	if (selected) {
		_handle_select(selected);
	}
}

void StageDock::_node_renamed() {
	_node_selected();
}

void StageDock::set_edited_scene(Entity *in_scene_arg) {
	edited_scene = in_scene_arg;
	scene_tree->set_selected(nullptr, false);
	_update_create_root_dialog_visibility();
}

void StageDock::clear_previous_node_selection() {
	for (const ObjectID &id : node_previous_selection) {
		if (Entity *entity = ObjectRegistry::get_instance<Entity>(id)) {
			entity->disconnect(CoreStringName(script_changed), member_callable(this, &StageDock::_queue_update_script_button));
		}
	}
	node_previous_selection.clear();
}

void StageDock::set_selection(const Vector<Entity *> &in_nodes) {
	if (StageSelectionRules::has_same_members(in_nodes, editor_selection->get_selection())) {
		return;
	}

	editor_selection->clear();
	for (Entity *entity : in_nodes) {
		editor_selection->add_entity(entity);
	}
}

void StageDock::set_selected(Entity *in_node_arg, bool in_emit_selected) {
	scene_tree->set_selected(in_node_arg, in_emit_selected);
}

void StageDock::highlight_node(Entity *in_node_arg) {
	TreeItem *item = scene_tree->get_node_item(in_node_arg);
	RETURN_IF_NULL(item);

	// The row has to be visible, so every row above it opens.
	for (TreeItem *ancestor = item->get_parent(); ancestor; ancestor = ancestor->get_parent()) {
		ancestor->set_collapsed(false);
	}

	highlighted_item = item->get_instance_id();
	highlight_timer = 3.5;

	Tree *tree = scene_tree->get_scene_tree();
	tree->scroll_to_item(item);
	tree->queue_redraw();
	set_internal_frame_enabled(true);
}

void StageDock::_setup_tree_menu() {
	PopupMenu *tree_menu = button_tree_menu->get_popup();

	struct TreeToggle {
		const char *label;
		int tool;
	};
	static const TreeToggle toggles[] = {
		{ TTRC("Auto Expand to Selected"), TOOL_AUTO_EXPAND },
		{ TTRC("Center Node on Reparent"), TOOL_CENTER_PARENT },
		{ TTRC("Hide Filtered Out Parents"), TOOL_HIDE_FILTERED_OUT_PARENTS },
	};
	for (const TreeToggle &toggle : toggles) {
		tree_menu->add_check_item(toggle.label, toggle.tool);
	}
	tree_menu->set_item_tooltip(tree_menu->get_item_index(TOOL_CENTER_PARENT), TTRC("If enabled, Reparent to New Node will create the new node in the center of the selected nodes, if possible."));

	tree_menu->add_separator();
	tree_menu->add_check_item(TTRC("Show Accessibility Warnings"), TOOL_ACCESSIBILITY_WARNINGS);

	PopupMenu *resources = heap_new(PopupMenu);
	resources->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	resources->connect("about_to_popup", member_callable(this, &StageDock::_list_all_subresources).bind(resources));
	resources->connect("index_pressed", member_callable(this, &StageDock::_edit_subresource).bind(resources));
	tree_menu->add_submenu_entity_item(TTRC("All Scene Sub-Resources"), resources);

	_append_filter_options_to(tree_menu);
}

void StageDock::_update_tree_menu() {
	struct TreeOption {
		int tool;
		const char *setting;
	};
	static const TreeOption options[] = {
		{ TOOL_AUTO_EXPAND, "docks/scene_tree/auto_expand_to_selected" },
		{ TOOL_CENTER_PARENT, "docks/scene_tree/center_node_on_reparent" },
		{ TOOL_HIDE_FILTERED_OUT_PARENTS, "docks/scene_tree/hide_filtered_out_parents" },
		{ TOOL_ACCESSIBILITY_WARNINGS, "docks/scene_tree/accessibility_warnings" },
	};

	PopupMenu *tree_menu = button_tree_menu->get_popup();
	for (const TreeOption &option : options) {
		tree_menu->set_item_checked(tree_menu->get_item_index(option.tool), GET_EDITOR_SETTING(option.setting));
	}
}

void StageDock::_filter_changed(const String &in_filter) {
	scene_tree->set_filter(in_filter);

	const String warning = scene_tree->get_filter_term_warning();
	if (warning.is_empty()) {
		filter->remove_theme_icon_override(CACHED_NAME("clear"));
		filter->set_tooltip_text(TTRC("Filter nodes by entering a part of their name, type (if prefixed with \"type:\" or \"t:\")\nor group (if prefixed with \"group:\" or \"g:\"). Filtering is case-insensitive."));
		return;
	}
	filter->add_theme_icon_override(CACHED_NAME("clear"), get_editor_theme_icon(CACHED_NAME("NodeWarning")));
	filter->set_tooltip_text(warning);
}

void StageDock::_filter_gui_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> click = in_event;
	if (click.is_null() || !click->is_pressed() || click->get_button_index() != MouseButton::MIDDLE) {
		return;
	}

	// The quick menu is made on the first middle click.
	if (!filter_quick_menu) {
		filter_quick_menu = heap_new(PopupMenu);
		filter_quick_menu->set_theme_type_variation("FlatMenuButton");
		_append_filter_options_to(filter_quick_menu);
		filter_quick_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &StageDock::_filter_option_selected));
		filter->add_child(filter_quick_menu);
	}

	PopupMenu *quick_menu = filter_quick_menu;
	quick_menu->set_position(get_screen_position() + get_local_mouse_position());
	quick_menu->reset_size();
	quick_menu->popup();
	quick_menu->grab_focus();
	accept_event();
}

void StageDock::_filter_option_selected(int in_option) {
	String prefix;
	if (in_option == FILTER_BY_TYPE) {
		prefix = "type";
	} else if (in_option == FILTER_BY_GROUP) {
		prefix = "group";
	}
	if (prefix.is_empty()) {
		return;
	}

	set_filter((get_filter() + " " + prefix + ":").strip_edges());
	filter->set_caret_column(filter->get_text().length());
	filter->grab_focus();
}

void StageDock::_append_filter_options_to(PopupMenu *in_menu) {
	if (in_menu->get_item_count() > 0) {
		in_menu->add_separator();
	}

	in_menu->add_item(TTRC("Filter by Type"), FILTER_BY_TYPE);
	in_menu->set_item_tooltip(-1, TTRC("Selects all Nodes of the given type.\nInserts \"type:\". You can also use the shorthand \"t:\"."));

	in_menu->add_item(TTRC("Filter by Group"), FILTER_BY_GROUP);
	in_menu->set_item_tooltip(-1, TTRC("Selects all Nodes belonging to the given group.\nIf empty, selects any Node belonging to any group.\nInserts \"group:\". You can also use the shorthand \"g:\"."));
}

String StageDock::get_filter() {
	return filter->get_text();
}

void StageDock::set_filter(const String &in_filter) {
	filter->set_text(in_filter);
	scene_tree->set_filter(in_filter);
}

void StageDock::save_branch_to_file(const String &in_directory) {
	new_scene_from_dialog->set_current_dir(in_directory);
	determine_path_automatically = false;
	_tool_selected(TOOL_NEW_SCENE_FROM);
}

void StageDock::_focus_node() {
	// The tree sends this on a double click of an icon, and nothing has to be selected then.
	Entity *target = scene_tree->get_selected();
	if (!target) {
		return;
	}

	if (!target->is_class("CanvasItem")) {
		Entity3DEditorPlugin *plugin = Object::cast_to<Entity3DEditorPlugin>(editor_data->get_editor_by_name("3D"));
		plugin->get_spatial_editor()->get_editor_viewport(0)->focus_selection();
		return;
	}
	CanvasItemEditorPlugin *plugin = Object::cast_to<CanvasItemEditorPlugin>(editor_data->get_editor_by_name("2D"));
	plugin->get_canvas_item_editor()->focus_selection();
}

void StageDock::add_remote_tree_editor(Tree *in_remote) {
	RETURN_IF(remote_tree != nullptr);
	main_mc->add_child(in_remote);
	remote_tree = in_remote;
	remote_tree->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_TOP);
	remote_tree->hide();
	remote_tree->connect("open", member_callable(this, &StageDock::_load_request));
}

void StageDock::show_remote_tree() {
	_remote_tree_selected();
}

void StageDock::hide_remote_tree() {
	_local_tree_selected();
}

void StageDock::show_tab_buttons() {
	button_panel->show();
}

void StageDock::hide_tab_buttons() {
	button_panel->hide();
}

void StageDock::_remote_tree_selected() {
	edit_local->set_pressed(false);
	edit_remote->set_pressed(true);

	main_mc->set_theme_type_variation("NoBorderHorizontalBottom");
	create_root_dialog->hide();
	scene_tree->hide();
	if (remote_tree) {
		remote_tree->show();
	}
	emit_signal(CACHED_NAME("remote_tree_selected"));
}

void StageDock::_local_tree_selected() {
	edit_local->set_pressed(true);
	edit_remote->set_pressed(false);

	if (remote_tree) {
		remote_tree->hide();
	}
	_update_create_root_dialog_visibility();
}

void StageDock::_update_thing_count() {
	thing_count->set_text(StageEditor::describe_rows(scene_tree->get_scene_tree()));
	// A count of the edited stage has no place under the remote tree or the first pick of a root.
	thing_count->set_visible(scene_tree->is_visible());
}

void StageDock::_update_create_root_dialog_visibility() {
	if (remote_tree && remote_tree->is_visible()) {
		return;
	}

	const bool has_root = edited_scene != nullptr;
	main_mc->set_theme_type_variation(has_root ? "NoBorderBottomPanel" : "");
	create_root_dialog->set_visible(!has_root);
	scene_tree->set_visible(has_root);
}

bool StageDock::_fill_favorite_buttons() {
	for (int i = 0; i < favorite_node_shortcuts->get_child_count(); i++) {
		favorite_node_shortcuts->get_child(i)->queue_destroy();
	}

	const String path = EditorPaths::get_singleton()->get_project_settings_dir().path_join("favorites.Entity");
	const Ref<FileAccess> file = FileAccess::open(path, FileAccess::READ);
	if (file.is_null()) {
		return false;
	}

	bool any = false;
	while (!file->eof_reached()) {
		const String line = file->get_line().strip_edges();
		if (line.is_empty()) {
			continue;
		}

		Button *button = heap_new(Button);
		favorite_node_shortcuts->add_child(button);
		any = true;
		button->set_text(line);
		button->set_clip_text(true);

		// The icon of a script class is the one of the native class below it.
		String class_name = line.get_slicec(' ', 0);
		if (ScriptSystem::is_global_class(class_name)) {
			class_name = ScriptSystem::get_global_class_native_base(class_name);
		}
		button->set_button_icon(EditorNode::get_singleton()->get_class_icon(class_name));
		button->connect(SCENE_NAME(pressed), member_callable(this, &StageDock::_favorite_root_selected).bind(line));
	}
	return any;
}

void StageDock::_update_create_root_dialog(bool in_initializing) {
	const bool favorites_shown = node_shortcuts_toggle->is_pressed();
	if (!in_initializing) {
		EditorSettings *settings = EditorSettings::get_singleton();
		settings->set_setting("_use_favorites_root_selection", favorites_shown);
		settings->save();
	}

	button_clipboard->set_visible(!node_clipboard.is_empty());
	beginner_node_shortcuts->set_visible(!favorites_shown);
	favorite_node_shortcuts->set_visible(favorites_shown && _fill_favorite_buttons());
}

void StageDock::_favorite_root_selected(const String &in_class) {
	selected_favorite_root = in_class;
	_tool_selected(TOOL_CREATE_FAVORITE);
}

void StageDock::_feature_profile_changed() {
	const Ref<EditorFeatureProfile> profile = EditorFeatureProfileManager::get_singleton()->get_current_profile();
	const bool restricted = profile.is_valid();

	profile_allow_editing = !restricted || !profile->is_feature_disabled(EditorFeatureProfile::FEATURE_SCENE_TREE);
	profile_allow_script_editing = !restricted || !profile->is_feature_disabled(EditorFeatureProfile::FEATURE_SCRIPT);

	button_3d->set_visible(!restricted || !profile->is_feature_disabled(EditorFeatureProfile::FEATURE_3D));
	scene_tree->set_can_rename(profile_allow_editing);
	button_instance->set_visible(profile_allow_editing);
	button_add->set_visible(profile_allow_editing);

	_queue_update_script_button();
}

bool StageDock::_is_local_subresource(const Ref<Resource> &in_resource) const {
	return in_resource->is_built_in() && in_resource->get_path().get_slice("::", 0) == edited_scene->get_scene_file_path();
}

void StageDock::_add_resource_group(PopupMenu *in_menu, const String &in_type, const List<Pair<Ref<Resource>, Entity *>> &in_group, HashMap<Ref<Resource>, int> &io_uses) {
	in_menu->add_icon_item(EditorNode::get_singleton()->get_class_icon(in_type), in_type);
	in_menu->set_item_as_separator(-1, true);

	for (const Pair<Ref<Resource>, Entity *> &entry : in_group) {
		String text = entry.first->get_name();
		if (text.is_empty()) {
			text = vformat(TTR("<Unnamed> at %s"), entry.second->get_name());
		}
		if (io_uses[entry.first] > 1) {
			text += " " + vformat(TTR("(used %d times)"), io_uses[entry.first]);
		}

		in_menu->add_item(text);
		in_menu->set_item_tooltip(-1, entry.first->get_path());
		in_menu->set_item_metadata(-1, entry.first->get_instance_id());
	}
}

void StageDock::_list_all_subresources(PopupMenu *in_menu) {
	in_menu->clear();

	List<Pair<Ref<Resource>, Entity *>> found;
	if (edited_scene) {
		_gather_resources(edited_scene, found);
	}

	// A resource used in several places is listed once, under the first user.
	HashMap<String, List<Pair<Ref<Resource>, Entity *>>> by_type;
	HashMap<Ref<Resource>, int> uses;
	for (const Pair<Ref<Resource>, Entity *> &entry : found) {
		if (!uses.has(entry.first)) {
			by_type[entry.first->get_class()].push_back(entry);
		}
		uses[entry.first]++;
	}

	for (const KeyValue<String, List<Pair<Ref<Resource>, Entity *>>> &group : by_type) {
		_add_resource_group(in_menu, group.key, group.value, uses);
	}
	if (by_type.is_empty()) {
		in_menu->add_item(TTR("None"));
		in_menu->set_item_disabled(-1, true);
	}
	in_menu->reset_size();
}

void StageDock::_gather_resources(Entity *in_node_arg, List<Pair<Ref<Resource>, Entity *>> &out_resources) {
	if (in_node_arg != edited_scene && in_node_arg->get_owner() != edited_scene) {
		return;
	}

	List<PropertyInfo> infos;
	in_node_arg->get_property_list(&infos);
	for (const PropertyInfo &info : infos) {
		if (!(info.usage & PROPERTY_USAGE_EDITOR) || info.hint != PROPERTY_HINT_RESOURCE_TYPE) {
			continue;
		}

		Variant value = in_node_arg->get(info.name);
		if (value.get_type() != Variant::OBJECT) {
			continue;
		}

		// Resources of other files and of other scenes do not belong to this scene.
		const Ref<Resource> resource = value;
		if (resource.is_valid() && _is_local_subresource(resource)) {
			out_resources.push_back(Pair<Ref<Resource>, Entity *>(resource, in_node_arg));
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_gather_resources(in_node_arg->get_child(i), out_resources);
	}
}

void StageDock::_edit_subresource(int in_idx_arg, const PopupMenu *in_from_menu) {
	const ObjectID &id = in_from_menu->get_item_metadata(in_idx_arg);

	Object *resource = ObjectRegistry::get_instance(id);
	RETURN_IF_NULL(resource);
	_push_item(resource);
}

void StageDock::register_members() {
	ClassRegistry::bind_method(D_METHOD("_post_do_create"), &StageDock::_post_do_create);
	ClassRegistry::bind_method(D_METHOD("_post_do_create_multi"), &StageDock::_post_do_create_multi);
	ClassRegistry::bind_method(D_METHOD("_apply_owners_map"), &StageDock::_apply_owners_map);
	ClassRegistry::bind_method(D_METHOD("_set_owners"), &StageDock::_set_owners);
	ClassRegistry::bind_method(D_METHOD("_reparent_nodes_to_root"), &StageDock::_reparent_nodes_to_root);
	ClassRegistry::bind_method(D_METHOD("_reparent_nodes_to_paths_with_transform_and_name"), &StageDock::_reparent_nodes_to_paths_with_transform_and_name);

	ClassRegistry::bind_method(D_METHOD("_queue_update_script_button"), &StageDock::_queue_update_script_button);

	ClassRegistry::bind_method(D_METHOD("instantiate"), &StageDock::instantiate);
	ClassRegistry::bind_method(D_METHOD("get_tree_editor"), &StageDock::get_tree_editor);
	ClassRegistry::bind_method(D_METHOD("replace_node"), &StageDock::_replace_node);

	ADD_SIGNAL(MethodInfo("remote_tree_selected"));
}

StageDock *StageDock::singleton = nullptr;

void StageDock::_update_configuration_warning() {
	if (singleton) {
		member_callable(singleton->scene_tree, &StageEditor::update_warning).call_deferred();
	}
}

Dictionary StageDock::_get_context_data(const List<Entity *> &in_selected_nodes) {
	TypedArray<Entity> chosen;
	chosen.reserve(in_selected_nodes.size());
	for (const Entity *entity : in_selected_nodes) {
		chosen.append(entity);
	}

	EditorContextMenuPlugin::OptionsData data;
	data["selected_nodes"] = chosen;
	return data;
}
