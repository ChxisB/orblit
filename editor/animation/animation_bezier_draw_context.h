/**************************************************************************/
/*  animation_bezier_draw_context.h                                       */

#pragma once

#include "editor/animation/animation_bezier_editor.h"

// Everything one redraw of the bezier view looks up once and shares between its steps: theme values, the
// row icons and the layout state of the track list. Only the draw files of the editor include this.
struct AnimationBezierTrackEdit::DrawContext {
	CurveView view;
	int limit = 0;
	int right_limit = 0;
	int h_separation = 0;
	int v_separation = 0;
	String lang;

	Ref<Font> font;
	int font_size = 0;
	Ref<Font> symbol_font;
	int symbol_font_size = 0;

	Color text_color;
	Color disabled_color;
	Color accent;
	Color h_line_color;
	Color v_line_color;
	Color focus_color;
	Color track_focus_color;

	Ref<Texture2D> remove_icon;
	Ref<Texture2D> visible_icon;
	Ref<Texture2D> hidden_icon;
	Ref<Texture2D> lock_icon;
	Ref<Texture2D> unlock_icon;
	Ref<Texture2D> solo_icon;

	// The track list is laid out from the top. `row_top` is where the next row starts and `margin` the
	// width of the node icon that the rows below it are indented by.
	int row_top = 0;
	int margin = 0;
	RBMap<int, Color> subtrack_colors;
	Color selected_track_color;
};
