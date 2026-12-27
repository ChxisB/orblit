/**************************************************************************/
/*  entity_spatial_editor_menu.cpp                                        */

#include "core/object/callable_mp.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_viewport.h"
#include "editor/scene/spatial/entity_spatial_panel_rules.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_icon_manager.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/line_edit.h" // IWYU pragma: keep. The transform fields are LineEdits.
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "systems/rendering/rendering_system.h"

using EntityPanelRules::ViewLayout;

namespace {

// How a lock or group action changes the nodes it touches.
struct FlagEdit {
	const char *meta_name;
	const char *changed_signal;
	bool enable;
	bool refresh_gizmo;
};

// One undo step that sets or removes a flag on each selected node in the stage.
void record_flag_edit(Entity3DEditor *in_editor, EditorSelection *in_selection, const String &in_action, const FlagEdit &in_edit) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_action);

	for (Entity *entity : in_selection->get_top_selected_node_list()) {
		Entity3D *node = Object::cast_to<Entity3D>(entity);
		if (!node || !node->is_inside_stage()) {
			continue;
		}

		if (in_edit.enable) {
			undo_redo->add_do_method(node, "set_meta", in_edit.meta_name, true);
			undo_redo->add_undo_method(node, "remove_meta", in_edit.meta_name);
		} else {
			undo_redo->add_do_method(node, "remove_meta", in_edit.meta_name);
			undo_redo->add_undo_method(node, "set_meta", in_edit.meta_name, true);
		}
		undo_redo->add_do_method(in_editor, "emit_signal", in_edit.changed_signal);
		undo_redo->add_undo_method(in_editor, "emit_signal", in_edit.changed_signal);
	}

	undo_redo->add_do_method(in_editor, "_refresh_menu_icons");
	undo_redo->add_undo_method(in_editor, "_refresh_menu_icons");
	if (in_edit.refresh_gizmo) {
		undo_redo->add_do_method(in_editor, "update_transform_gizmo");
		undo_redo->add_undo_method(in_editor, "update_transform_gizmo");
	}
	undo_redo->commit_action();
}

void apply_gizmo_state_icon(PopupMenu *in_menu, int in_index, int in_state) {
	switch (in_state) {
		case EditorEntity3DGizmoPlugin::VISIBLE:
			in_menu->set_item_icon(in_index, EditorIconManager::get_icon(CACHED_NAME("GuiVisibilityVisible")));
			break;
		case EditorEntity3DGizmoPlugin::ON_TOP:
			in_menu->set_item_icon(in_index, EditorIconManager::get_icon(CACHED_NAME("GuiVisibilityXray")));
			break;
		case EditorEntity3DGizmoPlugin::HIDDEN:
			in_menu->set_item_icon(in_index, EditorIconManager::get_icon(CACHED_NAME("GuiVisibilityHidden")));
			break;
	}
}

struct SelectionFlags {
	bool all_locked = false;
	bool all_grouped = false;
	bool has_nodes = false;
};

SelectionFlags scan_selection_flags(const List<Entity *> &in_selection) {
	SelectionFlags flags;
	if (in_selection.is_empty()) {
		return flags;
	}

	flags.all_locked = true;
	flags.all_grouped = true;
	for (Entity *entity : in_selection) {
		const Entity3D *node = Object::cast_to<Entity3D>(entity);
		if (node) {
			flags.all_locked = flags.all_locked && node->has_meta("_edit_lock_");
			flags.all_grouped = flags.all_grouped && node->has_meta("_edit_group_");
			flags.has_nodes = true;
		}
		if (!flags.all_locked && !flags.all_grouped) {
			break;
		}
	}
	flags.all_locked = flags.all_locked && flags.has_nodes;
	flags.all_grouped = flags.all_grouped && flags.has_nodes;
	return flags;
}

// The toolbar shows the button that undoes the current state: Lock turns into Unlock once all nodes are locked.
void show_flag_buttons(Button *in_set_button, Button *in_clear_button, bool in_flag_is_set, bool in_enabled) {
	in_set_button->set_visible(!in_flag_is_set);
	in_set_button->set_disabled(!in_enabled);
	in_clear_button->set_visible(in_flag_is_set);
	in_clear_button->set_disabled(!in_enabled);
}

} // namespace

void Entity3DEditor::_menu_item_toggled(bool pressed, int in_option) {
	// The button shows the state, also when the change came from a menu or a shortcut.
	const auto show_state = [this, pressed](ToolOptions in_button) {
		tool_option_button[in_button]->set_pressed(pressed);
	};

	switch (in_option) {
		case MENU_TOOL_LOCAL_COORDS:
			show_state(TOOL_OPT_LOCAL_COORDS);
			update_transform_gizmo();
			break;

		case MENU_TOOL_USE_SNAP:
			show_state(TOOL_OPT_USE_SNAP);
			snap_enabled = pressed;
			break;

		case MENU_TOOL_USE_TRACKBALL:
			show_state(TOOL_OPT_USE_TRACKBALL);
			trackball_enabled = pressed;
			for (Entity3DEditorViewport *viewport : viewports) {
				viewport->update_transform_gizmo_highlight();
			}
			break;

		case MENU_TOOL_PRESERVE_CHILDREN_TRANSFORM: {
			show_state(TOOL_OPT_PRESERVE_CHILDREN_TRANSFORM);
			// The inspector reports edits to this editor only while the option is on.
			const Callable hook = member_callable(this, &Entity3DEditor::_undo_redo_inspector_callback);
			if (pressed) {
				EditorNode::get_editor_data().add_undo_redo_inspector_hook_callback(hook);
			} else {
				EditorNode::get_editor_data().remove_undo_redo_inspector_hook_callback(hook);
			}
		} break;
	}
}

void Entity3DEditor::_menu_gizmo_toggled(int in_option) {
	const int index = gizmos_menu->get_item_index(in_option);
	gizmos_menu->toggle_item_multistate(index);

	const int state = gizmos_menu->get_item_state(index);
	apply_gizmo_state_icon(gizmos_menu, index, state);
	gizmo_plugins_by_name.write[in_option]->set_state(state);

	update_all_gizmos();
}

void Entity3DEditor::_update_gizmos_menu() {
	gizmos_menu->clear();

	// The id of an entry is the index of its plugin, so entries of plugins that cannot be hidden leave gaps.
	for (int i = 0; i < gizmo_plugins_by_name.size(); ++i) {
		const Ref<EditorEntity3DGizmoPlugin> &plugin = gizmo_plugins_by_name[i];
		if (!plugin->can_be_hidden()) {
			continue;
		}
		const int state = plugin->get_state();
		gizmos_menu->add_multistate_item(plugin->get_gizmo_name(), 3, state, i);

		const int index = gizmos_menu->get_item_index(i);
		gizmos_menu->set_item_tooltip(index, TTR("Click to toggle between visibility states.\n\nOpen eye: Gizmo is visible.\nClosed eye: Gizmo is hidden.\nHalf-open eye: Gizmo is also visible through opaque surfaces (\"x-ray\")."));
		apply_gizmo_state_icon(gizmos_menu, index, state);
	}
}

void Entity3DEditor::_update_gizmos_menu_theme() {
	for (int i = 0; i < gizmo_plugins_by_name.size(); ++i) {
		if (gizmo_plugins_by_name[i]->can_be_hidden()) {
			apply_gizmo_state_icon(gizmos_menu, gizmos_menu->get_item_index(i), gizmo_plugins_by_name[i]->get_state());
		}
	}
}

void Entity3DEditor::_refresh_menu_icons() {
	const SelectionFlags flags = scan_selection_flags(editor_selection->get_top_selected_node_list());

	show_flag_buttons(tool_button[TOOL_LOCK_SELECTED], tool_button[TOOL_UNLOCK_SELECTED], flags.all_locked, flags.has_nodes);
	show_flag_buttons(tool_button[TOOL_GROUP_SELECTED], tool_button[TOOL_UNGROUP_SELECTED], flags.all_grouped, flags.has_nodes);
}

void Entity3DEditor::_press_tool_button(int in_option) {
	for (int i = 0; i < TOOL_MAX; i++) {
		tool_button[i]->set_pressed(i == in_option);
	}
}

void Entity3DEditor::_select_tool_mode(int in_option) {
	for (uint32_t i = 0; i < VIEWPORTS_COUNT; i++) {
		if (viewports[i]->_edit.mode != Entity3DEditorViewport::TRANSFORM_NONE) {
			viewports[i]->commit_transform();
		}
	}

	_press_tool_button(in_option);
	tool_mode = (ToolMode)in_option;
	update_transform_gizmo();

	for (Entity3DEditorViewport *viewport : viewports) {
		viewport->update_transform_gizmo_highlight();
	}
}

void Entity3DEditor::_set_vertex_snap_base(bool in_origin_mode) {
	vertex_snap_origin_mode = in_origin_mode;
	PopupMenu *popup = snap_menu->get_popup();
	popup->set_item_checked(popup->get_item_index(MENU_VERTEX_SNAP_BASE_VERTEX), !in_origin_mode);
	popup->set_item_checked(popup->get_item_index(MENU_VERTEX_SNAP_BASE_ORIGIN), in_origin_mode);
}

void Entity3DEditor::_set_vertex_snap_source(bool in_use_collision) {
	vertex_snap_use_collision = in_use_collision;
	PopupMenu *popup = snap_menu->get_popup();
	popup->set_item_checked(popup->get_item_index(MENU_VERTEX_SNAP_SOURCE_MESH), !in_use_collision);
	popup->set_item_checked(popup->get_item_index(MENU_VERTEX_SNAP_SOURCE_COLLISION), in_use_collision);
}

void Entity3DEditor::_open_transform_dialog() {
	for (int axis = 0; axis < 3; axis++) {
		xform_translate[axis]->set_text("0");
		xform_scale[axis]->set_text("1");
		xform_rotate[axis]->set_text("0");
	}
	const Size2 dialog_size = Size2(320, 240) * EDSCALE;
	xform_dialog->popup_centered(dialog_size);
}

// The six layout entries of the View menu follow each other, in the order of EntityPanelRules::ViewLayout,
// and so do the layouts of the viewport container.
int Entity3DEditor::_get_layout_menu_id(ViewLayout in_layout) const {
	static_assert(MENU_VIEW_USE_4_VIEWPORTS - MENU_VIEW_USE_1_VIEWPORT == EntityPanelRules::VIEW_LAYOUT_COUNT - 1);
	return MENU_VIEW_USE_1_VIEWPORT + static_cast<int>(in_layout);
}

bool Entity3DEditor::_find_checked_layout(ViewLayout &r_layout) const {
	PopupMenu *popup = view_layout_menu->get_popup();
	for (int i = 0; i < EntityPanelRules::VIEW_LAYOUT_COUNT; i++) {
		const ViewLayout layout = static_cast<ViewLayout>(i);
		if (popup->is_item_checked(popup->get_item_index(_get_layout_menu_id(layout)))) {
			r_layout = layout;
			return true;
		}
	}
	return false;
}

void Entity3DEditor::_apply_view_layout(ViewLayout in_layout) {
	viewport_base->set_view(static_cast<Entity3DEditorViewportContainer::View>(in_layout));
	last_used_viewport = EntityPanelRules::clamp_last_used_viewport(in_layout, last_used_viewport);

	PopupMenu *popup = view_layout_menu->get_popup();
	for (int i = 0; i < EntityPanelRules::VIEW_LAYOUT_COUNT; i++) {
		const ViewLayout other = static_cast<ViewLayout>(i);
		popup->set_item_checked(popup->get_item_index(_get_layout_menu_id(other)), other == in_layout);
	}
}

void Entity3DEditor::_toggle_origin_view() {
	PopupMenu *popup = view_layout_menu->get_popup();
	const int index = popup->get_item_index(MENU_VIEW_ORIGIN);

	origin_enabled = !popup->is_item_checked(index);
	RenderingSystem::get_singleton()->instance_set_visible(origin_instance, origin_enabled);
	// The grid leaves out the lines that lie on the origin axes, so it has to be built again.
	_finish_grid();
	_init_grid();

	popup->set_item_checked(index, origin_enabled);
}

void Entity3DEditor::_toggle_grid_view() {
	PopupMenu *popup = view_layout_menu->get_popup();
	const int index = popup->get_item_index(MENU_VIEW_GRID);

	grid_enabled = !popup->is_item_checked(index);
	for (int plane = 0; plane < 3; ++plane) {
		if (grid_enable[plane]) {
			grid_visible[plane] = grid_enabled;
		}
	}
	_finish_grid();
	_init_grid();

	popup->set_item_checked(index, grid_enabled);
}

void Entity3DEditor::_menu_item_pressed(int in_option) {
	switch (in_option) {
		case MENU_TOOL_LIST_SELECT:
		case MENU_TOOL_SELECT:
		case MENU_TOOL_SCALE:
		case MENU_TOOL_ROTATE:
		case MENU_TOOL_MOVE:
		case MENU_TOOL_TRANSFORM:
			_select_tool_mode(in_option);
			break;
		case MENU_TRANSFORM_CONFIGURE_SNAP:
			snap_dialog->popup_centered(Size2(200, 180));
			break;
		case MENU_VERTEX_SNAP_BASE_VERTEX:
			_set_vertex_snap_base(false);
			break;
		case MENU_VERTEX_SNAP_BASE_ORIGIN:
			_set_vertex_snap_base(true);
			break;
		case MENU_VERTEX_SNAP_SOURCE_MESH:
			_set_vertex_snap_source(false);
			break;
		case MENU_VERTEX_SNAP_SOURCE_COLLISION:
			_set_vertex_snap_source(true);
			break;
		case MENU_TRANSFORM_DIALOG:
			_open_transform_dialog();
			break;
		case MENU_VIEW_USE_1_VIEWPORT:
			_apply_view_layout(ViewLayout::ONE);
			break;
		case MENU_VIEW_USE_2_VIEWPORTS:
			_apply_view_layout(ViewLayout::TWO);
			break;
		case MENU_VIEW_USE_2_VIEWPORTS_ALT:
			_apply_view_layout(ViewLayout::TWO_ALT);
			break;
		case MENU_VIEW_USE_3_VIEWPORTS:
			_apply_view_layout(ViewLayout::THREE);
			break;
		case MENU_VIEW_USE_3_VIEWPORTS_ALT:
			_apply_view_layout(ViewLayout::THREE_ALT);
			break;
		case MENU_VIEW_USE_4_VIEWPORTS:
			_apply_view_layout(ViewLayout::FOUR);
			break;
		case MENU_VIEW_ORIGIN:
			_toggle_origin_view();
			break;
		case MENU_VIEW_GRID:
			_toggle_grid_view();
			break;
		case MENU_VIEW_CAMERA_SETTINGS:
			settings_dialog->popup_centered(settings_vbc->get_combined_minimum_size() + Size2(50, 50));
			break;
		case MENU_SNAP_TO_FLOOR:
			snap_selected_nodes_to_floor();
			break;
		case MENU_LOCK_SELECTED:
			record_flag_edit(this, editor_selection, TTR("Lock Selected"), { "_edit_lock_", "item_lock_status_changed", true, true });
			break;
		case MENU_UNLOCK_SELECTED:
			record_flag_edit(this, editor_selection, TTR("Unlock Selected"), { "_edit_lock_", "item_lock_status_changed", false, true });
			break;
		case MENU_GROUP_SELECTED:
			record_flag_edit(this, editor_selection, TTR("Group Selected"), { "_edit_group_", "item_group_status_changed", true, false });
			break;
		case MENU_UNGROUP_SELECTED:
			record_flag_edit(this, editor_selection, TTR("Ungroup Selected"), { "_edit_group_", "item_group_status_changed", false, false });
			break;
		case MENU_RULER:
			_press_tool_button(in_option);
			tool_mode = ToolMode::TOOL_RULER;
			tool_button[TOOL_RULER]->set_pressed(true);
			update_transform_gizmo();
			break;
	}

	update_view_fill();
}

void Entity3DEditor::_toggle_maximize_view(Object *in_viewport) {
	Entity3DEditorViewport *clicked = Object::cast_to<Entity3DEditorViewport>(in_viewport);
	if (!clicked) {
		return;
	}

	int index = -1;
	for (int i = 0; i < 4; i++) {
		if (viewports[i] == clicked) {
			index = i;
			break;
		}
	}
	if (index == -1) {
		return;
	}

	const bool maximized = clicked->get_global_rect() == viewport_base->get_global_rect();
	if (!maximized) {
		// The clicked viewport fills the container. The others get out of its way.
		for (int i = 0; i < static_cast<int>(VIEWPORTS_COUNT); i++) {
			if (i == index) {
				viewports[i]->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
			} else {
				viewports[i]->hide();
			}
		}
		return;
	}

	for (Entity3DEditorViewport *viewport : viewports) {
		viewport->show();
	}
	// Going back means to apply the layout that the menu shows as chosen.
	ViewLayout layout;
	if (_find_checked_layout(layout)) {
		_menu_item_pressed(_get_layout_menu_id(layout));
	}
}
