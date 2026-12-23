/**************************************************************************/
/*  abstract_polygon_planar_editor.h                                      */

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "scene/planar/entity_planar.h"
#include "scene/ui/box_container.h"

class Button;
class CanvasItemEditor;
class ConfirmationDialog;

// The canvas tools that create, move and erase the points of polygons and lines.
// A subclass says which node holds the points and how they are stored.
class AbstractPolygon2DEditor : public HBoxContainer {
	ORBLIT_CLASS(AbstractPolygon2DEditor, HBoxContainer);

	// A point of one polygon. Polygon -1 is the one that is still being drawn.
	struct Vertex {
		int polygon = -1;
		int vertex = -1;

		Vertex() {}
		Vertex(int in_vertex) :
				vertex(in_vertex) {}
		Vertex(int in_polygon, int in_vertex) :
				polygon(in_polygon),
				vertex(in_vertex) {}

		[[nodiscard]] bool valid() const { return vertex >= 0; }
		[[nodiscard]] bool operator==(const Vertex &in_other) const { return polygon == in_other.polygon && vertex == in_other.vertex; }
		[[nodiscard]] bool operator!=(const Vertex &in_other) const { return !(*this == in_other); }
	};

	struct PosVertex : public Vertex {
		Vector2 pos;

		PosVertex() {}
		PosVertex(const Vertex &in_vertex, const Vector2 &in_position) :
				Vertex(in_vertex),
				pos(in_position) {}
		PosVertex(int in_polygon, int in_vertex, const Vector2 &in_position) :
				Vertex(in_polygon, in_vertex),
				pos(in_position) {}
	};

	// Where the pointer of a mouse button event is.
	struct Pointer {
		Vector2 screen; // Canvas pixels.
		Vector2 local; // Snapped, in node space.
		Transform2D to_screen;
	};

	// What one stage of the mouse button handling did with an event.
	enum class ButtonResult {
		PASS_ON, // The next stage looks at it.
		TAKEN,
		LEFT_TO_CANVAS, // No later stage may take it.
	};

	// The theme items and the transform of one overlay draw.
	struct OverlayStyle;

	Button *button_create = nullptr;
	Button *button_edit = nullptr;
	Button *button_delete = nullptr;
	Button *button_center = nullptr;
	ConfirmationDialog *create_resource = nullptr;
	CanvasItemEditor *canvas_item_editor = nullptr;

	PosVertex edited_point; // Being dragged or drawn.
	Vertex hover_point; // Under the pointer.
	Vertex selected_point;
	PosVertex edge_point; // Where a click would insert a point.
	Vector2 original_mouse_pos;
	Vector<Vector2> pre_move_edit;

	// The polygon that is being drawn.
	Vector<Vector2> wip;
	bool wip_active = false;
	bool wip_destructive = false; // Hides the other polygons while one is drawn.

	// Moving the geometric center, which moves all polygons.
	bool edit_origin_and_center = false;
	bool center_drag = false;
	Vector2 center_drag_origin;
	Vector<Vector<Vector2>> pre_center_move_edit;

	bool _polygon_editing_enabled = false;

	Button *_add_tool_button(int in_option);
	Button *_add_mode_button(int in_mode, const String &in_name);

	void _set_mode(int in_mode);
	void _clear_edit_state();
	void _commit_new_polygon();
	void _move_origin_to_center();
	[[nodiscard]] int _min_point_count() const;
	[[nodiscard]] Vector<Vector<Vector2>> _get_polygons() const;

	[[nodiscard]] bool _is_node_shown() const;
	[[nodiscard]] bool _edits_points() const;
	[[nodiscard]] Transform2D _get_node_to_canvas() const;
	[[nodiscard]] Vector2 _snap_to_node(const Vector2 &in_screen) const;

	bool _resourceless_input(const Ref<InputEventMouseButton> &in_button);
	bool _button_input(const Ref<InputEventMouseButton> &in_button);
	ButtonResult _edit_button(const InputEventMouseButton &in_button, const Pointer &in_pointer);
	ButtonResult _press_point(const InputEventMouseButton &in_button, const Pointer &in_pointer);
	ButtonResult _release_point(const Pointer &in_pointer);
	ButtonResult _erase_closest(const Vector2 &in_screen);
	ButtonResult _create_button(const InputEventMouseButton &in_button, const Pointer &in_pointer);
	ButtonResult _center_button(const InputEventMouseButton &in_button, const Pointer &in_pointer);
	ButtonResult _grab_center(const Pointer &in_pointer);
	void _grab_point(const PosVertex &in_closest, const Pointer &in_pointer);
	void _insert_on_edge(const PosVertex &in_edge, const Pointer &in_pointer);
	void _place_point(const Pointer &in_pointer);
	void _start_wip(const Vector2 &in_local);
	void _extend_wip(const Pointer &in_pointer);

	void _motion_input(const InputEventMouseMotion &in_motion);
	void _drag_center(const Vector2 &in_local);
	void _drag_point(Vector2 in_local, bool in_shift);
	void _update_hover(const Vector2 &in_screen);

	bool _key_input(Key in_key);
	bool _wip_key(Key in_key);

	[[nodiscard]] bool _is_polygon_drawn(int in_polygon) const;
	void _draw_origin_markers(Control *in_overlay, const OverlayStyle &in_style) const;
	void _draw_polygon(Control *in_overlay, int in_polygon, const OverlayStyle &in_style) const;
	void _draw_previous_outline(Control *in_overlay, int in_polygon, const OverlayStyle &in_style) const;
	void _draw_point_handles(Control *in_overlay, int in_polygon, const Vector<Vector2> &in_shown, const OverlayStyle &in_style) const;

protected:
	enum {
		MODE_CREATE,
		MODE_EDIT,
		MODE_DELETE,
		CENTER_POLY,
	};

	int mode = MODE_EDIT;

	void _notification(int in_what);
	void _node_removed(Entity *in_node_arg);

	virtual void _menu_option(int in_option);
	void _wip_changed();
	void _wip_close();
	bool _wip_undo();
	void _wip_cancel();
	bool _commit_drag();
	void _cancel_drag();

	void remove_point(const Vertex &in_vertex);
	Vertex get_active_point() const;
	PosVertex closest_point(const Vector2 &in_pos_arg) const;
	PosVertex closest_edge_point(const Vector2 &in_pos_arg) const;
	bool _is_empty() const;

	// The node and its points. The defaults are for a single polygon in a "polygon" property.
	virtual Entity2D *_get_node() const = 0;
	virtual void _set_node(Entity *in_polygon) = 0;
	virtual bool _is_line() const;
	virtual bool _has_uv() const;
	virtual int _get_polygon_count() const;
	virtual Vector2 _get_offset(int in_idx_arg) const;
	virtual Variant _get_polygon(int in_idx_arg) const;
	virtual void _set_polygon(int in_idx_arg, const Variant &in_polygon) const;
	virtual Vector2 _get_geometric_center() const;

	// Undoable changes. Each adds to the action that is open.
	virtual void _action_add_polygon(const Variant &in_polygon);
	virtual void _action_remove_polygon(int in_idx_arg);
	virtual void _action_set_polygon(int in_idx_arg, const Variant &in_polygon);
	virtual void _action_set_polygon(int in_idx_arg, const Variant &in_previous, const Variant &in_polygon);
	virtual void _commit_action();

	// A node that keeps its points in a resource can lack one until it is made here.
	virtual bool _has_resource() const;
	virtual void _create_resource();

public:
	void disable_polygon_editing(bool in_disable, const String &in_reason);
	void set_edit_origin_and_center(bool in_enabled);
	void edit(Entity *in_polygon);

	bool forward_gui_input(const Ref<InputEvent> &in_event);
	void forward_canvas_draw_over_viewport(Control *in_overlay);

	AbstractPolygon2DEditor(bool in_wip_destructive = true);
};

class AbstractPolygon2DEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(AbstractPolygon2DEditorPlugin, EditorPlugin);

	AbstractPolygon2DEditor *polygon_editor = nullptr;
	String klass;

public:
	virtual String get_plugin_name() const override { return klass; }
	virtual bool handles(Object *in_object) const override;
	virtual void edit(Object *in_object) override;
	virtual void make_visible(bool in_visible) override;

	virtual bool forward_canvas_gui_input(const Ref<InputEvent> &in_event) override { return polygon_editor->forward_gui_input(in_event); }
	virtual void forward_canvas_draw_over_viewport(Control *in_overlay) override { polygon_editor->forward_canvas_draw_over_viewport(in_overlay); }

	AbstractPolygon2DEditorPlugin(AbstractPolygon2DEditor *in_polygon_editor, const String &in_class);
};
