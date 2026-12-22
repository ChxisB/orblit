/**************************************************************************/
/*  animation_bezier_editor_draw.cpp                                      */

#include "animation_bezier_draw_context.h"

#include "core/string/translation_system.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/animation/animation_player.h"
#include "scene/ui/popup_menu.h"

AnimationBezierTrackEdit::DrawContext AnimationBezierTrackEdit::_make_draw_context() {
	DrawContext ctx;
	ctx.view = _get_view();
	ctx.limit = ctx.view.name_limit;
	ctx.right_limit = get_size().width;
	ctx.lang = _get_locale();

	ctx.font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	ctx.font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	ctx.symbol_font = get_theme_font(CACHED_NAME("source"), EditorStringName(EditorFonts));
	ctx.symbol_font_size = get_theme_font_size(CACHED_NAME("source_size"), EditorStringName(EditorFonts));

	ctx.text_color = get_theme_color(SCENE_NAME(font_color), CACHED_NAME("Label"));
	ctx.disabled_color = get_theme_color(CACHED_NAME("font_disabled_color"), EditorStringName(Editor));
	ctx.accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	ctx.h_line_color = get_theme_color(CACHED_NAME("h_line_color"), CACHED_NAME("AnimationBezierTrackEdit"));
	ctx.v_line_color = get_theme_color(CACHED_NAME("v_line_color"), CACHED_NAME("AnimationBezierTrackEdit"));
	ctx.focus_color = get_theme_color(CACHED_NAME("focus_color"), CACHED_NAME("AnimationBezierTrackEdit"));
	ctx.track_focus_color = get_theme_color(CACHED_NAME("track_focus_color"), CACHED_NAME("AnimationBezierTrackEdit"));

	// Both separations come from the h_separation constant, as the rows have always been spaced.
	ctx.h_separation = get_theme_constant(CACHED_NAME("h_separation"), CACHED_NAME("AnimationBezierTrackEdit"));
	ctx.v_separation = get_theme_constant(CACHED_NAME("h_separation"), CACHED_NAME("AnimationBezierTrackEdit"));

	ctx.remove_icon = get_editor_theme_icon(CACHED_NAME("Remove"));
	ctx.visible_icon = get_editor_theme_icon(CACHED_NAME("GuiVisibilityVisible"));
	ctx.hidden_icon = get_editor_theme_icon(CACHED_NAME("GuiVisibilityHidden"));
	ctx.lock_icon = get_editor_theme_icon(CACHED_NAME("Lock"));
	ctx.unlock_icon = get_editor_theme_icon(CACHED_NAME("Unlock"));
	ctx.solo_icon = get_editor_theme_icon(CACHED_NAME("AudioBusSolo"));
	return ctx;
}

void AnimationBezierTrackEdit::_draw_editor() {
	if (animation.is_null()) {
		return;
	}

	DrawContext ctx = _make_draw_context();
	_draw_frame(ctx);

	// The track list is rebuilt by every draw, so what it recorded for hit tests is dropped first.
	track_v_scroll_max = ctx.v_separation;
	ctx.row_top = ctx.v_separation + track_v_scroll;
	subtrack_icons.clear();
	node_icons.clear();
	subtracks.clear();

	_draw_marker_section(ctx);
	_draw_marker_lines(ctx);
	_draw_track_list(ctx);
	_draw_guides(ctx);
	_draw_curves(ctx);

	LocalVector<Point2> selected_pos;
	_draw_key_widgets(ctx, selected_pos);
	_draw_selection_box(ctx, selected_pos);
	_draw_box_selection();
}

void AnimationBezierTrackEdit::_draw_frame(const DrawContext &in_ctx) {
	if (has_focus(true)) {
		draw_rect(Rect2(Point2(1, 1), get_size() - Point2(1, 1)), in_ctx.focus_color, false, Math::round(EDSCALE));
	}

	// Past the end of the animation nothing can be keyed, so that part is dimmed.
	const int length_px = in_ctx.view.get_x(editor->get_current_animation()->get_length());
	const int dim_from = MAX(length_px, in_ctx.limit);
	const Rect2 unavailable(dim_from, 0, in_ctx.right_limit - dim_from, get_size().height);
	if (unavailable.size.width > 0) {
		draw_rect(unavailable, Color(0, 0, 0, 0.2));
	}

	draw_line(Point2(in_ctx.limit, 0), Point2(in_ctx.limit, get_size().height), in_ctx.v_line_color, Math::round(EDSCALE));
}

void AnimationBezierTrackEdit::_draw_marker_section(const DrawContext &in_ctx) {
	const PackedStringArray section = editor->get_selected_section();
	if (section.size() != 2) {
		return;
	}

	double start_time = animation->get_marker_time(StringName(section[0]));
	double end_time = animation->get_marker_time(StringName(section[1]));

	// The rect stays put while the player runs, so it keeps showing the section that plays.
	AnimationPlayer *player = AnimationPlayerEditor::get_singleton()->get_player();
	const bool playing = player && player->is_playing();
	if (editor->is_marker_moving_selection() && !playing) {
		start_time += editor->get_marker_moving_selection_offset();
		end_time += editor->get_marker_moving_selection_offset();
	}

	const bool overlaps = start_time < animation->get_length() && end_time >= 0;
	if (!overlaps) {
		return;
	}

	const int limit_end = get_size().width - timeline->get_buttons_width();
	const float start_offset = MAX(0, start_time) - in_ctx.view.scroll;
	const float end_offset = MIN(animation->get_length(), end_time) - in_ctx.view.scroll;
	const float left = MAX(start_offset * in_ctx.view.scale + in_ctx.limit, in_ctx.limit);
	const float right = MIN(end_offset * in_ctx.view.scale + in_ctx.limit, limit_end);
	draw_rect(Rect2(left, 0, right - left, get_size().height), Color(1, 0.1, 0.1, 0.2));
}

void AnimationBezierTrackEdit::_draw_marker_lines(const DrawContext &in_ctx) {
	for (const StringName marker : animation->get_marker_names()) {
		double time = animation->get_marker_time(marker);
		// A marker that is being dragged is shown where it will land.
		if (editor->is_marker_moving_selection() && editor->is_marker_selected(marker)) {
			time += editor->get_marker_moving_selection_offset();
		}
		const bool drawable = time >= 0;
		if (!drawable) {
			continue;
		}

		float column = time - in_ctx.view.scroll;
		column = column * in_ctx.view.scale + in_ctx.limit;
		Color line_color = animation->get_marker_color(marker);
		line_color.a = 0.2;
		draw_line(Point2(column, 0), Point2(column, get_size().height), line_color, Math::round(EDSCALE));
	}
}

void AnimationBezierTrackEdit::_draw_guides(const DrawContext &in_ctx) {
	const float min_left_scale = in_ctx.font->get_height(in_ctx.font_size) + in_ctx.v_separation;
	const AnimationBezierRules::GuideSpacing spacing = AnimationBezierRules::get_guide_spacing(min_left_scale, timeline_v_zoom);

	bool has_previous = false;
	int previous_band = 0;
	for (int row = in_ctx.font->get_height(in_ctx.font_size); row < get_size().height; row++) {
		float value = get_size().height / 2.0 - row;
		value *= timeline_v_zoom;
		value += timeline_v_scroll;

		// A guide is drawn where the value crosses into the next band.
		int band = int(value / spacing.scale);
		if (value < 0) {
			band -= 1;
		}
		const bool crossed = has_previous && band != previous_band;
		has_previous = true;
		previous_band = band;
		if (!crossed) {
			continue;
		}

		Color line_color = in_ctx.h_line_color;
		line_color.a *= 0.5;
		draw_line(Point2(in_ctx.limit, row), Point2(in_ctx.right_limit, row), line_color, Math::round(EDSCALE));

		Color label_color = in_ctx.text_color;
		label_color.a *= 0.5;
		const String label = TranslationSystem::get_singleton()->format_number(rtos(Math::snapped((band + 1) * spacing.scale, spacing.step)), in_ctx.lang);
		draw_string(in_ctx.font, Point2(in_ctx.limit + 8, row - 2), label, HORIZONTAL_ALIGNMENT_LEFT, -1, in_ctx.font_size, label_color);
	}
}

void AnimationBezierTrackEdit::_draw_curves(const DrawContext &in_ctx) {
	const Ref<Texture2D> point_icon = get_editor_theme_icon(CACHED_NAME("KeyValue"));

	for (const KeyValue<int, Color> &entry : in_ctx.subtrack_colors) {
		if (hidden_tracks.has(entry.key)) {
			continue;
		}
		_draw_track(entry.key, entry.value);

		for (int key = 0; key < animation->track_get_key_count(entry.key); key++) {
			const float time = animation->track_get_key_time(entry.key, key);
			const float value = animation->bezier_track_get_key_value(entry.key, key);
			const Vector2 pos(in_ctx.view.get_x(time), in_ctx.view.get_y(value));

			if (pos.x >= in_ctx.limit && pos.x <= in_ctx.right_limit) {
				draw_texture(point_icon, pos - point_icon->get_size() / 2.0, entry.value);
			}
		}
	}

	// The edited curve goes on top of the others.
	const bool edited_visible = selected_track >= 0 && animation->get_track_count() > 0 && !is_filtered && !hidden_tracks.has(selected_track);
	if (edited_visible) {
		_draw_track(selected_track, in_ctx.selected_track_color);
	}
}

void AnimationBezierTrackEdit::_draw_selection_box(const DrawContext &in_ctx, const LocalVector<Point2> &in_selected_pos) {
	selection_rect = Rect2();
	selection_handles_rect = Rect2();
	if (selection.size() <= 1) {
		return;
	}

	selection_rect.position = in_selected_pos[0];
	for (uint32_t i = 1; i < in_selected_pos.size(); i++) {
		selection_rect = selection_rect.expand(in_selected_pos[i]);
	}

	const int outer_ofs = Math::round(12 * EDSCALE);
	const int inner_ofs = Math::round(outer_ofs / 2.0);
	const Vector2 corner = selection_rect.position;
	const Vector2 inner(inner_ofs, inner_ofs);
	const Vector2 top_left = corner - inner;
	const Vector2 top_right = corner + Vector2(selection_rect.size.width + inner_ofs, -inner_ofs);
	const Vector2 bottom_left = corner + Vector2(-inner_ofs, selection_rect.size.height + inner_ofs);
	const Vector2 bottom_right = corner + selection_rect.size + inner;

	// An axis the box has no extent on cannot be scaled, so it gets no handle lines.
	if (selection_rect.size.height > CMP_EPSILON) {
		_draw_line_clipped(top_left, top_right, in_ctx.accent, in_ctx.limit, in_ctx.right_limit);
		_draw_line_clipped(bottom_left, bottom_right, in_ctx.accent, in_ctx.limit, in_ctx.right_limit);
	}
	if (selection_rect.size.width > CMP_EPSILON) {
		_draw_line_clipped(top_left, bottom_left, in_ctx.accent, in_ctx.limit, in_ctx.right_limit);
		_draw_line_clipped(top_right, bottom_right, in_ctx.accent, in_ctx.limit, in_ctx.right_limit);
	}

	selection_handles_rect.position = corner - Vector2(outer_ofs, outer_ofs);
	selection_handles_rect.size = selection_rect.size + Vector2(outer_ofs, outer_ofs) * 2;
}

Rect2 AnimationBezierTrackEdit::_get_box_selection_rect() const {
	const Vector2 low(MIN(box_drag.from.x, box_drag.to.x), MIN(box_drag.from.y, box_drag.to.y));
	const Vector2 high(MAX(box_drag.from.x, box_drag.to.x), MAX(box_drag.from.y, box_drag.to.y));
	return Rect2(low, high - low);
}

void AnimationBezierTrackEdit::_draw_box_selection() {
	if (!box_drag.active) {
		return;
	}

	const Rect2 box = _get_box_selection_rect();
	draw_rect(box, get_theme_color(CACHED_NAME("box_selection_fill_color"), EditorStringName(Editor)));
	draw_rect(box, get_theme_color(CACHED_NAME("box_selection_stroke_color"), EditorStringName(Editor)), false, Math::round(EDSCALE));
}

void AnimationBezierTrackEdit::_draw_line_clipped(const Vector2 &in_from, const Vector2 &in_to, const Color &in_color, int in_clip_left, int in_clip_right) {
	const AnimationBezierRules::Segment cut = AnimationBezierRules::clip_segment(in_from, in_to, in_clip_left, in_clip_right);
	if (cut.visible) {
		draw_line(cut.from, cut.to, in_color, Math::round(EDSCALE), true);
	}
}
