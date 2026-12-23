/**************************************************************************/
/*  abstract_polygon_planar_editor.h                                          */

#pragma once

#include "editor/plugins/editor_plugin.h"
#include "scene/planar/entity_planar.h"
#include "scene/ui/box_container.h"

class Button;
class CanvasItemEditor;
class ConfirmationDialog;

class AbstractPolygon2DEditor : public HBoxContainer {
	ORBLIT_CLASS(AbstractPolygon2DEditor, HBoxContainer);

	Button *button_create = nullptr;
	Button *button_edit = nullptr;
	Button *button_delete = nullptr;
	Button *button_center = nullptr;

	struct Vertex {
		Vertex() {}
		Vertex(int in_vertex) :
				vertex(in_vertex) {}
		Vertex(int in_polygon, int in_vertex) :
				polygon(in_polygon),
				vertex(in_vertex) {}

		bool operator==(const Vertex &in_vertex) const;
		bool operator!=(const Vertex &in_vertex) const;

		bool valid() const;

		int polygon = -1;
		int vertex = -1;
	};

	struct PosVertex : public Vertex {
		PosVertex() {}
		PosVertex(const Vertex &in_vertex, const Vector2 &in_pos_arg) :
				Vertex(in_vertex.polygon, in_vertex.vertex),
				pos(in_pos_arg) {}
		PosVertex(int in_polygon, int in_vertex, const Vector2 &in_pos_arg) :
				Vertex(in_polygon, in_vertex),
				pos(in_pos_arg) {}

		Vector2 pos;
	};

	PosVertex edited_point;
	Vertex hover_point; // point under mouse cursor
	Vertex selected_point; // currently selected
	PosVertex edge_point; // adding an edge point?
	Vector2 original_mouse_pos;

	Vector<Vector2> pre_move_edit;
	Vector<Vector2> wip;
	bool wip_active = false;
	bool wip_destructive = false;

	Vector<Vector<Vector2>> pre_center_move_edit;
	bool center_drag = false;
	Vector2 center_drag_origin;
	bool edit_origin_and_center = false;

	bool _polygon_editing_enabled = false;

	CanvasItemEditor *canvas_item_editor = nullptr;
	Panel *panel = nullptr;
	ConfirmationDialog *create_resource = nullptr;

protected:
	enum {
		MODE_CREATE,
		MODE_EDIT,
		MODE_DELETE,
		MODE_CONT,
		CENTER_POLY,
	};

	int mode = MODE_EDIT;

	virtual void _menu_option(int in_option);
	void _wip_changed();
	void _wip_close();
	bool _wip_undo();
	void _wip_cancel();

	void _notification(int in_what);
	void _node_removed(Entity *in_node_arg);

	bool _commit_drag();
	void _cancel_drag();

	void remove_point(const Vertex &in_vertex);
	Vertex get_active_point() const;
	PosVertex closest_point(const Vector2 &in_pos_arg) const;
	PosVertex closest_edge_point(const Vector2 &in_pos_arg) const;

	bool _is_empty() const;

	virtual Entity2D *_get_node() const = 0;
	virtual void _set_node(Entity *in_polygon) = 0;

	virtual bool _is_line() const;
	virtual bool _has_uv() const;
	virtual int _get_polygon_count() const;
	virtual Vector2 _get_offset(int in_idx_arg) const;
	virtual Variant _get_polygon(int in_idx_arg) const;
	virtual void _set_polygon(int in_idx_arg, const Variant &in_polygon) const;

	virtual void _action_add_polygon(const Variant &in_polygon);
	virtual void _action_remove_polygon(int in_idx_arg);
	virtual void _action_set_polygon(int in_idx_arg, const Variant &in_polygon);
	virtual void _action_set_polygon(int in_idx_arg, const Variant &in_previous, const Variant &in_polygon);
	virtual void _commit_action();

	virtual Vector2 _get_geometric_center() const;

	virtual bool _has_resource() const;
	virtual void _create_resource();

public:
	void disable_polygon_editing(bool in_disable, const String &in_reason);

	bool forward_gui_input(const Ref<InputEvent> &in_event);
	void forward_canvas_draw_over_viewport(Control *in_overlay);
	void set_edit_origin_and_center(bool in_enabled);

	void edit(Entity *in_polygon);
	AbstractPolygon2DEditor(bool in_wip_destructive = true);
};

class AbstractPolygon2DEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(AbstractPolygon2DEditorPlugin, EditorPlugin);

	AbstractPolygon2DEditor *polygon_editor = nullptr;
	String klass;

public:
	virtual bool forward_canvas_gui_input(const Ref<InputEvent> &in_event) override { return polygon_editor->forward_gui_input(in_event); }
	virtual void forward_canvas_draw_over_viewport(Control *in_overlay) override { polygon_editor->forward_canvas_draw_over_viewport(in_overlay); }

	virtual String get_plugin_name() const override { return klass; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;

	AbstractPolygon2DEditorPlugin(AbstractPolygon2DEditor *in_polygon_editor, const String &in_class);
};
