/**************************************************************************/
/*  cast_planar_editor_plugin.cpp                                             */

#include "cast_planar_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "scene/planar/physics/ray_cast_planar.h"
#include "scene/planar/physics/shape_cast_planar.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"

void Cast2DEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			get_stage()->connect("entity_removed", member_callable(this, &Cast2DEditor::_node_removed));
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			get_stage()->disconnect("entity_removed", member_callable(this, &Cast2DEditor::_node_removed));
		} break;
	}
}

void Cast2DEditor::_node_removed(Entity *in_node_arg) {
	if (in_node_arg == node) {
		node = nullptr;
	}
}

bool Cast2DEditor::forward_canvas_gui_input(const Ref<InputEvent> &in_event) {
	if (!node || !node->is_visible_in_stage()) {
		return false;
	}

	Viewport *vp = node->get_viewport();
	if (vp && !vp->is_visible_subviewport()) {
		return false;
	}

	Transform2D xform = canvas_item_editor->get_canvas_transform() * node->get_screen_transform();

	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT) {
		Vector2 target_position = node->get("target_position");

		Vector2 gpoint = mb->get_position();

		if (mb->is_pressed()) {
			if (xform.xform(target_position).distance_to(gpoint) < 8) {
				pressed = true;
				original_target_position = target_position;
				original_mouse_pos = gpoint;

				return true;
			} else {
				pressed = false;

				return false;
			}
		} else if (pressed) {
			if (original_mouse_pos != gpoint) {
				EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
				undo_redo->create_action(TTR("Set Target Position"));
				undo_redo->add_do_property(node, "target_position", target_position);
				undo_redo->add_do_method(canvas_item_editor, "update_viewport");
				undo_redo->add_undo_property(node, "target_position", original_target_position);
				undo_redo->add_undo_method(canvas_item_editor, "update_viewport");
				undo_redo->commit_action();
			}

			pressed = false;
			return true;
		}
	}

	Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid() && pressed) {
		Vector2 point = canvas_item_editor->get_canvas_item_manipulator()->snap_point(canvas_item_editor->get_canvas_transform().affine_inverse().xform(mm->get_position()));
		point = node->get_screen_transform().affine_inverse().xform(point);

		node->set("target_position", point);
		canvas_item_editor->update_viewport();

		return true;
	}

	return false;
}

void Cast2DEditor::forward_canvas_draw_over_viewport(Control *in_overlay) {
	if (!node || !node->is_visible_in_stage()) {
		return;
	}

	Viewport *vp = node->get_viewport();
	if (vp && !vp->is_visible_subviewport()) {
		return;
	}

	Transform2D gt = canvas_item_editor->get_canvas_transform() * node->get_screen_transform();

	const Ref<Texture2D> handle = get_editor_theme_icon(CACHED_NAME("EditorHandle"));
	in_overlay->draw_texture(handle, gt.xform((Vector2)node->get("target_position")) - handle->get_size() / 2);
}

void Cast2DEditor::edit(Entity2D *in_node_arg) {
	if (!canvas_item_editor) {
		canvas_item_editor = CanvasItemEditor::get_singleton();
	}

	if (node) {
		node->disconnect(SCENE_NAME(draw), member_callable((CanvasItem *)canvas_item_editor->get_viewport_control(), &CanvasItem::queue_redraw));
	}

	if (Object::cast_to<RayCast2D>(in_node_arg) || Object::cast_to<ShapeCast2D>(in_node_arg)) {
		node = in_node_arg;
		// Update the canvas overlay.
		node->connect(SCENE_NAME(draw), member_callable((CanvasItem *)canvas_item_editor->get_viewport_control(), &CanvasItem::queue_redraw));
	} else {
		node = nullptr;
	}

	canvas_item_editor->update_viewport();
}

///////////////////////

void Cast2DEditorPlugin::edit(Object *in_object) {
	cast_2d_editor->edit(Object::cast_to<Entity2D>(in_object));
}

bool Cast2DEditorPlugin::handles(Object *in_object) const {
	return Object::cast_to<RayCast2D>(in_object) != nullptr || Object::cast_to<ShapeCast2D>(in_object) != nullptr;
}

void Cast2DEditorPlugin::make_visible(bool in_visible) {
	if (!in_visible) {
		edit(nullptr);
	}
}

Cast2DEditorPlugin::Cast2DEditorPlugin() {
	cast_2d_editor = heap_new(Cast2DEditor);
	EditorNode::get_singleton()->get_gui_base()->add_child(cast_2d_editor);
}
