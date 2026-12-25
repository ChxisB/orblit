/**************************************************************************/
/*  canvas_item_editor_menu_actions.cpp                                   */

#include "core/object/callable_mp.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/canvas_item_snap_dialog.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/create_dialog.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/planar/entity_planar.h"
#include "scene/planar/skeleton_planar.h"
#include "scene/stage/stage.h"
#include "scene/stage/timer.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/separator.h"
#include "systems/rendering/rendering_system.h"

void CanvasItemEditor::_set_item_checked(PopupMenu *in_menu, int in_id, bool in_checked) {
	in_menu->set_item_checked(in_menu->get_item_index(in_id), in_checked);
}

void CanvasItemEditor::_snap_changed() {
	const SnapSettings snap = static_cast<SnapDialog *>(snap_dialog)->get_fields();
	primary_grid_step = snap.primary_grid_step;

	EditorSettings *settings = EditorSettings::get_singleton();
	settings->set_project_metadata("2d_editor", "grid_offset", snap.grid_offset);
	settings->set_project_metadata("2d_editor", "grid_step", snap.grid_step);
	settings->set_project_metadata("2d_editor", "primary_grid_step", primary_grid_step);
	settings->set_project_metadata("2d_editor", "snap_rotation_offset", snap.rotation_offset);
	settings->set_project_metadata("2d_editor", "snap_rotation_step", snap.rotation_step);
	settings->set_project_metadata("2d_editor", "snap_scale_step", snap.scale_step);

	ci_manipulator->set_grid_offset(snap.grid_offset);
	ci_manipulator->set_grid_step(snap.grid_step);
	ci_manipulator->set_grid_step_multiplier(0);
	ci_manipulator->set_snap_rotation_offset(snap.rotation_offset);
	ci_manipulator->set_snap_rotation_step(snap.rotation_step);
	ci_manipulator->set_snap_scale_step(snap.scale_step);

	viewport->queue_redraw();
	emit_signal("snap_changed");
}

bool CanvasItemEditor::_toggle_view_flag(int in_op) {
	for (const ViewFlag &row : view_flags) {
		if (row.menu_id != in_op) {
			continue;
		}
		bool &flag = this->*row.flag;
		flag = !flag;
		_set_item_checked(row.in_gizmos_menu ? gizmos_menu : view_menu->get_popup(), row.menu_id, flag);
		viewport->queue_redraw();
		return true;
	}
	return false;
}

// Options whose state is owned by the viewport or the manipulator.
bool CanvasItemEditor::_toggle_overlay_option(int in_op) {
	PopupMenu *view = view_menu->get_popup();
	switch (in_op) {
		case SHOW_INFORMATION:
			viewport->set_show_information(!viewport->is_showing_information());
			_set_item_checked(view, in_op, viewport->is_showing_information());
			viewport->queue_redraw();
			return true;
		case SHOW_FRAME_TIME:
			viewport->set_show_frame_time(!viewport->is_showing_frame_time());
			_set_item_checked(view, in_op, viewport->is_showing_frame_time());
			viewport->queue_redraw();
			return true;
		case SHOW_TRANSFORMATION_GIZMOS: {
			const bool shown = !ci_manipulator->is_showing_transformation_gizmos();
			ci_manipulator->set_show_transformation_gizmos(shown);
			_set_item_checked(gizmos_menu, in_op, shown);
			viewport->queue_redraw();
			return true;
		}
		case SHOW_RULERS: {
			const bool shown = !ci_manipulator->is_showing_rulers();
			ci_manipulator->set_show_rulers(shown);
			_set_item_checked(view, in_op, shown);
			update_viewport();
			return true;
		}
		case SHOW_GUIDES: {
			const bool shown = !ci_manipulator->is_showing_guides();
			ci_manipulator->set_show_guides(shown);
			_set_item_checked(view, in_op, shown);
			viewport->queue_redraw();
			return true;
		}
		default:
			return false;
	}
}

bool CanvasItemEditor::_toggle_snap_option(int in_op) {
	for (const SnapBit &row : snap_bits) {
		if (row.menu_id != in_op) {
			continue;
		}
		const int snap_mode = ci_manipulator->get_snap_mode() ^ row.mask;
		ci_manipulator->set_snap_mode(snap_mode);
		_set_item_checked(row.in_smart_popup ? smartsnap_config_popup : snap_config_menu->get_popup(), in_op, (snap_mode & row.mask) != 0);
		return true;
	}

	PopupMenu *config = snap_config_menu->get_popup();
	switch (in_op) {
		case SNAP_USE_ROTATION: {
			const bool turn_on = !ci_manipulator->is_snap_rotation_enabled();
			ci_manipulator->set_snap_rotation_enabled(turn_on);
			_set_item_checked(config, in_op, turn_on);
			return true;
		}
		case SNAP_USE_SCALE: {
			const bool turn_on = !ci_manipulator->is_snap_scale_enabled();
			ci_manipulator->set_snap_scale_enabled(turn_on);
			_set_item_checked(config, in_op, turn_on);
			return true;
		}
		case SNAP_RELATIVE: {
			const bool turn_on = !ci_manipulator->is_snap_relative_enabled();
			ci_manipulator->set_snap_relative_enabled(turn_on);
			_set_item_checked(config, in_op, turn_on);
			viewport->queue_redraw();
			return true;
		}
		default:
			return false;
	}
}

// Lock, unlock, group and ungroup differ only in the meta key, its direction and the signal.
void CanvasItemEditor::_edit_selection_meta(int in_op) {
	String heading;
	const char *key = "_edit_lock_";
	const char *changed_signal = "item_lock_status_changed";
	bool adding = true;
	switch (in_op) {
		case LOCK_SELECTED:
			heading = TTR("Lock Selected");
			break;
		case UNLOCK_SELECTED:
			heading = TTR("Unlock Selected");
			adding = false;
			break;
		case GROUP_SELECTED:
			heading = TTR("Group Selected");
			key = "_edit_group_";
			changed_signal = "item_group_status_changed";
			break;
		default:
			heading = TTR("Ungroup Selected");
			key = "_edit_group_";
			changed_signal = "item_group_status_changed";
			adding = false;
			break;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(heading);
	for (Entity *entity : editor_selection->get_top_selected_node_list()) {
		CanvasItem *item = Object::cast_to<CanvasItem>(entity);
		if (!item || !item->is_inside_stage()) {
			continue;
		}
		if (adding) {
			undo_redo->add_do_method(item, "set_meta", key, true);
			undo_redo->add_undo_method(item, "remove_meta", key);
		} else {
			undo_redo->add_do_method(item, "remove_meta", key);
			undo_redo->add_undo_method(item, "set_meta", key, true);
		}
		undo_redo->add_do_method(this, "emit_signal", changed_signal);
		undo_redo->add_undo_method(this, "emit_signal", changed_signal);
	}
	undo_redo->add_do_method(viewport, "queue_redraw");
	undo_redo->add_undo_method(viewport, "queue_redraw");
	undo_redo->commit_action();
}

void CanvasItemEditor::_copy_pose() {
	pose_clipboard.clear();
	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		Entity2D *item = ObjectRegistry::get_instance<Entity2D>(entry.key);
		if (!item || !item->is_visible_in_stage()) {
			continue;
		}
		PoseClipboard pose;
		pose.pos = item->get_position();
		pose.rot = item->get_rotation();
		pose.scale = item->get_scale();
		pose.id = item->get_instance_id();
		pose_clipboard.push_back(pose);
	}
}

void CanvasItemEditor::_paste_pose() {
	if (pose_clipboard.is_empty()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Paste Pose"));
	for (const PoseClipboard &pose : pose_clipboard) {
		Entity2D *item = ObjectRegistry::get_instance<Entity2D>(pose.id);
		if (!item) {
			continue;
		}
		undo_redo->add_do_method(item, "set_position", pose.pos);
		undo_redo->add_do_method(item, "set_rotation", pose.rot);
		undo_redo->add_do_method(item, "set_scale", pose.scale);
		undo_redo->add_undo_method(item, "set_position", item->get_position());
		undo_redo->add_undo_method(item, "set_rotation", item->get_rotation());
		undo_redo->add_undo_method(item, "set_scale", item->get_scale());
	}
	undo_redo->commit_action();
}

void CanvasItemEditor::_clear_pose() {
	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		CanvasItem *item = ObjectRegistry::get_instance<CanvasItem>(entry.key);
		if (!item || !item->is_visible_in_stage()) {
			continue;
		}
		if (Entity2D *item_2d = Object::cast_to<Entity2D>(item)) {
			if (key_pos) {
				item_2d->set_position(Vector2());
			}
			if (key_rot) {
				item_2d->set_rotation(0);
			}
			if (key_scale) {
				item_2d->set_scale(Vector2(1, 1));
			}
		} else if (Control *control = Object::cast_to<Control>(item)) {
			if (key_pos) {
				control->set_position(Point2());
			}
		}
	}
}

void CanvasItemEditor::_clear_guides() {
	Entity *const root = EditorNode::get_singleton()->get_edited_scene();
	const char *const horizontal_key = "_edit_horizontal_guides_";
	const char *const vertical_key = "_edit_vertical_guides_";
	if (!root || !(root->has_meta(horizontal_key) || root->has_meta(vertical_key))) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Clear Guides"));
	for (const char *key : { horizontal_key, vertical_key }) {
		if (!root->has_meta(key)) {
			continue;
		}
		const Array guides = root->get_meta(key);
		undo_redo->add_do_method(root, "remove_meta", key);
		undo_redo->add_undo_method(root, "set_meta", key, guides);
	}
	undo_redo->add_do_method(viewport, "queue_redraw");
	undo_redo->add_undo_method(viewport, "queue_redraw");
	undo_redo->commit_action();
}

// Walks the selected nodes and everything below them.
void CanvasItemEditor::_toggle_bone_gizmos() {
	List<Entity *> pending = editor_selection->get_top_selected_node_list();
	for (Entity *entity : pending) {
		for (int i = 0; i < entity->get_child_count(); i++) {
			pending.push_back(entity->get_child(i));
		}
		Bone2D *bone = Object::cast_to<Bone2D>(entity);
		if (bone && bone->is_inside_stage()) {
			bone->_editor_set_show_bone_gizmo(!bone->_editor_get_show_bone_gizmo());
		}
	}
}

void CanvasItemEditor::_make_bones_from_selection() {
	Entity *scene_root = get_stage()->get_edited_scene_root();
	if (!scene_root || editor_selection->get_selection().is_empty()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create Custom Bone2D(s) from Node(s)"));
	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		Entity2D *item = ObjectRegistry::get_instance<Entity2D>(entry.key);
		Entity *parent = item ? item->get_parent() : nullptr;
		if (!parent) {
			continue;
		}

		Bone2D *bone = heap_new(Bone2D);
		bone->set_name(String(item->get_name()) + "Bone2D");
		bone->set_transform(item->get_transform());

		undo_redo->add_do_method(parent, "add_child", bone);
		undo_redo->add_do_method(parent, "remove_child", item);
		undo_redo->add_do_method(bone, "add_child", item);
		undo_redo->add_do_method(item, "set_transform", Transform2D());
		undo_redo->add_do_method(this, "_set_owner_for_node_and_children", bone, scene_root);
		undo_redo->add_do_reference(bone);

		undo_redo->add_undo_method(bone, "remove_child", item);
		undo_redo->add_undo_method(parent, "add_child", item);
		undo_redo->add_undo_method(parent, "remove_child", bone);
		undo_redo->add_undo_method(item, "set_transform", bone->get_transform());
		undo_redo->add_undo_method(this, "_set_owner_for_node_and_children", item, scene_root);
	}
	undo_redo->commit_action();
}

void CanvasItemEditor::_toggle_auto_resampling() {
	auto_resampling_enabled = !auto_resampling_enabled;
	_set_item_checked(view_menu->get_popup(), AUTO_RESAMPLE_CANVAS_ITEMS, auto_resampling_enabled);
	if (!resample_timer->is_stopped()) {
		resample_timer->stop();
	}
	_update_oversampling();
	EditorSettings::get_singleton()->set_project_metadata("2d_editor", "auto_resampling_enabled", auto_resampling_enabled);
}

void CanvasItemEditor::_popup_callback(int in_op) {
	last_option = MenuOption(in_op);
	if (_toggle_view_flag(in_op) || _toggle_overlay_option(in_op) || _toggle_snap_option(in_op)) {
		return;
	}

	switch (in_op) {
		case SNAP_CONFIGURE: {
			SnapSettings snap;
			snap.grid_offset = ci_manipulator->get_grid_offset();
			snap.grid_step = ci_manipulator->get_grid_step();
			snap.primary_grid_step = primary_grid_step;
			snap.rotation_offset = ci_manipulator->get_snap_rotation_offset();
			snap.rotation_step = ci_manipulator->get_snap_rotation_step();
			snap.scale_step = ci_manipulator->get_snap_scale_step();
			static_cast<SnapDialog *>(snap_dialog)->set_fields(snap);
			snap_dialog->popup_centered(Size2(320, 160) * EDSCALE);
		} break;
		case SKELETON_SHOW_BONES:
			_toggle_bone_gizmos();
			break;
		case LOCK_SELECTED:
		case UNLOCK_SELECTED:
		case GROUP_SELECTED:
		case UNGROUP_SELECTED:
			_edit_selection_meta(in_op);
			break;
		case ANIM_INSERT_KEY:
		case ANIM_INSERT_KEY_EXISTING:
			_insert_animation_keys(true, true, true, in_op == ANIM_INSERT_KEY_EXISTING);
			break;
		case ANIM_INSERT_POS:
			key_pos = key_loc_button->is_pressed();
			break;
		case ANIM_INSERT_ROT:
			key_rot = key_rot_button->is_pressed();
			break;
		case ANIM_INSERT_SCALE:
			key_scale = key_scale_button->is_pressed();
			break;
		case ANIM_COPY_POSE:
			_copy_pose();
			break;
		case ANIM_PASTE_POSE:
			_paste_pose();
			break;
		case ANIM_CLEAR_POSE:
			_clear_pose();
			break;
		case CLEAR_GUIDES:
			_clear_guides();
			break;
		case VIEW_CENTER_TO_SELECTION:
		case VIEW_FRAME_TO_SELECTION:
			_focus_selection(in_op);
			break;
		case PREVIEW_CANVAS_SCALE: {
			PopupMenu *view = view_menu->get_popup();
			const bool preview = !view->is_item_checked(view->get_item_index(PREVIEW_CANVAS_SCALE));
			RS::get_singleton()->canvas_set_disable_scale(!preview);
			_set_item_checked(view, PREVIEW_CANVAS_SCALE, preview);
		} break;
		case SKELETON_MAKE_BONES:
			_make_bones_from_selection();
			break;
		case AUTO_RESAMPLE_CANVAS_ITEMS:
			_toggle_auto_resampling();
			break;
	}
}

namespace {

[[nodiscard]] bool shortcut_matches(const Ref<Shortcut> &in_shortcut, const Ref<InputEvent> &in_ev) {
	return in_shortcut.is_valid() && in_shortcut->matches_event(in_ev);
}

// The grid never gets more than twelve times coarser.
constexpr int MAX_GRID_MULTIPLIER = 12;

} // namespace

void CanvasItemEditor::_step_grid_by_shortcut(const Ref<InputEvent> &in_ev) {
	if (shortcut_matches(multiply_grid_step_shortcut, in_ev)) {
		ci_manipulator->set_grid_step_multiplier(MIN(ci_manipulator->get_grid_step_multiplier() + 1, MAX_GRID_MULTIPLIER));
		viewport->queue_redraw();
	} else if (shortcut_matches(divide_grid_step_shortcut, in_ev)) {
		// Halving stops before a cell gets narrower than one pixel.
		const Point2 halved_step = ci_manipulator->get_grid_step() * Math::pow(2.0, ci_manipulator->get_grid_step_multiplier() - 1);
		if (halved_step.x >= 1.0 && halved_step.y >= 1.0) {
			ci_manipulator->set_grid_step_multiplier(ci_manipulator->get_grid_step_multiplier() - 1);
		}
		viewport->queue_redraw();
	}
}

void CanvasItemEditor::_reset_by_shortcut(const Ref<InputEvent> &in_ev) {
	const Ref<Shortcut> *const shortcuts[] = { &reset_transform_position_shortcut, &reset_transform_rotation_shortcut, &reset_transform_scale_shortcut };
	static constexpr TransformType TYPES[] = { TransformType::POSITION, TransformType::ROTATION, TransformType::SCALE };
	for (int i = 0; i < 3; i++) {
		if (shortcut_matches(*shortcuts[i], in_ev)) {
			_reset_transform(TYPES[i]);
		}
	}
}

void CanvasItemEditor::shortcut_input(const Ref<InputEvent> &in_ev) {
	RETURN_IF(in_ev.is_null());
	if (!is_visible_in_stage() || EditorMainScreen::is_focus_in_other_view(EditorNode::get_editor_main_screen(), this)) {
		return;
	}
	const Ref<InputEventKey> key = in_ev;
	if (key.is_null()) {
		return;
	}

	// Modifier keys change what a drag would do, so the hints are redrawn.
	const Key code = key->get_keycode();
	if (!key->is_echo() && (code == Key::CTRL || code == Key::ALT || code == Key::SHIFT)) {
		viewport->queue_redraw();
	}

	const bool fresh_press = key->is_pressed() && !key->is_echo();
	if (fresh_press && !key->is_command_or_control_pressed() && (ci_manipulator->is_grid_snap_enabled() || is_grid_visible())) {
		_step_grid_by_shortcut(in_ev);
	}
	if (!fresh_press) {
		return;
	}
	_reset_by_shortcut(in_ev);

	const Callable custom_callback = EditorContextMenuPluginManager::get_singleton()->match_custom_shortcut(EditorContextMenuPlugin::CONTEXT_SLOT_2D_EDITOR, in_ev);
	if (custom_callback.is_valid()) {
		EditorContextMenuPlugin::OptionsData context_data = _get_context_data();
		EditorContextMenuPluginManager::get_singleton()->invoke_callback(custom_callback, context_data);
		accept_event();
	}
}

void CanvasItemEditor::_paste_nodes_at_click() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action_for_history(TTR("Paste Node(s) at Position"), EditorNode::get_editor_data().get_current_edited_scene_history_id());

	const Transform2D parent_inverse = _get_paste_parent_inverse();
	const List<Entity *> pasted = StageDock::get_singleton()->paste_nodes();
	// The action is committed even when nothing was pasted. Left open, it swallows later actions.
	for (Entity *node : pasted) {
		if (CanvasItem *item = Object::cast_to<CanvasItem>(node)) {
			undo_redo->add_do_method(item, "_edit_set_position", parent_inverse.xform(node_create_position));
			undo_redo->add_undo_method(item, "_edit_set_position", item->_edit_get_position());
		}
	}
	undo_redo->commit_action();
}

void CanvasItemEditor::_move_nodes_to_click() {
	const List<Entity *> selected = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
	if (selected.is_empty()) {
		return;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Move Node(s) to Position"));
	for (Entity *node : selected) {
		CanvasItem *item = Object::cast_to<CanvasItem>(node);
		if (!item || !ci_manipulator->is_node_movable(item, true)) {
			continue;
		}
		const Transform2D to_parent = item->get_transform() * item->get_global_transform_with_canvas().affine_inverse();
		undo_redo->add_do_method(item, "_edit_set_position", to_parent.xform(node_create_position));
		undo_redo->add_undo_method(item, "_edit_set_position", item->_edit_get_position());
	}
	undo_redo->commit_action();
}

void CanvasItemEditor::_add_node_pressed(int in_result) {
	switch (in_result) {
		case ADD_NODE:
			add_node_dialog->popup_create(true);
			break;
		case ADD_INSTANCE:
			EditorNode::get_singleton()->get_quick_open_dialog()->popup_dialog(Vector<StringName>{ "Prefab" }, member_callable(this, &CanvasItemEditor::_instantiate_scene));
			break;
		case ADD_PASTE:
			_paste_nodes_at_click();
			break;
		case ADD_MOVE:
			_move_nodes_to_click();
			break;
		default:
			if (in_result >= EditorContextMenuPlugin::BASE_ID) {
				EditorContextMenuPluginManager::get_singleton()->activate_custom_option(EditorContextMenuPlugin::CONTEXT_SLOT_2D_EDITOR, in_result);
			}
			break;
	}
}

void CanvasItemEditor::_update_context_toolbar() {
	bool any_visible = false;
	for (Entity *entry : context_toolbar_hbox->iterate_children()) {
		Control *item = Object::cast_to<Control>(entry);
		if (!item || !context_toolbar_separators.has(item)) {
			continue;
		}
		// The first visible item needs no divider before it.
		const bool leads = item->is_visible() && !any_visible;
		any_visible = any_visible || item->is_visible();
		context_toolbar_separators[item]->set_visible(item->is_visible() && !leads);
	}
	context_toolbar_panel->set_visible(any_visible);
}

List<CanvasItem *> CanvasItemEditor::_get_edited_canvas_items(bool in_retrieve_locked, bool in_remove_canvas_item_if_parent_in_selection, bool *out_has_locked_items) const {
	List<CanvasItem *> found;
	for (const KeyValue<ObjectID, Object *> &entry : editor_selection->get_selection()) {
		CanvasItem *item = ObjectRegistry::get_instance<CanvasItem>(entry.key);
		if (!item) {
			continue;
		}
		const bool usable = item->is_visible_in_stage() && (in_retrieve_locked || !CanvasItemManipulator::is_node_locked(item));
		if (!usable) {
			// Selected, but nothing can be done with it.
			if (out_has_locked_items) {
				*out_has_locked_items = true;
			}
			continue;
		}
		const Viewport *item_viewport = item->get_viewport();
		const bool hidden_subviewport = item_viewport && !item_viewport->is_visible_subviewport();
		if (!hidden_subviewport && editor_selection->get_node_editor_data<CanvasItemEditorSelectedItem>(item)) {
			found.push_back(item);
		}
	}
	if (!in_remove_canvas_item_if_parent_in_selection) {
		return found;
	}

	// Moving a parent already moves its children, so children of selected nodes drop out.
	HashSet<const Entity *> selected_nodes;
	for (CanvasItem *item : found) {
		selected_nodes.insert(item);
	}
	List<CanvasItem *> top_items;
	for (CanvasItem *item : found) {
		if (!selected_nodes.has(item->get_parent())) {
			top_items.push_back(item);
		}
	}
	return top_items;
}
