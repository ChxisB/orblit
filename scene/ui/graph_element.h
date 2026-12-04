/**************************************************************************/
/*  graph_element.h                                                       */

#pragma once

#include "scene/ui/container.h"

class GraphElement : public Container {
	ORBLIT_CLASS(GraphElement, Container);

protected:
	bool selected = false;
	bool resizable = false;
	bool resizing = false;
	bool draggable = true;
	bool selectable = true;

	Vector2 drag_from;
	Vector2 resizing_from;
	Vector2 resizing_from_size;

	Vector2 position_offset;

	bool scaling_menus = false;

	struct ThemeCache {
		Ref<Texture2D> resizer;
	} theme_cache;

#ifdef TOOLS_ENABLED
	void _edit_set_position(const Point2 &in_position) override;
#endif

protected:
	virtual void gui_input(const Ref<InputEvent> &in_ev) override;
	void _notification(int in_what);
	static void register_members();

	virtual void _resort();

	virtual Size2 get_minimum_size() const override;

	void _validate_property(PropertyInfo &in_property) const;

public:
	void set_position_offset(const Vector2 &in_offset_arg);
	Vector2 get_position_offset() const;

	void set_selected(bool in_selected);
	bool is_selected();

	void set_drag(bool in_drag);
	Vector2 get_drag_from();

	void set_resizable(bool in_enable);
	bool is_resizable() const;

	void set_draggable(bool in_draggable);
	bool is_draggable();

	void set_selectable(bool in_selectable);
	bool is_selectable();

	void set_scaling_menus(bool in_scaling_menus);
	bool is_scaling_menus() const;

	bool is_resizing() const {
		return resizing;
	}
};
