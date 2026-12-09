/**************************************************************************/
/*  audio_bus_drop.h                                                      */

#pragma once

#include "scene/ui/control.h"

// Outlines a control that would accept the bus being dragged.
void audio_bus_draw_drop_outline(Control *in_control);

// The target after the last strip, shown while a bus is dragged.
class EditorAudioBusDrop : public Control {
	ORBLIT_CLASS(EditorAudioBusDrop, Control);

	mutable bool hovering_drop = false;

	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;

	void _set_hovering(bool in_hovering);

protected:
	static void register_members();
	void _notification(int in_what);
};
