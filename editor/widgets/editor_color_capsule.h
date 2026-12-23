/**************************************************************************/
/*  editor_color_capsule.h                                                */

#pragma once

#include "scene/ui/color_picker.h"

// A colour reads as a field with a round swatch and its hex code, and opens the picker.
class EditorColorCapsule final : public ColorPickerButton {
	ORBLIT_CLASS(EditorColorCapsule, ColorPickerButton);

	Point2 _place(real_t in_from_start, real_t in_top, real_t in_width) const;
	void _draw_swatch(const Point2 &in_centre, real_t in_radius);
	void _draw_hex(real_t in_from_start, real_t in_end);

protected:
	virtual void _draw_color() override;

public:
	[[nodiscard]] String get_hex() const;

	EditorColorCapsule();
};
