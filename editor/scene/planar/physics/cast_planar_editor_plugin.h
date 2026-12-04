/**************************************************************************/
/*  cast_planar_editor_plugin.h                                               */

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "scene/planar/entity_planar.h"

class CanvasItemEditor;

class Cast2DEditor : public Control {
	ORBLIT_CLASS(Cast2DEditor, Control);

	CanvasItemEditor *canvas_item_editor = nullptr;
	Entity2D *node = nullptr;

	bool pressed = false;
	Point2 original_target_position;
	Vector2 original_mouse_pos;

protected:
	void _notification(int in_what);
	void _node_removed(Entity *in_node_arg);

public:
	bool forward_canvas_gui_input(const Ref<InputEvent> &in_event);
	void forward_canvas_draw_over_viewport(Control *in_overlay);
	void edit(Entity2D *in_node_arg);
};

class Cast2DEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(Cast2DEditorPlugin, EditorPlugin);

	Cast2DEditor *cast_2d_editor = nullptr;

public:
	virtual bool forward_canvas_gui_input(const Ref<InputEvent> &in_event) override { return cast_2d_editor->forward_canvas_gui_input(in_event); }
	virtual void forward_canvas_draw_over_viewport(Control *in_overlay) override { cast_2d_editor->forward_canvas_draw_over_viewport(in_overlay); }

	virtual String get_plugin_name() const override { return "Cast2D"; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool visible) override;

	Cast2DEditorPlugin();
};
