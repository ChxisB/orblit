/**************************************************************************/
/*  control_editor_plugin.cpp                                             */

#include "control_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/ui/control_inspector_editors.h"

ControlOffsetTransformPreview::ControlOffsetTransformPreview(EditorPlugin *in_plugin) :
		plugin(in_plugin) {
}

void ControlOffsetTransformPreview::edit(Control *in_control) {
	if (in_control == selected_control) {
		return;
	}

	// Redraw the overlay whenever the Control redraws itself.
	const Callable update_overlays = member_callable(plugin, &EditorPlugin::update_overlays);
	if (selected_control) {
		selected_control->disconnect(SCENE_NAME(draw), update_overlays);
	}
	selected_control = in_control;
	if (selected_control) {
		selected_control->connect(SCENE_NAME(draw), update_overlays);
	}

	plugin->update_overlays();
}

void ControlOffsetTransformPreview::forward_canvas_draw_over_viewport(Control *in_overlay) const {
	if (!selected_control || !selected_control->is_offset_transform_enabled() || selected_control->is_offset_transform_visual_only()) {
		return;
	}

	const Transform2D layout = selected_control->get_global_transform() * selected_control->get_offset_transform().affine_inverse();
	const Transform2D canvas = CanvasItemEditor::get_singleton()->get_canvas_transform();
	const Size2 size = selected_control->get_size();

	// Clockwise from the top left.
	Point2 corners[4] = { Point2(), Point2(size.x, 0), size, Point2(0, size.y) };
	for (Point2 &corner : corners) {
		corner = canvas.xform(layout.xform(corner));
	}

	const Color color(0.5, 0.5, 0.5, 0.75);
	for (int i = 0; i < 4; i++) {
		in_overlay->draw_dashed_line(corners[i], corners[(i + 1) % 4], color, 5.0, 4.0);
	}
}

ControlEditorPlugin::ControlEditorPlugin() {
	ControlEditorToolbar *toolbar = heap_new(ControlEditorToolbar);
	toolbar->hide();
	add_control_to_container(CONTAINER_CANVAS_EDITOR_MENU, toolbar);

	offset_transform_preview = heap_new(ControlOffsetTransformPreview(this));
	EditorNode::get_singleton()->get_gui_base()->add_child(offset_transform_preview);

	Ref<EditorInspectorPluginControl> inspector_plugin;
	inspector_plugin.instantiate();
	add_inspector_plugin(inspector_plugin);
}

void ControlEditorPlugin::edit(Object *in_object) {
	offset_transform_preview->edit(Object::cast_to<Control>(in_object));
}

bool ControlEditorPlugin::handles(Object *in_object) const {
	return Object::cast_to<Control>(in_object) != nullptr;
}

void ControlEditorPlugin::forward_canvas_draw_over_viewport(Control *in_overlay) {
	offset_transform_preview->forward_canvas_draw_over_viewport(in_overlay);
}
