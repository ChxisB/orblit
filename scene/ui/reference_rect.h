/**************************************************************************/
/*  reference_rect.h                                                      */

#pragma once

#include "scene/ui/control.h"

class ReferenceRect : public Control {
	ORBLIT_CLASS(ReferenceRect, Control);

	Color border_color = Color(1, 0, 0);
	float border_width = 1.0;
	bool editor_only = true;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_border_color(const Color &in_color);
	Color get_border_color() const;

	void set_border_width(float in_width_arg);
	float get_border_width() const;

	void set_editor_only(const bool &in_enabled);
	bool get_editor_only() const;
};
