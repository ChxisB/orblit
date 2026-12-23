/**************************************************************************/
/*  stage_dock_menu.cpp                                                   */

#include "core/object/callable_mp.h"
#include "editor/docks/stage_dock.h"
#include "editor/docks/stage_dock_selection_rules.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/settings/editor_settings.h"

// Facts the sections of the context menu share while the menu is being built.
struct StageDock::MenuState {
	PopupMenu *menu = nullptr;
	StageSelectionRules::EditRights rights;
	Ref<Script> existing_script;
	bool existing_script_removable = true;
	bool allow_attach_new_script = true;
	bool scene_open_available = false;
	bool scene_open_inherited_available = false;

	// Sections are only separated once something was added after the previous one ended.
	bool section_started = false;
	bool section_ended = false;

	void begin_section() {
		if (section_ended) {
			section_ended = false;
			menu->add_separator();
		}
		section_started = true;
	}

	void end_section() {
		if (section_started) {
			section_ended = true;
			section_started = false;
		}
	}
};

namespace {

bool menu_any_script(const List<Entity *> &in_entities) {
	for (const Entity *entity : in_entities) {
		if (!entity->get_script().is_null()) {
			return true;
		}
	}
	return false;
}

bool menu_all_owned_by(const List<Entity *> &in_entities, const Entity *in_owner) {
	for (const Entity *entity : in_entities) {
		if (entity->get_owner() != in_owner) {
			return false;
		}
	}
	return true;
}

} //namespace

void StageDock::_menu_add_tool(const StringName &in_icon, const String &in_shortcut, int in_tool) {
	menu->add_icon_shortcut(get_editor_theme_icon(in_icon), ED_GET_SHORTCUT(in_shortcut), in_tool);
}

void StageDock::_menu_show_check_state(ItemCheckState in_state) {
	if (in_state == STATE_INDETERMINATE) {
		menu->set_item_indeterminate(-1, true);
	} else {
		menu->set_item_checked(-1, bool(in_state));
	}
}

void StageDock::_menu_add_plugin_options(const List<Entity *> &in_selection) {
	EditorContextMenuPluginManager *plugins = EditorContextMenuPluginManager::get_singleton();
	if (plugins->has_plugins_for_slot(EditorContextMenuPlugin::CONTEXT_SLOT_SCENE_TREE)) {
		plugins->add_options_from_plugins(menu, EditorContextMenuPlugin::CONTEXT_SLOT_SCENE_TREE, StageDock::_get_context_data(in_selection));
	}
}

void StageDock::_menu_popup_at(const Vector2 &in_position) {
	menu->reset_size();
	menu->set_position(in_position);
	menu->popup();
}

void StageDock::_menu_add_start(MenuState &io_state, const List<Entity *> &in_selection) {
	io_state.begin_section();
	Entity *first = in_selection.front()->get();

	if (profile_allow_editing) {
		subresources.clear();
		menu_subresources->clear();
		menu_subresources->reset_size();
		if (in_selection.size() == 1) {
			_add_children_to_popup(first, 0);
			if (menu->get_item_count() > 0) {
				menu->add_separator();
			}
		}
		_menu_add_tool(CACHED_NAME("Add"), "scene_tree/add_child_node", TOOL_NEW);
		_menu_add_tool(CACHED_NAME("Instance"), "scene_tree/instantiate_scene", TOOL_INSTANTIATE);
	}
	_menu_add_tool(CACHED_NAME("Collapse"), "scene_tree/expand_collapse_all", TOOL_EXPAND_COLLAPSE);

	if (in_selection.size() == 1) {
		io_state.existing_script = first->get_script();
	}
	if (EditorNode::get_singleton()->get_object_custom_type_base(first) == io_state.existing_script) {
		io_state.existing_script_removable = false;
	}
	if (first->has_meta(SCENE_NAME(_custom_type_script))) {
		io_state.allow_attach_new_script = false;
	}
	io_state.end_section();
}

void StageDock::_menu_add_paste_entries(const MenuState &in_state, const List<Entity *> &in_selection) {
	const bool first_is_root = in_selection.front()->get() == edited_scene;
	bool icon_added = false;

	if (in_selection.size() == 1) {
		_menu_add_tool(CACHED_NAME("ActionPaste"), "scene_tree/paste_node", TOOL_PASTE);
		icon_added = true;
		if (!first_is_root) {
			menu->add_shortcut(ED_GET_SHORTCUT("scene_tree/paste_node_as_sibling"), TOOL_PASTE_AS_SIBLING);
		}
	}

	if (!first_is_root && (in_state.rights.can_rename || in_state.rights.can_replace)) {
		menu->add_shortcut(ED_GET_SHORTCUT("scene_tree/paste_node_as_replacement"), TOOL_PASTE_AS_REPLACEMENT);
		if (!icon_added) {
			menu->set_item_icon(-1, get_editor_theme_icon(CACHED_NAME("ActionPaste")));
		}
	}
}

void StageDock::_menu_add_clipboard(MenuState &io_state, const List<Entity *> &in_selection) {
	io_state.begin_section();
	_menu_add_tool(CACHED_NAME("ActionCut"), "scene_tree/cut_node", TOOL_CUT);
	_menu_add_tool(CACHED_NAME("ActionCopy"), "scene_tree/copy_node", TOOL_COPY);

	if (!node_clipboard.is_empty()) {
		_menu_add_paste_entries(io_state, in_selection);
	}
	if (scene_tree->get_selected() != edited_scene) {
		_menu_add_tool(CACHED_NAME("Duplicate"), "scene_tree/duplicate", TOOL_DUPLICATE);
	}
	io_state.end_section();
}

void StageDock::_menu_add_script_entries(MenuState &io_state, const List<Entity *> &in_everything) {
	if (in_everything.size() == 1) {
		io_state.begin_section();
		if (io_state.allow_attach_new_script) {
			_menu_add_tool(CACHED_NAME("ScriptCreate"), "scene_tree/attach_script", TOOL_ATTACH_SCRIPT);
		}
		if (io_state.existing_script.is_valid() && !io_state.existing_script->is_built_in()) {
			_menu_add_tool(CACHED_NAME("ScriptExtend"), "scene_tree/extend_script", TOOL_EXTEND_SCRIPT);
		}
	}

	const bool one_to_detach = io_state.existing_script.is_valid() && io_state.existing_script_removable;
	if (one_to_detach || (in_everything.size() > 1 && menu_any_script(in_everything))) {
		io_state.begin_section();
		_menu_add_tool(CACHED_NAME("ScriptRemove"), "scene_tree/detach_script", TOOL_DETACH_SCRIPT);
	}
	io_state.end_section();
}

void StageDock::_menu_add_edit_entries(MenuState &io_state, const List<Entity *> &in_selection, const List<Entity *> &in_everything) {
	const StageSelectionRules::EditRights rights = io_state.rights;
	if (rights.can_rename || rights.can_replace) {
		io_state.begin_section();
		if (rights.can_rename) {
			_menu_add_tool(CACHED_NAME("Rename"), "scene_tree/rename", TOOL_RENAME);
			if (in_everything.size() > 1) {
				menu->add_shortcut(ED_GET_SHORTCUT("scene_tree/batch_rename"), TOOL_BATCH_RENAME);
			}
		}
		if (rights.can_replace) {
			_menu_add_tool(CACHED_NAME("Reload"), "scene_tree/change_node_type", TOOL_CHANGE_TYPE);
		}
		io_state.end_section();
	}

	if (scene_tree->get_selected() == edited_scene) {
		return;
	}
	io_state.begin_section();
	_menu_add_tool(CACHED_NAME("MoveUp"), "scene_tree/move_up", TOOL_MOVE_UP);
	_menu_add_tool(CACHED_NAME("MoveDown"), "scene_tree/move_down", TOOL_MOVE_DOWN);
	_menu_add_tool(CACHED_NAME("Reparent"), "scene_tree/reparent", TOOL_REPARENT);
	_menu_add_tool(CACHED_NAME("ReparentToNewNode"), "scene_tree/reparent_to_new_node", TOOL_REPARENT_TO_NEW_NODE);
	if (in_selection.size() == 1) {
		_menu_add_tool(CACHED_NAME("NewRoot"), "scene_tree/make_root", TOOL_MAKE_ROOT);
	}
	io_state.end_section();
}

void StageDock::_menu_add_instance_entries(MenuState &io_state, List<Entity *> &in_everything) {
	menu->add_item(TTR("Make Local"), TOOL_SCENE_MAKE_LOCAL);

	menu->add_check_item(TTR("Editable Children"), TOOL_SCENE_EDITABLE_CHILDREN);
	menu->set_item_shortcut(-1, ED_GET_SHORTCUT("scene_tree/toggle_editable_children"));
	_menu_show_check_state(_is_editable_children(in_everything));

	menu->add_check_item(TTR("Load as Placeholder"), TOOL_SCENE_USE_PLACEHOLDER);
	_menu_show_check_state(_is_placeholder(in_everything));
	io_state.end_section();
}

void StageDock::_menu_add_scene_entries(MenuState &io_state, const List<Entity *> &in_selection, List<Entity *> &in_everything) {
	if (in_selection.size() == 1) {
		Entity *only = in_selection.front()->get();
		if (profile_allow_editing) {
			io_state.begin_section();
			_menu_add_tool(CACHED_NAME("CreateNewSceneFrom"), "scene_tree/save_branch_as_scene", TOOL_NEW_SCENE_FROM);
		}
		if (_is_external(only)) {
			if (profile_allow_editing && only->get_scene_inherited_state().is_valid() && _is_top_level(only)) {
				io_state.begin_section();
				menu->add_item(TTR("Clear Inheritance"), TOOL_SCENE_CLEAR_INHERITANCE);
				io_state.end_section();
			}
			io_state.scene_open_inherited_available = true;
		}
	}

	const TypedArray<Entity> chosen = editor_selection->get_selected_entities();
	const bool all_top_level = chosen.all(member_callable(this, &StageDock::_is_top_level));
	const bool all_external = chosen.all(member_callable(this, &StageDock::_is_external));
	if (all_external && !all_top_level) {
		if (profile_allow_editing) {
			io_state.begin_section();
			_menu_add_instance_entries(io_state, in_everything);
		}
		io_state.scene_open_available = true;
	}

	if (in_selection.size() == 1 && in_everything.size() == 1) {
		io_state.begin_section();
		_menu_add_tool(CACHED_NAME("CopyEntityPath"), "scene_tree/copy_node_path", TOOL_COPY_ENTITY_PATH);
		io_state.end_section();
	}
}

void StageDock::_menu_add_unique_name(MenuState &io_state, List<Entity *> &in_everything) {
	// The toggle only makes sense when the scene root owns every selected entity.
	if (menu_all_owned_by(in_everything, EditorNode::get_singleton()->get_edited_scene())) {
		// A unique name entry joins the section of "copy_node_path" when that one is there.
		if (menu->get_item_index(TOOL_COPY_ENTITY_PATH) == -1) {
			io_state.begin_section();
		}
		menu->add_icon_check_item(get_editor_theme_icon(CACHED_NAME("SceneUniqueName")), TTRC("Access as Unique Name"), TOOL_TOGGLE_SCENE_UNIQUE_NAME);
		menu->set_item_shortcut(-1, ED_GET_SHORTCUT("scene_tree/toggle_unique_name"));
		_menu_show_check_state(_is_unique_name(in_everything));
	}
	io_state.end_section();
}

void StageDock::_menu_add_closing(MenuState &io_state, const List<Entity *> &in_selection, const List<Entity *> &in_everything) {
	io_state.begin_section();
	// "Open in Editor" sits next to "Show in File System" when that entry exists.
	if (io_state.scene_open_inherited_available || io_state.scene_open_available) {
		const int open_tool = io_state.scene_open_inherited_available ? TOOL_SCENE_OPEN_INHERITED : TOOL_SCENE_OPEN;
		menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Load")), TTRC("Open in Editor"), open_tool);
		menu->set_item_shortcut(-1, ED_GET_SHORTCUT("scene_tree/open_scene_in_editor"));
	}

	if (in_everything.size() == 1 && in_selection.front()->get()->is_instance()) {
		_menu_add_tool(CACHED_NAME("ShowInFileSystem"), "scene_tree/show_in_file_system", TOOL_SHOW_IN_FILE_SYSTEM);
	}
	menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Help")), TTRC("Open Documentation"), TOOL_OPEN_DOCUMENTATION);

	if (profile_allow_editing) {
		menu->add_separator();
		_menu_add_tool(CACHED_NAME("Remove"), "scene_tree/delete", TOOL_ERASE);
	}
	io_state.end_section();
}

void StageDock::_menu_fill_for_nothing() {
	_menu_add_tool(CACHED_NAME("Add"), "scene_tree/add_child_node", TOOL_NEW);
	_menu_add_tool(CACHED_NAME("Instance"), "scene_tree/instantiate_scene", TOOL_INSTANTIATE);
	_menu_add_plugin_options(List<Entity *>());
}

void StageDock::_tree_rmb(const Vector2 &in_menu_pos) {
	RETURN_IF(!EditorNode::get_singleton()->get_edited_scene());
	menu->clear(false);

	const List<Entity *> selection = editor_selection->get_top_selected_node_list(); // Only the top-level selected nodes.
	List<Entity *> full_selection = editor_selection->get_full_selected_node_list(); // All selected nodes.

	scene_tree->get_scene_tree()->grab_focus(true);

	if (selection.is_empty()) {
		if (profile_allow_editing) {
			_menu_fill_for_nothing();
			_menu_popup_at(in_menu_pos);
		}
		return;
	}

	MenuState state;
	state.menu = menu;
	_menu_add_start(state, selection);

	if (profile_allow_editing) {
		state.rights = StageSelectionRules::find_edit_rights(full_selection, edited_scene);
		_menu_add_clipboard(state, selection);
	}
	if (profile_allow_script_editing) {
		_menu_add_script_entries(state, full_selection);
	}
	if (profile_allow_editing) {
		_menu_add_edit_entries(state, selection, full_selection);
	}
	_menu_add_scene_entries(state, selection, full_selection);
	if (profile_allow_editing) {
		_menu_add_unique_name(state, full_selection);
	}
	_menu_add_closing(state, selection, full_selection);

	_menu_add_plugin_options(selection);
	_menu_popup_at(in_menu_pos);
}
