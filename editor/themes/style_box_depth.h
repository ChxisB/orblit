/**************************************************************************/
/*  style_box_depth.h                                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             ORBLIT ENGINE                              */
/*                        https://orblitengine.com                        */
/**************************************************************************/
/* Copyright (c) 2026-present Orblit Engine contributors (see AUTHORS.md). */
/*                                                                        */
/* PolyForm Shield License 1.0.0                                          */
/*                                                                        */
/* You may use this software for any purpose except to provide a product  */
/* that competes with it. The full terms are in LICENSE.txt, or at:       */
/* https://polyformproject.org/licenses/shield/1.0.0                      */
/*                                                                        */
/* Making games, apps, tools or services with this software is not        */
/* competition with it.                                                   */
/*                                                                        */
/* As far as the law allows, the software comes as is, without any        */
/* warranty or condition.                                                 */
/**************************************************************************/

#pragma once

#include "scene/resources/style_box_flat.h"

// A flat box with a second, tight shadow under its soft one. The border is the edge line, so a floating box
// reads as lifted in three layers.
class StyleBoxDepth final : public StyleBoxFlat {
	ORBLIT_CLASS(StyleBoxDepth, StyleBoxFlat);

	Color contact_color = Color(0, 0, 0, 0.5);
	int contact_size = 0;
	Point2 contact_offset;
	// Built on first use, and again after the box changes.
	mutable Ref<StyleBoxFlat> contact_layer;

	Ref<StyleBoxFlat> _get_contact_layer() const;
	void _drop_contact_layer();

protected:
	static void register_members();

public:
	StyleBoxDepth();

	void set_contact_shadow(const Color &in_color, int in_size_arg, const Point2 &in_offset_arg);

	void set_contact_shadow_color(const Color &in_color);
	Color get_contact_shadow_color() const;

	void set_contact_shadow_size(int in_size_arg);
	int get_contact_shadow_size() const;

	void set_contact_shadow_offset(const Point2 &in_offset_arg);
	Point2 get_contact_shadow_offset() const;

	virtual Rect2 get_draw_rect(const Rect2 &in_rect_arg) const override;
	virtual void draw(RID in_canvas_item, const Rect2 &in_rect_arg) const override;
};
