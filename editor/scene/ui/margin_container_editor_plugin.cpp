/**************************************************************************/
/*  margin_container_editor_plugin.cpp                                    */

#include "margin_container_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/themes/editor_scale.h"

void MarginContainerEditorPlugin::edit(Object *in_object) {
	if (margin_container) {
		margin_container->disconnect(CACHED_NAME("draw"), member_callable(CanvasItemEditor::get_singleton(), &CanvasItemEditor::update_viewport));
	}

	margin_container = Object::cast_to<MarginContainer>(in_object);

	if (margin_container) {
		margin_container->connect(CACHED_NAME("draw"), member_callable(CanvasItemEditor::get_singleton(), &CanvasItemEditor::update_viewport));
	}
	CanvasItemEditor::get_singleton()->update_viewport();
}

bool MarginContainerEditorPlugin::handles(Object *in_object) const {
	return Object::cast_to<MarginContainer>(in_object) != nullptr;
}

void MarginContainerEditorPlugin::forward_canvas_draw_over_viewport(Control *in_viewport_control) {
	if (!margin_container || !margin_container->is_visible_in_stage()) {
		return;
	}

	Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * margin_container->get_screen_transform();

	// NOTE: This color is copied from Camera2DEditor::forward_canvas_draw_over_viewport.
	// We may want to unify them somehow in the future.
	Color border_color = Color(1, 1, 0.25, 0.63);

	int border_width = Math::round(1 * EDSCALE);

	Rect2 rect = margin_container->_edit_get_rect();

	int margin_left = margin_container->get_margin_size(SIDE_LEFT);
	int margin_top = margin_container->get_margin_size(SIDE_TOP);
	int margin_right = margin_container->get_margin_size(SIDE_RIGHT);
	int margin_bottom = margin_container->get_margin_size(SIDE_BOTTOM);

	Vector2 p1, p2;

	// Calculate left margin line.
	p1 = xform.xform(rect.position + Vector2(margin_left, margin_top));
	p2 = xform.xform(rect.position + Vector2(margin_left, rect.size.y - margin_bottom));
	in_viewport_control->draw_line(p1, p2, border_color, border_width);

	// Calculate top margin line.
	p1 = xform.xform(rect.position + Vector2(margin_left, margin_top));
	p2 = xform.xform(rect.position + Vector2(rect.size.x - margin_right, margin_top));
	in_viewport_control->draw_line(p1, p2, border_color, border_width);

	// Calculate right margin line.
	p1 = xform.xform(rect.position + Vector2(rect.size.x - margin_right, margin_top));
	p2 = xform.xform(rect.position + Vector2(rect.size.x - margin_right, rect.size.y - margin_bottom));
	in_viewport_control->draw_line(p1, p2, border_color, border_width);

	// Calculate bottom margin line.
	p1 = xform.xform(rect.position + Vector2(margin_left, rect.size.y - margin_bottom));
	p2 = xform.xform(rect.position + Vector2(rect.size.x - margin_right, rect.size.y - margin_bottom));
	in_viewport_control->draw_line(p1, p2, border_color, border_width);
}
