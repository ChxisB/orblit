/**************************************************************************/
/*  animation_track_overlays.cpp                                          */

#include "animation_track_overlays.h"

#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/themes/editor_scale.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/animation.h"

namespace AnimationTrackOverlays {

int get_unavailable_start(const TimeView &in_view) {
	const int from_px = (in_view.length - in_view.scroll) * in_view.scale + in_view.limit;
	return MAX(from_px, in_view.limit);
}

PixelSpan get_section_span(double in_start, double in_end, const TimeView &in_view) {
	PixelSpan span;
	if (in_start >= in_view.length || in_end < 0) {
		return span;
	}

	float begin = MAX(0, in_start) - in_view.scroll;
	float end = MIN(in_view.length, in_end) - in_view.scroll;
	span.begin = MAX(begin * in_view.scale + in_view.limit, in_view.limit);
	span.end = MIN(end * in_view.scale + in_view.limit, in_view.limit_end);
	span.visible = true;
	return span;
}

bool find_marker_column(double in_time, const TimeView &in_view, float &out_x) {
	if (in_time < 0) {
		return false;
	}
	float x = in_time - in_view.scroll;
	x = x * in_view.scale + in_view.limit;
	out_x = x;
	return x >= in_view.limit && x < in_view.limit_end;
}

void draw_unavailable_area(Control &in_canvas, const TimeView &in_view) {
	const int from_px = get_unavailable_start(in_view);
	const Rect2 shaded(from_px, 0, in_view.limit_end - from_px, in_canvas.get_size().height);
	if (shaded.size.width > 0) {
		in_canvas.draw_rect(shaded, Color(0, 0, 0, 0.2));
	}
}

void draw_section_preview(Control &in_canvas, const TimeView &in_view, const Animation &in_animation, AnimationTrackEditor &in_editor) {
	const PackedStringArray section = in_editor.get_selected_section();
	if (section.size() != 2) {
		return;
	}

	double start_time = in_animation.get_marker_time(StringName(section[0]));
	double end_time = in_animation.get_marker_time(StringName(section[1]));

	// While the player runs, the preview stays put, so it keeps showing the playing section.
	const AnimationPlayer *player = AnimationPlayerEditor::get_singleton()->get_player();
	if (in_editor.is_marker_moving_selection() && !(player && player->is_playing())) {
		start_time += in_editor.get_marker_moving_selection_offset();
		end_time += in_editor.get_marker_moving_selection_offset();
	}

	const PixelSpan span = get_section_span(start_time, end_time, in_view);
	if (span.visible) {
		in_canvas.draw_rect(Rect2(Vector2(span.begin, 0), Vector2(span.end - span.begin, in_canvas.get_size().height)), Color(1, 0.1, 0.1, 0.2));
	}
}

void draw_marker_lines(Control &in_canvas, const TimeView &in_view, const Animation &in_animation, AnimationTrackEditor &in_editor) {
	for (const StringName marker : in_animation.get_marker_names()) {
		double time = in_animation.get_marker_time(marker);
		if (in_editor.is_marker_selected(marker) && in_editor.is_marker_moving_selection()) {
			time += in_editor.get_marker_moving_selection_offset();
		}

		float x = 0;
		if (!find_marker_column(time, in_view, x)) {
			continue;
		}
		Color color = in_animation.get_marker_color(marker);
		color.a = 0.2;
		in_canvas.draw_line(Point2(x, 0), Point2(x, in_canvas.get_size().height), color, Math::round(EDSCALE));
	}
}

} //namespace AnimationTrackOverlays
