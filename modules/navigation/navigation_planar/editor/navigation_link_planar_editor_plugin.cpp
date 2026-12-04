/**************************************************************************/
/*  navigation_link_planar_editor_plugin.cpp                                  */

#include "navigation_link_planar_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"

void NavigationLink2DEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			get_stage()->connect("entity_removed", member_callable(this, &NavigationLink2DEditor::_node_removed));
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			get_stage()->disconnect("entity_removed", member_callable(this, &NavigationLink2DEditor::_node_removed));
		} break;
	}
}

void NavigationLink2DEditor::_node_removed(Entity *in_node_arg) {
	if (in_node_arg == node) {
		node = nullptr;
	}
}

bool NavigationLink2DEditor::forward_canvas_gui_input(const Ref<InputEvent> &in_event) {
	if (!node || !node->is_visible_in_stage()) {
		return false;
	}

	Viewport *vp = node->get_viewport();
	if (vp && !vp->is_visible_subviewport()) {
		return false;
	}

	real_t grab_threshold = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
	Transform2D xform = canvas_item_editor->get_canvas_transform() * node->get_screen_transform();

	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT) {
		if (mb->is_pressed()) {
			// Start position
			if (xform.xform(node->get_start_position()).distance_to(mb->get_position()) < grab_threshold) {
				start_grabbed = true;
				original_start_position = node->get_start_position();

				return true;
			} else {
				start_grabbed = false;
			}

			// End position
			if (xform.xform(node->get_end_position()).distance_to(mb->get_position()) < grab_threshold) {
				end_grabbed = true;
				original_end_position = node->get_end_position();

				return true;
			} else {
				end_grabbed = false;
			}
		} else {
			EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
			if (start_grabbed) {
				undo_redo->create_action(TTR("Set start_position"));
				undo_redo->add_do_method(node, "set_start_position", node->get_start_position());
				undo_redo->add_do_method(canvas_item_editor, "update_viewport");
				undo_redo->add_undo_method(node, "set_start_position", original_start_position);
				undo_redo->add_undo_method(canvas_item_editor, "update_viewport");
				undo_redo->commit_action();

				start_grabbed = false;

				return true;
			}

			if (end_grabbed) {
				undo_redo->create_action(TTR("Set end_position"));
				undo_redo->add_do_method(node, "set_end_position", node->get_end_position());
				undo_redo->add_do_method(canvas_item_editor, "update_viewport");
				undo_redo->add_undo_method(node, "set_end_position", original_end_position);
				undo_redo->add_undo_method(canvas_item_editor, "update_viewport");
				undo_redo->commit_action();

				end_grabbed = false;

				return true;
			}
		}
	}

	Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid()) {
		Vector2 point = canvas_item_editor->get_canvas_item_manipulator()->snap_point(canvas_item_editor->get_canvas_transform().affine_inverse().xform(mm->get_position()));
		point = node->get_screen_transform().affine_inverse().xform(point);

		if (start_grabbed) {
			node->set_start_position(point);
			canvas_item_editor->update_viewport();

			return true;
		}

		if (end_grabbed) {
			node->set_end_position(point);
			canvas_item_editor->update_viewport();

			return true;
		}
	}

	return false;
}

void NavigationLink2DEditor::forward_canvas_draw_over_viewport(Control *in_overlay) {
	if (!node || !node->is_visible_in_stage()) {
		return;
	}

	Viewport *vp = node->get_viewport();
	if (vp && !vp->is_visible_subviewport()) {
		return;
	}

	Transform2D gt = canvas_item_editor->get_canvas_transform() * node->get_screen_transform();
	Vector2 global_start_position = gt.xform(node->get_start_position());
	Vector2 global_end_position = gt.xform(node->get_end_position());

	// Only drawing the handles here, since the debug rendering will fill in the rest.
	const Ref<Texture2D> handle = get_editor_theme_icon(CACHED_NAME("EditorHandle"));
	in_overlay->draw_texture(handle, global_start_position - handle->get_size() / 2);
	in_overlay->draw_texture(handle, global_end_position - handle->get_size() / 2);
}

void NavigationLink2DEditor::edit(NavigationLink2D *in_node_arg) {
	if (!canvas_item_editor) {
		canvas_item_editor = CanvasItemEditor::get_singleton();
	}

	if (in_node_arg) {
		node = in_node_arg;
	} else {
		node = nullptr;
	}

	canvas_item_editor->update_viewport();
}

///////////////////////

void NavigationLink2DEditorPlugin::edit(Object *in_object) {
	editor->edit(Object::cast_to<NavigationLink2D>(in_object));
}

bool NavigationLink2DEditorPlugin::handles(Object *in_object) const {
	return Object::cast_to<NavigationLink2D>(in_object) != nullptr;
}

void NavigationLink2DEditorPlugin::make_visible(bool in_visible) {
	if (!in_visible) {
		edit(nullptr);
	}
}

NavigationLink2DEditorPlugin::NavigationLink2DEditorPlugin() {
	editor = heap_new(NavigationLink2DEditor);
	EditorNode::get_singleton()->get_gui_base()->add_child(editor);
}
