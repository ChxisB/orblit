/**************************************************************************/
/*  floating_view.h                                                       */
/**************************************************************************/

#pragma once

#include "core/containers/local_vector.h"
#include "scene/ui/control.h"

class ToolDock;

// Keeps a view's place in the editor layout while the view fills a layer behind the editor chrome.
// The containers over the view stop drawing and taking the mouse, so the view shows through them and
// the panels beside it float over it.
class FloatingView final : public Control {
	ORBLIT_CLASS(FloatingView, Control);

	struct Cleared {
		ObjectID control;
		MouseFilter mouse_filter = MOUSE_FILTER_STOP;
		float alpha = 1;
	};

	ObjectID view;
	ObjectID layer;
	ObjectID ornament;
	bool fill = true;
	bool queued = false;
	LocalVector<Cleared> cleared;

	bool _can_float() const;
	void _queue_update();
	void _update();
	void _move_view(Control *in_parent);
	void _clear_chrome();
	void _restore_chrome();

protected:
	void _notification(int in_what);

public:
	[[nodiscard]] ToolDock *get_view() const;
	void float_over(Control *in_layer);
	// An edge drawn around the view's place, which would frame nothing while the view fills the window.
	void hide_while_floating(Control *in_ornament);
	// A view that does not fill stays in its place, as one viewport of several does.
	void set_fill(bool in_fill);

	virtual Size2 get_minimum_size() const override;

	explicit FloatingView(ToolDock *in_view);
};
