/**************************************************************************/
/*  stage_editor.cpp                                                      */

#include "stage_editor.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/groups_dock.h"
#include "editor/docks/signals_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/scene/stage_kind_names.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/filter_line_edit.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/prefab.h"
#include "scene/stage/canvas_layer.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/check_box.h"
#include "scene/ui/check_button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"

namespace {

// The kind is a little smaller than the name, so it reads as a note on it.
constexpr int KIND_NAME_SIZE_STEP = 2;
// Pixels at 100 percent scale. The indent is a guess at what the tree draws
// for one level plus the icon, enough to keep the kind off a long name.
constexpr int KIND_NAME_EDGE = 6;
constexpr int KIND_NAME_GAP = 6;
constexpr int KIND_NAME_INDENT = 32;
constexpr int KIND_NAME_NAME_ROOM = 12;

// A function, because a StringName built at load time runs before the name table exists.
const StringName &_get_kind_meta() {
	return CACHED_NAME("_kind_name");
}

int _get_depth(const TreeItem *in_item) {
	int depth = 0;
	for (const TreeItem *up = in_item->get_parent(); up != nullptr; up = up->get_parent()) {
		depth++;
	}
	return depth;
}

} // namespace

Entity *StageEditor::get_scene_node() const {
	RETURN_VALUE_IF(!is_inside_stage(), nullptr);

	return get_stage()->get_edited_scene_root();
}

PackedStringArray StageEditor::_get_node_configuration_warnings(Entity *in_node_arg) {
	PackedStringArray warnings = in_node_arg->get_configuration_warnings();
	if (in_node_arg == get_scene_node()) {
		Entity2D *node_2d = Object::cast_to<Entity2D>(in_node_arg);
		if (node_2d) {
			// Note: Warn for Entity2D but not all CanvasItems, don't warn for Control nodes.
			// Control nodes may have reasons to use a transformed root node like anchors.
			if (!node_2d->get_position().is_zero_approx()) {
				warnings.append(TTR("The root node of a scene is recommended to not be transformed, since instances of the scene will usually override this. Reset the transform and reload the scene to remove this warning."));
			}
		}
		Entity3D *node_3d = Object::cast_to<Entity3D>(in_node_arg);
		if (node_3d) {
			if (!node_3d->get_position().is_zero_approx()) {
				warnings.append(TTR("The root node of a scene is recommended to not be transformed, since instances of the scene will usually override this. Reset the transform and reload the scene to remove this warning."));
			}
		}
	}
	return warnings;
}

PackedStringArray StageEditor::_get_node_accessibility_configuration_warnings(Entity *in_node_arg) {
	PackedStringArray warnings = in_node_arg->get_accessibility_configuration_warnings();

	return warnings;
}

void StageEditor::_gui_input(const Ref<InputEvent> &in_event) {
	if (connect_to_script_mode) {
		return; // Don't do anything in this mode.
	}

	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid()) {
		if (mb->get_button_index() == MouseButton::LEFT) {
			if (mb->is_pressed()) {
				Vector2 tree_mouse_pos = tree->get_transform().xform_inv(mb->get_position());
				int tree_button_id = tree->get_button_id_at_position(tree_mouse_pos);
				if (tree_button_id == BUTTON_VISIBILITY) {
					TreeItem *tree_item = tree->get_item_at_position(tree_mouse_pos);
					RETURN_IF_NULL(tree_item);
					EntityPath node_path = tree_item->get_metadata(0);
					Entity *node = get_scene_node()->get_entity_or_null(node_path);
					if (node != nullptr) {
						visibility_drag_value = !node->call(SCENE_NAME(is_visible));
						visibility_drag_start_pos = tree_mouse_pos;
						visibility_drag_start_node = node->get_instance_id();
					}
				}
			} else if (mb->is_released() && visibility_drag_start_node.is_valid()) {
				if (!visibility_drag_nodes.is_empty()) {
					EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
					undo_redo->create_action(vformat(TTR("Toggle Visibility of %d Nodes"), visibility_drag_nodes.size()));

					for (ObjectID id : visibility_drag_nodes) {
						Entity *node = ObjectRegistry::get_instance<Entity>(id);
						if (node != nullptr) {
							undo_redo->add_do_method(node, "set_visible", visibility_drag_value);
							undo_redo->add_undo_method(node, "set_visible", !visibility_drag_value);
						}
					}

					undo_redo->commit_action(false);
				}

				// Defer this so that `_cell_button_pressed` can still react to the dragging.
				member_callable(this, &StageEditor::_reset_visibility_drag).call_deferred();
			}
		} else if (mb->get_button_index() == MouseButton::RIGHT && visibility_drag_start_node.is_valid()) {
			_reset_visibility_drag();
			accept_event();
		}

		return;
	}

	Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid()) {
		if (visibility_drag_start_node.is_valid()) {
			Vector2 tree_mouse_pos = tree->get_transform().xform_inv(mm->get_position());
			int tree_button_id = tree->get_button_id_at_position(tree_mouse_pos);
			bool crossed_drag_threshold = visibility_drag_start_pos.distance_to(tree_mouse_pos) > get_viewport()->get_drag_threshold();
			if (tree_button_id == BUTTON_VISIBILITY && (crossed_drag_threshold || !visibility_drag_nodes.is_empty())) {
				Entity *start_node = ObjectRegistry::get_instance<Entity>(visibility_drag_start_node);
				if (start_node != nullptr && (bool)start_node->call(SCENE_NAME(is_visible)) != visibility_drag_value) {
					start_node->call("set_visible", visibility_drag_value);
					visibility_drag_nodes.push_back(visibility_drag_start_node);
				}

				TreeItem *tree_item = tree->get_item_at_position(tree_mouse_pos);
				RETURN_IF_NULL(tree_item);
				EntityPath node_path = tree_item->get_metadata(0);
				Entity *node = get_scene_node()->get_entity_or_null(node_path);
				if (node != nullptr && (bool)node->call(SCENE_NAME(is_visible)) != visibility_drag_value) {
					node->call("set_visible", visibility_drag_value);
					visibility_drag_nodes.push_back(node->get_instance_id());
				}
			}
		}

		return;
	}

	if (in_event->is_action_type()) {
		if (in_event->is_action_pressed(CACHED_NAME("ui_cancel")) && visibility_drag_start_node.is_valid()) {
			_reset_visibility_drag();
			accept_event();
		}
	}
}

void StageEditor::_cell_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button) {
	if (in_button != MouseButton::LEFT) {
		return;
	}

	if (connect_to_script_mode) {
		return; // Don't do anything in this mode.
	}

	TreeItem *item = Object::cast_to<TreeItem>(in_item);
	RETURN_IF_NULL(item);

	EntityPath np = item->get_metadata(0);

	Entity *n = _get_node(np);
	RETURN_IF_NULL(n);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (in_id_arg == BUTTON_SUBSCENE) {
		if (n == get_scene_node()) {
			if (n && n->get_scene_inherited_state().is_valid()) {
				emit_signal(CACHED_NAME("open"), n->get_scene_inherited_state()->get_path());
			}
		} else {
			emit_signal(CACHED_NAME("open"), n->get_scene_file_path());
		}
	} else if (in_id_arg == BUTTON_SCRIPT) {
		Ref<Script> script_typed = n->get_script();
		if (script_typed.is_valid()) {
			emit_signal(CACHED_NAME("open_script"), script_typed);
		}

	} else if (in_id_arg == BUTTON_VISIBILITY) {
		if (!visibility_drag_nodes.is_empty()) {
			return;
		}

		undo_redo->create_action(TTR("Toggle Visible"));
		_toggle_visible(n);
		List<Entity *> selection = editor_selection->get_top_selected_node_list();
		if (selection.size() > 1 && selection.find(n) != nullptr) {
			for (Entity *nv : selection) {
				RETURN_IF_NULL(nv);
				if (nv == n) {
					continue;
				}
				_toggle_visible(nv);
			}
		}
		undo_redo->commit_action();
	} else if (in_id_arg == BUTTON_LOCK) {
		undo_redo->create_action(TTR("Unlock Node"));
		undo_redo->add_do_method(n, "remove_meta", "_edit_lock_");
		undo_redo->add_undo_method(n, "set_meta", "_edit_lock_", true);
		undo_redo->add_do_method(this, "emit_signal", "node_changed");
		undo_redo->add_undo_method(this, "emit_signal", "node_changed");
		if (Object::cast_to<CanvasItem>(n)) {
			undo_redo->add_do_method(CanvasItemEditor::get_singleton(), "emit_signal", "item_lock_status_changed");
			undo_redo->add_undo_method(CanvasItemEditor::get_singleton(), "emit_signal", "item_lock_status_changed");
		} else if (Object::cast_to<Entity3D>(n)) {
			Entity3DEditor *node_3d_editor = Entity3DEditor::get_singleton();
			undo_redo->add_do_method(node_3d_editor, "emit_signal", "item_lock_status_changed");
			undo_redo->add_undo_method(node_3d_editor, "emit_signal", "item_lock_status_changed");
			undo_redo->add_do_method(node_3d_editor, "_refresh_menu_icons");
			undo_redo->add_undo_method(node_3d_editor, "_refresh_menu_icons");
			undo_redo->add_do_method(node_3d_editor, "update_transform_gizmo");
			undo_redo->add_undo_method(node_3d_editor, "update_transform_gizmo");
		}
		undo_redo->commit_action();
	} else if (in_id_arg == BUTTON_PIN) {
		if (n->is_class("AnimationMixer")) {
			AnimationPlayerEditor::get_singleton()->unpin();
			_update_tree();
		}

	} else if (in_id_arg == BUTTON_GROUP) {
		undo_redo->create_action(TTR("Ungroup Children"));

		if (n->is_class("CanvasItem") || n->is_class("Entity3D")) {
			undo_redo->add_do_method(n, "remove_meta", "_edit_group_");
			undo_redo->add_undo_method(n, "set_meta", "_edit_group_", true);
			undo_redo->add_do_method(this, "emit_signal", "node_changed");
			undo_redo->add_undo_method(this, "emit_signal", "node_changed");
			undo_redo->add_do_method(CanvasItemEditor::get_singleton(), "emit_signal", "item_lock_status_changed");
			undo_redo->add_undo_method(CanvasItemEditor::get_singleton(), "emit_signal", "item_lock_status_changed");
		}
		undo_redo->commit_action();
	} else if (in_id_arg == BUTTON_WARNING) {
		PackedStringArray warnings = _get_node_configuration_warnings(n);
		if (accessibility_warnings) {
			warnings.append_array(_get_node_accessibility_configuration_warnings(n));
		}
		if (warnings.is_empty()) {
			return;
		}

		// Improve looks on tooltip, extra spacing on non-bullet point newlines.
		const String bullet_point = U"•  ";
		String all_warnings;
		for (const String &w : warnings) {
			all_warnings += "\n" + bullet_point + w;
		}

		// Limit the line width while keeping some padding.
		// It is not efficient, but it does not have to be.
		const PackedInt32Array boundaries = TS->string_get_word_breaks(all_warnings, "", 80);
		PackedStringArray lines;
		for (int i = 0; i < boundaries.size(); i += 2) {
			const int start = boundaries[i];
			const int end = boundaries[i + 1];
			const String line = all_warnings.substr(start, end - start);
			lines.append(line);
		}
		// We don't want the first two newlines.
		all_warnings = String("\n").join(lines).indent("    ").replace(U"    •", U"\n•").substr(2);

		warning->set_text(all_warnings);
		warning->popup_centered();

	} else if (in_id_arg == BUTTON_SIGNALS) {
		editor_selection->clear();
		editor_selection->add_entity(n);

		set_selected(n);

		EditorDockManager::get_singleton()->focus_dock(SignalsDock::get_singleton());
	} else if (in_id_arg == BUTTON_GROUPS) {
		editor_selection->clear();
		editor_selection->add_entity(n);

		set_selected(n);

		EditorDockManager::get_singleton()->focus_dock(GroupsDock::get_singleton());
	} else if (in_id_arg == BUTTON_UNIQUE) {
		bool ask_before_revoking_unique_name = GET_EDITOR_SETTING("docks/scene_tree/ask_before_revoking_unique_name");
		revoke_node = n;
		if (ask_before_revoking_unique_name) {
			String msg = vformat(TTR("Revoke unique name for node \"%s\"?"), n->get_name());
			ask_before_revoke_checkbox->set_pressed(false);
			revoke_dialog_label->set_text(msg);
			revoke_dialog->reset_size();
			revoke_dialog->popup_centered();
		} else {
			_revoke_unique_name();
		}
	}
}

void StageEditor::_update_ask_before_revoking_unique_name() {
	if (ask_before_revoke_checkbox->is_pressed()) {
		EditorSettings::get_singleton()->set("docks/scene_tree/ask_before_revoking_unique_name", false);
		ask_before_revoke_checkbox->set_pressed(false);
	}

	_revoke_unique_name();
}

void StageEditor::_revoke_unique_name() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();

	undo_redo->create_action(TTR("Disable Scene Unique Name"));
	undo_redo->add_do_method(revoke_node, "set_unique_name_in_owner", false);
	undo_redo->add_undo_method(revoke_node, "set_unique_name_in_owner", true);
	undo_redo->add_do_method(this, "_update_tree");
	undo_redo->add_undo_method(this, "_update_tree");
	undo_redo->commit_action();
}

void StageEditor::_toggle_visible(Entity *in_node_arg) {
	if (in_node_arg->has_method(SCENE_NAME(is_visible)) && in_node_arg->has_method(CACHED_NAME("set_visible"))) {
		bool v = bool(in_node_arg->call(SCENE_NAME(is_visible)));
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->add_do_method(in_node_arg, "set_visible", !v);
		undo_redo->add_undo_method(in_node_arg, "set_visible", v);
	}
}

void StageEditor::_update_node_path(Entity *in_node_arg, bool in_recursive) {
	if (!in_node_arg) {
		return;
	}

	HashMap<Entity *, CachedNode>::Iterator I = node_cache.get(in_node_arg);
	if (!I) {
		return;
	}

	I->value.item->set_metadata(0, _get_node_path(in_node_arg));

	if (!in_recursive) {
		return;
	}

	int cc = in_node_arg->get_child_count(false);
	for (int i = 0; i < cc; i++) {
		Entity *c = in_node_arg->get_child(i, false);
		_update_node_path(c, in_recursive);
	}
}

void StageEditor::_update_node_subtree(Entity *in_node_arg, TreeItem *in_parent, bool in_force) {
	if (!in_node_arg) {
		return;
	}

	// Only owned nodes are editable, since nodes can create their own (manually owned) child nodes,
	// which the editor needs not to know about.

	bool part_of_subscene = false;

	if (!display_foreign && in_node_arg->get_owner() != get_scene_node() && in_node_arg != get_scene_node()) {
		if ((show_enabled_subscene || can_open_instance) && in_node_arg->get_owner() && (get_scene_node()->is_editable_instance(in_node_arg->get_owner()))) {
			part_of_subscene = true;
			// Allow.
		} else {
			// Stale node, remove recursively.
			node_cache.remove(in_node_arg, true);
			return;
		}
	} else {
		part_of_subscene = in_node_arg != get_scene_node() && get_scene_node()->get_scene_inherited_state().is_valid() && get_scene_node()->get_scene_inherited_state()->find_node_by_path(get_scene_node()->get_path_to(in_node_arg)) >= 0;
	}

	HashMap<Entity *, CachedNode>::Iterator I = node_cache.get(in_node_arg);
	TreeItem *item = nullptr;

	bool is_new = false;

	if (I) {
		item = I->value.item;
		TreeItem *current_parent = item->get_parent();

		// Our parent might be re-created because of a changed type.
		if (in_parent && in_parent != current_parent) {
			if (current_parent) {
				current_parent->remove_child(item);
			}
			in_parent->add_child(item);
			I->value.removed = false;
			_move_node_item(in_parent, I);
		}

		if (I->value.has_moved_children) {
			_move_node_children(I);
		}
	} else {
		int index = -1;
		// Check to see if there is a root node for us to reuse.
		if (!in_parent) {
			item = tree->get_root();
			if (!item) {
				item = tree->create_item(nullptr);
			}
			index = 0;
		} else {
			index = in_node_arg->get_index(false);
			item = tree->create_item(in_parent, index);
		}

		I = node_cache.add(in_node_arg, item);
		I->value.index = index;
		is_new = true;
	}

	if (!(in_force || I->value.dirty)) {
		// Nothing to do.
		return;
	}

	if (is_scene_tree_dock) {
		EditorNode::get_singleton()->update_resource_count(in_node_arg);
	}

	_update_node(in_node_arg, item, part_of_subscene);
	I->value.dirty = false;
	I->value.can_run = is_scene_tree_dock && in_node_arg->can_run();

	// Force update all our children if we are new or if we were forced to update.
	bool force_update_children = in_force || is_new;
	// Update all our children.
	for (int i = 0; i < in_node_arg->get_child_count(false); i++) {
		_update_node_subtree(in_node_arg->get_child(i, false), item, force_update_children);
	}

	if (valid_types.size()) {
		bool valid = false;
		for (const StringName &E : valid_types) {
			if (in_node_arg->is_class(E) ||
					EditorNode::get_singleton()->is_object_of_custom_type(in_node_arg, E)) {
				valid = true;
				break;
			} else {
				Ref<Script> node_script = in_node_arg->get_script();
				while (node_script.is_valid()) {
					if (node_script->get_path() == E) {
						valid = true;
						break;
					}
					node_script = node_script->get_base_script();
				}
				if (valid) {
					break;
				}
			}
		}

		if (!valid) {
			_set_item_custom_color(item, get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
			item->set_selectable(0, false);
			item->deselect(0);
			if (selected == in_node_arg) {
				selected = nullptr;
			}
		}
	}
}

void StageEditor::_update_node(Entity *in_node_arg, TreeItem *in_item, bool in_part_of_subscene) {
	// Reset item properties that are not explicitly set in the default case.
	in_item->clear_buttons();
	in_item->remove_meta(CACHED_NAME("custom_color"));
	in_item->clear_custom_color(0);
	in_item->set_selectable(0, true);

	in_item->set_text(0, in_node_arg->get_name());
	in_item->set_text_overrun_behavior(0, TextSystem::OVERRUN_NO_TRIMMING);
	if (can_rename && !in_part_of_subscene) {
		in_item->set_editable(0, true);
	}

	if (can_rename) {
		bool collapsed = in_node_arg->is_displayed_folded();
		if (collapsed) {
			in_item->set_collapsed(true);
		}
	}

	Ref<Texture2D> icon = EditorNode::get_singleton()->get_object_icon(in_node_arg);
	in_item->set_icon(0, icon);
	in_item->set_metadata(0, _get_node_path(in_node_arg));
	in_item->set_meta(_get_kind_meta(), is_scene_tree_dock ? StageKindNames::get_plain_name(in_node_arg->get_class_name()) : String());

	if (!in_node_arg->is_connected("child_order_changed", member_callable(this, &StageEditor::_node_child_order_changed))) {
		in_node_arg->connect("child_order_changed", member_callable(this, &StageEditor::_node_child_order_changed).bind(in_node_arg));
	}

	if (!in_node_arg->is_connected("editor_state_changed", member_callable(this, &StageEditor::_node_editor_state_changed))) {
		in_node_arg->connect("editor_state_changed", member_callable(this, &StageEditor::_node_editor_state_changed).bind(in_node_arg));
	}

	if (connecting_signal || (can_open_instance && is_scene_tree_dock)) {
		if (!in_node_arg->is_connected(CoreStringName(script_changed), member_callable(this, &StageEditor::_node_script_changed))) {
			in_node_arg->connect(CoreStringName(script_changed), member_callable(this, &StageEditor::_node_script_changed).bind(in_node_arg));
		}
	}

	if (connecting_signal) {
		// Add script icons for all scripted nodes.
		Ref<Script> scr = in_node_arg->get_script();
		if (scr.is_valid()) {
			in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Script")), BUTTON_SCRIPT);
			if (EditorNode::get_singleton()->get_object_custom_type_base(in_node_arg) == scr) {
				// Disable button on custom scripts (pure visual cue).
				in_item->set_button_disabled(0, in_item->get_button_count(0) - 1, true);
			}
		}
	}

	if (connect_to_script_mode) {
		Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));

		Ref<Script> scr = in_node_arg->get_script();
		bool has_custom_script = scr.is_valid() && EditorNode::get_singleton()->get_object_custom_type_base(in_node_arg) == scr;
		if (scr.is_null() || has_custom_script) {
			_set_item_custom_color(in_item, get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
			in_item->set_selectable(0, false);

			accent.a *= 0.7;
		}

		if (marked.has(in_node_arg)) {
			String node_name = in_node_arg->get_name();
			if (connecting_signal) {
				node_name += " " + TTR("(Connecting From)");
			}
			in_item->set_text(0, node_name);
			_set_item_custom_color(in_item, accent);
		}
	} else if (in_part_of_subscene) {
		if (valid_types.is_empty()) {
			_set_item_custom_color(in_item, get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
		}
	} else if (marked.has(in_node_arg)) {
		String node_name = in_node_arg->get_name();
		if (connecting_signal) {
			node_name += " " + TTR("(Connecting From)");
		}
		in_item->set_text(0, node_name);
		in_item->set_selectable(0, marked_selectable);
		_set_item_custom_color(in_item, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)));
	} else if (is_scene_tree_dock && !in_node_arg->can_run()) {
		_set_item_custom_color(in_item, get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
	} else if (!marked_selectable && !marked_children_selectable) {
		Entity *node = in_node_arg;
		while (node) {
			if (marked.has(node)) {
				in_item->set_selectable(0, false);
				_set_item_custom_color(in_item, get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
				break;
			}
			node = node->get_parent();
		}
	}

	if (can_rename) { // TODO Should be can edit..
		PackedStringArray warnings = _get_node_configuration_warnings(in_node_arg);
		if (accessibility_warnings) {
			warnings.append_array(_get_node_accessibility_configuration_warnings(in_node_arg));
		}

		const int num_warnings = warnings.size();
		if (num_warnings > 0) {
			StringName warning_icon;
			if (num_warnings == 1) {
				warning_icon = CACHED_NAME("NodeWarning");
			} else if (num_warnings <= 3) {
				warning_icon = vformat("NodeWarnings%d", num_warnings);
			} else {
				warning_icon = CACHED_NAME("NodeWarnings4Plus");
			}

			// Improve looks on tooltip, extra spacing on non-bullet point newlines.
			const String bullet_point = U"•  ";
			String all_warnings;
			for (const String &w : warnings) {
				all_warnings += "\n\n" + bullet_point + w.replace("\n", "\n    ");
			}
			if (num_warnings == 1) {
				all_warnings.remove_at(0); // With only one warning, two newlines do not look great.
			}

			in_item->add_button(0, get_editor_theme_icon(warning_icon), BUTTON_WARNING, false, TTR("Node configuration warning:") + all_warnings);
		}

		if (in_node_arg->is_unique_name_in_owner()) {
			const bool disabled = in_node_arg->get_owner() != EditorNode::get_singleton()->get_edited_scene();
			String button_text = vformat(TTR("This node can be accessed from anywhere within the scene it belongs to by using the '%s' prefix in the node path."), UNIQUE_NODE_PREFIX);
			if (!disabled) {
				button_text += "\n" + TTR("Click to disable this.");
			}
			in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("SceneUniqueName")), BUTTON_UNIQUE, disabled, button_text);
		}

		int num_connections = in_node_arg->get_persistent_signal_connection_count();
		int num_groups = in_node_arg->get_persistent_group_count();

		String msg_temp;
		if (num_connections >= 1) {
			Array arr = { num_connections };
			msg_temp += TTRN("Node has one connection.", "Entity has {num} connections.", num_connections).format(arr, "{num}");
			if (num_groups >= 1) {
				msg_temp += "\n";
			}
		}
		if (num_groups >= 1) {
			msg_temp += TPL(num_groups, TTR("Node is in this group:"), TTR("Node is in the following groups:")) + "\n";

			List<GroupInfo> groups;
			in_node_arg->get_groups(&groups);
			for (const GroupInfo &E : groups) {
				if (E.persistent) {
					msg_temp += String::utf8("•  ") + String(E.name) + "\n";
				}
			}
		} else {
			msg_temp += "\n";
		}

		Ref<Texture2D> icon_temp;
		StageEditorButton signal_temp = BUTTON_SIGNALS;
		String msg_temp_end = TTR("Click to show signals dock.");

		if (num_connections >= 1 && num_groups >= 1) {
			icon_temp = get_editor_theme_icon(CACHED_NAME("SignalsAndGroups"));
		} else if (num_connections >= 1) {
			icon_temp = get_editor_theme_icon(CACHED_NAME("Signals"));
		} else if (num_groups >= 1) {
			icon_temp = get_editor_theme_icon(CACHED_NAME("Groups"));
			signal_temp = BUTTON_GROUPS;
			msg_temp_end = TTR("Click to show groups dock.");
		}

		if (num_connections >= 1 || num_groups >= 1) {
			msg_temp += msg_temp_end;
			in_item->add_button(0, icon_temp, signal_temp, false, msg_temp);
		}
	}

	{
		_update_node_tooltip(in_node_arg, in_item);
		Callable delay_update_tooltip = member_callable(this, &StageEditor::_queue_update_node_tooltip);
		if (in_node_arg->is_connected("editor_description_changed", delay_update_tooltip)) {
			in_node_arg->disconnect("editor_description_changed", delay_update_tooltip);
		}
		in_node_arg->connect("editor_description_changed", delay_update_tooltip.bind(in_item));
	}

	// Show buttons only when necessary (StageDock) to avoid crashes.
	if (can_open_instance && is_scene_tree_dock) {
		Ref<Script> scr = in_node_arg->get_script();
		if (scr.is_valid()) {
			String additional_notes;
			Color button_color = Color(1, 1, 1);
			// Can't set tooltip after adding button, need to do it before.
			if (scr->is_tool()) {
				if (Engine::get_singleton()->is_recovery_mode_hint()) {
					additional_notes += "\n" + TTR("This script can run in the editor.\nIt is currently disabled due to recovery mode.");
					button_color = get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor));
				} else {
					additional_notes += "\n" + TTR("This script is currently running in the editor.");
					button_color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
				}
			}
			if (EditorNode::get_singleton()->get_object_custom_type_base(in_node_arg) == scr) {
				additional_notes += "\n" + TTR("This script is a custom type.");
				button_color.a = 0.5;
			}
			in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Script")), BUTTON_SCRIPT, false, TTR("Open Script:") + " " + scr->get_path() + additional_notes);
			in_item->set_button_color(0, in_item->get_button_count(0) - 1, button_color);
		}

		if (in_node_arg->has_meta("_edit_lock_")) {
			in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Lock")), BUTTON_LOCK, false, TTR("Node is locked.\nClick to unlock it."));
		}
		if (in_node_arg->has_meta("_edit_group_")) {
			in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Group")), BUTTON_GROUP, false, TTR("Children are not selectable.\nClick to make them selectable."));
		}

		if (in_node_arg->has_method(SCENE_NAME(is_visible)) && in_node_arg->has_method(CACHED_NAME("set_visible")) && in_node_arg->has_signal(SCENE_NAME(visibility_changed))) {
			bool is_visible = in_node_arg->call(SCENE_NAME(is_visible));
			if (is_visible) {
				in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("GuiVisibilityVisible")), BUTTON_VISIBILITY, false, TTR("Toggle Visibility"));
			} else {
				in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("GuiVisibilityHidden")), BUTTON_VISIBILITY, false, TTR("Toggle Visibility"));
			}
			const Callable vis_changed = member_callable(this, &StageEditor::_node_visibility_changed);
			if (!in_node_arg->is_connected(SCENE_NAME(visibility_changed), vis_changed)) {
				in_node_arg->connect(SCENE_NAME(visibility_changed), vis_changed.bind(in_node_arg));
			}
			_update_visibility_color(in_node_arg, in_item);
		}

		if (in_node_arg->is_class("AnimationMixer")) {
			bool is_pinned = AnimationPlayerEditor::get_singleton()->get_editing_node() == in_node_arg && AnimationPlayerEditor::get_singleton()->is_pinned();

			if (is_pinned) {
				in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("Pin")), BUTTON_PIN, false, TTR("AnimationPlayer is pinned.\nClick to unpin."));
			}
		}
	}

	if (editor_selection) {
		if (editor_selection->is_selected(in_node_arg)) {
			in_item->select(0);
		}
	}

	if (selected == in_node_arg) {
		if (!editor_selection) {
			in_item->select(0);
		} else {
			in_item->set_as_cursor(0);
		}
	}
}

// The kind sits at the right of the row, before its buttons, because the tree
// draws a cell as one run of text in one color and offers no spot after the name.
void StageEditor::_draw_kind_names() {
	TreeItem *item = tree->get_item_at_position(Point2(1, 1));
	if (item == nullptr) {
		return;
	}
	const Ref<Font> font = tree->get_theme_font(SCENE_NAME(font), CACHED_NAME("Tree"));
	const int font_size = MAX(tree->get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Tree")) - KIND_NAME_SIZE_STEP, 1);
	const Color color = get_theme_color(CACHED_NAME("font_placeholder_color"), EditorStringName(Editor));
	const float scroll_width = tree->get_vscroll_bar()->is_visible() ? tree->get_vscroll_bar()->get_size().x : 0;
	const float edge = tree->get_size().x - scroll_width - EDSCALE_RND(KIND_NAME_EDGE);
	const float name_room = EDSCALE_RND(KIND_NAME_NAME_ROOM);
	const float row_step = tree->get_item_rect(item, 0).size.y;
	float row_top = tree->get_item_rect(item, 0).position.y;
	for (; item != nullptr && row_top < tree->get_size().y; item = item->get_next_visible(), row_top += row_step) {
		const String kind = item->get_meta(_get_kind_meta(), String());
		if (kind.is_empty()) {
			continue;
		}
		const int buttons = item->get_button_count(0);
		const float right = buttons > 0 ? tree->get_item_rect(item, 0, 0).position.x - EDSCALE_RND(KIND_NAME_GAP) : edge;
		const float width = font->get_string_size(kind, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size).x;
		const float name_end = EDSCALE_RND(KIND_NAME_INDENT) * _get_depth(item) + font->get_string_size(item->get_text(0), HORIZONTAL_ALIGNMENT_LEFT, -1, tree->get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Tree"))).x;
		if (right - width < name_end + name_room) {
			continue;
		}
		const float baseline = row_top + (row_step - font->get_height(font_size)) * 0.5 + font->get_ascent(font_size);
		tree->draw_string(font, Point2(right - width, baseline), kind, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, color);
	}
}

void StageEditor::_update_if_clean() {
	if (tree_dirty) {
		return;
	}

	member_callable(this, &StageEditor::_update_tree).call_deferred(false);
	tree_dirty = true;
}

void StageEditor::_queue_update_node_tooltip(Entity *in_node_arg, TreeItem *in_item) {
	Callable update_tooltip = member_callable(this, &StageEditor::_update_node_tooltip);
	if (update_node_tooltip_delay->is_connected("timeout", update_tooltip)) {
		update_node_tooltip_delay->disconnect("timeout", update_tooltip);
	}

	update_node_tooltip_delay->connect("timeout", update_tooltip.bind(in_node_arg, in_item));
	update_node_tooltip_delay->start();
}

void StageEditor::_update_node_tooltip(Entity *in_node_arg, TreeItem *in_item) {
	// Display the node name in all tooltips so that long node names can be previewed
	// without having to rename them.
	String tooltip = in_node_arg->get_name();

	if (in_node_arg == get_scene_node() && in_node_arg->get_scene_inherited_state().is_valid()) {
		if (in_item->get_button_by_id(0, BUTTON_SUBSCENE) == -1) {
			in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("InstanceOptions")), BUTTON_SUBSCENE, false, TTR("Open in Editor"));
		}
		tooltip += String("\n" + TTR("Inherits:") + " " + in_node_arg->get_scene_inherited_state()->get_path());
	} else if (in_node_arg != get_scene_node() && in_node_arg->is_instance() && can_open_instance) {
		if (in_item->get_button_by_id(0, BUTTON_SUBSCENE) == -1) {
			in_item->add_button(0, get_editor_theme_icon(CACHED_NAME("InstanceOptions")), BUTTON_SUBSCENE, false, TTR("Open in Editor"));
		}
		tooltip += String("\n" + TTR("Instance:") + " " + in_node_arg->get_scene_file_path());
	}

	StringName custom_type = EditorNode::get_singleton()->get_object_custom_type_name(in_node_arg);
	tooltip += "\n" + TTR("Type:") + " " + (custom_type != StringName() ? String(custom_type) : in_node_arg->get_class());

	if (!in_node_arg->get_editor_description().is_empty()) {
		const PackedInt32Array boundaries = TS->string_get_word_breaks(in_node_arg->get_editor_description(), "", 80);
		tooltip += "\n";

		for (int i = 0; i < boundaries.size(); i += 2) {
			const int start = boundaries[i];
			const int end = boundaries[i + 1];
			tooltip += "\n" + in_node_arg->get_editor_description().substr(start, end - start).rstrip("\n");
		}
	}

	in_item->set_tooltip_text(0, tooltip);
}

void StageEditor::_node_visibility_changed(Entity *in_node_arg) {
	HashMap<Entity *, CachedNode>::Iterator I = node_cache.get(in_node_arg, false);
	if (!I) {
		// We leave these signals connected when switching tabs.
		// If the node is not in cache it was for a different tab.
		return;
	}

	if (!in_node_arg || (in_node_arg != get_scene_node() && !in_node_arg->get_owner())) {
		return;
	}

	TreeItem *item;
	if (I->value.item && I->value.item->get_metadata(0) == _get_node_path(in_node_arg)) {
		item = I->value.item;
	} else {
		item = _find(tree->get_root(), _get_node_path(in_node_arg));
	}

	if (!item) {
		return;
	}

	int idx = item->get_button_by_id(0, BUTTON_VISIBILITY);
	RETURN_IF(idx == -1);

	bool node_visible = false;

	if (in_node_arg->has_method(SCENE_NAME(is_visible))) {
		node_visible = in_node_arg->call(SCENE_NAME(is_visible));
		if (Object::cast_to<CanvasItem>(in_node_arg) || Object::cast_to<CanvasLayer>(in_node_arg) || Object::cast_to<Window>(in_node_arg)) {
			CanvasItemEditor::get_singleton()->get_viewport_control()->queue_redraw();
		}
	}

	if (node_visible) {
		item->set_button(0, idx, get_editor_theme_icon(CACHED_NAME("GuiVisibilityVisible")));
	} else {
		item->set_button(0, idx, get_editor_theme_icon(CACHED_NAME("GuiVisibilityHidden")));
	}

	_update_visibility_color(in_node_arg, item);
}

void StageEditor::_update_visibility_color(Entity *in_node_arg, TreeItem *in_item) {
	if (in_node_arg->has_method(CACHED_NAME("is_visible_in_stage"))) {
		Color color(1, 1, 1, 1);
		bool visible_on_screen = in_node_arg->call("is_visible_in_stage");
		if (!visible_on_screen) {
			color.a = 0.6;
		}
		int idx = in_item->get_button_by_id(0, BUTTON_VISIBILITY);
		in_item->set_button_color(0, idx, color);
	}
}

void StageEditor::_set_item_custom_color(TreeItem *in_item, Color in_color) {
	in_item->set_custom_color(0, in_color);
	in_item->set_meta(CACHED_NAME("custom_color"), in_color);
}

void StageEditor::_node_script_changed(Entity *in_node_arg) {
	HashMap<Entity *, CachedNode>::Iterator I = node_cache.get(in_node_arg, false);
	if (!I) {
		// We leave these signals connected when switching tabs.
		// If the node is not in cache it was for a different tab.
		return;
	}

	node_cache.mark_dirty(in_node_arg);

	_update_if_clean();
}

void StageEditor::_move_node_children(HashMap<Entity *, CachedNode>::Iterator &in_I) {
	TreeItem *item = in_I->value.item;
	TreeItem *previous_item = nullptr;
	Entity *node = in_I->key;
	int cc = node->get_child_count(false);

	for (int i = 0; i < cc; i++) {
		HashMap<Entity *, CachedNode>::Iterator CI = node_cache.get(node->get_child(i, false));
		if (CI) {
			_move_node_item(item, CI, previous_item);
			previous_item = CI->value.item;
		} else {
			previous_item = nullptr;
		}
	}

	in_I->value.has_moved_children = false;
}

void StageEditor::_move_node_item(TreeItem *in_parent, HashMap<Entity *, CachedNode>::Iterator &in_I, TreeItem *in_correct_prev) {
	if (!in_parent) {
		return;
	}

	Entity *node = in_I->key;

	int current_node_index = node->get_index(false);
	int current_item_index = -1;
	TreeItem *item = in_I->value.item;

	if (item->get_parent() != in_parent) {
		TreeItem *p = item->get_parent();
		if (p) {
			item->get_parent()->remove_child(item);
		}
		in_parent->add_child(item);
		in_I->value.removed = false;
		current_item_index = in_parent->get_child_count() - 1;
		in_I->value.index = current_item_index;
	}

	if (in_I->value.index != current_node_index) {
		bool already_in_correct_location;
		if (current_item_index >= 0) {
			// If we just re-parented we know our index.
			already_in_correct_location = current_item_index == current_node_index;
		} else if (in_correct_prev) {
			// It's cheaper to check if we're set up correctly by checking via correct_prev if we can
			already_in_correct_location = item->get_prev() == in_correct_prev;
		} else {
			already_in_correct_location = item->get_index() == current_node_index;
		}

		// Are we already in the right place?
		if (already_in_correct_location) {
			in_I->value.index = current_node_index;
			return;
		}

		// Are we the first node?
		if (current_node_index == 0) {
			// There has to be at least 1 other node, otherwise we would not have gotten here.
			TreeItem *neighbor_item = in_parent->get_first_child();
			item->move_before(neighbor_item);
		} else {
			TreeItem *prev_item = in_correct_prev;
			if (!prev_item) {
				prev_item = in_parent->get_child(CLAMP(current_node_index - 1, 0, in_parent->get_child_count() - 1));
			}
			item->move_after(prev_item);
		}

		in_I->value.index = current_node_index;
	}
}

void StageEditor::_node_child_order_changed(Entity *in_node_arg) {
	// Do not try to change children on nodes currently marked for removal.
	HashMap<Entity *, CachedNode>::Iterator I = node_cache.get(in_node_arg, false);
	if (I) {
		node_cache.mark_dirty(I->key);
		I->value.has_moved_children = true;
	}

	_update_if_clean();
}

void StageEditor::_node_editor_state_changed(Entity *in_node_arg) {
	node_cache.mark_dirty(in_node_arg);
	HashMap<Entity *, CachedNode>::Iterator I = node_cache.get(in_node_arg, false);
	if (I) {
		if (in_node_arg->is_inside_stage() && in_node_arg->can_run() != I->value.can_run) {
			// All our children also change process mode.
			node_cache.mark_children_dirty(in_node_arg, true);
		}
	}

	_update_if_clean();
}

void StageEditor::_node_added(Entity *in_node_arg) {
	if (!get_scene_node()) {
		return;
	}

	if (in_node_arg != get_scene_node() && !get_scene_node()->is_ancestor_of(in_node_arg)) {
		return;
	}

	node_cache.mark_dirty(in_node_arg);
	_update_if_clean();
}

void StageEditor::_node_removed(Entity *in_node_arg) {
	if (EditorNode::get_singleton()->is_exiting()) {
		return; // Speed up exit.
	}

	if (EditorNode::get_singleton()->is_changing_scene()) {
		return; // Switching tabs we will be destroying node cache anyway.
	}

	if (!get_scene_node()) {
		return;
	}

	if (in_node_arg != get_scene_node() && !get_scene_node()->is_ancestor_of(in_node_arg)) {
		return;
	}
	node_cache.remove(in_node_arg);
	_update_if_clean();
}

void StageEditor::_node_renamed(Entity *in_node_arg) {
	if (!get_scene_node()) {
		return;
	}

	if (in_node_arg != get_scene_node() && !get_scene_node()->is_ancestor_of(in_node_arg)) {
		return;
	}

	node_cache.mark_dirty(in_node_arg);
	// Recursively update child node paths.
	_update_node_path(in_node_arg, true);

	emit_signal(CACHED_NAME("entity_renamed"));

	_update_if_clean();
}

void StageEditor::_update_tree(bool in_scroll_to_selected) {
	if (!is_inside_stage()) {
		tree_dirty = false;
		return;
	}

	Entity *scene_node = get_scene_node();
	const ObjectID scene_id = scene_node ? scene_node->get_instance_id() : ObjectID();
	if (node_cache.current_scene_id != scene_id) {
		_reset();
		marked.clear();
		node_cache.current_scene_id = scene_id;
		node_cache.force_update = true;
	}

	if (!update_when_invisible && !is_visible_in_stage()) {
		return;
	}

	if (tree->is_editing()) {
		return;
	}

	updating_tree = true;

	last_hash = hash_djb2_one_64(0);

	if (node_cache.current_scene_id.is_valid()) {
		// Handle pinning/unpinning the animation player only do this once per iteration.
		Entity *pinned_node = AnimationPlayerEditor::get_singleton()->get_editing_node();
		// If pinned state changed, update the currently pinned node.
		if (AnimationPlayerEditor::get_singleton()->is_pinned() != node_cache.current_has_pin) {
			node_cache.current_has_pin = AnimationPlayerEditor::get_singleton()->is_pinned();
			if (node_cache.has(pinned_node)) {
				node_cache.mark_dirty(pinned_node);
			}
		}
		// If the current pinned node changed update both the old and new node.
		if (node_cache.current_pinned_node != pinned_node) {
			// get_editing_node() will return deleted nodes. If the nodes are not in cache don't try to mark them.
			if (node_cache.has(pinned_node)) {
				node_cache.mark_dirty(pinned_node);
			}
			if (node_cache.has(node_cache.current_pinned_node)) {
				node_cache.mark_dirty(node_cache.current_pinned_node);
			}
			node_cache.current_pinned_node = pinned_node;
		}
		_update_node_subtree(get_scene_node(), nullptr, node_cache.force_update);
		_compute_hash(get_scene_node(), last_hash);

		node_cache.delete_pending();
	}

	updating_tree = false;
	tree_dirty = false;
	node_cache.force_update = false;

	if (!filter.strip_edges().is_empty() || !show_all_nodes) {
		_update_filter(nullptr, in_scroll_to_selected);
	} else {
		emit_signal(CACHED_NAME("rows_changed"));
	}
}

String StageEditor::describe_rows(const Tree *in_tree) {
	int count = 0;
	TreeItem *item = in_tree->get_root();
	// A hidden root is still a visible item, but it has no row.
	if (item && in_tree->is_root_hidden()) {
		item = item->get_next_in_tree();
	}
	for (; item; item = item->get_next_in_tree()) {
		count += item->is_visible_in_tree();
	}
	return vformat(TTRN("%d thing", "%d things", count), count);
}

bool StageEditor::_update_filter(TreeItem *in_parent, bool in_scroll_to_selected) {
	TreeItem *last_selected = nullptr;
	bool result = _update_filter_helper(in_parent, in_scroll_to_selected, last_selected);
	if (in_scroll_to_selected && last_selected) {
		// Scrolling to the first selected in the _update_filter call above followed by the last
		// selected here is enough to frame all selected items as well as possible.
		member_callable(this, &StageEditor::_tree_scroll_to_item).call_deferred(last_selected->get_instance_id(), false);
	}
	emit_signal(CACHED_NAME("rows_changed"));
	return result;
}

bool StageEditor::_update_filter_helper(TreeItem *in_parent, bool in_scroll_to_selected, TreeItem *&out_last_selected) {
	if (!in_parent) {
		in_parent = tree->get_root();
		filter_term_warning.clear();
	}

	if (!in_parent) {
		// Tree is empty, nothing to do here.
		return false;
	}

	// Now find other reasons to keep this Entity, too.
	PackedStringArray terms = filter.to_lower().split_spaces();
	bool keep = _item_matches_all_terms(in_parent, terms);

	bool selectable = keep;
	bool is_root = in_parent == tree->get_root();

	if (keep) {
		Entity *n = _get_node(in_parent->get_metadata(0));
		if (!in_parent->is_visible() || (is_root && tree->is_root_hidden())) {
			// Place back moved out children from when this item has hidden.
			HashMap<Entity *, CachedNode>::Iterator I = node_cache.get(n, false);
			if (I && I->value.has_moved_children) {
				_update_node_subtree(I->value.node, nullptr, true);
			}
		}

		if (!valid_types.is_empty()) {
			selectable = false;
			for (const StringName &E : valid_types) {
				if (n->is_class(E) ||
						EditorNode::get_singleton()->is_object_of_custom_type(n, E)) {
					selectable = true;
					break;
				} else {
					Ref<Script> node_script = n->get_script();
					while (node_script.is_valid()) {
						if (node_script->get_path() == E) {
							selectable = true;
							break;
						}
						node_script = node_script->get_base_script();
					}
					if (selectable) {
						break;
					}
				}
			}
		}
	}

	bool keep_for_children = false;
	for (TreeItem *child = in_parent->get_first_child(); child; child = child->get_next()) {
		// Always keep if at least one of the children are kept.
		// Only scroll if we haven't already found a child to scroll to.
		keep_for_children = _update_filter_helper(child, in_scroll_to_selected && !keep_for_children, out_last_selected) || keep_for_children;
	}

	if (!is_root) {
		if (show_all_nodes) {
			in_parent->set_visible(keep_for_children || keep);
		} else {
			// Show only selectable nodes, or parents of selectable.
			in_parent->set_visible(keep_for_children || selectable);
		}
	}

	if (selectable) {
		Color custom_color = in_parent->get_meta(CACHED_NAME("custom_color"), Color(0, 0, 0, 0));
		if (custom_color == Color(0, 0, 0, 0)) {
			in_parent->clear_custom_color(0);
		} else {
			in_parent->set_custom_color(0, custom_color);
		}

		in_parent->set_selectable(0, true);
	} else if (keep_for_children) {
		in_parent->set_visible(!hide_filtered_out_parents || is_root);

		if (!in_parent->is_visible()) {
			TreeItem *candidate_sibling = in_parent;
			TreeItem *filtered_parent = in_parent->get_parent();
			while (filtered_parent) {
				if (filtered_parent == tree->get_root() || (filtered_parent->is_selectable(0) && filtered_parent->is_visible())) {
					break;
				}
				candidate_sibling = filtered_parent;
				filtered_parent = filtered_parent->get_parent();
			}

			if (filtered_parent) {
				for (Variant &item : in_parent->get_children()) {
					TreeItem *ti = Object::cast_to<TreeItem>(item);
					bool is_selected = ti->is_selected(0);

					in_parent->remove_child(ti);
					filtered_parent->add_child(ti);
					ti->move_after(candidate_sibling);
					candidate_sibling = ti;

					if (is_selected) {
						ti->select(0);
					}

					HashMap<Entity *, CachedNode>::Iterator I = node_cache.get(_get_node(in_parent->get_metadata(0)), false);
					if (I) {
						I->value.has_moved_children = true;
					}
				}

				return false;
			}
		} else {
			in_parent->set_custom_color(0, get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor)));
			in_parent->set_selectable(0, false);
		}
	}
	if (is_root) {
		tree->set_hide_root(hide_filtered_out_parents && !selectable);
		if (tree->is_root_hidden()) {
			in_parent->set_collapsed(false);
		}
	}

	if (editor_selection) {
		Entity *n = _get_node(in_parent->get_metadata(0));
		if (selectable) {
			if (n && editor_selection->is_selected(n)) {
				if (in_scroll_to_selected) {
					// Needs to be deferred to account for possible root visibility change.
					member_callable(this, &StageEditor::_tree_scroll_to_item).call_deferred(in_parent->get_instance_id(), false);
				} else {
					out_last_selected = in_parent;
				}
			}
		}
	}

	return in_parent->is_visible();
}

bool StageEditor::_node_matches_class_term(const Entity *in_item_node, const String &in_term) {
	if (in_term.is_empty()) {
		// An empty term matches every item.
		return true;
	}
	Ref<Script> item_script = in_item_node->get_script();
	while (item_script.is_valid()) {
		String global_name = item_script->get_global_name();
		if (global_name.to_lower().contains(in_term)) {
			return true;
		}
		item_script = item_script->get_base_script();
	}

	String type = in_item_node->get_class();
	// Every Entity is a Entity, duh!
	while (type != "Entity") {
		if (type.to_lower().contains(in_term)) {
			return true;
		}

		type = ClassRegistry::get_parent_class(type);
	}

	return false;
}

bool StageEditor::_item_matches_all_terms(TreeItem *in_item, const PackedStringArray &in_terms) {
	if (in_terms.is_empty()) {
		return true;
	}

	for (int i = 0; i < in_terms.size(); i++) {
		const String &term = in_terms[i];

		// Recognize special filter.
		if (term.contains_char(':') && !term.get_slicec(':', 0).is_empty()) {
			String parameter = term.get_slicec(':', 0);
			String argument = term.get_slicec(':', 1);

			if (parameter == "type" || parameter == "t") {
				// Filter by Type.
				Entity *item_node = _get_node(in_item->get_metadata(0));
				if (!_node_matches_class_term(item_node, argument)) {
					return false;
				}
			} else if (parameter == "group" || parameter == "g") {
				// Filter by Group.
				Entity *node = _get_node(in_item->get_metadata(0));

				if (argument.is_empty()) {
					// When argument is empty, match all Nodes belonging to any exposed group.
					if (node->get_persistent_group_count() == 0) {
						return false;
					}
				} else {
					List<Entity::GroupInfo> group_info_list;
					node->get_groups(&group_info_list);

					bool term_in_groups = false;
					for (const Entity::GroupInfo &group_info : group_info_list) {
						if (!group_info.persistent) {
							continue; // Ignore internal groups.
						}
						if (String(group_info.name).to_lower().contains(argument)) {
							term_in_groups = true;
							break;
						}
					}
					if (!term_in_groups) {
						return false;
					}
				}
			} else if (filter_term_warning.is_empty()) {
				filter_term_warning = vformat(TTR("\"%s\" is not a known filter."), parameter);
				continue;
			}
		} else {
			// Default.
			if (!in_item->get_text(0).to_lower().contains(term)) {
				return false;
			}
		}
	}

	return true;
}

void StageEditor::_compute_hash(Entity *in_node_arg, uint64_t &hash) {
	// Nodes are added and removed by Entity* pointers.
	hash = hash_djb2_one_64((ptrdiff_t)in_node_arg, hash);
	// This hash is non-commutative: if the node order changes so will the hash.
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_compute_hash(in_node_arg->get_child(i), hash);
	}
}

void StageEditor::_reset() {
	// Stop any waiting change to tooltip.
	update_node_tooltip_delay->stop();
	tree->clear();
	node_cache.clear();
}

void StageEditor::_test_update_tree() {
	pending_test_update = false;

	if (!is_inside_stage()) {
		return;
	}

	if (tree_dirty) {
		return; // Don't even bother.
	}

	uint64_t hash = hash_djb2_one_64(0);
	if (get_scene_node()) {
		_compute_hash(get_scene_node(), hash);
	}

	// Test hash.
	if (hash == last_hash) {
		return; // Did not change.
	}

	_update_if_clean();
}

void StageEditor::_stage_run_mode_changed() {
	member_callable(this, &StageEditor::_update_tree).call_deferred(false);
	tree_dirty = true;
}

void StageEditor::_stage_changed() {
	if (EditorNode::get_singleton()->is_exiting()) {
		return; // Speed up exit.
	}

	if (pending_test_update) {
		return;
	}

	if (tree_dirty) {
		return;
	}

	member_callable(this, &StageEditor::_test_update_tree).call_deferred();
	pending_test_update = true;
}

void StageEditor::_selected_changed() {
	TreeItem *s = tree->get_selected();
	RETURN_IF_NULL(s);
	EntityPath np = s->get_metadata(0);

	Entity *n = _get_node(np);

	if (n == selected) {
		return;
	}

	selected = n;

	blocked++;
	emit_signal(CACHED_NAME("node_selected"));
	blocked--;
}

void StageEditor::_deselect_items() {
	// Clear currently selected items in scene tree dock.
	if (editor_selection) {
		editor_selection->clear();
		emit_signal(CACHED_NAME("node_changed"));
	}
}

void StageEditor::_cell_multi_selected(Object *in_object, int in_cell, bool in_selected) {
	TreeItem *item = Object::cast_to<TreeItem>(in_object);
	RETURN_IF_NULL(item);

	if (!item->is_visible()) {
		return;
	}

	EntityPath np = item->get_metadata(0);

	Entity *n = _get_node(np);

	if (!n) {
		return;
	}

	if (!editor_selection) {
		return;
	}

	if (in_selected) {
		editor_selection->add_entity(n);

	} else {
		editor_selection->remove_entity(n);
	}

	// Emitted "selected" in _selected_changed() when select single node, so select multiple node emit "changed".
	if (editor_selection->get_selection().size() > 1 && !pending_selection_update) {
		pending_selection_update = true;
		member_callable(this, &StageEditor::_process_selection_update).call_deferred();
	}
}

void StageEditor::_process_selection_update() {
	pending_selection_update = false;
	emit_signal(CACHED_NAME("node_changed"));
}

void StageEditor::_tree_scroll_to_item(ObjectID in_item_id, bool in_center_on_item) {
	RETURN_IF_NULL(tree);
	TreeItem *item = ObjectRegistry::get_instance<TreeItem>(in_item_id);
	if (item) {
		tree->scroll_to_item(item, in_center_on_item);
	}
}

void StageEditor::_reset_visibility_drag() {
	visibility_drag_value = false;
	visibility_drag_start_pos = Vector2();
	visibility_drag_start_node = ObjectID();
	visibility_drag_nodes.clear();
}

void StageEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			get_stage()->connect("stage_changed", member_callable(this, &StageEditor::_stage_changed));
			get_stage()->connect("stage_run_mode_changed", member_callable(this, &StageEditor::_stage_run_mode_changed));
			get_stage()->connect("entity_added", member_callable(this, &StageEditor::_node_added));
			get_stage()->connect("entity_removed", member_callable(this, &StageEditor::_node_removed));
			get_stage()->connect("entity_renamed", member_callable(this, &StageEditor::_node_renamed));
			get_stage()->connect(SCENE_NAME(entity_configuration_warning_changed), member_callable(this, &StageEditor::_warning_changed));

			tree->connect("item_collapsed", member_callable(this, &StageEditor::_cell_collapsed));

			_update_tree();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			get_stage()->disconnect("stage_changed", member_callable(this, &StageEditor::_stage_changed));
			get_stage()->disconnect("stage_run_mode_changed", member_callable(this, &StageEditor::_stage_run_mode_changed));
			get_stage()->disconnect("entity_added", member_callable(this, &StageEditor::_node_added));
			get_stage()->disconnect("entity_removed", member_callable(this, &StageEditor::_node_removed));
			get_stage()->disconnect("entity_renamed", member_callable(this, &StageEditor::_node_renamed));
			tree->disconnect("item_collapsed", member_callable(this, &StageEditor::_cell_collapsed));
			get_stage()->disconnect(SCENE_NAME(entity_configuration_warning_changed), member_callable(this, &StageEditor::_warning_changed));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			// Wait for the node to be inspected before triggering the unfolding.
			tree->add_theme_constant_override("dragging_unfold_wait_msec", (float)GET_EDITOR_SETTING("interface/editor/timers/dragging_hover_wait_seconds") * 1000 * 2);
			tree->add_theme_constant_override("icon_max_width", get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)));
			[[fallthrough]];
		}
		case NOTIFICATION_TRANSLATION_CHANGED: {
			// When we change theme or translation we need to re-do everything.
			_reset();
			_update_tree();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				TreeItem *item = nullptr;
				if (selected) {
					// Scroll to selected node.
					item = _find(tree->get_root(), _get_node_path(selected));
				} else if (marked.size() == 1) {
					// Scroll to a single marked node.
					Entity *marked_node = *marked.begin();
					if (marked_node) {
						item = _find(tree->get_root(), _get_node_path(marked_node));
					}
				}

				bool has_item = item;

				if (update_when_invisible) {
					if (has_item) {
						ObjectID item_id = item->get_instance_id();
						member_callable(this, &StageEditor::_tree_scroll_to_item).call_deferred(item_id, true);
					}
				} else {
					member_callable(this, &StageEditor::_update_tree).call_deferred(has_item);
				}
			}
		} break;

		case NOTIFICATION_APPLICATION_FOCUS_OUT:
		case NOTIFICATION_WM_WINDOW_FOCUS_OUT: {
			_reset_visibility_drag();
		} break;
	}
}

TreeItem *StageEditor::_find(TreeItem *in_node_arg, const EntityPath &in_path) {
	if (!in_node_arg) {
		return nullptr;
	}

	EntityPath np = in_node_arg->get_metadata(0);
	if (np == in_path) {
		return in_node_arg;
	}

	TreeItem *children = in_node_arg->get_first_child();
	while (children) {
		TreeItem *n = _find(children, in_path);
		if (n) {
			return n;
		}
		children = children->get_next();
	}

	return nullptr;
}

void StageEditor::set_selected(Entity *in_node_arg, bool in_emit_selected) {
	RETURN_IF(blocked > 0);

	if (pending_test_update) {
		_test_update_tree();
	}

	if (tree_dirty) {
		_update_tree();
	}

	if (selected == in_node_arg) {
		return;
	}
	selected = in_node_arg;

	TreeItem *item = in_node_arg ? _find(tree->get_root(), _get_node_path((in_node_arg))) : nullptr;
	if (item) {
		if (auto_expand_selected) {
			// Make visible when it's collapsed.
			TreeItem *node = item->get_parent();
			while (node) {
				node->set_collapsed(false);
				node = node->get_parent();
			}
			item->select(0);
			tree->ensure_cursor_is_visible();
		} else {
			// Ensure the node is selected and visible for the user if the node
			// is not collapsed.
			bool collapsed = false;
			TreeItem *node = item;
			while (node && node != tree->get_root()) {
				if (node->is_collapsed()) {
					collapsed = true;
					break;
				}
				node = node->get_parent();
			}
			if (!collapsed) {
				item->select(0);
				tree->ensure_cursor_is_visible();
			}
		}
	}

	if (in_emit_selected) {
		emit_signal(CACHED_NAME("node_selected"));
	}
}

void StageEditor::rename_node(Entity *in_node_arg, const String &in_name_arg, TreeItem *in_item) {
	TreeItem *item;
	if (in_item) {
		item = in_item; // During batch rename the paths may change, so using _find() is unreliable.
	} else {
		item = _find(tree->get_root(), _get_node_path(in_node_arg));
	}
	RETURN_IF_NULL(item);
	bool check_for_unique_name_token = !in_name_arg.is_empty() && in_name_arg[0] == '%';
	String substr_name = in_name_arg;

	if (check_for_unique_name_token) {
		substr_name = in_name_arg.substr(1);

		// No need to do anything else with this if already unique.
		if (in_node_arg->is_unique_name_in_owner()) {
			check_for_unique_name_token = false;
			// Do not set scene root as unique.
		} else if (get_stage()->get_edited_scene_root() == in_node_arg) {
			check_for_unique_name_token = false;
			String text = TTR("Root nodes cannot be accessed as unique names in their own scene. Instantiate in another scene and set as unique name there.");
			if (error->is_visible()) {
				error->set_text(error->get_text() + "\n\n" + text);
			} else {
				error->set_text(text);
				error->popup_centered();
			}
		}
	}

	String new_name = substr_name.validate_node_name();

	// If in_name_arg only has "%" at the beginning and no other invalid characters, do not error.
	if (new_name != substr_name) {
		String text = TTR("Invalid node name, the following characters are not allowed:") + "\n" + String::get_invalid_node_name_characters();
		if (error->is_visible()) {
			if (!error->get_meta("invalid_character", false)) {
				error->set_text(error->get_text() + "\n\n" + text);
				error->set_meta("invalid_character", true);
			}
		} else {
			error->set_text(text);
			error->set_meta("invalid_character", true);
			error->set_meta("same_unique_name", false);
			error->popup_centered();
		}
	}

	// Trim leading/trailing whitespace to prevent node names from containing accidental whitespace,
	// which would make it more difficult to get the node via `get_entity()`.
	new_name = new_name.strip_edges();
	if (new_name.is_empty() && in_node_arg->get_owner() != nullptr && in_node_arg->is_instance()) {
		// If name is empty and node is root of an instance, revert to the original name.
		const Ref<Prefab> node_scene = ResourceLoader::load(in_node_arg->get_scene_file_path());
		if (node_scene.is_valid()) {
			const Ref<SceneState> &state = node_scene->get_state();
			if (state->get_entity_count() > 0) {
				new_name = state->get_entity_name(0); // Root's name.
			}
		}
	}

	if (new_name.is_empty()) {
		// If name is still empty, fallback to class name.
		if (GET_PROJECT_SETTING("editor/naming/node_name_casing").operator int() != NAME_CASING_PASCAL_CASE) {
			new_name = Entity::adjust_name_casing(in_node_arg->get_class());
		} else {
			new_name = in_node_arg->get_class();
		}
	}

	new_name = in_node_arg->get_parent()->prevalidate_child_name(in_node_arg, new_name);
	if (new_name == in_node_arg->get_name()) {
		item->set_text(0, new_name);
		// If setting name as unique, check for existing unique node below first.
		if (!check_for_unique_name_token) {
			return;
		}
	}

	// We previously made sure name is not the same as current name
	// so that it won't complain about already used unique name when not changing name.
	if ((check_for_unique_name_token || in_node_arg->is_unique_name_in_owner()) && get_stage()->get_edited_scene_root()->get_entity_or_null("%" + new_name)) {
		check_for_unique_name_token = false;
		String text = vformat(TTR("A node with the unique name %s already exists in this scene."), new_name);
		if (error->is_visible()) {
			if (!error->get_meta("same_unique_name", false)) {
				error->set_text(error->get_text() + "\n\n" + text);
				error->set_meta("same_unique_name", true);
			}
		} else {
			error->set_text(text);
			error->set_meta("same_unique_name", true);
			error->set_meta("invalid_character", false);
			error->popup_centered();
		}
		item->set_text(0, in_node_arg->get_name());
		if (in_node_arg->is_unique_name_in_owner()) {
			return;
		}
	}

	// If same name and check_for_unique_name_token is still true, now set as unique.
	// This is separate from final action so "Rename Entity" is not added to undo history.
	if (new_name == in_node_arg->get_name()) {
		if (check_for_unique_name_token) {
			if (!is_scene_tree_dock) {
				in_node_arg->set_unique_name_in_owner(true);
			} else {
				EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
				undo_redo->create_action(TTR("Enable Scene Unique Name(s)"));
				undo_redo->add_undo_method(in_node_arg, "set_unique_name_in_owner", false);
				undo_redo->add_do_method(in_node_arg, "set_unique_name_in_owner", true);
				undo_redo->commit_action();
			}
		}
		return;
	}

	if (!is_scene_tree_dock) {
		in_node_arg->set_name(new_name);
		if (check_for_unique_name_token) {
			in_node_arg->set_unique_name_in_owner(true);
		}
		item->set_metadata(0, _get_node_path(in_node_arg));
		emit_signal(CACHED_NAME("entity_renamed"));
	} else {
		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(TTR("Rename Node"), UndoRedo::MERGE_DISABLE, in_node_arg);

		if (check_for_unique_name_token) {
			undo_redo->add_undo_method(in_node_arg, "set_unique_name_in_owner", false);
		}

		emit_signal(CACHED_NAME("node_prerename"), in_node_arg, new_name);

		undo_redo->add_undo_method(in_node_arg, "set_name", in_node_arg->get_name());
		undo_redo->add_undo_method(item, "set_metadata", 0, _get_node_path(in_node_arg));
		undo_redo->add_undo_method(item, "set_text", 0, in_node_arg->get_name());

		undo_redo->add_do_method(in_node_arg, "set_name", new_name);
		undo_redo->add_do_method(item, "set_metadata", 0, _get_node_path(in_node_arg));
		undo_redo->add_do_method(item, "set_text", 0, new_name);

		if (check_for_unique_name_token) {
			undo_redo->add_do_method(in_node_arg, "set_unique_name_in_owner", true);
		}

		undo_redo->commit_action();
	}
}

void StageEditor::_edited() {
	TreeItem *which = tree->get_next_selected(nullptr);
	RETURN_IF_NULL(which);
	TreeItem *edited = tree->get_edited();
	RETURN_IF_NULL(edited);

	if (is_scene_tree_dock && tree->get_next_selected(which)) {
		List<Entity *> nodes_to_rename;
		for (TreeItem *item = which; item; item = tree->get_next_selected(item)) {
			Entity *n = _get_node(item->get_metadata(0));
			RETURN_IF_NULL(n);
			nodes_to_rename.push_back(n);
		}
		RETURN_IF(nodes_to_rename.is_empty());

		EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
		undo_redo->create_action(TTR("Rename Nodes"), UndoRedo::MERGE_DISABLE, nodes_to_rename.front()->get(), true);

		TreeItem *item = which;
		String new_name = edited->get_text(0);
		for (Entity *n : nodes_to_rename) {
			rename_node(n, new_name, item);
			item = tree->get_next_selected(item);
		}

		undo_redo->commit_action();
	} else {
		Entity *n = _get_node(which->get_metadata(0));
		RETURN_IF_NULL(n);
		rename_node(n, which->get_text(0));
	}
}

Entity *StageEditor::get_selected() {
	return selected;
}

void StageEditor::_update_marking_list(const HashSet<Entity *> &in_marked) {
	for (Entity *N : in_marked) {
		HashMap<Entity *, CachedNode>::Iterator I = node_cache.get(N);
		if (I) {
			node_cache.mark_dirty(N);
			node_cache.mark_children_dirty(N, true);
		}
	}
}

void StageEditor::set_marked(const HashSet<Entity *> &in_marked, bool in_selectable, bool in_children_selectable) {
	_update_if_clean();

	_update_marking_list(marked);
	_update_marking_list(in_marked);

	marked = in_marked;

	marked_selectable = in_selectable;
	marked_children_selectable = in_children_selectable;
	_update_tree();
}

void StageEditor::set_marked(Entity *in_marked, bool in_selectable, bool in_children_selectable) {
	HashSet<Entity *> s;
	if (in_marked) {
		s.insert(in_marked);
	}
	set_marked(s, in_selectable, in_children_selectable);
}

void StageEditor::set_filter(const String &in_filter) {
	filter = in_filter;
	_update_filter(nullptr, true);
}

String StageEditor::get_filter() const {
	return filter;
}

String StageEditor::get_filter_term_warning() {
	return filter_term_warning;
}

void StageEditor::set_show_all_nodes(bool in_show_all_nodes) {
	show_all_nodes = in_show_all_nodes;
	_update_filter(nullptr, true);
}

void StageEditor::set_as_scene_tree_dock() {
	is_scene_tree_dock = true;
	tree->set_theme_type_variation("StageTree");
}

void StageEditor::set_display_foreign_nodes(bool in_display) {
	display_foreign = in_display;
	_update_tree();
}

void StageEditor::clear_cache() {
	node_cache.force_update = true;
	member_callable(this, &StageEditor::_update_tree).call_deferred(false);
	tree_dirty = true;
}

void StageEditor::set_valid_types(const Vector<StringName> &in_valid) {
	valid_types = in_valid;
	clear_cache();
}

void StageEditor::set_editor_selection(EditorSelection *in_selection) {
	editor_selection = in_selection;
	tree->set_select_mode(Tree::SELECT_MULTI);
	tree->set_cursor_can_exit_tree(false);
	editor_selection->connect("selection_changed", member_callable(this, &StageEditor::_selection_changed));
}

TreeItem *StageEditor::get_node_item(Entity *in_node_arg) const {
	const CachedNode *node = node_cache.cache.getptr(in_node_arg);
	if (node) {
		return node->item;
	}
	return nullptr;
}

void StageEditor::_update_selection(TreeItem *item) {
	RETURN_IF_NULL(item);

	EntityPath np = item->get_metadata(0);

	if (!is_inside_stage() || !get_scene_node() || !get_scene_node()->has_entity(np)) {
		return;
	}

	Entity *n = _get_node(np);

	if (!n) {
		return;
	}

	if (editor_selection->is_selected(n)) {
		if (!item->is_selected(0)) {
			item->select(0);
		}
	} else {
		if (item->is_selected(0)) {
			TreeItem *previous_cursor_item = tree->get_selected();
			item->deselect(0);
			if (previous_cursor_item) {
				previous_cursor_item->set_as_cursor(0);
			}
		}
	}

	TreeItem *c = item->get_first_child();

	while (c) {
		_update_selection(c);
		c = c->get_next();
	}
}

void StageEditor::_selection_changed() {
	if (!editor_selection) {
		return;
	}

	TreeItem *root = tree->get_root();

	if (!root) {
		return;
	}
	_update_selection(root);
}

void StageEditor::_cell_collapsed(Object *in_obj) {
	if (updating_tree) {
		return;
	}
	if (!can_rename) {
		return;
	}

	TreeItem *ti = Object::cast_to<TreeItem>(in_obj);
	if (!ti) {
		return;
	}

	bool collapsed = ti->is_collapsed();

	EntityPath np = ti->get_metadata(0);

	Entity *n = _get_node(np);
	RETURN_IF_NULL(n);

	n->set_display_folded(collapsed);
}

Variant StageEditor::get_drag_data_fw(const Point2 &in_point, Control *in_from) {
	if (!can_rename) {
		return Variant(); // Not editable tree.
	}

	if (tree->get_button_id_at_position(in_point) != -1) {
		return Variant(); // Dragging from button.
	}

	Vector<Entity *> selected_nodes;
	Vector<Ref<Texture2D>> icons;
	TreeItem *next = tree->get_next_selected(nullptr);
	while (next) {
		EntityPath np = next->get_metadata(0);

		Entity *n = _get_node(np);
		if (n) {
			selected_nodes.push_back(n);
			icons.push_back(next->get_icon(0));
		}
		next = tree->get_next_selected(next);
	}

	if (selected_nodes.is_empty()) {
		return Variant();
	}

	VBoxContainer *vb = heap_new(VBoxContainer);
	Array objs;
	int list_max = 10;
	float opacity_step = 1.0f / list_max;
	float opacity_item = 1.0f;
	for (int i = 0; i < selected_nodes.size(); i++) {
		if (i < list_max) {
			HBoxContainer *hb = heap_new(HBoxContainer);
			TextureRect *tf = heap_new(TextureRect);
			int icon_size = get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));
			tf->set_custom_minimum_size(Size2(icon_size, icon_size));
			tf->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
			tf->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
			tf->set_texture(icons[i]);
			hb->add_child(tf);
			Label *label = heap_new(Label(selected_nodes[i]->get_name()));
			label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
			hb->add_child(label);
			vb->add_child(hb);
			hb->set_modulate(Color(1, 1, 1, opacity_item));
			opacity_item -= opacity_step;
		}
		EntityPath p = selected_nodes[i]->get_path();
		objs.push_back(p);
	}

	set_drag_preview(vb);
	Dictionary drag_data;
	drag_data["type"] = "nodes";
	drag_data["nodes"] = objs;
	drag_data["scene_root"] = get_stage()->get_edited_scene_root();

	tree->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN | Tree::DROP_MODE_ON_ITEM);
	emit_signal(CACHED_NAME("nodes_dragged"));

	return drag_data;
}

bool StageEditor::_is_script_type(const StringName &in_type_arg) const {
	return (script_types->has(in_type_arg));
}

EntityPath StageEditor::_get_node_path(Entity *in_node_arg) const {
	if (likely(get_scene_node())) {
		return get_scene_node()->get_path_to(in_node_arg);
	}
	return EntityPath();
}

Entity *StageEditor::_get_node(const EntityPath &in_path) const {
	if (likely(get_scene_node())) {
		return get_scene_node()->get_entity(in_path);
	}
	return nullptr;
}

bool StageEditor::_has_drop_selection(TreeItem *in_item, const Point2 &in_point) const {
	int section = (in_point == Vector2(Math::INF, Math::INF)) ? tree->get_drop_section_at_position(tree->get_item_rect(in_item).position) : tree->get_drop_section_at_position(in_point);
	return !(section < -1 || (section == -1 && !in_item->get_parent()));
}

bool StageEditor::can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const {
	if (!can_rename) {
		return false; // Not editable tree.
	}

	Dictionary d = in_data_arg;
	if (!d.has("type")) {
		return false;
	}

	Object *data_root = d.get("scene_root", (Object *)nullptr);
	if (data_root && get_stage()->get_edited_scene_root() != data_root) {
		return false;
	}

	TreeItem *item = (in_point == Vector2(Math::INF, Math::INF)) ? tree->get_selected() : tree->get_item_at_position(in_point);
	if (!item) {
		return false;
	}

	if (String(d["type"]) == "files") {
		Vector<String> files = d["files"];

		if (files.is_empty()) {
			return false; // TODO Weird?
		}

		if (_is_script_type(EditorFileSystem::get_singleton()->get_file_type(files[0]))) {
			tree->set_drop_mode_flags(Tree::DROP_MODE_ON_ITEM);
			return _has_drop_selection(item, in_point);
		}

		bool scene_drop = true;
		bool audio_drop = true;
		for (int i = 0; i < files.size(); i++) {
			String ftype = EditorFileSystem::get_singleton()->get_file_type(files[i]);
			if (ftype != "Prefab") {
				scene_drop = false;
			}
			if (audio_drop && !ClassRegistry::is_parent_class(ftype, "AudioStream")) {
				audio_drop = false;
			}
		}

		if (scene_drop) {
			tree->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN | Tree::DROP_MODE_ON_ITEM);
			return _has_drop_selection(item, in_point);
		}

		if (audio_drop) {
			if (files.size() > 1) {
				tree->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN);
			} else {
				tree->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN | Tree::DROP_MODE_ON_ITEM);
			}
			return _has_drop_selection(item, in_point);
		}

		if (files.size() > 1) {
			return false;
		}
		tree->set_drop_mode_flags(Tree::DROP_MODE_ON_ITEM);
		return _has_drop_selection(item, in_point);
	}

	if (String(d["type"]) == "script_list_element") {
		ScriptEditorBase *se = Object::cast_to<ScriptEditorBase>(d["script_list_element"]);
		if (se) {
			Ref<Resource> sr = se->get_edited_resource();
			if (_is_script_type(sr->get_class())) {
				tree->set_drop_mode_flags(Tree::DROP_MODE_ON_ITEM);
				return _has_drop_selection(item, in_point);
			}
		}
	}

	if (filter.is_empty() && String(d["type"]) == "nodes") {
		Array nodes = d["nodes"];

		for (int i = 0; i < nodes.size(); i++) {
			Entity *n = get_entity(nodes[i]);
			// Nodes from an instantiated scene can't be rearranged.
			if (n && n->get_owner() && n->get_owner() != get_scene_node() && n->get_owner()->is_instance()) {
				return false;
			}
		}

		return _has_drop_selection(item, in_point);
	}

	return false;
}

void StageEditor::drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) {
	if (!can_drop_data_fw(in_point, in_data_arg, in_from)) {
		return;
	}

	TreeItem *item = (in_point == Vector2(Math::INF, Math::INF)) ? tree->get_selected() : tree->get_item_at_position(in_point);
	if (!item) {
		return;
	}
	int section = (in_point == Vector2(Math::INF, Math::INF)) ? tree->get_drop_section_at_position(tree->get_item_rect(item).position) : tree->get_drop_section_at_position(in_point);
	if (section < -1) {
		return;
	}

	EntityPath np = item->get_metadata(0);
	Entity *n = _get_node(np);
	if (!n) {
		return;
	}

	Dictionary d = in_data_arg;

	if (String(d["type"]) == "nodes") {
		Array nodes = d["nodes"];
		emit_signal(CACHED_NAME("nodes_rearranged"), nodes, n, section);
	}

	if (String(d["type"]) == "files") {
		Vector<String> files = d["files"];

		String ftype = EditorFileSystem::get_singleton()->get_file_type(files[0]);
		if (_is_script_type(ftype)) {
			emit_signal(CACHED_NAME("script_dropped"), files[0], n);
		} else {
			emit_signal(CACHED_NAME("files_dropped"), files, n, section);
		}
	}

	if (String(d["type"]) == "script_list_element") {
		ScriptEditorBase *se = Object::cast_to<ScriptEditorBase>(d["script_list_element"]);
		if (se) {
			Ref<Resource> sr = se->get_edited_resource();
			if (_is_script_type(sr->get_class())) {
				// Check if we are setting a built-in script from another scene.
				if (sr->is_built_in()) {
					String src_scene = sr->get_path().get_slice("::", 0);
					Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
					String current_scene_path = edited_scene ? edited_scene->get_scene_file_path() : "";
					if (src_scene != current_scene_path) {
						sr = sr->duplicate();
						EditorNode::setup_built_in_resource(sr, current_scene_path);
					}
				}
				String sp = sr->get_path();
				emit_signal(CACHED_NAME("script_dropped"), sp, n);
			}
		}
	}
}

void StageEditor::_empty_clicked(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button != MouseButton::RIGHT) {
		return;
	}
	_rmb_select(in_pos_arg);
}

void StageEditor::_rmb_select(const Vector2 &in_pos_arg, MouseButton in_button) {
	if (in_button != MouseButton::RIGHT) {
		return;
	}
	emit_signal(CACHED_NAME("rmb_pressed"), tree->get_screen_position() + in_pos_arg);
}

void StageEditor::update_warning() {
	_warning_changed(nullptr);
}

void StageEditor::_warning_changed(Entity *in_for_node) {
	node_cache.mark_dirty(in_for_node);

	// Should use a timer.
	update_timer->start();
}

void StageEditor::set_auto_expand_selected(bool in_auto, bool in_update_settings) {
	if (in_update_settings) {
		EditorSettings::get_singleton()->set("docks/scene_tree/auto_expand_to_selected", in_auto);
	}
	auto_expand_selected = in_auto;
}

void StageEditor::set_hide_filtered_out_parents(bool in_hide, bool in_update_settings) {
	if (in_hide == hide_filtered_out_parents) {
		return;
	}

	if (in_update_settings) {
		EditorSettings::get_singleton()->set("docks/scene_tree/hide_filtered_out_parents", in_hide);
	}
	hide_filtered_out_parents = in_hide;

	if (hide_filtered_out_parents) {
		_update_filter();
	} else {
		node_cache.force_update = true;
		_update_tree();
	}
}

void StageEditor::set_accessibility_warnings(bool in_enable, bool in_update_settings) {
	if (in_update_settings) {
		EditorSettings::get_singleton()->set("docks/scene_tree/accessibility_warnings", in_enable);
	}
	accessibility_warnings = in_enable;
}

void StageEditor::set_connect_to_script_mode(bool in_enable) {
	connect_to_script_mode = in_enable;
	_update_tree();
}

void StageEditor::set_connecting_signal(bool in_enable) {
	connecting_signal = in_enable;
	_update_tree();
}

void StageEditor::set_update_when_invisible(bool in_enable) {
	update_when_invisible = in_enable;
	_update_tree();
}

void StageEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_tree"), &StageEditor::_update_tree, DEFVAL(false)); // Still used by UndoRedo.

	ClassRegistry::bind_method(D_METHOD("update_tree"), &StageEditor::update_tree);

	ADD_SIGNAL(MethodInfo("rows_changed"));
	ADD_SIGNAL(MethodInfo("node_selected"));
	ADD_SIGNAL(MethodInfo("entity_renamed"));
	ADD_SIGNAL(MethodInfo("node_prerename"));
	ADD_SIGNAL(MethodInfo("node_changed"));
	ADD_SIGNAL(MethodInfo("nodes_dragged"));
	ADD_SIGNAL(MethodInfo("nodes_rearranged", PropertyInfo(Variant::ARRAY, "paths"), PropertyInfo(Variant::OBJECT, "to_parent"), PropertyInfo(Variant::INT, "type")));
	ADD_SIGNAL(MethodInfo("files_dropped", PropertyInfo(Variant::PACKED_STRING_ARRAY, "files"), PropertyInfo(Variant::OBJECT, "to_parent"), PropertyInfo(Variant::INT, "type")));
	ADD_SIGNAL(MethodInfo("script_dropped", PropertyInfo(Variant::STRING, "file"), PropertyInfo(Variant::OBJECT, "to_parent")));
	ADD_SIGNAL(MethodInfo("rmb_pressed", PropertyInfo(Variant::VECTOR2, "position")));

	ADD_SIGNAL(MethodInfo("open"));
	ADD_SIGNAL(MethodInfo("open_script"));
}

StageEditor::StageEditor(bool in_label, bool in_can_rename, bool in_can_open_instance) :
		node_cache(this) {
	selected = nullptr;

	can_rename = in_can_rename;
	can_open_instance = in_can_open_instance;
	editor_selection = nullptr;

	if (in_label) {
		Label *label = heap_new(Label);
		label->set_theme_type_variation("HeaderSmall");
		label->set_position(Point2(10, 0));
		label->set_text(TTRC("Scene Tree (Nodes):"));

		add_child(label);
	}

	tree = heap_new(Tree);
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_anchor(SIDE_RIGHT, ANCHOR_END);
	tree->set_anchor(SIDE_BOTTOM, ANCHOR_END);
	tree->set_begin(Point2(0, in_label ? 18 : 0));
	tree->set_end(Point2(0, 0));
	tree->set_allow_reselect(true);
	tree->add_theme_constant_override("button_margin", 0);

	add_child(tree);

	SET_DRAG_FORWARDING_GCD(tree, StageEditor);
	if (in_can_rename) {
		tree->set_allow_rmb_select(true);
		tree->connect("item_mouse_selected", member_callable(this, &StageEditor::_rmb_select));
		tree->connect("empty_clicked", member_callable(this, &StageEditor::_empty_clicked));
	}

	tree->connect("cell_selected", member_callable(this, &StageEditor::_selected_changed));
	tree->connect("item_edited", member_callable(this, &StageEditor::_edited));
	tree->connect("multi_selected", member_callable(this, &StageEditor::_cell_multi_selected));
	tree->connect("button_clicked", member_callable(this, &StageEditor::_cell_button_pressed));
	tree->connect("nothing_selected", member_callable(this, &StageEditor::_deselect_items));
	tree->connect(SCENE_NAME(gui_input), member_callable(this, &StageEditor::_gui_input));
	tree->connect(SCENE_NAME(draw), member_callable(this, &StageEditor::_draw_kind_names));

	error = heap_new(AcceptDialog);
	add_child(error);

	warning = heap_new(AcceptDialog);
	add_child(warning);
	warning->set_title(TTRC("Node Configuration Warning!"));
	warning->set_flag(Window::FLAG_POPUP, true);

	last_hash = 0;
	blocked = 0;

	update_timer = heap_new(Timer);
	update_timer->connect("timeout", member_callable(this, &StageEditor::_update_tree).bind(false));
	update_timer->set_one_shot(true);
	update_timer->set_wait_time(0.5);
	add_child(update_timer);

	update_node_tooltip_delay = heap_new(Timer);
	update_node_tooltip_delay->set_wait_time(0.5);
	update_node_tooltip_delay->set_one_shot(true);
	add_child(update_node_tooltip_delay);

	revoke_dialog = heap_new(ConfirmationDialog);
	revoke_dialog->set_ok_button_text(TTRC("Revoke"));
	add_child(revoke_dialog);
	revoke_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &StageEditor::_update_ask_before_revoking_unique_name));
	VBoxContainer *vb = heap_new(VBoxContainer);
	revoke_dialog->add_child(vb);
	revoke_dialog_label = heap_new(Label);
	revoke_dialog_label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	vb->add_child(revoke_dialog_label);
	ask_before_revoke_checkbox = heap_new(CheckBox(TTRC("Don't Ask Again")));
	ask_before_revoke_checkbox->set_tooltip_text(TTRC("This dialog can also be enabled/disabled in the Editor Settings: Docks > Scene Tree > Ask Before Revoking Unique Name."));
	vb->add_child(ask_before_revoke_checkbox);

	script_types = heap_new(LocalVector<StringName>);
	ClassRegistry::get_inheriters_from_class("Script", *script_types);
}

StageEditor::~StageEditor() {
	heap_delete(script_types);
}

/******** DIALOG *********/

void StageDialog::popup_scenetree_dialog(Entity *in_selected_node, Entity *in_marked_node, bool in_marked_node_selectable, bool in_marked_node_children_selectable) {
	get_scene_tree()->set_marked(in_marked_node, in_marked_node_selectable, in_marked_node_children_selectable);
	get_scene_tree()->set_selected(in_selected_node);
	popup_centered_clamped(Size2(350, 700) * EDSCALE);
}

void StageDialog::_show_all_nodes_changed(bool in_button_pressed) {
	EditorSettings::get_singleton()->set_project_metadata("editor_metadata", "show_all_nodes_for_node_selection", in_button_pressed);
	tree->set_show_all_nodes(in_button_pressed);
}

void StageDialog::set_valid_types(const Vector<StringName> &in_valid) {
	if (allowed_types_hbox) {
		allowed_types_hbox->queue_destroy();
		allowed_types_hbox = nullptr;
		valid_type_icons.clear();
	}

	tree->set_valid_types(in_valid);

	if (in_valid.is_empty()) {
		return;
	}

	allowed_types_hbox = heap_new(HBoxContainer);
	content->add_child(allowed_types_hbox);
	content->move_child(allowed_types_hbox, 0);

	{
		Label *label = heap_new(Label(TTRC("Allowed:")));
		allowed_types_hbox->add_child(label);
	}

	HFlowContainer *hflow = heap_new(HFlowContainer);
	allowed_types_hbox->add_child(hflow);
	hflow->set_h_size_flags(Control::SIZE_EXPAND_FILL);

	for (const StringName &type : in_valid) {
		HBoxContainer *hb = heap_new(HBoxContainer);
		hflow->add_child(hb);

		// Attempt to get the correct name and icon for script path types.
		String name = type;
		Ref<Texture2D> icon = EditorNode::get_singleton()->get_class_icon(type);

		// If we can't find a global class icon, try to find one for the script.
		if (icon.is_null() && ResourceLoader::exists(type, "Script")) {
			Ref<Script> node_script = ResourceLoader::load(type);
			if (node_script.is_valid()) {
				name = name.get_file();
				icon = EditorNode::get_singleton()->get_object_icon(node_script.ptr());
			}
		}

		TextureRect *trect = heap_new(TextureRect);
		hb->add_child(trect);
		trect->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
		trect->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
		trect->set_meta("icon", icon);
		valid_type_icons.push_back(trect);

		Label *label = heap_new(Label);
		hb->add_child(label);
		label->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
		label->set_text(name);
		label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	}

	show_all_nodes->show();
	if (is_inside_stage()) {
		_update_valid_type_icons();
	}
}

void StageDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				tree->update_tree();

				// Select the search bar by default.
				member_callable((Control *)filter, &Control::grab_focus).call_deferred(false);
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			connect(SCENE_NAME(confirmed), member_callable(this, &StageDialog::_select));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_update_valid_type_icons();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			disconnect(SCENE_NAME(confirmed), member_callable(this, &StageDialog::_select));
		} break;
	}
}

void StageDialog::_update_valid_type_icons() {
	for (TextureRect *trect : valid_type_icons) {
		trect->set_custom_minimum_size(Vector2(get_theme_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor)), 0));
		trect->set_texture(trect->get_meta("icon"));
	}
}

void StageDialog::_cancel() {
	hide();
}

void StageDialog::_select() {
	if (tree->get_selected()) {
		// The signal may cause another dialog to be displayed, so be sure to hide this one first.
		hide();
		emit_signal(CACHED_NAME("selected"), tree->get_selected()->get_path());
	}
}

void StageDialog::_selected_changed() {
	get_ok_button()->set_disabled(!tree->get_selected());
}

void StageDialog::_filter_changed(const String &in_filter) {
	tree->set_filter(in_filter);
}

void StageDialog::register_members() {
	ClassRegistry::bind_method("_cancel", &StageDialog::_cancel);

	ADD_SIGNAL(MethodInfo("selected", PropertyInfo(Variant::ENTITY_PATH, "path")));
}

LineEdit *StageDialog::get_filter_line_edit() {
	return filter;
}

StageDialog::StageDialog() {
	set_title(TTRC("Select a Node"));
	content = heap_new(VBoxContainer);
	add_child(content);

	HBoxContainer *filter_hbc = heap_new(HBoxContainer);
	content->add_child(filter_hbc);

	filter = heap_new(FilterLineEdit);
	filter->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	filter->set_placeholder(TTRC("Filter Entities"));
	filter->add_theme_constant_override("minimum_character_width", 0);
	filter->connect(SCENE_NAME(text_changed), member_callable(this, &StageDialog::_filter_changed));

	register_text_enter(filter);

	filter_hbc->add_child(filter);

	// Add 'Show All' button to HBoxContainer next to the filter, visible only when valid_types is defined.
	show_all_nodes = heap_new(CheckButton);
	show_all_nodes->set_text(TTRC("Show All"));
	show_all_nodes->connect(SCENE_NAME(toggled), member_callable(this, &StageDialog::_show_all_nodes_changed));
	show_all_nodes->set_h_size_flags(Control::SIZE_SHRINK_BEGIN);
	show_all_nodes->hide();
	filter_hbc->add_child(show_all_nodes);

	MarginContainer *mc = heap_new(MarginContainer);
	mc->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	mc->set_theme_type_variation("NoBorderHorizontalWindow");
	content->add_child(mc);

	tree = heap_new(StageEditor(false, false, true));
	filter->set_forward_control(tree->get_scene_tree());
	tree->set_update_when_invisible(false);
	tree->get_scene_tree()->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
	tree->get_scene_tree()->connect("item_activated", member_callable(this, &StageDialog::_select));
	// Initialize button state, must be done after the tree has been created to update its 'show_all_nodes' flag.
	// This is also done before adding the tree to the content to avoid triggering unnecessary tree filtering.
	show_all_nodes->set_pressed(EditorSettings::get_singleton()->get_project_metadata("editor_metadata", "show_all_nodes_for_node_selection", false));
	mc->add_child(tree);

	// Disable the OK button when no node is selected.
	get_ok_button()->set_disabled(!tree->get_selected());
	tree->connect("node_selected", member_callable(this, &StageDialog::_selected_changed));
}

/******** CACHE *********/

HashMap<Entity *, StageEditor::CachedNode>::Iterator StageEditor::NodeCache::add(Entity *in_node_arg, TreeItem *in_item) {
	if (!in_node_arg) {
		return HashMap<Entity *, CachedNode>::Iterator();
	}

	return cache.insert(in_node_arg, CachedNode(in_node_arg, in_item));
}

HashMap<Entity *, StageEditor::CachedNode>::Iterator StageEditor::NodeCache::get(Entity *in_node_arg, bool in_deleted_ok) {
	if (!in_node_arg) {
		return HashMap<Entity *, CachedNode>::Iterator();
	}

	HashMap<Entity *, CachedNode>::Iterator I = cache.find(in_node_arg);
	if (I) {
		if (I->value.delete_serial != UINT16_MAX) {
			// Don't give us a node marked for deletion.
			if (!in_deleted_ok) {
				return HashMap<Entity *, CachedNode>::Iterator();
			}

			to_delete.erase(&I->value);
			I->value.delete_serial = UINT16_MAX;

			// If we were resurrected from near-death we might have been renamed.
			// Make sure that we are updated properly.
			mark_dirty(in_node_arg);
			mark_children_dirty(in_node_arg, true);
		}
	}

	return I;
}

bool StageEditor::NodeCache::has(Entity *in_node_arg) {
	return get(in_node_arg, false).operator bool();
}

void StageEditor::NodeCache::remove(Entity *in_node_arg, bool in_recursive) {
	if (!in_node_arg) {
		return;
	}

	if (in_node_arg == editor->selected) {
		editor->selected = nullptr;
	}

	if (in_node_arg == current_pinned_node) {
		current_pinned_node = nullptr;
		current_has_pin = false;
	}

	editor->marked.erase(in_node_arg);

	HashMap<Entity *, CachedNode>::Iterator I = cache.find(in_node_arg);
	if (I) {
		if (editor->is_scene_tree_dock) {
			EditorNode::get_singleton()->update_resource_count(I->key, true);
		}
		if (in_recursive) {
			int cc = in_node_arg->get_child_count(false);

			for (int i = 0; i < cc; i++) {
				remove(in_node_arg->get_child(i, false), in_recursive);
			}
		}

		if (current_scene_id != in_node_arg->get_instance_id()) {
			// Do not remove from the Tree control here. See delete_pending below.
			I->value.item->deselect(0);
			I->value.delete_serial = delete_serial;
			I->value.index = -1;
			I->value.cache_iterator = I;
			to_delete.insert(&I->value);
		} else {
			// If it is the root node, we leave the TreeItem and reuse it later.
			cache.remove(I);
		}
	}
}

void StageEditor::NodeCache::mark_dirty(Entity *in_node_arg, bool in_parents) {
	Entity *node = in_node_arg;
	while (node) {
		HashMap<Entity *, CachedNode>::Iterator I = cache.find(node);
		if (I) {
			I->value.dirty = true;
		}

		if (!in_parents) {
			break;
		}

		node = node->get_parent();
	}
}

void StageEditor::NodeCache::mark_children_dirty(Entity *in_node_arg, bool in_recursive) {
	if (!in_node_arg) {
		return;
	}

	int cc = in_node_arg->get_child_count(false);
	for (int i = 0; i < cc; i++) {
		Entity *c = in_node_arg->get_child(i, false);
		HashMap<Entity *, CachedNode>::Iterator IC = cache.find(c);

		if (IC) {
			IC->value.dirty = true;

			if (in_recursive) {
				mark_children_dirty(c, in_recursive);
			}
		}
	}
}

void StageEditor::NodeCache::delete_pending() {
	HashSet<CachedNode *>::Iterator I = to_delete.begin();
	while (I) {
		// We want to keep TreeItems around just long enough for a Entity removal,
		// and immediate reinsertion. This is what happens with moves and
		// type changes.
		if (Math::abs((*I)->delete_serial - delete_serial) >= 2) {
			heap_delete((*I)->item);
			cache.remove((*I)->cache_iterator);
			to_delete.remove(I);
		} else if (!(*I)->removed) {
			// We don't remove from the tree until now because if the node got
			// deleted from a @tool script the StageEditor might have had it
			// marked or selected before the node was removed. If we immediately
			// remove from the Tree control then we end up trying to scroll to an
			// Item without a parent.
			//
			// We might already be removed (and thus not have a parent) by rapid
			// undo/redo.
			if (!(*I)->removed) {
				TreeItem *parent = (*I)->item->get_parent();
				parent->remove_child((*I)->item);
			}
			(*I)->removed = true;
		}
		++I;
	}

	++delete_serial;
}

void StageEditor::NodeCache::clear() {
	for (CachedNode *E : to_delete) {
		// Only removed entries won't be automatically cleaned up by Tree::clear().
		if (E->removed) {
			heap_delete(E->item);
		}
	}
	cache.clear();
	to_delete.clear();
	current_pinned_node = nullptr;
	current_has_pin = false;
}
