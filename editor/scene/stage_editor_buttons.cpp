/**************************************************************************/
/*  stage_editor_buttons.cpp                                              */

#include "core/object/callable_mp.h"
#include "core/object/script_language.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/groups_dock.h"
#include "editor/docks/signals_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/stage_editor.h"
#include "editor/scene/stage_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/prefab.h"
#include "scene/scene_string_names.h"
#include "scene/stage/canvas_item.h"
#include "scene/stage/viewport.h"
#include "scene/ui/check_box.h"
#include "scene/ui/label.h"

namespace {

// Undoing has to refresh the same views as doing, so both directions record the call.
void _stage_call_both_ways(EditorUndoRedoManager *in_undo_redo, Object *in_target, const char *in_method) {
	in_undo_redo->add_do_method(in_target, in_method);
	in_undo_redo->add_undo_method(in_target, in_method);
}

void _stage_announce(EditorUndoRedoManager *in_undo_redo, Object *in_emitter, const char *in_signal) {
	in_undo_redo->add_do_method(in_emitter, "emit_signal", in_signal);
	in_undo_redo->add_undo_method(in_emitter, "emit_signal", in_signal);
}

// Locks and groups are meta flags, so clearing one removes it.
void _stage_add_meta_removal(EditorUndoRedoManager *in_undo_redo, Entity *in_node_arg, const char *in_meta) {
	in_undo_redo->add_do_method(in_node_arg, "remove_meta", in_meta);
	in_undo_redo->add_undo_method(in_node_arg, "set_meta", in_meta, true);
}

} // namespace

void StageEditor::_cell_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	if (in_button != MouseButton::LEFT || connect_to_script_mode) {
		return;
	}

	TreeItem *item = Object::cast_to<TreeItem>(in_item);
	RETURN_IF_NULL(item);
	Entity *n = _get_node(item->get_metadata(0));
	RETURN_IF_NULL(n);

	switch (in_id_arg) {
		case BUTTON_SUBSCENE: {
			_press_open_scene(n);
		} break;
		case BUTTON_SCRIPT: {
			_press_open_script(n);
		} break;
		case BUTTON_VISIBILITY: {
			_press_visibility(n);
		} break;
		case BUTTON_LOCK: {
			_press_lock(n);
		} break;
		case BUTTON_PIN: {
			_press_pin(n);
		} break;
		case BUTTON_GROUP: {
			_press_group(n);
		} break;
		case BUTTON_WARNING: {
			_press_warning(n);
		} break;
		case BUTTON_SIGNALS: {
			_press_dock_link(n, false);
		} break;
		case BUTTON_GROUPS: {
			_press_dock_link(n, true);
		} break;
		case BUTTON_UNIQUE: {
			_press_unique_name(n);
		} break;
	}
}

void StageEditor::_press_open_scene(Entity *in_node_arg) {
	if (in_node_arg != get_scene_node()) {
		emit_signal(CACHED_NAME("open"), in_node_arg->get_scene_file_path());
		return;
	}

	// The root row has the button when the scene inherits another one, and that one opens.
	const Ref<SceneState> base = in_node_arg->get_scene_inherited_state();
	if (base.is_valid()) {
		emit_signal(CACHED_NAME("open"), base->get_path());
	}
}

void StageEditor::_press_open_script(Entity *in_node_arg) {
	const Ref<Script> script = in_node_arg->get_script();
	if (script.is_valid()) {
		emit_signal(CACHED_NAME("open_script"), script);
	}
}

void StageEditor::_press_visibility(Entity *in_node_arg) {
	// The release that ends a drag also arrives as a press of the button.
	if (visibility_drag.has_painted()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Toggle Visible"));
	_toggle_visible(in_node_arg);
	// The button of a selected row stands for the whole selection.
	const List<Entity *> selection = editor_selection->get_top_selected_node_list();
	if (selection.size() > 1 && selection.find(in_node_arg) != nullptr) {
		for (Entity *nv : selection) {
			RETURN_IF_NULL(nv);
			if (nv != in_node_arg) {
				_toggle_visible(nv);
			}
		}
	}
	undo_redo->commit_action();
}

void StageEditor::_press_lock(Entity *in_node_arg) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Unlock Node"));
	_stage_add_meta_removal(undo_redo, in_node_arg, "_edit_lock_");
	_stage_announce(undo_redo, this, "node_changed");
	if (Object::cast_to<CanvasItem>(in_node_arg)) {
		_stage_announce(undo_redo, CanvasItemEditor::get_singleton(), "item_lock_status_changed");
	} else if (Object::cast_to<Entity3D>(in_node_arg)) {
		Entity3DEditor *editor_3d = Entity3DEditor::get_singleton();
		_stage_announce(undo_redo, editor_3d, "item_lock_status_changed");
		_stage_call_both_ways(undo_redo, editor_3d, "_refresh_menu_icons");
		_stage_call_both_ways(undo_redo, editor_3d, "update_transform_gizmo");
	}
	undo_redo->commit_action();
}

void StageEditor::_press_group(Entity *in_node_arg) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Ungroup Children"));
	if (in_node_arg->is_class("CanvasItem") || in_node_arg->is_class("Entity3D")) {
		_stage_add_meta_removal(undo_redo, in_node_arg, "_edit_group_");
		_stage_announce(undo_redo, this, "node_changed");
		_stage_announce(undo_redo, CanvasItemEditor::get_singleton(), "item_lock_status_changed");
	}
	undo_redo->commit_action();
}

void StageEditor::_press_pin(Entity *in_node_arg) {
	if (in_node_arg->is_class("AnimationMixer")) {
		AnimationPlayerEditor::get_singleton()->unpin();
		_update_tree();
	}
}

void StageEditor::_press_warning(Entity *in_node_arg) {
	const PackedStringArray warnings = _get_node_warnings(in_node_arg);
	if (warnings.is_empty()) {
		return;
	}
	warning->set_text(stage_rules::warning_dialog_text(warnings));
	warning->popup_centered();
}

void StageEditor::_press_dock_link(Entity *in_node_arg, bool in_groups) {
	// The docks show the selection, so the entity has to be the only thing in it.
	editor_selection->clear();
	editor_selection->add_entity(in_node_arg);
	set_selected(in_node_arg);

	EditorDock *dock = SignalsDock::get_singleton();
	if (in_groups) {
		dock = GroupsDock::get_singleton();
	}
	EditorDockManager::get_singleton()->focus_dock(dock);
}

void StageEditor::_press_unique_name(Entity *in_node_arg) {
	const bool ask = GET_EDITOR_SETTING("docks/scene_tree/ask_before_revoking_unique_name");
	revoke.target = in_node_arg;
	if (!ask) {
		_revoke_unique_name();
		return;
	}

	revoke.never_again->set_pressed(false);
	revoke.question->set_text(vformat(TTR("Revoke unique name for node \"%s\"?"), in_node_arg->get_name()));
	revoke.dialog->reset_size();
	revoke.dialog->popup_centered();
}

void StageEditor::_update_ask_before_revoking_unique_name() {
	if (revoke.never_again->is_pressed()) {
		EditorSettings::get_singleton()->set("docks/scene_tree/ask_before_revoking_unique_name", false);
		revoke.never_again->set_pressed(false);
	}

	_revoke_unique_name();
}

void StageEditor::_revoke_unique_name() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Disable Scene Unique Name"));
	undo_redo->add_do_method(revoke.target, "set_unique_name_in_owner", false);
	undo_redo->add_undo_method(revoke.target, "set_unique_name_in_owner", true);
	_stage_call_both_ways(undo_redo, this, "_update_tree");
	undo_redo->commit_action();
}

// Adds to the action that the caller has open.
void StageEditor::_toggle_visible(Entity *in_node_arg) {
	if (!in_node_arg->has_method(SCENE_NAME(is_visible)) || !in_node_arg->has_method(CACHED_NAME("set_visible"))) {
		return;
	}

	const bool shown = in_node_arg->call(SCENE_NAME(is_visible));
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(in_node_arg, "set_visible", !shown);
	undo_redo->add_undo_method(in_node_arg, "set_visible", shown);
}

void StageEditor::_gui_input(const Ref<InputEvent> &in_event) {
	// Rows are only clicked to connect a script then, so nothing else reacts.
	if (connect_to_script_mode) {
		return;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		_visibility_drag_button(button);
		return;
	}
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_visibility_drag_motion(motion);
		return;
	}
	if (visibility_drag.is_armed() && in_event->is_action_type() && in_event->is_action_pressed(CACHED_NAME("ui_cancel"))) {
		_reset_visibility_drag();
		accept_event();
	}
}

void StageEditor::_visibility_drag_button(const Ref<InputEventMouseButton> &in_button) {
	if (in_button->get_button_index() == MouseButton::RIGHT && visibility_drag.is_armed()) {
		_reset_visibility_drag();
		accept_event();
		return;
	}
	if (in_button->get_button_index() != MouseButton::LEFT) {
		return;
	}

	if (in_button->is_pressed()) {
		const Vector2 pos = tree->get_transform().xform_inv(in_button->get_position());
		if (tree->get_button_id_at_position(pos) != BUTTON_VISIBILITY) {
			return;
		}
		TreeItem *tree_item = tree->get_item_at_position(pos);
		RETURN_IF_NULL(tree_item);
		Entity *node = get_scene_node()->get_entity_or_null(tree_item->get_metadata(0));
		if (node) {
			visibility_drag.arm(node, pos);
		}
	} else if (in_button->is_released() && visibility_drag.is_armed()) {
		if (visibility_drag.has_painted()) {
			visibility_drag.commit();
		}
		// The button press that this release also causes has to find the drag still there.
		member_callable(this, &StageEditor::_reset_visibility_drag).call_deferred();
	}
}

void StageEditor::_visibility_drag_motion(const Ref<InputEventMouseMotion> &in_motion) {
	if (!visibility_drag.is_armed()) {
		return;
	}
	const Vector2 pos = tree->get_transform().xform_inv(in_motion->get_position());
	if (tree->get_button_id_at_position(pos) != BUTTON_VISIBILITY) {
		return;
	}
	if (!visibility_drag.has_painted() && !visibility_drag.is_past(pos, get_viewport()->get_drag_threshold())) {
		return;
	}
	visibility_drag.paint_origin();

	TreeItem *tree_item = tree->get_item_at_position(pos);
	RETURN_IF_NULL(tree_item);
	visibility_drag.paint(get_scene_node()->get_entity_or_null(tree_item->get_metadata(0)));
}

void StageEditor::_reset_visibility_drag() {
	visibility_drag.reset();
}
