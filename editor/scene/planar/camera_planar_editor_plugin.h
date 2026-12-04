/**************************************************************************/
/*  camera_planar_editor_plugin.h                                             */

#pragma once

#include "editor/plugins/editor_plugin.h"

class Camera2D;
class Label;
class MenuButton;

class Camera2DEditor : public Control {
	ORBLIT_CLASS(Camera2DEditor, Control);

	EditorPlugin *plugin = nullptr;

	enum Menu {
		MENU_SNAP_LIMITS_TO_VIEWPORT,
	};

	enum class Drag {
		NONE,
		LEFT,
		TOP,
		RIGHT,
		BOTTOM,
		TOP_LEFT,
		TOP_RIGHT,
		BOTTOM_LEFT,
		BOTTOM_RIGHT,
		CENTER,
	};
	Drag drag_type = Drag::NONE;
	Drag hover_type = Drag::NONE;

	Rect2 drag_revert;
	Vector2 center_drag_point;

	Camera2D *selected_camera = nullptr;

	friend class Camera2DEditorPlugin;
	MenuButton *options = nullptr;

	void _menu_option(int in_option);
	void _snap_limits_to_viewport(Camera2D *in_camera);
	void _update_overlays_if_needed(Camera2D *in_camera);
	void _update_hover(const Vector2 &in_mouse_pos);

protected:
	static void register_members();
	void _notification(int in_what);

public:
	void edit(Camera2D *in_camera);

	bool forward_canvas_gui_input(const Ref<InputEvent> &in_event);
	void forward_canvas_draw_over_viewport(Control *in_overlay);

	Camera2DEditor(EditorPlugin *in_plugin);
};

class Camera2DEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(Camera2DEditorPlugin, EditorPlugin);

	Camera2DEditor *camera_2d_editor = nullptr;

public:
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;

	virtual bool forward_canvas_gui_input(const Ref<InputEvent> &in_event) override { return camera_2d_editor->forward_canvas_gui_input(in_event); }
	virtual void forward_canvas_draw_over_viewport(Control *in_overlay) override { camera_2d_editor->forward_canvas_draw_over_viewport(in_overlay); }

	Camera2DEditorPlugin();
};
