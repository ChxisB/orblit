/**************************************************************************/
/*  line_planar_editor_plugin.cpp                                             */

#include "line_planar_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"

Entity2D *Line2DEditor::_get_node() const {
	return node;
}

void Line2DEditor::_set_node(Entity *in_line) {
	CanvasItem *ci_editor_control = CanvasItemEditor::get_singleton()->get_viewport_control();

	if (node) {
		node->disconnect(SCENE_NAME(draw), member_callable(ci_editor_control, &CanvasItem::queue_redraw));
	}

	node = Object::cast_to<Line2D>(in_line);
	if (node) {
		// Update the canvas overlay.
		node->connect(SCENE_NAME(draw), member_callable(ci_editor_control, &CanvasItem::queue_redraw));
	}
}

bool Line2DEditor::_is_line() const {
	return true;
}

Variant Line2DEditor::_get_polygon(int in_idx_arg) const {
	return _get_node()->get("points");
}

void Line2DEditor::_set_polygon(int in_idx_arg, const Variant &in_polygon) const {
	_get_node()->set("points", in_polygon);
}

void Line2DEditor::_action_set_polygon(int in_idx_arg, const Variant &in_previous, const Variant &in_polygon) {
	Entity2D *_node = _get_node();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(_node, "set_points", in_polygon);
	undo_redo->add_undo_method(_node, "set_points", in_previous);
}

Line2DEditorPlugin::Line2DEditorPlugin() :
		AbstractPolygon2DEditorPlugin(heap_new(Line2DEditor), "Line2D") {
}
